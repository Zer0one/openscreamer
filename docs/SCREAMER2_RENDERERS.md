# Screamer 2 renderer variants

Local standalone implementation, 2026-11-15. No Libretro core is included.

## Launching

With both game folders present, the launcher includes the following entries and a final backend selector:

| Entry | Graphics |
| --- | --- |
| SCREAMER | Original indexed renderer |
| SCREAMER 2 | Original indexed renderer, 256 colours |
| SCREAMER 2 (65K) | Software renderer, original RGB565 assets |
| SCREAMER 2 (3DFX) | Experimental native Metal/OpenGL renderer, RGB565 assets |
| SCREAMER RALLY | Indexed Rally graphics, 256 colours |
| SCREAMER RALLY (65K) | Rally software RGB565 |
| SCREAMER RALLY (3DFX) | Original Rally texture/state/fog arithmetic on Metal/OpenGL |
| BACKEND: METAL / OPENGL / CPU | Enter, Right or Space cycles the backend and stays on this row |

Selection is remembered. Software has the two sizes of the original programs,
320x200 and 640x400. 3DFX has one, 640x480, the only video mode S2_3DFX opens
(`grSstWinOpen` at 0x56aa3, resolution 7), for menus and races alike, and no
setting for it: the launcher shows the size in place of a choice, and a request
for 320x200 starts at 640x480 with a line in the log. The menu's 400-row
layout fills the 480 rows as the original's does: on the team page a picture of
the port and one of S2_3DFX in DOSBox-X are the same in title, name and
backdrop, and differ only where the badges turn. TAB is the standalone viewer's camera-mode shortcut, not a renderer or
colour-depth selector. Normal Screamer 2 windows identify the variant and demo
state rather than advertising the viewer camera mode.

Optional command-line overrides remain available: `-game 2 -colors 65k` and
`-game 2 -renderer 3dfx`; `-colors 256` selects indexed graphics. 3DFX requires
macOS with an `OS_3DFX=ON` build (the macOS default). Other platforms
use the stub and omit the 3DFX launcher entry. Missing high-colour assets produce
an explicit error rather than silently using indexed textures. In the launcher, where
3DFX and 65K are the first choice since 1 January 2027, a version without them starts with
the best it has and a notice says so (`os_select_game_fit`).

S2 and Rally select separate 3Dfx profiles. Both original patches use the same
material-state sequences and fog-table generator. S2 computes a colour key from
the resized texture and the preceding bank records. Rally takes its key from
palette entry zero. [Rally profile](assessment/SCREAMER_RALLY_3DFX.md)

## Format and material handling

The high-colour loader selects the format-2 GFX/ANIMS containers while retaining
the same DATA, track identities and simulation. It supports RGB565 PKC pictures,
BKK menu pictures, BCK skies, 32-byte MLB materials, HIC textures with local
palettes, and the format-2 fonts and sprites. Indexed framebuffer values remain
indices until presentation, preserving palette changes in the existing games;
tagged RGB565 values retain their native colour independently of that palette.

The original 65K executable's drawing loops and table construction were inspected
to distinguish the special materials. Type 256 uses transparent index zero,
opaque indices 1–239 and half-transparent indices 240–255. Type 224 blends
nonzero palette texels at half strength. Type 288 contains five groups of 16
strengths (shadow, smoke, dust, brightening and white), followed by literal local
palette colours from index 80. These rules differ from the indexed SMG tables.
The software path blends quantised RGB565 channels. In S2 3Dfx the ARGB4444
window alpha is 6/15 for indices 240–255. Type 224 uses colour keying and adds
the source RGB to destination RGB multiplied by source RGB. Both GPU backends
receive these states from the S2 profile. Reflections precede keyed bodywork within each object, and blended
faces follow the opaque faces.

## What the 3DFX entry implements

This is a native renderer for OpenScreamer's reconstructed geometry and materials.
It does **not** execute the original DOS 3Dfx patch or transplant its complete
rendering routines. Inspection of that patch informed the painter ordering,
disabled hardware depth, bilinear filtering and blend-state choices. Geometry is
submitted to an offscreen Metal or OpenGL context and composed with the existing background
and HUD. There is no silent software polygon fallback in this variant.

The Metal backend is adapted from the MIT-licensed POD Glide backend; attribution
is retained under `port/src/third_party/pod_glide/` and in the bundled licences.
The standalone host does not depend on the POD project at runtime or build time.

Original-Voodoo pixel fidelity remains unverified. In particular, the current
adapter samples the original 64-entry fog table with interpolated native vertex
depths. Voodoo dithering and TMU memory limits remain unmodelled. Geometry reconstruction,
material ordering and filtered transparent edges can still differ from the
original hardware. Treat this entry as experimental.

## Boundaries for a future Libretro frontend

`render_format.h` owns colour conversion without SDL types. `render_3dfx.h`
exposes an opaque context with open/begin/draw/end/close and explicit texture
revisions, without SDL or Objective-C types. GPU resources are closed before a
standalone session transition restores program globals. Asset selection belongs
to the host configuration, not the reconstructed physics routines.

