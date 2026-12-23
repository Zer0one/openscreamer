# Screamer 4x4: REA evaluation and POD service reuse

Local checkpoint, 2026-11-16. Branch: `feature/screamer4x4-rea`.
This is the existing OpenScreamer repository, with a distinct 4x4 engine scope.
The branch also carries the pre-existing uncommitted macOS/Rally work. No
commit, push, installed app replacement or 4x4 launcher entry was made here.

## Scope and budget

The eventual application may share the launcher, content discovery, presentation,
input and audio services. Keep 4x4 simulation and content contracts independent
of the DOS engines, and frontend-neutral for future Libretro hosting. No core
is implemented. The initial objective is to measure REA's practical usefulness.

The initial weekly usage allowance ran from 31% to 41%. For the CD and
Windows comparison the user raised the absolute ceiling to 50% in the same
window. These account readings measure shared usage. Astra / High is recommended for
reverse engineering, ABI analysis and execution strategy. Sol / High is
appropriate for bounded decoder, host-service and build implementation once
contracts are established. The user selected Astra for this investigation.

## Reproducible evidence

Private inputs and results remain under ignored `build/assessment/`:

- Supplied GOG files: `series/4x4-gog/app/`.
- Reports, exports and probes: `screamer4x4/`.
- Full REA requests, answers, evidence IDs and timings: `screamer4x4/rea-evidence/`.
- Independent Ghidra run and comparison: `screamer4x4/direct-ghidra/`.
- Native POD GPU/HLE probe hashes and exact import gaps:
  `screamer4x4/pod-reuse/results.json`.

The selected native reference is `Screamer4x4_gl.exe`, SHA-256
`66a2904c37ae3235bde4406d2f88e2d4b28e6f76be1d0a9f542e934fd4ef775a`.
The Glide and D3D PE import inventories are also retained. Cross-renderer
function equivalence has not been established.

REA source is installed at `/Users/andrea/dev/rea`, revision
`3676ec632bfbe4fde2f5303daa0d9261072ce04a`; the scoped runtime uses published
`rea-agents@6.9.0`, Node 24.22.3 and Ghidra 12.2 with JDK 25. The scoped native
doctor passed. No global Node installation or Codex MCP configuration changed.

## Established contracts and offline implementation

| Group | Owning GL procedure | Result and verification |
| --- | --- | --- |
| COD mount/read | `0x455cc0`, `0x455ff0`, mount caller `0x4c7aa0` | 28-byte header, 136-byte index records; loose file first, then first mounted match. Assembly establishes Patch12, Game, Language, Bigtextures order. Available Game/Patch12 indices and bounded reads validated; 11 synthetic fixture groups pass. |
| Terrain generation/cache | `0x412080`, `0x413720`, `0x416660` | 14 terrains, 917,504 finite cached positions; 64-byte records with positions at +8/+12/+16. Generation and cache agree on 13 terrains. Kingofthehill has 257 raw heights of 255: generation clamps to 254, existing cache retains 255, giving a 5.25 height difference. Both original branches are retained explicitly. Six fixture groups pass. |
| Render-part geometry | `0x4aedc0`, insertion `0x40a9b0`, `0x40aaa0` | 140 valid parts, 152,604 vertices and 194,421 bounded triangles. Actual rendered models use verticle/faces/mapcoord/textures/norms/fnorms DAT files. Seven fixture groups pass. UV corner binding, runtime material remapping and dynamic assembly remain open. |
| Texture headers/mips | `0x403a20`, tables `0x4dc5f8` | 940 textures inventoried; 938 fit the sampled original GL decoder's formats, two format-3 effects remain explicitly unsupported by that decoder path. All declared payload lengths match. Six fixture groups pass. |
| Native presentation reuse | POD portable GPU API and Metal implementation | POD's rebuilt GPU/vertex/texture fixtures pass on Apple M4. An offline preview renders a CJ7 part with 1,740 vertices/2,036 actual faces and a terrain with 65,536 point glyphs. Preview colors and camera are diagnostic, with no original lighting, textures or cell topology. |

Texture mip levels are tightly concatenated in 4x4: 857 assets differ from
POD's per-level eight-byte allocation alignment. POD's texel expansion can be
reused through explicit per-level slices, but its guest upload layout cannot be
copied unchanged. The original GL RGB565 expansion also differs from generic
full-range Glide channel expansion. A decoded dashboard preview is not proof
of original GL rendering parity.

The Python decoders accept bytes and explicit settings independently of host
windowing. The native C preview consumes exported PLY, not a running game.
At the asset-probe checkpoint no 4x4 executable had been executed. The F2 startup experiment below supersedes this. No physics, gameplay, audio playback,
save, fullscreen, Finder or physical-controller result is claimed for 4x4.

## POD's Windows HLE: concrete reuse candidate

POD uses pcrecomp's `runtime/win32hle`, staged with POD's local patches by
`tools/macos/prepare_runtime.py`. Its pinned toolkit revision is
`a255839d0b78688aa98e677f05d0f0f74710d8aa`. The HLE implements Win32 services
using libc/POSIX/SDL and the recomp32 guest ABI. It can be compiled natively for
ARM64, while preserving guest addresses, handles, callbacks and COM layouts.

The asset-free `s4x4_hle_probe.c` links the existing patched POD runtime and
registers POD's DirectInput service. It calls the real `hle_resolve`, never the
stub-generating resolver, for every recorded import of all three executables.
This measures registered entry points; it does not validate API behavior or COM
methods. No original image is loaded by this probe.

| Component | Actual coverage / next action |
| --- | --- |
| Kernel32 | GL and D3D: 69/69 resolved; Glide: 71/72, missing SetEnvironmentVariableW. Audit called contracts before adopting. |
| User32 / GDI | GL: 27/31 User32 and 1/5 GDI; display settings, window enumeration and WGL/pixel-format boundary need adaptation. Glide/D3D have 23/25 User32 and 1/1 GDI. |
| DirectSound | `dsound.dll#1` resolves to DirectSoundCreate. Required COM methods, formats, mixer and callbacks still need testing. |
| DirectInput | POD registers DirectInputCreateA; 4x4 imports DirectInputCreateEx. Interface version, device enumeration and physical-controller support require implementation. |
| Legacy xaudio.dll | All seven imported player/control functions remain unresolved. Identify the bundled API and audio formats; do not treat it as Microsoft's XAudio2 interface. |
| WinMM | mciSendCommandA unresolved in this probe configuration. Audio/CD behavior needs a separate contract. |
| Winsock | 0/15 exact WS2_32 import keys resolve. Existing WSOCK32 services are a candidate, but DLL ordinal aliases and WSASocketA semantics must be checked before reuse. |
| Glide | Separate static bootstrap comparison finds 28/42 exact registered names. Fourteen functions are absent; matching names still require state/argument and behavior validation. |
| GL / D3D | No automatic WGL/fixed-function bridge or DirectDrawCreateEx path is provided by this probe. The existing native GPU layer is a useful presentation target. |

