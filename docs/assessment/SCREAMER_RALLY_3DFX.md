# Screamer Rally: standalone 3Dfx profile

Implemented 16 November 2026. The launcher provides SCREAMER RALLY,
SCREAMER RALLY (65K) and SCREAMER RALLY (3DFX), followed by the persistent
BACKEND: METAL / OPENGL selector. Saved IDs 5, 6 and 7 are independent of row
order. Letter height is retained; eight rows use the available horizontal space
and smaller vertical gaps. Indexed races are restored after the RGB565 menus. Fresh Rally configurations
default to high resolution (640x480 3Dfx races, 640x400 software/menus), while
existing settings and explicit overrides are respected. The native
low-resolution 3Dfx mode, an adaptation that the original patch does not have,
was removed on 25 December 2026: 3Dfx is 640x480 for menus and races.

## Original implementation and runtime boundary

The private Italian STRT3FX.EXE, unpacked with fixed-up LE relocations, has
SHA-256 `a1a839720b3e73381655e7c0db6b3b227935ce4a154e6f2457217645e8597154`.
Production code contains hand-written C arithmetic and named state. It does not
load or execute that binary, DOS, an x86 interpreter or an external Glide wrapper.

`rally_glide.c/.h` implements the original services:

- `0xcc714` / `0xccae2`: texture dimension selection, conversion and formats.
- `0xdb470`: original fractional-carry resampling, including advance-before-fetch
  on upsampling. Native high quality is explicit; it is not a new arbitrary blur.
- `0xcc388`: material blend, key, wrap, alpha and filter state.
- `0x5527a`: 64-entry Voodoo fog table.

Opaque/keyed textures retain the original P8/RGB565 choice. Window textures use
ARGB4444: the translucent palette range has alpha 6/15. Material 224 uses
ONE / SRC_COLOR blending. SMG material 288 uses the original indexed alpha
families and special glow conversion/blend. RGB conversion includes the
original chroma-key helper's green-table anomaly.

The scene renderer selects a per-context Rally profile. Cache invalidation,
source extents and normalized UVs follow that profile; Screamer 2 retains its
existing defaults. Metal and OpenGL implement table-fog lookup. No software
polygon fallback is hidden behind the 3Dfx selection.

The services require no SDL, window, filesystem, wall clock or graphics context.
`render_3dfx.h` keeps an opaque context and explicit begin/draw/end lifetime.
Simulation, input, audio, content and presentation remain separate. This is
preparation for a future Libretro frontend, not an implemented core/lifecycle.

## Measured evidence

`tools/verify_rally_glide.py` executes private original instructions in Unicorn
and compares the native C output:

| Original comparison | Result |
| --- | --- |
| Whole texture conversions, six material kinds, sizes and quality levels | 160 fixtures, all pixels/formats/dimensions/key/glow match |
| Captured Glide material states | 7 fixtures pass |
| Original fog tables | 16 complete tables match |

These are service-level comparisons, not original full-scene pixel comparisons.
Private results: `build/verification/rally-glide/results.json`.

Integrated checks include:

- All three launcher variants, complete six-car China race, process restart,
  persistent selection and Metal/OpenGL inheritance: eight passes, equal
  physical CRC (`build/verification/rally-final-launcher/results.json`).
- Native frontend progression, results, replays, four championship rounds,
  corruption preservation and isolated namespaces: 16 passes
  (`build/verification/rally-final-frontend/results.json`).
- Seven-track driving matrix with distinct original opponent models/grid,
  restart/input replay, other cars and weather on both GPU backends: 91 races
  with four-entrant diagnostic fixtures
  (`build/verification/rally-original-grid-races/results.json`).
- Seven-track, six-entrant three-lap race/restart/input replay: 21 passes
  (`build/verification/rally-final-six-car/results.json`).
- Particle/shadow visibility from a repeatable camera above roadside walls,
  unchanged simulation when hiding effects, and Metal/OpenGL agreement:
  `build/verification/rally-final-effects/results.json`. A wall-occluded camera
  must not be interpreted as proof that a hidden shadow was not drawn.

