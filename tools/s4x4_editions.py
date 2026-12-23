"""Verified guest symbols for the two 32-bit OpenGL editions, in virtual addresses."""
GOG = '66a2904c37ae3235bde4406d2f88e2d4b28e6f76be1d0a9f542e934fd4ef775a'
EU_CD = '274e417f014244a6e4e58b2be2178bdbe656623b24df1f4f7ec15ab20d9c2cbc'

# Code references were checked against the PE imports and original callers.
# MENU_PAGE is an object offset. All other entries are virtual addresses.
symbols = {
    'WINMAIN': (0x4ca740, 0x4c73a0),
    'WNDPROC': (0x4ca920, 0x4c7580),
    'ENUM_CALLBACK': (0x4cad70, 0x4c79d0),
    'DISPLAY_ENUM': (0x4032f0, 0x4030b0),
    'DISPLAY_SELECT': (0x402e00, 0x402bc0),
    'DISPLAY_HEAD': (0x62e0dc, 0x626f6c),
    'DISPLAY_COUNT': (0x62e0e0, 0x626f70),
    'PIXEL_FORMAT': (0x402c40, 0x402a00),
    'GRAPHICS_CAPS': (0x4029a0, 0x402760),
    'MUSIC_INIT': (0x45c810, 0x484760),
    'PAUSE_OBJECT': (0x59cd78, 0x599bb0),
    'RACE_RESULT': (0x46ad70, 0x492cb0),
    'INPUT_HWND': (0x63ded4, 0x636d64),
    'INPUT_INIT': (0x451c30, 0x451280),
    'INPUT_KEYBOARD': (0x451ef0, 0x451540),
    'INPUT_MOUSE': (0x451fb0, 0x451600),
    'INPUT_CLOSE': (0x451de0, 0x451430),
    'INPUT_RELEASE': (0x454e50, 0x454490),
    'CRT_AUX': (0x4cc020, 0x4c8c80),
    'FRONTEND': (0x493e50, 0x47bc10),
    'FRONTEND_FILE_DIALOG': (0x48bab0, 0x4737f0),
    'MENU_ROWS_FREE_CALL': (0x495028, 0x47cd8e),
    'MENU_IMAGE_TRANSFER': (0x492fd0, 0x47ad90),
    'MENU_IMAGE_FREE_CALL': (0x493454, 0x47b211),
    'FRONTEND_OBJECT': (0x63e44c, 0x6372dc),
    'MENU_PAGE': (0x5bbec, 0x5b9ac),
    'ARRAY_CONSTRUCTOR': (0x401000, 0x401000),
    'ARRAY_DESTRUCTOR': (0x4ccdf9, 0x4c9a59),
    'REGISTER_ATEXIT': (0x4cca51, 0x4c96b1),
}

# Start/end pairs passed to the MSVC CRT initializer walker by each PE.
crt_tables = {
    GOG: ((0x4dc114, 0x4dc12c), (0x4dc000, 0x4dc110)),
    EU_CD: ((0x4d9114, 0x4d912c), (0x4d9000, 0x4d9110)),
}

def load_symbols(digest):
    if digest not in (GOG, EU_CD):
        raise ValueError('Unknown Screamer 4x4 OpenGL executable')
    return {name: pair[int(digest==EU_CD)] for name,pair in symbols.items()}
