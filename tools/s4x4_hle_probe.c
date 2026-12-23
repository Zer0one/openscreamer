/* Query existing POD/pcrecomp registrations without loading a game or
 * manufacturing fallback stubs. Input: one exact import resolver key per line. */
#include <stdio.h>
#include <string.h>
#include "win32hle.h"
#include "host.h"
#include "dinput.h"

const recomp_dispatch_entry_t recomp_dispatch_table[] = {{0, NULL}};
const uint32_t recomp_dispatch_count = 0;

int main(void)
{
    recomp_host_init();
    win32hle_register(pod_dinput_shims);
    char name[512];
    while (fgets(name, sizeof name, stdin)) {
        size_t length = strcspn(name, "\r\n");
        if (length == sizeof name - 1) return 2;
        name[length] = 0;
        if (*name) printf("%s\t%d\n", name, hle_resolve(name) != 0);
    }
    return ferror(stdin) ? 1 : 0;
}
