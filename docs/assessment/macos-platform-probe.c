/* Synthetic platform probe; no original game data. */
#include <assert.h>
#include <float.h>
#include <stdint.h>
#include <string.h>
#include "port.c"
static volatile int initialized = 17;
static volatile int zeroed;
volatile int common_value;
int main(void)
{
    membuf *m = malloc(sizeof *m);
    m->bytes = (unsigned char *)strdup("abcdef"); m->len = 6; m->at = 0;
    FILE *f = funopen(m, mem_read, NULL, mem_seek, mem_close);
    assert(f);
    char out[8] = {0};
    assert(fread(out, 1, 2, f) == 2 && !memcmp(out, "ab", 2));
    assert(fseek(f, -1, SEEK_CUR) == 0 && ftell(f) == 1);
    assert(fgetc(f) == 'b');
    assert(fseek(f, -2, SEEK_END) == 0 && fread(out, 1, 4, f) == 2 && !memcmp(out, "ef", 2));
    assert(feof(f));
    assert(fseek(f, 0, SEEK_SET) == 0 && !feof(f));
    assert(fseek(f, -1, SEEK_SET) != 0);
    assert(fclose(f) == 0);
    puts("PASS funopen: read, seek SET/CUR/END, tell, EOF, invalid negative seek, close");
    K = calloc(1, sizeof *K);
    int *persistent = os_keep_calloc(1, sizeof *persistent);
    *persistent = 73;
    os_slot_set(5, persistent);
    os_state_save();
    for (int cycle = 0; cycle < 20; ++cycle) {
        initialized = 999; zeroed = 888; common_value = 777;
        void *allocation = os_malloc(4096);
        assert(allocation && K->blocks);
        memset(allocation, 0xa5, 4096);
        os_state_restore();
        assert(initialized == 17 && zeroed == 0 && common_value == 0);
        assert(K && !K->blocks && os_slot(5) == persistent && *persistent == 73);
    }
    puts("PASS Mach-O reset: 20 cycles, initialized/zero/common globals, tracked allocations, persistent slot");
    printf("long double: size=%zu mantissa=%d; double mantissa=%d\n", sizeof(long double), LDBL_MANT_DIG, DBL_MANT_DIG);
    for (size_t i = 0; i < 3; ++i) printf("section %zu: %zu bytes\n", i, K->sections[i].len);
    return 0;
}
