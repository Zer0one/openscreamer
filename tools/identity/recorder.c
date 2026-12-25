/* What the program shows, plays and is told, recorded at its border with SDL (macOS).
 *
 * Built as a library and put under an unchanged openscreamer with DYLD_INSERT_LIBRARIES by
 * tools/identity_set.py. Nothing in the program knows about it. It answers for SDL:
 *
 *   the clock     its own: a picture shown takes IDENT_STEP microseconds, SDL_Delay what it was
 *                 asked. No real time passes, so a run repeats and is as fast as the computer.
 *   the pictures  one line for each SDL_RenderPresent in frames.txt: number, time in ms, size,
 *                 hash of the picture last handed over. Some are kept as PNG.
 *   the sound     the program's callback is called from the clock, on the program's own thread,
 *                 1024 frames at a time; sound.txt has the hash of each quarter of a second.
 *   the controls  keys, controllers and the closing of the window from a script (IDENT_SCRIPT);
 *                 the computer's own controllers are not seen. Rumble goes to rumble.txt.
 *
 * Script: one action a line, "<ms> down|up <scancode name>", "<ms> pad <n>" (n controllers there
 * from now on), "<ms> button <pad> <button> 0|1", "<ms> axis <pad> <axis> <value>",
 * "<ms> click <x> <y>" (in a screen of 960 x 720), "<ms> keep" (the next picture is kept), "<ms> quit".
 */
#include <SDL.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zlib.h>

#define SWAP(ours, theirs) \
    __attribute__((used)) static struct { const void *a, *b; } swap_##theirs \
    __attribute__((section("__DATA,__interpose"))) = { (const void *)(uintptr_t)&ours, (const void *)(uintptr_t)&theirs }

#define PADS 2
#define HZ 44100
#define CHUNK 1024

typedef struct { uint64_t at; int kind, a, b, c; } action;
enum { KEY_DOWN, KEY_UP, PAD, BUTTON, AXIS, CLICK, KEEP, QUIT };

static uint64_t now_us = 1000000;            /* the clock starts at one second: some code takes 0 for "never" */
static uint64_t step_us = 16667, end_us;
static unsigned asked;                        /* clock reads since it last moved */
static action *script;
static int nscript, next_action;
static Uint8 keys[SDL_NUM_SCANCODES];
static SDL_Event queue[256];
static int queue_from, queue_to;
static int npads;
static Uint8 pad_button[PADS][SDL_CONTROLLER_BUTTON_MAX];
static Sint16 pad_axis[PADS][SDL_CONTROLLER_AXIS_MAX];
static char out[900];
static FILE *f_frames, *f_sound, *f_rumble, *f_pcm;
static uint32_t *picture;
static int pic_w, pic_h, frame, keep_every, keep_next;
static uint64_t pic_hash;
static int *picks, npicks;
static SDL_AudioSpec audio;
static int audio_open, audio_paused = 1;
static uint64_t audio_from, audio_done;       /* clock when the device started; frames asked since */
static uint64_t sound_total, sound_hash;
static int in_audio;

static uint64_t hash_bytes(const void *p, size_t n, uint64_t h)
{
    const uint8_t *b = p;
    uint64_t lane[4] = { h ^ 0x9e3779b97f4a7c15u, h ^ 0xc2b2ae3d27d4eb4fu, h ^ 0x165667b19e3779f9u, h ^ 0x27d4eb2f165667c5u }, v;
    for (; n >= 32; n -= 32, b += 32)
        for (int i = 0; i < 4; i++) {
            memcpy(&v, b + 8 * i, 8);
            lane[i] = (lane[i] ^ v) * 0xff51afd7ed558ccdu;
            lane[i] ^= lane[i] >> 32;
        }
    for (; n; n--) lane[0] = (lane[0] ^ *b++) * 0x100000001b3u;
    for (int i = 1; i < 4; i++) { lane[0] = (lane[0] ^ lane[i]) * 0xc4ceb9fe1a85ec53u; lane[0] ^= lane[0] >> 29; }
    return lane[0];
}