The recommended direction is a distinct 4x4 engine/runtime adapter using the
proven POD services where their contracts fit. HLE supplies imported system
services; the game's x86 routines still require translation or native
reconstruction. REA supplies analysis and evidence retrieval, not that execution
engine. Choose the execution route after validating startup, indirect dispatch,
callbacks and audio dependencies. Keep the adapter outside the shared launcher
and simulation API, so a future Libretro frontend need not emulate Windows APIs
itself. POD source and installation were not modified. Preserve upstream license
notices and pinned revisions when any source is incorporated.

## REA evaluation result and limits

REA is useful for a persistent, scriptable investigation: portable PE inventories,
native strings/xrefs, containing-function resolution, disassembly, pseudocode
and evidence identities were used to locate the owning loaders above. The first
native string query took 38.208 seconds after opening; warm focused queries were
typically milliseconds to below a second in this run. This does not establish a
general performance or token advantage over direct Ghidra.

An independent fresh Ghidra import decompiled four selected owners through
`S4x4Reference.java`. None of the four pseudocodes was byte-identical to REA's
output. Manual review found matching loader arithmetic and record sizes, while
direct Ghidra inferred ECX-based thiscall/fastcall parameters that REA sometimes
left implicit. In particular, archive mount order required assembly inspection
because pseudocode omitted the string argument passed in ECX. The cause of the
analysis/type differences is unresolved. Pseudocode is evidence to check against
instructions and assets, not an automatically equivalent implementation.

The REA binary was closed and the investigation exported with
`reset_investigation`; full answers remain in the private evidence directory.

## Roadmap and acceptance

The [4x4 roadmap](SCREAMER_4X4_ROADMAP.md) tracks F0–F4, original routine coverage by edition, and the evidence required for each open point. The sections below preserve the sequence of experiments. Later results supersede the limits observed during earlier experiments.

## Re-run the service probes

From the repository, with the existing POD native-glide build and local evidence:

```sh
python3 tools/assess_s4x4_pod.py \
  --pod /Users/andrea/dev/pod-recomp \
  --evidence build/assessment/screamer4x4/rea-evidence \
  --output build/assessment/screamer4x4/pod-reuse \
  --hle --gpu \
  --geometry build/assessment/screamer4x4/cj7-render-part.ply \
  --geometry build/assessment/screamer4x4/catchup-terrain.ply
```

Metal requires normal device access; a sandbox run returned the probe's explicit
skip code 77. The same source probes passed with device access. Decoder scripts
provide `--help`; COD additionally provides `--self-test`. Pass Game.cod before
Patch12.cod to these explicit low-to-high overlay tools. Proprietary data,
derived exports and decompiled routines remain local build evidence.

## F2 startup experiment with POD win32hle

The GOG OpenGL build now executes a diagnostic ARM64 lift from PE entry
`0x4cdb3b` through WinMain `0x4ca740` and window setup `0x4ca4d0`.
The loader with strict binding resolves 98 of 181 imports and returns status 2.
For the execution test the same loader binds missing imports to POD's diagnostic
traps. Calling one of these terminates the run and identifies the caller.

REA's Ghidra provider identified the CRT initialization, WinMain's message
loop and the window setup. The setup routine installs WndProc `0x4ca920`,
calls CreateWindowExA, tests the returned handle and calls EnumWindows at
`0x4ca603` with callback `0x4cad70`. Ghidra did not identify standalone
function bodies for the two callback labels in this analysis. The WndProc
address was confirmed by the HLE callback and the lifted instructions.

The probe uses the pinned POD lifter and patched native library. It discovers
guest dispatch targets by restarting at PE entry with their translated code.
The run with the supplied game directory reached 153 distinct translated
functions, including the archive mount caller during CRT initialization.
An empty-directory control had missed six functions needed on the file-reading
path. Two fresh content-directory runs produced identical traces. Each used
private copies of the supplied files and SDL's dummy drivers.

The original window procedure received WM_NCCREATE (0x81) and WM_CREATE (1)
for the same HLE window handle. Control returned to the caller on its window
creation success path. The first unimplemented import actually called was
**EnumWindows** from `0x4ca4d0`. The previously missing mvplr.dll had already
caused the optional intro path to return, and initialization continued. REA
shows SystemParametersInfoA immediately after enumeration. Its runtime
behavior, the frame loop, visible rendering, input and audio are still open.
The engineering scope for the next group is top-level window enumeration,
its guest callback and the subsequent system-parameter request.

Private evidence is in `build/assessment/screamer4x4/startup/`. The
`rea/` directory stores the entry, instructions, WinMain, init and exported
investigation. The `content/` directory stores the strict-bind log, both final
content traces, generated code and result.json. Reproduce from the repository
using the Python environment that supplies Capstone for POD:

```sh
/Users/andrea/dev/pod-recomp/work/venv/bin/python tools/s4x4_startup.py \
  build/assessment/series/4x4-gog/app/Screamer4x4_gl.exe \
  --pod /Users/andrea/dev/pod-recomp \
  --output build/assessment/screamer4x4/startup/reproduction
```

This closes the startup-to-first-missing-import test for this binary. The F2
execution strategy remains under evaluation for later subsystems.

## F2 window enumeration and activation

The current GL startup reaches the DirectInput initialization at `0x451c30`.
The original code requests version `0x0700` at `0x451c46` through the import
thunk `0x4cbf70`. The first unavailable service invoked is now
**DirectInputCreateEx**. The window smoke test uses the POD HLE window manager
and SDL dummy drivers. Visible presentation and the game menu remain pending.

