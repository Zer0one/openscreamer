/* Synthetic platform probe; no original game data. */
/* These checks must execute in Release builds too. */
#undef NDEBUG
#include <assert.h>
#include <float.h>
#include <stdint.h>
#include <string.h>
#include "host/port.c"
#include "engine/key_state.h"
/* the host's, which this probe has not */
/* the drive holds the game's own disc (host/music_disc.c) */
int os_drive_disc(void) { return OS_DRIVE_OWN; }
const char *os_drive_tracks(int *first, int *last) { *first = *last = 0; return NULL; }
void os_drive_own(int close) { (void)close; }
void os_drive_rest(void) { }
void host_error(const char *text, const char *window) { (void)window; fputs(text, stderr); }
void host_notice(os_own_text which) { (void)which; }
int host_detail_menu(void) { return 1; }
int host_detail_chosen(int level) { (void)level; return 0; }
int host_detail_told(void) { return 0; }
const char *host_switches(void) { return NULL; }                       /* (the environment's, as the program with a window) */
const char *host_switch(const char *name) { return (getenv)(name); }
static volatile int initialized = 17;
static volatile int zeroed;
volatile int common_value;
int main(void)
{
    os_key_state keys = {0};
    uint8_t visible[128];
    os_keys_begin(&keys);
    os_keys_event(&keys, 0x1c, 1);
    os_keys_event(&keys, 0x1c, 0);
    os_keys_read(&keys, visible);
    assert(visible[0x1c] == 1);              /* down and up in the same poll */
    os_keys_begin(&keys); os_keys_read(&keys, visible);
    assert(visible[0x1c] == 0);
    os_keys_event(&keys, 0x48, 1);
    os_keys_begin(&keys); os_keys_read(&keys, visible);
    assert(visible[0x48] == 1);              /* held across frames */
    os_keys_event(&keys, 0x48, 0); os_keys_read(&keys, visible);
    assert(visible[0x48] == 0);
    os_keys_event(&keys, 128, 1);            /* outside the scancode table */
    puts("PASS menu keys: short tap, release, held key, bounds");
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
    assert(mem_seek(m, LONG_MAX, SEEK_SET) == LONG_MAX);
    assert(mem_seek(m, 1, SEEK_CUR) == -1);
    assert(mem_seek(m, 0, 99) == -1);
    assert(fclose(f) == 0);
    puts("PASS funopen: read, seek SET/CUR/END, tell, EOF, invalid negative seek, close");
    K = calloc(1, sizeof *K);
    K->game = 2; K->colors = 1;
    char variant[256];
    assert(!strcmp(os_graphics_path("build/dec/MAP1/MAP1OPP.SPL", variant, sizeof variant), "build/dec/MAP1/MAP1OPP.SPL"));
    assert(!strcmp(os_graphics_path("build/dec/MAP1H01/MAP1.MLB", variant, sizeof variant), "build/dec/MAP1H02/MAP1.MLB"));
    assert(!strcmp(os_graphics_path("build/dec/MENU11/MAP1.COL", variant, sizeof variant), "build/dec/MENU11/MAP1.COL"));
    assert(!strcmp(os_graphics_path("build/dec/GAME1/GAMEL.SPR", variant, sizeof variant), "build/dec/GAME1/GAMEL.SPR"));
    assert(!strcmp(os_graphics_path("build/dec/MAP1H02/MAP1.MLB", variant, sizeof variant), "build/dec/MAP1H02/MAP1.MLB"));
    K->game = 1;
    assert(!strcmp(os_graphics_path("build/dec/MAP1H01/MAP1.MLB", variant, sizeof variant), "build/dec/MAP1H01/MAP1.MLB"));
    K->game=OS_GAME_RALLY;
    strcpy(K->home,"/private/tmp/rally-home");
    assert(!strcmp(os_path("openscreamer.cfg"),"/private/tmp/rally-home/openscreamer.rally.cfg"));
    assert(!strcmp(os_path("openscreamer.rally.cfg"),"/private/tmp/rally-home/openscreamer.rally.cfg"));
    assert(!strcmp(os_graphics_path("build/dec/MAP12/MAP1H.UNR",variant,sizeof variant),"build/dec/MAP12/MAP1H.UNR"));
    os_rally_paths rally;
    assert(os_rally_content_paths(&rally,7,1,2,5,0));
    assert(!strcmp(rally.graphics,"build/dec/MAP72") && !strcmp(rally.geometry,"MAP7H"));
    assert(!strcmp(rally.car,"build/dec/CARS102/AUTO5"));
    assert(!os_rally_content_paths(&rally,8,1,2,5,0) && !os_rally_content_paths(&rally,1,1,0,1,0));
    assert(!os_rally_content_paths(&rally,1,1,2,6,0));
    assert(os_rally_content_paths(&rally,3,1,1,2,1));
    assert(!strcmp(rally.car,"build/dec/CARS111/AUTO2") && !strcmp(rally.environment,"build/dec/ENVP311/ENV.MLB"));
    assert(!os_rally_content_paths(&rally,3,1,1,2,3));
    K->game=2;
    assert(!strcmp(os_path("openscreamer.cfg"),"/private/tmp/rally-home/openscreamer.cfg"));
    puts("PASS Rally: distinct content identity, explicit filenames, bounds and isolated settings");
    puts("PASS graphics dialect selection: data isolation, indexed ABI and explicit set 2");
    int *persistent = os_keep_calloc(1, sizeof *persistent);
    *persistent = 73;
    os_slot_set(5, persistent);
    assert(os_state_save());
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
    /* the end, and a second start in the same process */
    os_options_begin(&K->options);
    os_setenv("OS_PROBE", "one", 1); os_setenv("OS_PROBE", "two", 1);
    assert(!strcmp(os_getenv("OS_PROBE"), "two"));
    os_keep_free(persistent);
    assert(os_keep_calloc(1, 10) && os_malloc(10));
    os_end();
    assert(!K && !os_getenv("OS_PROBE"));
    os_end();
    char *wrong[] = { "openscreamer", "-colors", "17", NULL }, *none_there[] = { "openscreamer", "-data", "/nowhere", "-home", "/private/tmp", NULL };
    char *version[] = { "openscreamer", "--version", NULL };
    for (int again = 0; again < 3; again++) {
        assert(os_init(3, wrong) == OS_INIT_FAILED && !K);
        assert(os_init(5, none_there) == OS_INIT_FAILED && !K);
        assert(os_init(2, version) == OS_INIT_ANSWERED && !K);
    }
    puts("PASS end and start again: nothing kept, options gone, a start that fails leaves nothing and can be made again");
    return 0;
}