static FILE *out_file(const char *name)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", out, name);
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "identity: %s: %s\n", path, strerror(errno)); _exit(97); }
    setvbuf(f, NULL, _IOFBF, 1 << 16);
    return f;
}

static void png_part(FILE *f, const char *kind, const uint8_t *data, uint32_t n)
{
    uint8_t w[8] = { n >> 24, n >> 16, n >> 8, n };
    memcpy(w + 4, kind, 4);
    fwrite(w, 1, 8, f);
    if (n) fwrite(data, 1, n, f);
    uint32_t c = (uint32_t)crc32(crc32(0, w + 4, 4), data, n);
    uint8_t e[4] = { c >> 24, c >> 16, c >> 8, c };
    fwrite(e, 1, 4, f);
}

static void keep_picture(void)
{
    if (!picture) return;
    const size_t row = 1 + 3 * (size_t)pic_w, size = row * (size_t)pic_h;
    uint8_t *raw = malloc(size), *packed;
    uLongf n = compressBound(size);
    packed = malloc(n);
    for (int y = 0; y < pic_h; y++) {
        uint8_t *q = raw + row * (size_t)y;
        *q++ = 0;
        for (int x = 0; x < pic_w; x++) {
            const uint32_t p = picture[y * pic_w + x];
            *q++ = (uint8_t)(p >> 16); *q++ = (uint8_t)(p >> 8); *q++ = (uint8_t)p;
        }
    }
    compress2(packed, &n, raw, size, 6);
    char name[40];
    snprintf(name, sizeof name, "f%06d.png", frame);
    FILE *f = out_file(name);
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    const uint32_t w = (uint32_t)pic_w, h = (uint32_t)pic_h;
    const uint8_t head[13] = { w >> 24, w >> 16, w >> 8, w, h >> 24, h >> 16, h >> 8, h, 8, 2, 0, 0, 0 };
    png_part(f, "IHDR", head, 13);
    png_part(f, "IDAT", packed, (uint32_t)n);
    png_part(f, "IEND", NULL, 0);
    fclose(f);
    free(raw); free(packed);
}

/* ---- the sound ---- */

static void sound_run(void)
{
    if (!audio_open || audio_paused || in_audio) return;
    static int16_t block[CHUNK * 2];
    in_audio = 1;
    while ((now_us - audio_from) * HZ / 1000000 >= audio_done + CHUNK) {
        memset(block, 0, sizeof block);
        audio.callback(audio.userdata, (Uint8 *)block, sizeof block);
        audio_done += CHUNK;
        sound_total += CHUNK;
        sound_hash = hash_bytes(block, sizeof block, sound_hash);
        if (f_pcm) fwrite(block, 1, sizeof block, f_pcm);
        if (sound_total / CHUNK % 11 == 0) {
            fprintf(f_sound, "%llu %llu %016llx\n", (unsigned long long)(sound_total / CHUNK / 11 - 1),
                    (unsigned long long)(now_us / 1000), (unsigned long long)sound_hash);
            sound_hash = 0;                   /* each line by itself: a difference shows where it is, and how long */
        }
    }
    in_audio = 0;
}

static int my_OpenAudio(SDL_AudioSpec *want, SDL_AudioSpec *got)
{
    if (want->freq != HZ || want->format != AUDIO_S16SYS || want->channels != 2 || !want->callback) {
        fprintf(stderr, "identity: a sound device the recorder does not know\n");
        _exit(97);
    }
    want->size = (Uint32)want->samples * 4;
    want->silence = 0;
    audio = *want;
    if (got) *got = *want;
    audio_open = 1; audio_paused = 1;
    return 0;
}
static void my_PauseAudio(int on)
{
    if (audio_paused && !on) { audio_from = now_us; audio_done = 0; }
    audio_paused = on;
}
static void my_CloseAudio(void) { audio_open = 0; audio_paused = 1; }
static void my_LockAudio(void) {}
static void my_UnlockAudio(void) {}

/* ---- the clock ---- */