This is a useful renderer boundary, not a complete core lifecycle. Process-global
game state, session resets, callback audio, clock ownership and SDL input still
need the changes listed in `MACOS_ARM64.md` before a Libretro core can be built.

## Verification

Build and run the optional checks:

```sh
cmake -S port -B build/macos-arm64 -DCMAKE_OSX_ARCHITECTURES=arm64 -DOS_PLATFORM_TESTS=ON
cmake --build build/macos-arm64 -j 6
ctest --test-dir build/macos-arm64 --output-on-failure
python3 tools/verify_renderers.py --gpu --output build/verification/renderers-final
```

Metal checks require access to a real GPU; they report skipped when none is
available. Tests cover RGB565 conversion, native half blends, palette/path
isolation, texture revision, keyed and partial transparency, brightening,
background composition, fog, readback and context teardown.

The bounded renderer matrix covers 126 cases: both resolutions, all six Screamer
tracks, all seven Screamer 2 tracks, available night tracks and fog, across the
three Screamer 2 variants. It checks nonempty images and equal deterministic
simulation traces across renderers. `--reference results.json` also compares
indexed image hashes and all simulation hashes against an earlier run. These
checks do not establish visual equivalence to the original executable or replace
extended interactive play. Private screenshots, traces and binary research stay
under ignored `build/`; no game assets or patch binaries are distributed.

Before the DOSBox-X comparison all three CTest checks passed on Apple M4, including
real Metal. All 126 matrix cases passed in `build/verification/renderers-final/`:
50 indexed image hashes and all 114 Screamer 2 simulation traces matched the
previous run. A further 600-step high-resolution RGB565 run with acceleration
and steering completed under AddressSanitizer/UndefinedBehaviorSanitizer without
reported errors (leak detection disabled). Software and Metal race captures are
in `build/verification/transparency-final/`; this particular first-person view
does not expose all glass/smoke effects. Targeted material tests provide the
evidence for those blending rules, not exhaustive in-race visual validation.

The updated four-entry launcher was observed interactively with complete labels
and the original letter height; only long labels are fitted horizontally. The
normal bundled instance logged `driver=coreaudio, 44100 Hz, stereo`. Opening the
device is verified; speaker output quality was not assessed by listening.

Audio tests that use `SDL_AUDIODRIVER=dummy` deliberately produce no audible
output. The normal bundled application uses CoreAudio. The active device driver
is now printed when the audio device opens, making that distinction observable.

## Original DOSBox-X comparison follow-up

The [reference comparison](assessment/SCREAMER2_DOSBOX_COMPARISON.md) now includes
original software 65K and both static/dynamic Glide patch observations. It found
a high-colour clear-colour error, corrected for fog and night, and a Metal shadow
composition defect affecting the body/rear window, subsequently corrected below. Smoke covering
part of a car also occurs in the original; synchronized emission states are
needed to judge particle differences reliably.

After the clear-colour correction, all three CTests and all 126 renderer cases
passed again in `build/verification/renderers-dosbox-fog-fix/`. All 50 indexed
image hashes and 114 simulation traces match the previous reference. Six
controlled day/night/fog captures additionally verify grey fog clear colour in
both high-colour paths and byte-identical day images. The local app was rebuilt,
rebundled and its signature verified. The 3DFX entry remains experimental.

The shadow correction gives a ground decal an explicit owner in `scene_object`.
The Metal adapter uses the original patch's placement (30 units away from the
camera in the ground plane and ground minus 2), and keeps the shadow immediately
before its owner's object in painter order. The software path retains its own
ground-plus-4 placement and depth bias. Grouping the decal with its owner also
prevents a road piece from being inserted between the shadow and vehicle, which
otherwise removed California's ground shadow. This role is separate from material
type 288, which also carries smoke/dust; it does not depend on SDL or a game ID.

The high-resolution race raster is 640x480, rather than stretching 640x400 to a
4:3 window. Vertical projection/backdrop sampling follow the square-pixel video
mode. HUD sprites and cockpit artwork retain their native dimensions and edge
anchors; the cockpit viewport extends to the shifted dashboard. The fixed-size
mirror retains its own projection. The launcher's SCREEN row reports 640X480 for
3DFX. The port's own 3DFX picture of 320x200 is no longer drawn (25 December 2026).

Texture bilinear filtering is retained, as confirmed by DOSBox-X's original
Voodoo TMU state. The complete framebuffer is presented with nearest scaling;
a real-Metal test distinguishes bilinear sampling from point sampling. This
improves the avoidable resolution loss; it does not reproduce Voodoo's complete
dithering, fixed-point filtering, fog table or colour-conversion precision.

`tools/verify_metal_scene.py` adds real-data integration checks: nine normal/
shadow-disabled pairs spanning all seven tracks and three England weather
conditions, the other four camera choices, mirror and low mode. The fixed
external-view body/window region has zero changed pixels in all nine pairs,
while 6944–11280 road/ground pixels still change. It also guards against a black
gap above the fixed-size dashboard after changing the video height. Captures
and results are in `build/verification/metal-scene-final/`.