The original STRT3FX also reached Arcade and Championship races in source-built
DOSBox-X. Its old Glide overlay requires the isolated reference configuration
`voodoo_maxmem=false` (standard 4 MB Voodoo). DOSBox-X's larger default memory
caused the original driver to reject a mipmap crossing a 2 MB boundary. The
reference uses a private data-track ISO; sound was disabled there. This is
observed original execution, not a claim of matched input trajectories or audio.

## Remaining differences

Original Rally submits painter-ordered scene geometry without enabling hardware
depth. The native scene uses different road/object subdivision and still needs
explicit reciprocal-depth visibility for driving, opaque writes followed by
translucent faces. Removing it made road tiles paint across the car, so it is
retained as an identified host adaptation. Car/road visibility was inspected
after restoring it. The original painter/object-list reconstruction remains open.

Single-level bilinear RGBA samples and fog at matched reciprocal depths now
agree with the DOSBox-X Voodoo1 arithmetic in the cases recorded in the
[standalone audit](STANDALONE_INTEGRATION_AUDIT.md). Raster setup, RGB565
framebuffer dithering, chip memory limits and whole-frame image parity remain open.
Original smoke placement/lifetime, HUD, audio mixing and menu choreography
also retain native adaptations. See [R3/R4 closure](SCREAMER_RALLY_CLOSURE.md).

Original binaries, game data, decoded assets, traces and captures remain private
under ignored `build/`; none is included in the app bundle.

The [S2/Rally reuse audit](SCREAMER_RALLY_REUSE.md#3dfx-profiles) compares both original 3Dfx executables on 160 texture inputs, seven material states and sixteen fog tables.


## Reflection UV correction — 2026-11-17

The shared scene path incorrectly used S2's factor 16 for Rally's type-160
materials. S2's face has an 8-texel extent and its shared environment map is
128 texels. Rally's sampled face materials already have 128-by-128 extents.
`reflection_uv.h` now takes the S2 shared-map convention explicitly, so Rally
uses its unmultiplied coordinates across static, dynamic and slow scene paths.

`verify_rally_reflections.py` executes original setup 0xccae2 and vertex loop
0xcc5e8..0xcc6bf, with three reciprocal depths, eight coordinates, four scrolls,
three corners and both axes. All 576 comparisons pass; maximum normalized
error is 3.37e-8. The old mapping fails 540 of them. This verifies scale/scroll
units. A further 1,254 fractional and half-texel cases execute the original
multiply/FISTP/packing stage at 0xbb65c..0xbb688. They verify rounding of each
component before adding 127 and subtracting scroll. Rally now follows that
order, using the exact double product of the input float before rounding.
The original per-vertex loop 0xbb5f0..0xbb68a is also compared with the actual
view-space C equation extracted from the renderer. All 2,000 seeded position
and normal cases produce identical quantized coordinates. This isolates the
equation from object/normal/camera transforms, which remain outside the fixture.

The original rate selector at 0x2cfb4 passes another twelve cases: the player
sets .03 for contact kind 11 and .002 otherwise, while an opponent leaves
the global rate unchanged. Those values agree with the current native path.
The .008 value in the binary is an initial constant, overwritten by gameplay;
it is not evidence for changing the native rate by a factor of four.

The daytime rear-glass image loses the repeated stripes. Simulation states
are unchanged in two race captures. Daytime Metal/OpenGL output is identical;
the night/other-car case differs at one pixel by one RGB565 step between
backends. Four targeted S1/S2 before/after cases retain exact images/states.
The original 160 texture, seven material-state and sixteen fog-table fixtures
and all eleven CTest checks pass. Evidence is in
`build/verification/rally-reflections`; remaining limits are recorded in the
[standalone integration audit](STANDALONE_INTEGRATION_AUDIT.md).

In source-built DOSBox-X, the original Motrail was observed in car selection
and the China race with F3 chase view. Its rear glass displays a broad map,
consistent with removing the native sixteenfold repetition. This is a visual
cross-check of the defect, not a synchronized full-frame comparison: the
trajectories, camera transforms and simulation timing were not matched.