static void finish(void)
{
    static int done;
    if (done || !f_frames) return;
    done = 1;
    fprintf(f_frames, "end %llu\n", (unsigned long long)(now_us / 1000));
    fclose(f_frames); fclose(f_sound); fclose(f_rumble);
    if (f_pcm) fclose(f_pcm);
}

static void clock_on(uint64_t us)
{
    now_us += us;
    asked = 0;
    sound_run();
    if (end_us && now_us > end_us + 20000000) {   /* told to quit twenty seconds ago */
        fprintf(stderr, "identity: the program did not end\n");
        finish();
        fflush(NULL);
        _exit(98);
    }
}
static void clock_asked(void) { if (++asked > 200000) clock_on(1000); }     /* a loop that waits by reading the clock */

static Uint32 my_GetTicks(void) { clock_asked(); return (Uint32)(now_us / 1000); }
static Uint64 my_GetTicks64(void) { clock_asked(); return now_us / 1000; }
static Uint64 my_GetPerformanceCounter(void) { clock_asked(); return now_us; }
static Uint64 my_GetPerformanceFrequency(void) { return 1000000; }
static void my_Delay(Uint32 ms) { clock_on((uint64_t)ms * 1000); }

/* ---- the pictures ---- */

static int my_UpdateTexture(SDL_Texture *t, const SDL_Rect *r, const void *pixels, int pitch)
{
    int w = 0, h = 0;
    SDL_QueryTexture(t, NULL, NULL, &w, &h);
    if (r || pitch != w * 4) { fprintf(stderr, "identity: a picture handed over in parts\n"); _exit(97); }
    if (w != pic_w || h != pic_h) { free(picture); picture = malloc((size_t)w * (size_t)h * 4); pic_w = w; pic_h = h; }
    memcpy(picture, pixels, (size_t)w * (size_t)h * 4);
    pic_hash = hash_bytes(picture, (size_t)w * (size_t)h * 4, (uint64_t)w << 32 | (uint32_t)h);
    return 0;
}
static int my_RenderCopy(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *a, const SDL_Rect *b) { (void)r; (void)t; (void)a; (void)b; return 0; }
static int my_RenderClear(SDL_Renderer *r) { (void)r; return 0; }
static void my_RenderPresent(SDL_Renderer *r)
{
    (void)r;
    fprintf(f_frames, "%d %llu %dx%d %016llx\n", frame, (unsigned long long)(now_us / 1000), pic_w, pic_h, (unsigned long long)pic_hash);
    int keep = keep_next || (keep_every && frame % keep_every == 0);
    for (int i = 0; i < npicks; i++) keep |= picks[i] == frame;
    if (keep) keep_picture();
    keep_next = 0;
    frame++;
    clock_on(step_us);
}

/* No window and no display of the computer: SDL's dummy screen, which has no Metal or OpenGL
   renderer to give. The program is told the usual name, or it would take its own way for tests. */
static const char *my_GetCurrentVideoDriver(void) { return "cocoa"; }
static SDL_Renderer *my_CreateRenderer(SDL_Window *w, int driver, Uint32 flags)
{
    SDL_RendererInfo i;
    if (driver >= 0 && SDL_GetRenderDriverInfo(driver, &i) == 0) printf("identity: asked for a %s renderer, flags %x\n", i.name, flags);
    return SDL_CreateRenderer(w, -1, SDL_RENDERER_SOFTWARE);
}

/* ---- the controls ---- */

static SDL_Event *event_new(Uint32 type)
{
    SDL_Event *e = &queue[queue_to++ & 255];
    memset(e, 0, sizeof *e);
    e->type = type;
    e->common.timestamp = (Uint32)(now_us / 1000);
    return e;
}