## Runtime OpenGL backend (2026-11-15)

The final launcher row switches between Metal, OpenGL and, since 27 December 2026, the CPU
(`glide_soft.c`: the card's sums in whole numbers, presented by Metal). The selection is saved
as `backend=metal|opengl|cpu` in `openscreamer.cfg` and survives process restart and
menu/race transitions. The standalone recreates its display when switching and
returns focus to this row; it does not launch a game. Its text uses uppercase
because the original menu alphabet maps lowercase character codes differently.
All five rows retain the previous letter height and spacing, with the additional
row below the games rather than shrinking the whole menu.

`-backend metal|opengl|cpu` overrides the saved setting for that invocation. This is
independent of `-renderer software|3dfx` and `-colors`: for Screamer 1, indexed
Screamer 2 and 65K, the selected API presents the software framebuffer; for 3DFX
it also rasterizes the scene. Metal remains the default. A requested unavailable
backend fails explicitly; there is no silent switch of polygon renderer.

`glide_gpu.c` dispatches an explicit backend per opaque C context. The new CGL
adapter owns a private accelerated OpenGL 4.1 core context, embedded GLSL shaders,
FBO colour pair, depth attachment, texture versions and vertex batches. It
restores the caller's current CGL context on every operation. Deferred draws
retain immutable texture versions through submission, including replacements of
the same cache slot. Material decoding, fog parameters and painter order stay
shared with Metal. OpenGL types and SDL/window ownership do not cross the public
renderer API. The GLSL state indices are generated from `glide_state_layout.h`.
This implementation is for macOS; Linux/Windows context providers and a Libretro
hardware-render callback integration are future work, not included here.

Validation on Apple M4:

- All five CTests pass with real GPU access: platform, formats, Metal material
  rendering, OpenGL material rendering, and mixed-backend lifecycle/context tests.
  The latter exercises six lifecycles, front/back orientation, host CGL context
  restoration, invalid inputs, deferred texture replacement, cancel and close.
- Both 126-case matrices pass (`renderers-opengl` and
  `renderers-metal-opengl-dispatch`). All indexed images and simulation traces
  match the pre-dispatch reference. A build with `OS_3DFX=OFF` also builds and
  passes its two CTests.
- All 24 targeted OpenGL captures pass, including nine shadow pairs over seven
  tracks, day/night/fog, other cameras, cockpit, mirror and low mode. The 24
  initial OpenGL captures are byte-identical to the earlier Metal fixtures on
  this Mac. This establishes backend agreement for those fixtures, not original
  Voodoo equivalence or a guarantee about other GPU drivers.
- A 600-step OpenGL run with acceleration/steering and mirror passes ASAN/UBSAN
  (leak detection disabled). Private evidence is under `build/verification/`.
- The macOS launcher was observed switching both ways. A subsequent native 3DFX
  race, launched without `-backend`, logged OpenGL from the saved setting;
  its external view, cockpit and mirror were observed in the window. UI tests
  used dummy audio and isolated saves; this is not extended gameplay testing.

Commands for either backend:

```sh
python3 tools/verify_renderers.py --gpu --backend opengl --output build/verification/renderers-opengl
python3 tools/verify_metal_scene.py --backend opengl --output build/verification/opengl-scene-final
```

Both backends implement the SST-1 four-bit bilinear weights and per-axis RGBA8
truncation for single-level game textures. Matched-depth fog samples also agree
with the DOSBox-X Voodoo combiner. RGB565 framebuffer dithering, BGRA8
blending differences, raster setup and projected depths on real geometry remain
open. See [the reproducible comparisons](assessment/STANDALONE_INTEGRATION_AUDIT.md).
Existing DOSBox-X/MAME Voodoo code can supply executable reference formulas;
original-game captures should resolve game-specific state/order ambiguities and
provide final spot checks, rather than being prerequisites for every change.
See [the original Glide source](https://github.com/sezero/glide) and the local
DOSBox-X `src/hardware/voodoo_emu.cpp` / `voodoo_data.h` implementation. Do not
copy a wrapper blindly: translating the API and reproducing the original chip's
quantization are different contracts.

## Rally layered vehicle surfaces, 2026-11-17

(History: the renderer's scene depth and `surface_owner` were removed on 31 December 2026; the backends keep Glide's own depth state.)

`os_3dfx_material.surface_owner` (0 ordinary scene, 1..255 frame-local objects)
keeps the original material order within Rally vehicles while preserving depth
against other objects. Metal/OpenGL use cleared stencil ownership and disjoint
same-owner/other-owner passes per primitive. Shaders and UV arithmetic are
unchanged. S2 retains ordinary painter mode. The owner remains caller-supplied
data behind the opaque C boundary, with no frontend or Libretro dependency.
See [the comparison report](assessment/RALLY_NAME_AND_REFLECTION_RECHECK.md).
