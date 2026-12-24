/*
 * coroutine.c - the change of stacks behind coroutine.h, by what the system itself gives:
 *
 *   Windows       fibers (kernel32: CreateFiberEx, SwitchToFiber).  The thread becomes a fiber
 *                 the first time it resumes a coroutine, and stays one.  NOT BUILT YET: this
 *                 half was written on a machine without a Windows compiler.
 *   elsewhere     the POSIX contexts (makecontext, swapcontext) of the C library: glibc on
 *                 Linux, libSystem on macOS (arm64 and x86_64), where the calls are marked
 *                 deprecated and still shipped.  The stack is pages of the system's with one
 *                 page below that may not be touched.
 *
 * No code of another project and nothing to install.  Not covered: a C library without the
 * contexts (musl; Android's before API 28) -- this file is then the one place to give another
 * change of stacks.
 *
 * The address checker (-fsanitize=address) is told of every change of stack.
 */

#include "engine/coroutine.h"

#if defined(__SANITIZE_ADDRESS__)
#define OS_COROUTINE_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define OS_COROUTINE_ASAN 1
#endif
#endif
#ifdef OS_COROUTINE_ASAN
void __sanitizer_start_switch_fiber(void **fake_stack_save, const void *bottom, size_t size);
void __sanitizer_finish_switch_fiber(void *fake_stack_save, const void **bottom_old, size_t *size_old);
#endif

#ifdef _WIN32

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600             /* IsThreadAFiber */
#endif
#include <windows.h>
#include <stdlib.h>

struct os_coroutine {
    os_coroutine_entry *entry;
    void  *with;
    LPVOID outside, inside;
    int    running, ended;
    size_t size;
};

static VOID CALLBACK run(LPVOID p)
{
    os_coroutine *c = p;
    c->entry(c->with);
    c->ended = 1;
    c->running = 0;
    SwitchToFiber(c->outside);          /* (a fiber's routine must not return: the thread would end) */
}

os_coroutine *os_coroutine_new(os_coroutine_entry *entry, void *with, size_t stack_bytes)
{
    os_coroutine *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->entry = entry; c->with = with; c->size = stack_bytes;
    /* (the size is what the stack may grow to, none of it taken in advance; the processor's
       floating-point state goes with the fiber) */
    c->inside = CreateFiberEx(0, stack_bytes, FIBER_FLAG_FLOAT_SWITCH, run, c);
    if (!c->inside) { free(c); return NULL; }
    return c;
}

int os_coroutine_resume(os_coroutine *c)
{
    if (c->ended) return 0;
    c->outside = IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiber(NULL);
    if (!c->outside) return 0;
    c->running = 1;
    SwitchToFiber(c->inside);
    return !c->ended;
}

void os_coroutine_yield(os_coroutine *c)
{
    c->running = 0;
    SwitchToFiber(c->outside);
}

int os_coroutine_inside(const os_coroutine *c) { return c->running; }

void os_coroutine_free(os_coroutine *c)
{
    if (!c) return;
    DeleteFiber(c->inside);
    free(c);
}

size_t os_coroutine_stack_used(const os_coroutine *c) { (void)c; return 0; }   /* (not measured here) */

#else

#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 700               /* the contexts: macOS gives their full size only when asked this way */
#endif
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE 1              /* MAP_ANON, with the line above */
#endif
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE 1               /* the same on Linux */
#endif
#include <stdint.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>

#if defined(__APPLE__) && defined(__clang__)
#pragma clang diagnostic ignored "-Wdeprecated-declarations"    /* marked so since macOS 10.6, and there */
#endif
#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif

enum { STACK_END = 256 };               /* bytes left alone above the stack */

struct os_coroutine {
    os_coroutine_entry *entry;
    void  *with;
    ucontext_t outside, inside;
    unsigned char *pages;               /* the guard page, then the stack */
    size_t guard, size;
    int    running, ended;
#ifdef OS_COROUTINE_ASAN
    void  *fake_outside, *fake_inside;
    const void *outside_bottom;
    size_t outside_size;
#endif
};

/* makecontext hands over whole numbers of the size of an int: the pointer comes in two halves */
static void run(unsigned low, unsigned high)
{
    os_coroutine *c = (os_coroutine *)(uintptr_t)((uint64_t)low | (uint64_t)high << 32);
#ifdef OS_COROUTINE_ASAN
    __sanitizer_finish_switch_fiber(NULL, &c->outside_bottom, &c->outside_size);
#endif
    c->entry(c->with);
    c->ended = 1;
    c->running = 0;
#ifdef OS_COROUTINE_ASAN
    __sanitizer_start_switch_fiber(NULL, c->outside_bottom, c->outside_size);    /* (NULL: this stack is not come back to) */
#endif
    /* the end of this routine goes on in `outside` (uc_link) */
}

os_coroutine *os_coroutine_new(os_coroutine_entry *entry, void *with, size_t stack_bytes)
{
    const long page_long = sysconf(_SC_PAGESIZE);
    const size_t page = page_long > 0 ? (size_t)page_long : 16384;
    os_coroutine *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->entry = entry; c->with = with;
    c->guard = page;
    c->size = (stack_bytes + STACK_END + page - 1) / page * page;
    c->pages = mmap(NULL, c->guard + c->size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (c->pages == MAP_FAILED) { free(c); return NULL; }
    mprotect(c->pages, c->guard, PROT_NONE);
    if (getcontext(&c->inside) != 0) { munmap(c->pages, c->guard + c->size); free(c); return NULL; }
    /* The stack ends a little under the pages' end, and what is above it stays zero: a library
       that lists its callers (backtrace; Metal does when it makes a queue) follows the frames
       upwards, and must find "no caller" there and not the end of the memory. */
    c->inside.uc_stack.ss_sp = c->pages + c->guard;
    c->inside.uc_stack.ss_size = c->size - STACK_END;
    c->inside.uc_link = &c->outside;
    const uint64_t me = (uint64_t)(uintptr_t)c;
    makecontext(&c->inside, (void (*)(void))run, 2, (unsigned)me, (unsigned)(me >> 32));
    return c;
}

int os_coroutine_resume(os_coroutine *c)
{
    if (c->ended) return 0;
    c->running = 1;
#ifdef OS_COROUTINE_ASAN
    __sanitizer_start_switch_fiber(&c->fake_outside, c->pages + c->guard, c->size);
#endif
    swapcontext(&c->outside, &c->inside);
#ifdef OS_COROUTINE_ASAN
    __sanitizer_finish_switch_fiber(c->fake_outside, NULL, NULL);
#endif
    return !c->ended;
}

void os_coroutine_yield(os_coroutine *c)
{
    c->running = 0;
#ifdef OS_COROUTINE_ASAN
    __sanitizer_start_switch_fiber(&c->fake_inside, c->outside_bottom, c->outside_size);
#endif
    swapcontext(&c->inside, &c->outside);
#ifdef OS_COROUTINE_ASAN
    __sanitizer_finish_switch_fiber(c->fake_inside, &c->outside_bottom, &c->outside_size);
#endif
}

int os_coroutine_inside(const os_coroutine *c) { return c->running; }

void os_coroutine_free(os_coroutine *c)
{
    if (!c) return;
    munmap(c->pages, c->guard + c->size);
    free(c);
}

/* the stack grows downwards and its pages begin as zeros: the lowest byte that is not one */
size_t os_coroutine_stack_used(const os_coroutine *c)
{
    const unsigned char *stack = c->pages + c->guard;
    size_t at = 0;
    while (at < c->size && !stack[at]) at++;
    return c->size - at;
}

#endif