static void script_run(void)
{
    if (end_us && now_us >= end_us) {
        static int told;
        if (!told) { told = 1; event_new(SDL_QUIT); }
    }
    while (next_action < nscript && script[next_action].at <= now_us) {
        const action *a = &script[next_action++];
        switch (a->kind) {
        case KEY_DOWN: case KEY_UP: {
            SDL_Event *e = event_new(a->kind == KEY_DOWN ? SDL_KEYDOWN : SDL_KEYUP);
            e->key.state = a->kind == KEY_DOWN ? SDL_PRESSED : SDL_RELEASED;
            e->key.keysym.scancode = (SDL_Scancode)a->a;
            e->key.keysym.sym = SDL_GetKeyFromScancode((SDL_Scancode)a->a);
            keys[a->a] = a->kind == KEY_DOWN;
            break;
        }
        case PAD:
            for (; npads < a->a; npads++) event_new(SDL_CONTROLLERDEVICEADDED)->cdevice.which = npads;
            for (; npads > a->a; npads--) event_new(SDL_CONTROLLERDEVICEREMOVED)->cdevice.which = npads - 1;
            break;
        case BUTTON: {
            pad_button[a->a][a->b] = (Uint8)a->c;
            SDL_Event *e = event_new(a->c ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP);
            e->cbutton.which = a->a; e->cbutton.button = (Uint8)a->b; e->cbutton.state = (Uint8)a->c;
            break;
        }
        case AXIS: {
            pad_axis[a->a][a->b] = (Sint16)a->c;
            SDL_Event *e = event_new(SDL_CONTROLLERAXISMOTION);
            e->caxis.which = a->a; e->caxis.axis = (Uint8)a->b; e->caxis.value = (Sint16)a->c;
            break;
        }
        case CLICK: {
            SDL_Event *e = event_new(SDL_MOUSEBUTTONDOWN);
            e->button.button = SDL_BUTTON_LEFT; e->button.state = SDL_PRESSED; e->button.x = a->a; e->button.y = a->b;
            break;
        }
        case KEEP: keep_next = 1; break;
        case QUIT: end_us = now_us; event_new(SDL_QUIT); break;
        }
    }
}

static int my_PollEvent(SDL_Event *e)
{
    script_run();
    if (queue_from != queue_to) {
        if (e) *e = queue[queue_from++ & 255];
        return 1;
    }
    SDL_Event real;                           /* what the program itself put there; nothing of the computer's own */
    while (SDL_PollEvent(&real))
        if (real.type == SDL_KEYDOWN || real.type == SDL_KEYUP || real.type == SDL_MOUSEBUTTONDOWN) { if (e) *e = real; return 1; }
    return 0;
}
static void my_PumpEvents(void) { script_run(); }
static SDL_bool my_HasEvent(Uint32 type)
{
    script_run();
    for (int i = queue_from; i != queue_to; i++) if (queue[i & 255].type == type) return SDL_TRUE;
    return SDL_FALSE;
}
static const Uint8 *my_GetKeyboardState(int *n) { if (n) *n = SDL_NUM_SCANCODES; return keys; }

static int pad_of(const void *p) { return (int)(intptr_t)p - 1; }
static int my_NumJoysticks(void) { return npads; }
static const char *my_JoystickNameForIndex(int i) { (void)i; return "Identity pad"; }
/* What a controller is: IDENT_PADS="kind/number/name,..." in the order they are connected (a kind
   is one digit; the number may be empty).  A program asks only when its CONTROLS page is used. */
