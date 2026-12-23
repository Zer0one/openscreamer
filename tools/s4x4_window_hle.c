/* USER32 services for the diagnostic 4x4 host, using POD's guest window list. */
#include <stdio.h>
#include "win32hle.h"

static uint32_t screensaver_running;

static void enum_windows(void)
{
    uint32_t callback = A32(0), context = A32(1);
    uint32_t top = hle_resolve("GetTopWindow"), next = hle_resolve("GetWindow");
    uint32_t desktop = 0, siblings[2] = {0, 2}; /* GW_HWNDNEXT */
    uint32_t snapshot[2048]; /* MAX_WIN in the pinned POD USER32 */
    size_t count = 0;
    if (!callback || !top || !next) {
        hle_set_last_error(87);
        RET(0, 2);
    }
    siblings[0] = hle_call_guest(top, 1, &desktop);
    while (siblings[0]) {
        if (count == sizeof snapshot / sizeof snapshot[0]) {
            hle_set_last_error(8);
            RET(0, 2);
        }
        snapshot[count++] = siblings[0];
        siblings[0] = hle_call_guest(next, 2, siblings);
    }
    for (size_t i = 0; i < count; ++i) {
        if (!hle_is_window(snapshot[i])) continue;
        uint32_t args[2] = {snapshot[i], context};
        uint32_t result = hle_call_guest(callback, 2, args);
        if (win32hle_trace)
            fprintf(stderr, "enum callback=%08x hwnd=%08x context=%08x result=%u\n",
                    callback, args[0], context, result);
        if (!result) RET(0, 2);
    }
    RET(1, 2);
}

static void system_parameters_info(void)
{
    uint32_t action = A32(0);
    if (action == 0x61 && !A32(3)) { /* SPI_SETSCREENSAVERRUNNING */
        screensaver_running = A32(1) != 0;
        if (win32hle_trace) fprintf(stderr, "spi action=0061 running=%u\n", screensaver_running);
        RET(1, 4);
    }
    if (action == 0x72 && A32(2) && !A32(3)) { /* SPI_GETSCREENSAVERRUNNING */
        MEM32(A32(2)) = screensaver_running;
        RET(1, 4);
    }
    hle_set_last_error(87);
    RET(0, 4);
}

const win32hle_shim s4x4_window_shims[] = {
    {"EnumWindows", enum_windows},
    {"SystemParametersInfoA", system_parameters_info},
    {NULL, NULL}
};
