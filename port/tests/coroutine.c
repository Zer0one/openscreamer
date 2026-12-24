/* The change of stacks behind engine/coroutine.h: a routine stopped and gone on with, what it
 * holds in its variables and in floating point kept, a large stack, a longjmp inside it, the
 * callers listed from inside it, the measure of the stack used, and many made, left in the
 * middle and let go. */
#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

#include "engine/coroutine.h"

#if defined(__APPLE__) || defined(__GLIBC__)
#include <execinfo.h>
#define WALKS_THE_STACK 1
#endif

static os_coroutine *me;
static int seen[8], nseen, failed;
static jmp_buf back;
static double expected;

static void check(int ok, const char *what)
{
    if (!ok) { printf("FAIL: %s\n", what); failed = 1; }
}

/* 400 KB of stack in use, and a stop with them in use */
static double deep(double x)
{
    volatile char pad[400 * 1024];
    for (size_t i = 0; i < sizeof pad; i += 1024) pad[i] = (char)(1 + i / 1024 % 100);
    os_coroutine_yield(me);
    for (size_t i = 0; i < sizeof pad; i += 1024) if (pad[i] != (char)(1 + i / 1024 % 100)) return -1.0;
    return x + 100.0;
}

static void jump(int n)
{
    if (n == 3) longjmp(back, n);
    os_coroutine_yield(me);
    jump(n + 1);
}

static void flow(void *with)
{
    int *count = with;
    double f = 1.5;
    for (int i = 0; i < 5; i++) {
        seen[nseen++] = i;
        f = f * 2.0 + sqrt((double)i);
        *count += 1;
        os_coroutine_yield(me);
    }
    check(f == expected, "a floating-point value kept over five stops");
    check(deep(3.0) == 103.0, "400 KB of stack kept over a stop");
#ifdef WALKS_THE_STACK
    {   /* a library that asks who called it (Metal does, when a queue is made) must find the stack's end */
        void *who[64];
        const int n = backtrace(who, 64);
        check(n > 0 && n < 64, "the callers listed from inside the coroutine");
    }
#endif
    const int r = setjmp(back);
    if (!r) jump(0);
    check(r == 3, "a longjmp inside the coroutine");
    seen[nseen++] = 99;
}

int main(void)
{
    int count = 0, resumes = 0;
    expected = 1.5;
    for (int i = 0; i < 5; i++) expected = expected * 2.0 + sqrt((double)i);
    me = os_coroutine_new(flow, &count, 1 << 20);
    if (!me) { puts("FAIL: no coroutine made"); return 1; }
    check(!os_coroutine_inside(me), "outside before the first resume");
    while (os_coroutine_resume(me)) {
        resumes++;
        check(!os_coroutine_inside(me), "outside after a stop");
    }
    check(count == 5 && nseen == 6 && seen[5] == 99 && resumes == 9, "five stops, the large one, three in the jump");
    check(!os_coroutine_resume(me), "an ended one stays ended");
    const size_t used = os_coroutine_stack_used(me);
#ifndef _WIN32
    check(used > 400 * 1024 && used < 1 << 20, "the stack used was measured");
#endif
    os_coroutine_free(me);
    for (int i = 0; i < 2000 && !failed; i++) {            /* left in the middle and let go */
        int some = 0;
        nseen = 0;
        os_coroutine *c = me = os_coroutine_new(flow, &some, 1 << 20);
        if (!c) { puts("FAIL: no coroutine made"); return 1; }
        os_coroutine_resume(c);
        os_coroutine_resume(c);
        os_coroutine_free(c);
        check(some == 2, "two stops of one left in the middle");
    }
    if (!failed) printf("coroutine: %d resumes, %zu bytes of stack used at most, 2000 made and let go\n", resumes, used);
    return failed;
}