static const char *pad_word(int i, int word)
{
    static char text[8][64];
    static int at;
    char *to = text[at++ & 7];
    const char *p = getenv("IDENT_PADS");
    for (; p && i > 0; i--) p = strchr(p, ',') ? strchr(p, ',') + 1 : NULL;
    for (; p && word > 0; word--) p += strcspn(p, "/,") + (p[strcspn(p, "/,")] == '/');
    if (!p) return word == 2 ? "Identity pad" : "";
    snprintf(to, 64, "%.*s", (int)strcspn(p, "/,"), p);
    return to;
}
static const char *my_GameControllerNameForIndex(int i) { return pad_word(i, 2); }
static const char *my_GameControllerGetSerial(SDL_GameController *c) { const char *w = pad_word(pad_of(c), 1); return w[0] ? w : NULL; }
static SDL_JoystickGUID my_JoystickGetDeviceGUID(int i)
{
    SDL_JoystickGUID g = { { 3, 0, 0, 0 } };
    g.data[4] = (Uint8)atoi(pad_word(i, 0));
    return g;
}
static SDL_JoystickID my_JoystickGetDeviceInstanceID(int i) { return i; }
static SDL_bool my_IsGameController(int i) { return i >= 0 && i < npads ? SDL_TRUE : SDL_FALSE; }
static SDL_GameController *my_GameControllerOpen(int i) { return i >= 0 && i < npads ? (SDL_GameController *)(intptr_t)(i + 1) : NULL; }
static void my_GameControllerClose(SDL_GameController *c) { (void)c; }
static SDL_Joystick *my_GameControllerGetJoystick(SDL_GameController *c) { return (SDL_Joystick *)c; }
static SDL_JoystickID my_JoystickInstanceID(SDL_Joystick *j) { return pad_of(j); }
static SDL_GameController *my_GameControllerFromInstanceID(SDL_JoystickID id) { return my_GameControllerOpen(id); }
static void my_GameControllerUpdate(void) { script_run(); }
static Sint16 my_GameControllerGetAxis(SDL_GameController *c, SDL_GameControllerAxis a) { return a < 0 || !c ? 0 : pad_axis[pad_of(c)][a]; }
static Uint8 my_GameControllerGetButton(SDL_GameController *c, SDL_GameControllerButton b) { return b < 0 || !c ? 0 : pad_button[pad_of(c)][b]; }
static int my_GameControllerRumble(SDL_GameController *c, Uint16 low, Uint16 high, Uint32 ms)
{
    fprintf(f_rumble, "%llu %d %u %u %u\n", (unsigned long long)(now_us / 1000), pad_of(c), low, high, ms);
    return 0;
}

/* ---- the start ---- */

static void script_read(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[200], what[20], name[60];
    if (!f) { fprintf(stderr, "identity: no script %s\n", path); _exit(97); }
    while (fgets(line, sizeof line, f)) {
        unsigned long long ms;
        int used = 0;
        action a = { 0 };
        if (sscanf(line, "%llu %19s %n", &ms, what, &used) < 2) continue;
        const char *rest = line + used;
        a.at = now_us + ms * 1000;
        if (!strcmp(what, "down") || !strcmp(what, "up")) {
            a.kind = what[0] == 'd' ? KEY_DOWN : KEY_UP;
            if (sscanf(rest, "%59[^\n]", name) != 1 || !(a.a = (int)SDL_GetScancodeFromName(name))) goto bad;
        }
        else if (!strcmp(what, "pad")) { a.kind = PAD; if (sscanf(rest, "%d", &a.a) != 1 || a.a < 0 || a.a > PADS) goto bad; }
        else if (!strcmp(what, "button") || !strcmp(what, "axis")) {
            a.kind = what[0] == 'b' ? BUTTON : AXIS;
            if (sscanf(rest, "%d %d %d", &a.a, &a.b, &a.c) != 3 || a.a < 0 || a.a >= PADS || a.b < 0
                || a.b >= (a.kind == BUTTON ? (int)SDL_CONTROLLER_BUTTON_MAX : (int)SDL_CONTROLLER_AXIS_MAX)) goto bad;
        }
        else if (!strcmp(what, "click")) { a.kind = CLICK; if (sscanf(rest, "%d %d", &a.a, &a.b) != 2) goto bad; }
        else if (!strcmp(what, "keep")) a.kind = KEEP;
        else if (!strcmp(what, "quit")) a.kind = QUIT;
        else goto bad;
        script = realloc(script, (size_t)(nscript + 1) * sizeof *script);
        script[nscript++] = a;
        continue;
bad:    fprintf(stderr, "identity: not an action: %s", line);
        _exit(97);
    }
    fclose(f);
}