The 4x4 host registers two supplemental USER32 services. EnumWindows snapshots
the HLE top-level window list, rechecks live handles, and invokes each guest
callback with HWND and LPARAM. A zero callback result stops enumeration.
SystemParametersInfoA implements the observed legacy 0x61 screen-saver-running
setting for the guest process with flags zero. The setter uses uiParam. The
companion 0x72 query exposes that guest state. Other actions return failure.
This model follows the setter behavior in
[Wine's USER32 implementation](https://github.com/wine-mirror/wine/blob/wine-1.3.19/dlls/user32/sysparams.c).

REA supplied the callback bytes and eight references to `0x4cad70`. Decoding
those bytes and resolving the indirect call against the PE import table shows
that the callback skips the HWND stored at LPARAM+0, calls EnableWindow on
others with the flag at LPARAM+4, and returns 1. During normal startup the
callback received the game HWND and returned 1. The original code then enabled
the guest screen-saver-running state, called ShowWindow, processed activation
and focus messages, and invoked SetFocus and SetCursor before DirectInput.

A separate fixture exercised the original translated callback on two top-level
windows (one owned) and a child. With flags 0 and 1, only the other top-level
window changed its enabled state. The fixture also verified setting, querying
and clearing the screen-saver-running state. Two fresh launches with content
produced identical traces through DirectInputCreateEx. Strict binding resolves
100 of the 181 imports. The 81 unresolved entries are an inventory count.

The command above now reproduces this boundary, including the window fixture.
Private records are under `build/assessment/screamer4x4/window/rea/` and
`build/assessment/screamer4x4/window/verified/`.

## F2 DirectInput 7 keyboard and mouse

The GOG OpenGL build now acquires its keyboard and mouse through the original
initialization routine at `0x451c30`. The first unavailable import called is
**EnumDisplaySettingsA** in the display-mode enumeration routine at `0x4032f0`
(call site `0x403314`). Two launches from entry with independent game
directories reached that boundary. The startup trace enters 164 distinct guest
routines. The separate fixture also executes the original input readers and
cleanup routines. Strict import resolution now binds 101 of 181 entries.

REA recovered the instruction sequence, GUIDs and data-format headers.
DirectInputCreateEx receives version 0x0700 and the ANSI IDirectInput7 IID.
The game uses slot 9 (CreateDeviceEx) for GUID_SysKeyboard with the ANSI
IDirectInputDevice7 IID, and slot 3 (CreateDevice) for GUID_SysMouse. Both set
their respective data format, set the cooperative level and acquire. Keyboard
uses foreground/nonexclusive (6), mouse foreground/exclusive (5). The diagnostic
host records these cooperative requests. Desktop capture and focus transitions
with physical devices remain to be tested in a visible frontend.

The adapter reuses POD guest COM memory, add-ref, the DIK keyboard state,
key transitions and the underlying POD keyboard state method. The 4x4 layer
provides the DI7 vtable slots and object lifetime, format checks, acquisition,
and relative X/Y/wheel accumulators with four button bytes. A state read
consumes per-device motion deltas. Joystick enumeration for the separate
attached-joystick request delegates to POD's empty diagnostic enumeration.
Physical controllers and force feedback remain outside this verification.

A separate launch maps the same executable and calls its original initialization,
keyboard reader (0x451ef0), mouse reader (0x451fb0) and cleanup (0x451de0)
on a private guest input object. With synthetic DIK and mouse events it checks
press/release, signed motion, wheel, button and consumption on a second read.
Explicit unacquisition of both devices exercises the game's original recovery
branches before another key and motion read. Cleanup releases all three COM
objects and clears the guest pointers. This fixture and the prior USER32 fixture
pass. No physical input or menu interaction was exercised.

Use the startup command above. The REA session and private evidence are under
`build/assessment/screamer4x4/input/rea/`. Final repeated traces and both
fixture logs are under `build/assessment/screamer4x4/input/final/`.

## F2 video mode enumeration and selection

The GOG OpenGL build now completes guest video-mode enumeration and switches to
640×480×16 using CDS_FULLSCREEN. It obtains the GDI device context and reaches
ChoosePixelFormat at 0x402ca0 in the graphics initialization routine 0x402c40.
This is the first missing import called. Two fresh launches with content
reached the same boundary. The startup path enters 168 distinct guest routines.
Strict binding resolves 103 of 181 imports. Visible rendering and WGL context
creation remain pending.

REA identified the enumeration loop at 0x4032f0, duplicate check at 0x4ca190
and insertion at 0x4ca0d0. The original code filters for at least 640×480 and
16 or 32 bits per pixel. Insertion takes width and height in ECX and EDX and
color depth on the stack. A read-only check at the entry of selector 0x402e00
verified every node, count, order and termination of the actual guest list.
With the diagnostic host's SDL dummy drivers, the game kept 46 modes across
23 resolutions. The catalogue is the pinned POD DirectDraw list, including
its 8-bit candidates which the game skips. These are virtual adapter modes.

The 4x4 USER32 adapter uses hle_dd_modes, hle_screen_desktop, hle_dd_mode
and hle_set_screen_size. EnumDisplaySettingsA supplies an indexed snapshot
with the five display fields of the 32-bit ANSI layout. The two original
callers allocate 148 bytes on the stack and omit dmSize initialization.
The adapter accepts those call sites and writes only the first 124 bytes.
ChangeDisplaySettingsA supports dynamic, test, temporary fullscreen and
default-restore operations on the guest display. Changes update the HLE
screen metrics and deliver WM_DISPLAYCHANGE to top-level guest windows.

An isolated fixture ran the original selector at 800×600×32. It checked the
reported mode, refresh rate, window resize, display notification and screen
metrics. It then tested another mode without applying it, rejected an
unsupported width and restored the initial mode. The USER32 and DirectInput
fixtures also pass. No physical macOS display change was requested.

The same startup command runs the new fixture. REA responses and the saved
investigation are in `build/assessment/screamer4x4/video/rea/`. The final
traces and test output are in `build/assessment/screamer4x4/video/final/`.
The guest ABI references are Microsoft's
[EnumDisplaySettingsA](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-enumdisplaysettingsa)
and [ChangeDisplaySettingsA](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-changedisplaysettingsa).

## F2 pixel format and WGL context

The GOG GL startup now binds a native legacy OpenGL context on the Apple M4.
The first missing guest import is glGetString(GL_EXTENSIONS), called by the
capability probe at 0x4029c9. Two independent launches went from the original
entry through the window, input and mode configuration to that same call.

REA located pixel-format negotiation at 0x402c40. The code requests a 40-byte
PIXELFORMATDESCRIPTOR with flags 0x25 (window, OpenGL, double buffer), RGBA
type, 16 color bits and 32 depth bits. It calls ChoosePixelFormat,
DescribePixelFormat and SetPixelFormat, then rejects the generic software flag.
The parent routine at 0x404ad0 calls wglCreateContext and wglMakeCurrent,
queries the client rectangle and enters the GL capability probe at 0x4029a0.

The diagnostic shim retains POD's guest window and GDI DC allocation and
release. It associates the guest window's selected format with a hidden SDL2
Cocoa drawable. On this machine the accelerated native configuration provides
24 RGB bits, 32 depth bits and double buffering. The guest display mode still
reports 640×480×16. The host context reports Apple M4 and OpenGL 2.1 Metal -
90.5. Native context pointers stay in the host. This implementation covers the
single render thread and game window of this startup experiment.

The WGL fixture runs the game's original format routine, reads a known RGB
pixel (255, 0, 255) from the native back buffer, checks binding and current
handle queries across two contexts, then detaches, deletes and rejects a stale
handle. Window, DirectInput and mode-setting fixtures still pass. The readback
uses synthetic content. Gameplay rendering and visible presentation remain
pending.

The existing startup command now needs Cocoa display/GPU access for the
normal trace and WGL fixture. In a restricted session SDL could not enumerate
a display, and the game took its rasterizer-error path. The saved REA
investigation is in `build/assessment/screamer4x4/wgl/rea/`. Native repeated
traces, fixture logs and the result are under `build/assessment/screamer4x4/wgl/final/`.

## F2 OpenGL inventory and original splash screen

The GOG GL executable imports 50 functions from OPENGL32, one from GLU32
and SwapBuffers from GDI32. The standalone diagnostic now binds all 52 on
the existing WGL context. The POD runtime owns guest memory and import
dispatch. Graphics calls forward to macOS compatibility OpenGL, including
client arrays, fog, depth, matrices, RGBA readback and mipmap generation.
Native strings are copied to the guest heap and cached per context.

REA identified all 13 dynamic names in the resolver at 0x402890. The
capability probe at 0x4029a0 checks the following three extension tokens.

| Extension | Original decision | Apple M4 path |
| --- | --- | --- |
| GL_EXT_texture_filter_anisotropic | Checked, then the game clears its flag before resolving procedures. | Driver supports it through texture parameters. |
| GL_EXT_compiled_vertex_array | Optionally locks arrays around glDrawArrays in 0x401f90. | Both extension entry points must exist before the bridge advertises the token. The measured context uses ordinary client arrays. |
| GL_NV_vertex_array_range | Tested twice. The game clears the flag gating the 11 NV allocation, vertex-range and fence lookups. | NV functions are unavailable to the guest. |

The accelerated context returned OpenGL 2.1 and a maximum texture size of
16384. A guest-ABI fixture created a texture, generated mipmaps, queried
level 1, drew a triangle and read both its interior and the cleared
background. It also tested extension lookup and context lifetime.

Two normal launches with the GOG files reached 273 distinct original
functions and 38 of the 52 graphics imports, including texture upload,
client-array drawing and two swaps. Readback of both swaps in the second
launch produced the original 640×480 jeep splash, with 92,662 distinct RGB
values and identical PPM SHA-256
`2432d7ead96bf2b5d49b76edefa90937ca8cd5067fd619e6bacb18c150d731a2`.
The fixture additionally exercises paths such as GLU mipmaps and
glReadPixels that the splash did not use.

The next fault was traced with LLDB to the original sound initializer
at 0x458310. Its QueryInterface request for IDirectSound3DListener received
the ordinary buffer vtable from POD, dispatching a five-word listener call
to the two-word SetFormat method. The diagnostic now returns E_NOINTERFACE
for interfaces absent on this buffer. The game then initializes its original
2D DirectSound path and reaches XAudio initialization at 0x45c810. PCM
playback was routed to the diagnostic's dummy device during these launches.

Static REA evidence is under `build/assessment/screamer4x4/gl/rea/`. The
repeated traces, fixture logs and the two original buffers are under
`build/assessment/screamer4x4/gl/verified/`. Reproduction uses the English
GOG data with the Music, Movies and configuration directories preserved.

## F2 original frontend, music and digital-edition services

The original GOG startup now completes its WGL checks, draws the licensing
screens, starts the menu music and enters the frontend loop at 0x493e50.
The diagnostic binds all 181 static imports in strict mode. Its framebuffer
captures come from the guest's SwapBuffers calls. A separate fixture covers
graphics procedures the original route does not call. The union covers all
52 graphics imports. The Apple M4 route through the main menu called 42 of
them. The result records the names in each set.

REA identified the seven XAudio exports, all 30 direct call sites of the
variadic control thunk and the hidden notification window. The guest asks
for the 3.2 API. The adapter supports the commands found in this executable
for opening a track, selecting the DirectSound output, setting its window
and gain, and starting or stopping playback. The original callback receives
ready and player-state messages. The player's worker uses the project's
dr_mp3 and feeds stereo signed PCM into POD's existing audio mixer. A
fixture opened the supplied menu track, observed queued samples and checked
stop and deletion. These runs used SDL's dummy audio output. The optional
DirectSound 3D listener remains unavailable.

The optional intro runs through the game's LoadLibraryA and GetProcAddress
path at 0x46bc40. REA confirmed the one-argument stdcall playmovie export in
the supplied mvplr.dll. A DLL-specific adapter decodes the English GOG Indeo
5 AVI with FFmpeg, presents its video via SDL and submits its PCM to POD. In
the startup regression an Escape event skips after frame 32. Independent
decoding of frame 32 produced the same RGBA Adler-32, f4c7d549. The recorded
startup skip exercises a segment of the 92.64-second film.

The digital-edition MCI service reports that no optical device is installed.
Fourteen WS2_32 ordinal imports reuse POD's Winsock implementations. The
service fixture started Winsock 1.1, opened and closed a UDP socket and
checked the error for the unsupported optional raw ICMP probe. Multiplayer
traffic has not been verified. The MCI error constants follow Microsoft's
[Windows SDK header](https://github.com/microsoft/win32metadata/blob/main/generation/WinSDK/RecompiledIdlHeaders/um/mciapi.h).

The frontend test feeds keyboard scans or screen-coordinate clicks into
the original DirectInput devices at the menu poll. A disposable clone
contains all writes, including team saves. Single Player, Create New Team,
driver and co-driver setup, Free Drive, the Cloud Peak Mountain terrain
preview and the Land Rover Defender selection have been exercised. REA's
procedure catalog allows whole ranges to be translated ahead of time.
Result JSON keeps generated functions separate from original functions
entered. Supporting evidence is in `build/assessment/screamer4x4/gl/`,
including `audio-rea`, `player-rea`, `movie-rea`, `startup-rea`, and
`terrain/frames/checkpoint.ppm` for the original vehicle selection.

Reproduce the English GOG route to Vehicle Select on macOS with the data
files, Movies, Music and writable subdirectories extracted in the game
directory. The assessment build also uses Homebrew FFmpeg, SDL2, and the
existing POD ARM64 runtime and lift environment.

```sh
/Users/andrea/dev/pod-recomp/work/venv/bin/python tools/s4x4_startup.py \
  build/assessment/series/4x4-gog/app/Screamer4x4_gl.exe \
  --pod /Users/andrea/dev/pod-recomp \
  --rea-catalog build/assessment/screamer4x4/gl/startup-rea/catalog.json \
  --range 401000-4d7000 --expect-page 9 \
  --menu-input 320:173,320:150,500:438,320:126,500:438 \
  --output build/assessment/screamer4x4/gl/reproduction
```

## F2 original Free Drive scene and vehicle input

The English GOG OpenGL executable proceeds from Vehicle Select through
Vehicle Setup into Free Drive on Cloud Peak Mountain with the Land Rover
Defender. On entering the course it destroys the frontend window, creates
the driving window and queries the modes again. POD reuses the HWND value.
The bridge ties the pixel format and drawable to the lifetime of the
window and the diagnostic checks the entire set of modes after the
desktop mode is appended. A fixture also destroys and recreates a window
and repeats its context and framebuffer checks.

Seven method tables assigned by the original code in the read-only PE
section contain 2, 5, 5, 43, 43, 23 and 23 slots. `--object-tables`
translates those targets and their direct callees as a group. The two
23-slot tables start at 0x4d8068 and 0x4d80c4. Dynamic coverage is
counted separately. The first Free Drive capture contained the vehicle,
terrain, helicopter and instrument panel after 20 swaps.

In two further pairs of launches, the diagnostic compared 120 consecutive
swaps in Free Drive. Both runs with the keyboard neutral reached 688
distinct original functions. Pressing the documented accelerator (Up,
DirectInput 0xc8) at swap 12 reached 690. The stationary readback shows
zero distance and speed. The accelerated readback shows changed scenery,
tire tracks, increased distance, speed and engine RPM. The guest used
48 of 52 graphics imports over this route. The native fixture covered the
other four: glGetError, glLineWidth, glReadPixels and wglGetProcAddress.
Physical input, audible output and full-course completion remain untested.

To reproduce, use the Vehicle Select command above, omit `--expect-page`,
enable `--object-tables` and use the following arguments:

```sh
--menu-input 320:173,320:150,500:438,320:126,500:438,500:438,500:438 \
--post-menu-swaps 120 --drive-key c8
```

Omit `--drive-key` to obtain the stationary control at the same swap.
The paired results are under `build/assessment/screamer4x4/gl/driving`
and `gl/neutral`. Each contains both traces, the service tests, a
machine-readable result and the final framebuffer.

## European CD, GOG and the macOS window

The European CD contains game version 1.0 (`SCREAM~2.EXE` is the OpenGL
executable in the ISO directory). The GOG release identifies itself as 1.2 and adds `Patch12.cod`. The two
OpenGL executables have identical sets of 181 imports, including 52 graphics
imports. Both contain the same three extension tokens and 13 extension
procedure names. In the comparison of 1,323 GOG function entries, 1,034 had
a unique matching instruction prefix in both binaries. These are candidates
for pairing. Paths through each executable are tested independently.
The per-edition profile selects by executable SHA-256 and records the
addresses confirmed against the instructions and original callers.

Prepare the English CD game directory with Python 3 and `unshield`.
The tool extracts the game from the supplied BIN/CUE archive, verifies the
OpenGL PE and creates the writable directories needed by the original game,
including `Res`, which receives a raw image on entry to Free Drive.

```sh
python3 tools/s4x4_prepare_cd.py "/path/to/Screamer 4x4 (Europe) (En,Fr,Es,It).zip" \
  build/assessment/screamer4x4/cd/reproduced
```

Build the GOG executable with the REA command above and the Free Drive
arguments. For the CD, substitute the CD executable and its catalog at
`build/assessment/screamer4x4/cd/rea/catalog.json`. For a playable
window, run the matching generated host with the extracted game executable.
From the repository root the tested installations launch with:

```sh
build/assessment/screamer4x4/gl/verified-play/startup \
  build/assessment/series/4x4-gog/app/Screamer4x4_gl.exe play

build/assessment/screamer4x4/cd/verified-play/startup \
  build/assessment/screamer4x4/cd/reproduced/Screamer4x4_gl.exe play
```

In play mode the original engine reads and writes the chosen game directory.
The separate Cocoa frontend forwards SDL keys, mouse buttons, wheel and
focus loss through DirectInput. Native button positions also work without
a preceding mouse movement. The CD frontend was navigated into Free Drive
using the mouse in the visible window. Keyboard navigation was exercised on
the GOG menu. The audio device opened and received music samples. Audible
playback and a physical controller still need an operator check.

From Free Drive, closing the window previously re-entered the destructor
of a menu row array already freed on the transition to the course. A native
stack sample and the guest allocation trace identify the same allocation.
After the original call to free at GOG `0x495028` or CD `0x47cd8e`, the
port clears its owner field at `this + 0x299f0`. The original shutdown
then handles the remaining objects and calls `ExitProcess(0)`. The test
uses `--close-at-checkpoint` with the 120-swap accelerated run above.
It passed twice on each edition, reaching 775 distinct game/CRT functions
on CD and 781 on GOG, including teardown. The guest reached 48 graphics
imports. The host fixture exercised the remaining four.

The in-game route through Escape, Quit and Yes also returns to the original
mode-selection page (2), with Tutorial, Free Drive and Championship visible.
The paired CD runs reached 805 distinct original functions and the GOG runs
reached 809. Both redrew the menu and subsequently exited normally. These
arguments replace `--drive-key` for the return test:

```sh
--post-menu-swaps 180 --drive-input 12:+01,18:-01,24:@141:441,31:down,36:up,50:@257:266,56:down,60:up \
--expect-return-page 2 --close-at-checkpoint
```

On macOS, the original F12 handler wrote a 640×480, 24-bit TGA. After
two selection changes and two actual redraws at the main menu, the TGA
contained zero nonblack pixels on both editions. A separate readback
of the presented menu contained 278,424 nonblack pixels on GOG and
278,433 on CD. Reproduce with `--menu-input d0,c8,58 --expect-page 0`.
In Free Drive, 302,485 of the 307,200 pixels in the GOG TGA were nonblack.
The CD Free Drive capture from the visible window contained 302,439 nonblack
pixels.

### Windows reference on Radeon RX Vega 11

On 2026-11-16 the English GOG OpenGL executable ran in the interactive
Windows session on RetroStation (AMD Radeon RX Vega 11, driver
31.0.21925.1001). The executable SHA-256 was
`66a2904c37ae3235bde4406d2f88e2d4b28e6f76be1d0a9f542e934fd4ef775a`.
The reference used a temporary copy of the installed game with the user's
normal privileges and the WIN7RTM, DWM8And16BitMitigation and HIGHDPIAWARE
compatibility flags. The installed path additionally requests elevation.

The Windows desktop capture continued to show the Jeep splash after the
original frontend reached page 0. Read-only observations of the game's
page and selection fields confirmed keyboard navigation. On page 0 the
game's F12 TGA after Down and Up was byte-identical to the GOG macOS
capture, with SHA-256
`16dc43ade655176cd71b34cfe25131048b41dfeb8a1e3d13cbe53556f1e2f30a`.

The Windows route passed through team selection, driver setup, mode
selection, and Free Drive pages 8, 9 and 10. F12 in Cloud Peak Mountain
captured the Defender, terrain, buildings, shadow and HUD. Windows had
302,474 nonblack pixels and macOS had 302,485. The captures were taken
at different race times. At native resolution the mean absolute difference
across RGB channels was 6.36 on a scale of 0 to 255.

With the Windows vehicle still on the course, a normal WM_CLOSE request
was accepted and the original process exited with 0xC0000005. Windows
recorded Application Error event 1000 in ntdll.dll. The event does not
establish the underlying cause. The port's GOG run of the same close action
exited with status 0. Raw TGA files and a side-by-side view are in
`build/assessment/screamer4x4/win-reference/retrostation-211854A/`.

### Weekend Championship, scoring and persistence

Both GL editions drove the Defender in the original Weekend Championship's Hind Trophy. The original track configuration selects hindd.tre, hindp.tre and hind.spl. The championship lists Hind, Aurora, Condor, Sherman and Polaris. Retirement from the pause menu returned to mode selection (page 2) on both editions. Extended drives crossed terrain while the HUD still showed gate 1 and zero penalties. The original result and saved championship progression require an actual scored run.

In the GOG executable, 0x45b1b0 loads judge audio and 0x4695b0 references disqualification artwork. These identify presentation paths. Identifying the routine that awards a result requires a trace that actually changes the score. The generated source has save-path references at 0x47a5ec, 0x483782 and 0x4846a5. The frontend calls 0x47ec20 at 0x494fe4 to write Restart.Cfg.

Creating a team in a writable test copy produced Saved/PLAYER TEAM.sav (4,745 bytes) and Cfg/Restart.Cfg (10,287 bytes). Load Team enters a nested original file dialog with its own input loop at 0x48bab0 (GOG) and 0x4737f0 (CD). The host now services the keyboard poll inside both editions' file dialogs. Compare the saving and scoring acceptance criteria in [the roadmap](SCREAMER_4X4_ROADMAP.md).

The regression test `tools/verify_s4x4_team.py HOST CONTENT NEW_OUTPUT_DIRECTORY` creates a disposable game copy, starts the original frontend twice and checks the guest open after the Load button. Both editions produced the same team digest (SHA-256 8ab94c0d04c8d86d6eff8a6ad7501493ed6b9f57bf8f75e20c9fdb97c37c5163). Normal exit wrote 10,287 bytes of restart data on GOG and 10,140 on CD. The test removed that file from each temporary copy before selecting the saved team and returned to mode selection on both editions. Evidence is in each edition's f3-team-verified directory. A separate close request posted while the GOG file dialog was still open did not complete.

### Hind Trophy gate and scoring analysis

The two original GL executables expose the same ordered list of 32 course posts on Hind. The HUD obtains a pair for each of 16 gates, including the start and finish. Types 50, 51 and 59 are the types accepted by the GOG post selector at 0x450f70. The current and following gate endpoints feed separate cursors on the original compass. The game's Hind spline has 64 XYZ records (the horizontal plane is in its first two fields) followed by the little-endian count 64. A keyboard test driver reads the car pose passed to the original HUD, divides the horizontal coordinates by three as the HUD does, and steers towards the course using the normal DirectInput arrow keys. Checkpoints, vehicle motion, timing and penalties all update in the original code.

| Original observation | English GOG 1.2 | European CD 1.0 |
| --- | --- | --- |
| HUD routine receiving the vehicle and heading | 0x45f280 | 0x4871d0 |
| Current gate / number of gates | 0x61ef64 / 0x61ef60 | 0x617df4 / 0x617df0 |
| Score data object | 0x61ffd0 | 0x618e60 |
| Elapsed time getter | 0x4b48e0 | 0x4b27f0 |
| Penalty getter used by both the HUD and results | 0x4b4910 | 0x4b2820 |
| Final score calculation | 0x4b4840 | 0x4b2750 |
| Result table assembly | 0x46ad70 | 0x492cb0 |

The penalty getter clamps the current gate index to the valid range and reads the 32-bit value at object offset 0xbf8 plus 12 times that index. The final score takes the final gate's elapsed whole seconds plus its penalties. The results code also handles a sentinel for an unclassified run. A HUD time during driving or a retire action cannot establish the final classification. Local REA pseudocode and per-edition race traces are under `build/assessment/screamer4x4/f3-scoring/`.

### Classified Hind Trophy and independent reload

The isolated recorded-finish test supplied current and previous positions from each edition’s stock Hind ghost to the original gate intersection routine (GOG 0x451590, CD 0x450be0). It inferred the nearby course post from the recorded position and extended the last movement across the finish line. The adapter only substituted these inputs for the duration of the call. The original game determined crossings, applied penalties, measured elapsed time, ranked drivers and wrote the team. Times from this test characterize the diagnostic run. They do not measure driving performance.

| Edition | Original in-event player row | Championship standings after Accept and Load Team | Saved team SHA-256 |
| --- | --- | --- | --- |
| GOG 1.2 | 9th, 39 seconds + 100 penalty seconds = 139 | PLAYER 9th with 0 points. Joss Ellis leads with 10. | ad1001fbb8882ac781877e0eaf67baac5d6bcf9626e37ba0df910d74eda010fd |
| European CD 1.0 | 10th, 39 seconds + 105 penalty seconds = 144 | PLAYER 10th with 0 points. Darth Paw leads with 10. | c600be352e35f8ed6dc3f05faed922aca74015fb0433f9c71e2b623e760a4c21 |

The original result assembly and championship update both executed (GOG 0x46ad70 and 0x4784f0, CD 0x492cb0 and 0x461500). Each process exited normally. A second process opened a clone of its own saved files with Restart.Cfg removed and explicitly selected Load Team. Both reached championship standings page 24, with championship 0 and progress 1. All ten names and points matched the pre-exit screenshots. The two standings columns were pixel-identical before and after reload in both editions. The 4,745-byte team file retained its digest across the reload. Evidence is under each edition’s `f3-scoring/{gl,cd}/recorded-finish` directory, with the fresh-process trace and screenshot in `restarted`. The saved team restores championship standings. The elapsed seconds and penalties above were read from the original race results screen.

### Hind finish through original driving controls on GOG and CD

A separate run drove the Defender from the original Weekend Championship menu using the DirectInput steering, accelerator, brake and transmission controls. The test read the pose for steering, took the northern route around the ridge and physically crossed the finish. The game handled the missed gates, applied its penalties and classified the player in both editions. The gate judge received the live vehicle data throughout these two runs.

| Edition | Gate counter observed | PLAYER on the original race results screen | Fresh championship load |
| --- | --- | --- | --- |
| GOG 1.2 | 0 through 12 in order, then 16/16 at the finish | 10th, 6:13 + 435 seconds = 808 | Progress 1, Carlos Gesto leads with 10 points, PLAYER 10th with 0. |
| European CD 1.0 | 0 through 13 in order, then 16/16 at the finish | 10th, 4:59 + 490 seconds = 789 | Progress 1, Phil Matthews leads with 10 points, PLAYER 10th with 0. |

After Accept, the original frontend wrote the team and displayed championship standings on page 24. The test closed the game normally, removed Restart.Cfg in a fresh copy and used Load Team in a new process. The restored player names and points match the pre-exit standings on all ten rows. The name and points columns are pixel-identical. Both team files retain their pre-exit hashes. Each edition's `f3-scoring/{gl,cd}/north-finish/` directory contains `classification.png`, the pre-exit `checkpoint.ppm`, the `restarted` capture and trace, and `verified.json` with the observed gate sequence, classification, ten saved standings and hashes.

### F4 standalone installation and launcher

The installed app is `/Users/andrea/Retro/Apps/OpenScreamer/OpenScreamer.app`. The SCREAMER 4X4 row appears when the launcher finds a hash-supported OpenGL executable and its matching ARM64 runtime. The two executables are in Contents/MacOS as screamer4x4-gog and screamer4x4-cd. The launcher starts a separate process, pauses its audio, waits while pumping native events and restores its own window on return. It stores the selected row as game=8. The runtime log is screamer4x4.log in the OpenScreamer preferences directory.

Content lives outside the app in `/Volumes/MacBook External Drive/Retro/_Media/Microsoft - Windows/Games (_Custom)/OpenScreamer/`, with screamer4x4 and screamer4x4-cd symlinks beside the installed app. Automatic discovery prefers GOG. Set OS_SCREAMER4X4_DATA to an edition directory to select it explicitly. The game writes its original settings and saves in that content directory. 4x4 uses its original OpenGL path. The launcher's shared renderer/backend selection resolves to this supported path. Alt+Enter or Command+Enter toggles fullscreen. The initial fullscreen state follows the launcher.

Build the two runtime inventories using POD's existing lifting environment, its staged win32hle and the matching original executables. The JSON inventories contain the addresses translated for this playable scope. Generated C and game data remain in ignored build directories.

```sh
/Users/andrea/dev/pod-recomp/work/venv/bin/python tools/s4x4_startup.py /path/to/GOG/Screamer4x4_gl.exe --pod /Users/andrea/dev/pod-recomp --output build/s4x4/gog --seed-result tools/s4x4_gog_runtime.json --object-tables --build-only
/Users/andrea/dev/pod-recomp/work/venv/bin/python tools/s4x4_startup.py /path/to/CD/Screamer4x4_gl.exe --pod /Users/andrea/dev/pod-recomp --output build/s4x4/cd --seed-result tools/s4x4_cd_runtime.json --object-tables --build-only
cmake --build build/macos-arm64 -j4
python3 tools/bundle_macos.py --s4x4-build build/s4x4
```

Fresh builds using the checked-in address inventories reproduced 1,437 GOG entries and 1,431 CD entries, matching the installed builds.

The bundler resolves dylib loader paths, copies dependencies and signs both runtimes and the app. It assembles a fresh bundle and then replaces the output. Updating signed executable files in place caused taskgated to reject the cached signature on this Mac. Atomic installation fixed the observed SIGKILL.

Evidence under `build/verification/s4x4-f4` includes installed.json, per-edition fixture logs, original menu captures and launcher-results.json. Both installed editions passed music and input fixtures, including the added SDL fullscreen toggle test. Their original menus ran in play mode with automated test inputs, reached page 0 and exited with code 0. CoreAudio opened the default 44,100 Hz output and the music decoder queued PCM. The installed launcher's two end-to-end runs each exited with code 0 and produced snapshots of SCREAMER 4X4 selected after the child returned. All eleven existing CTest checks passed outside the graphics-restricted sandbox. The existing four launcher options checks also passed.

Finder's Apple Event open request succeeded and the installed app process was observed. Native CUA inspection repeatedly failed with cgWindowNotFound. Direct observation of the desktop/fullscreen transition is pending. SDL reported zero attached joystick/controller devices. Physical controller operation and direct listening remain pending. F4 therefore remains 3/5 while initial-scope acceptance reaches 21/25.

### F4 desktop observation after unlocking macOS

The blocked CUA observations were caused by the locked macOS session. The unlocked desktop exposed an additional integration problem with the child sharing the main app identity. The bundle now contains a signed internal Screamer4x4.app helper with its own identity. From Finder, CUA opened OpenScreamer.app, selected SCREAMER 4X4, observed the GOG 1.2 menu, toggled Alt+Enter to fullscreen and back to a window, and closed the game. The main launcher returned with SCREAMER 4X4 selected. F4 criterion 4 is satisfied and initial-scope acceptance is now 22/25. Mouse navigation and the new controller adapter continue to receive interactive checks.

### Terrain cell topology and normal parity

REA procedures 0x416aa0 and 0x416890 establish two normals per 40-byte cell record. The shared diagonal runs northwest to southeast. The first normal corresponds to northwest, southeast and southwest. The second corresponds to northwest, northeast and southeast. Coordinates wrap independently modulo width and depth, including the last row and column. Each normal occupies three floats, followed by a material index and a retained field. The builder reads the cached height byte at vertex offset 0x38 and applies the configured height scale.

The independent decoder `tools/s4x4_terrain_cells.py` validated all 917,504 cells and 1,835,008 normals in the 14 GOG terrains. It repeated the same inventory on CD 1.0. Each edition had zero errors above 1e-6; the maximum component difference was 1.1920928955078125e-7. This also covers the raw-255 height values retained by the Kingofthehill cache. Five synthetic fixture groups cover the diagonal, wrapped indices, record channels, a deliberately wrong normal and invalid lengths/non-finite data. The PLY exporter emits interior cells. Validation includes wrapped boundary cells.

Evidence is under `build/assessment/screamer4x4/f1-topology/`. The rea directory retains the owning procedure pseudocode and evidence IDs. cells.json and cd-cells.json retain per-terrain hashes and comparisons. The existing native asset probe rendered terrain.ply through POD Metal as 65,536 vertices and 130,050 faces, observed in terrain-mesh.png. The preview uses diagnostic colors. UV/material binding remains the final F1 criterion.

### SDL controller adapter

The standalone SDL frontend maps a game controller into the existing POD keyboard state and the original mouse provider. It owns discovery, hotplug, focus and per-source key/button merging. In menus, the stick/d-pad moves the original cursor, A/Start clicks, and B/Back selects the back button. In driving, stick/d-pad steer through the original directional keyboard controls, RT/A accelerates, LT/B brakes, X is the handbrake, Y recovers the car, shoulders shift, L3 toggles low range and R3 toggles the transfer lock. Start/Back pause. In the original pause overlay, B or Start resumes. Steering uses the original keyboard treatment after the stick dead zone.

The original pause byte is at session offset 0x10abc, reached through 0x59cd78 on GOG and 0x599bb0 on CD. Paired instruction sequences at 0x4526e0 and 0x451d30 toggle it on Escape and stop/resume the original sounds. The frontend reads this byte to select cursor or driving controls. It releases controller state on focus loss and disconnect, preserves independently held keyboard keys and only sends mouse state changes. Result-table entry restores menu handling.

The original input fixtures passed on both editions with a virtual SDL controller. A separate Free Drive test selected its virtual device by instance ID, drove, paused, checked unchanged vehicle coordinates, resumed and observed movement again, then retired to original mode page 2 and exited normally. Evidence and numeric assertions are in `build/verification/s4x4-gamepad/results-final.json`. Physical gamepad operation and direct listening remain pending. The user could not listen during this phase.

The updated helper was also exercised interactively through CUA. Mouse input loaded the existing PLAYER TEAM, selected Free Drive and configured the Defender. Holding Up produced visible motion and RPM response. Fullscreen and windowed gameplay were observed, then Escape opened the original pause menu and Quit/Yes restored mode selection. Native close returned to the launcher. A transitional resized viewport recovered after the fullscreen animation. The existing team overwrite prompt was declined during the setup exploration.


### Independent UV/material binding and textured asset scene

F1 is now 5/5. Its final diagnostic criterion uses decoded archive data and
POD's window-independent Metal API. It does not run the original executable
or the Windows adapters while rendering the independent scene.

REA establishes the body loader at GOG `0x4aedc0` / CD `0x4acf60`, the GOG
wheel loader at `0x4b1740` and GL material load sequence at `0x4b22c0`.
The first pair in mapcoord.dat is stored in face corner 2, the second in
corner 1 and the third in corner 0. Winding corrections swap indices and
UVs together. GL submitters `0x401430` and `0x401820` then apply `v = 1-v`
before filling the texture-coordinate array. `face_uvs` exposes stored face
binding and `gl_face_uvs` includes this last GL transformation.

GL textures and the software texture list use separate counters. For the
selected Defender the GL sequence is t1, colour/t9, colour/t10, t4, driver
clothing, co-driver clothing, followed by a separately indexed shadow. The
body uses local material IDs 1–5. Glass material 3 receives flag 0x1000 in
addition to the car's texture base. Software-only t11/t12 loads must not
shift the GL indices.

The reference fixture captures the clean body immediately before the original
physics binding calls at GOG `0x4b13e0` and CD `0x4af50d`. A later HUD snapshot
already has 120 altered vertices, so it is unsuitable as a static-loader
position reference. On each edition the clean snapshot has 1,791 vertices and
2,260 faces; 1,972 faces have joint winding reversal. Every UV and material
agrees. Maximum position difference after the original centroid, scale and
translation is 1.7093978783577768e-6, below the 1e-4 check tolerance. The snapshot
uses base 14; this is an observation for this load, not a global fixed index.
The relevant offsets after the common object header differ by eight bytes
between the two editions and are explicit in the reference fixture.

The original normal-colour texel routines were also executed for every u16
value: format 8 at 0x4036a0, format 10 at 0x403770, format 11 at 0x403840.
All 65,536 values per format match `gl_texels` byte for byte. This preserves
original channel shifts, including format 8's alpha >> 1 and RGB565 maxima
248/252/248. The converter also implements the directly observed format-2
white/alpha expansion. It explicitly rejects format 12; the independent
preview does not need it and does not infer its unusual original decoder.

The diagnostic scene uses the decoded Defender 00 body, the centroid-adjusted
wheel mesh and four anchors from jeep.ker. It renders 2,644 vehicle triangles
and 32 triangles from the Cloud Peak Mountain cache. The static pose places
the vehicle over the selected terrain vertex with scale 1.2. It uses viewer
lighting, neutral terrain colours and opaque diagnostic glass. Dynamic
suspension, steering, original lighting, terrain textures, glass reflections
and translucency are not certified by this preview. Those remain separate
from the original in-game renderer. GOG and CD independent scenes produced
identical RGBA hashes after the GL V inversion was applied.

Evidence is under `build/assessment/screamer4x4/f1-reference/{gog,cd}` and
`f1-scene/{gog,cd}`. Reference executables and all extracted game data remain
in ignored build directories. To reproduce from existing native builds:

```sh
python3 tools/verify_s4x4_assets.py --edition gog --build build/s4x4/gog \
  --game /path/to/GOG --pod /Users/andrea/dev/pod-recomp \
  --output build/assessment/screamer4x4/f1-reference/gog
python3 tools/verify_s4x4_assets.py --edition cd --build build/s4x4/cd \
  --game /path/to/CD --pod /Users/andrea/dev/pod-recomp \
  --output build/assessment/screamer4x4/f1-reference/cd
python3 tools/s4x4_materials.py /path/to/GOG/Game.cod /path/to/GOG/Patch12.cod \
  --native build/assessment/screamer4x4/f1-reference/gog \
  --texel-reference build/assessment/screamer4x4/f1-reference/gog \
  --output build/assessment/screamer4x4/f1-reference/gog/validation.json
python3 tools/s4x4_asset_scene.py /path/to/GOG/Game.cod /path/to/GOG/Patch12.cod \
  --pod /Users/andrea/dev/pod-recomp \
  --output build/assessment/screamer4x4/f1-scene/gog
```

The fixture uses an isolated APFS copy of the game, restores a clean test team
there and removes that temporary copy after the run. Original content, saves,
production objects and the installed app are unchanged. Native structs passed
to POD Metal contain no guest pointers or window ownership, preserving the
existing separation needed for a future Libretro frontend.

F4 remains 4/5. The user cannot listen during this phase. A fresh SDL inventory
still reports devices=0, so physical-controller and direct-listening evidence
remain pending. Acceptance is 24/25 (96%); the shared usage window reads 56%
against the authorized 60% cap at this checkpoint.