__attribute__((constructor)) static void begin(void)
{
    const char *dir = getenv("IDENT_OUT"), *s;
    if (!dir) return;
    snprintf(out, sizeof out, "%s", dir);
    f_frames = out_file("frames.txt");
    f_sound = out_file("sound.txt");
    f_rumble = out_file("rumble.txt");
    if (getenv("IDENT_PCM")) f_pcm = out_file("sound.s16");
    if ((s = getenv("IDENT_STEP"))) step_us = strtoull(s, NULL, 10);
    if ((s = getenv("IDENT_EVERY"))) keep_every = atoi(s);
    if ((s = getenv("IDENT_END"))) end_us = now_us + strtoull(s, NULL, 10) * 1000;
    if ((s = getenv("IDENT_SCRIPT"))) script_read(s);
    for (s = getenv("IDENT_PICK"); s && *s; ) {
        picks = realloc(picks, (size_t)(npicks + 1) * sizeof *picks);
        picks[npicks++] = (int)strtol(s, (char **)&s, 10);
        if (*s == ',') s++;
    }
    unsetenv("DYLD_INSERT_LIBRARIES");
    unsetenv("SDL_VIDEODRIVER");
    SDL_SetHintWithPriority("SDL_VIDEODRIVER", "dummy", SDL_HINT_OVERRIDE);
    SDL_SetHintWithPriority("SDL_AUDIODRIVER", "dummy", SDL_HINT_OVERRIDE);
}
__attribute__((destructor)) static void end(void) { finish(); }

SWAP(my_GetTicks, SDL_GetTicks); SWAP(my_GetTicks64, SDL_GetTicks64); SWAP(my_Delay, SDL_Delay);
SWAP(my_GetPerformanceCounter, SDL_GetPerformanceCounter); SWAP(my_GetPerformanceFrequency, SDL_GetPerformanceFrequency);
SWAP(my_UpdateTexture, SDL_UpdateTexture); SWAP(my_RenderCopy, SDL_RenderCopy); SWAP(my_RenderClear, SDL_RenderClear);
SWAP(my_RenderPresent, SDL_RenderPresent);
SWAP(my_GetCurrentVideoDriver, SDL_GetCurrentVideoDriver); SWAP(my_CreateRenderer, SDL_CreateRenderer);
SWAP(my_PollEvent, SDL_PollEvent); SWAP(my_PumpEvents, SDL_PumpEvents); SWAP(my_HasEvent, SDL_HasEvent);
SWAP(my_GetKeyboardState, SDL_GetKeyboardState);
SWAP(my_OpenAudio, SDL_OpenAudio); SWAP(my_PauseAudio, SDL_PauseAudio); SWAP(my_CloseAudio, SDL_CloseAudio);
SWAP(my_LockAudio, SDL_LockAudio); SWAP(my_UnlockAudio, SDL_UnlockAudio);
SWAP(my_NumJoysticks, SDL_NumJoysticks); SWAP(my_JoystickNameForIndex, SDL_JoystickNameForIndex);
SWAP(my_GameControllerNameForIndex, SDL_GameControllerNameForIndex); SWAP(my_GameControllerGetSerial, SDL_GameControllerGetSerial);
SWAP(my_JoystickGetDeviceGUID, SDL_JoystickGetDeviceGUID);
SWAP(my_JoystickGetDeviceInstanceID, SDL_JoystickGetDeviceInstanceID); SWAP(my_IsGameController, SDL_IsGameController);
SWAP(my_GameControllerOpen, SDL_GameControllerOpen); SWAP(my_GameControllerClose, SDL_GameControllerClose);
SWAP(my_GameControllerGetJoystick, SDL_GameControllerGetJoystick); SWAP(my_JoystickInstanceID, SDL_JoystickInstanceID);
SWAP(my_GameControllerFromInstanceID, SDL_GameControllerFromInstanceID);
SWAP(my_GameControllerUpdate, SDL_GameControllerUpdate); SWAP(my_GameControllerGetAxis, SDL_GameControllerGetAxis);
SWAP(my_GameControllerGetButton, SDL_GameControllerGetButton); SWAP(my_GameControllerRumble, SDL_GameControllerRumble);
