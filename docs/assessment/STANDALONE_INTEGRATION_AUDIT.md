# Standalone integration audit — 2026-11-17

Screamer 4x4 was archived on 24 December 2026: its rows here are history, and the files they name are in the tag `archive/screamer4x4`.

This audit follows the reported 4x4 controller/fullscreen failures, macOS
unresponsiveness during page changes and Rally 3Dfx reflections. It covers the
identified host adapters and their affected routes. It is not a claim that
every original game path or every branch of the Windows adapters is verified.

## Confirmed defects and changes

| Area | Cause and correction | Evidence |
| --- | --- | --- |
| 4x4 fullscreen shortcut | The child handled Alt/Cmd+Return but omitted F11, which the other titles use. F11 now works with modifiers, consumes repeats/releases and updates the child session's fullscreen preference. New original windows inherit that preference. | Both editions pass original-reader shortcut fixtures. CUA observed Cmd+F11 fullscreen and window restoration in the installed helper. The full virtual-controller flow enables F11 in the menu and verifies fullscreen after entry to Free Drive. |
| 4x4 menu gamepad | The adapter moved the pointer instead of using the original frontend's arrow/Return handling. D-pad/left stick now navigate the original selection and A/Start confirms. B/Back uses the original Back target. Right stick and X retain pointer access. The original pause overlay retains pointer control, with B/Start resuming. | Original menu procedures GOG 0x493e50 and CD 0x47bc10. Virtual SDL controller traverses pages 0, 1, 23, 2, 8, 9 and 10, enters Free Drive, drives, pauses and resumes on each edition. A separate flow returns from Single Player with B. |
| 4x4 macOS loading responsiveness | SDL was serviced at input reads, PeekMessage and swaps. Long translated loading loops could run between those points. A throttled main-window-thread heartbeat now pumps Cocoa without consuming SDL input or dispatching a guest window procedure inside a loader. It preserves POD's original machine-yield hook. | GOG/CD Free Drive loading and shutdown, with per-window event-gap telemetry. Non-debugger full-load samples measured 35 ms and 22 ms maxima. These are bounded samples, not a guarantee for every course or host load. |
| 4x4 menu image ownership | LLDB observed the same 0x12c000-byte menu-image allocation freed after upload and then passed to HeapFree by frontend destruction. The owner at +0x98 retained its released pointer. The translator now clears it after the paired original release sites, without weakening the heap guard. | GOG transfer 0x492fd0 / release call 0x493454; CD transfer 0x47ad90 / release call 0x47b211. The reference warning and both stacks are retained in heap.log. Updated GOG/CD load/exit runs contain no invalid-heap warning. |
| Rally reflection coordinates | The shared renderer applied S2's factor 16 to Rally. S2 replaces an 8-texel face material with a 128-texel environment map; Rally's face is already 128 texels. The extra factor tiled Rally reflections sixteen times. The native utility now takes the S2 shared-map convention explicitly. | Actual CARS102/CARS112 and ENVP102 headers, original setup 0xccae2 and vertex loop 0xcc5e8..0xcc6bf. 576 native/original normalized-coordinate comparisons pass; 540 exposed the old mismatch. Daytime rear-glass captures change from repeated stripes to the broad map. |

The previous controller fixtures checked reader state, sharing, focus loss and
unplugging. They did not establish standard menu selection semantics. That
integration omission is now covered by original page transitions, rather than
being inferred from a successful input-state read.

## Verification still open and known integration limits

| Item | Current boundary |
| --- | --- |
| Physical controller | Xbox Series X Controller is now detected as a mapped SDL device. The reported failure was physical; the corrected route has been verified with virtual SDL input, not a new physical-button test. |
| Listening | CoreAudio/PCM and mixer checks do not establish audible playback. The user cannot listen during this phase. |
| 4x4 analog joystick | The adapter converts driving input to the original default keyboard controls. It does not expose an analog DirectInput joystick or follow arbitrary original keyboard rebinding. |
| Global video Options for 4x4 | The launcher passes fullscreen. 4x4 runs the original OpenGL executable and its original video settings. Complete inheritance of the launcher's Resolution/Colors/Render preferences is not wired into the child. This is outstanding unified-launcher integration. |
| F5/F12 conventions | The other titles' host FPS display on F5 is not implemented in the 4x4 helper. F12 retains the original game's screenshot behavior, rather than the DOS engine's host PPM capture. |
| Graphics fidelity | The Rally correction verifies UV scale, component rounding, scroll rates and the view-space reflection equation. Complete object/normal/camera transforms and whole-frame DOSBox/Voodoo parity remain outside that fixture. The documented painter/depth adaptation, filtering/dithering and fog precision limits remain. |
| 4x4 breadth | The fixed initial scope covers the two pinned OpenGL editions and one event. Other renderers, every car/course/event and whole-campaign behavior are not all certified by that acceptance score. |

The 4x4 roadmap remains **24/25 (96%)** against its fixed initial scope, with
F4 at **4/5**. That score does not imply that the integration limits in this
section have been completed. R3/R4's Rally acceptance denominator likewise
does not measure complete original-GPU pixel fidelity.

## Evidence and reproduction

- `build/verification/s4x4-input-regression/input-results-final.json`
- `build/verification/s4x4-input-regression/installed-input-results.json`
- `build/verification/s4x4-input-regression/menu-results.json`
- `build/verification/s4x4-input-regression/full-controller-results.json`
- `build/verification/s4x4-input-regression/loading-results.json`
- `build/verification/s4x4-input-regression/heap.log`
- `build/verification/rally-reflections/original/results.json`
- `build/verification/rally-reflections/capture-results.json`
- `build/verification/rally-reflections/other-games/results.json`
- `build/verification/rally-reflections/material-regression/results.json`

The reference-only `verify_s4x4_controller.py` builds instrumented copies of
the native frontend/HUD and selects its own virtual controller by instance ID.
It does not alter installed runtime objects. `verify_rally_reflections.py`
executes the hash-pinned original texture setup and vertex loop in Unicorn.
The shared `rally_glide_oracle.py` retains the existing texture/state/fog
oracle, whose 160/7/16 cases pass after extraction.

The reflection oracle also executes the original component multiply/FISTP/pack
stage at 0xbb65c..0xbb688 on 1,254 fractional and half-texel inputs. The native
Rally path now rounds components before the 127 offset and scroll subtraction.
The original Motrail rear glass was observed in DOSBox-X car selection and
China race chase view: the broad map corroborates the removed tiling defect,
without establishing synchronized whole-frame parity.
Twelve original rate-selector cases at 0x2cfb4 also confirm the native .002/.03
rates, contact-kind-11 selection and the player's ownership of the global
rate. The executable's initial .008 constant is overwritten during gameplay.
The fixture also compares the original per-vertex loop 0xbb5f0..0xbb68a with
the actual view-space equation extracted from `main.c`: all 2,000 seeded
position/normal cases produce identical quantized UV coordinates. Its coverage
does not extend to the object/normal/camera transforms surrounding that loop.

The two Rally capture cases retain identical simulation states before/after.
Daytime Metal/OpenGL images match exactly. The night/other-car capture has no
visible change from the UV fix; the two backends differ at one pixel by one
RGB565 green step, within the existing bounded comparator. Four targeted S1/S2
before/after cases preserve exact images and states. All eleven CTest checks pass.

The implementation keeps SDL/Cocoa ownership in the standalone frontend.
Reflection coordinate conversion has explicit arguments and no frontend state.
No Libretro core, commit or push is part of this checkpoint. The updated bundle
was installed atomically at `Retro/Apps/OpenScreamer/OpenScreamer.app`, and its
strict recursive code-signature verification passes. CUA observed the final
installed launcher from Finder, the original GOG menu, Cmd+F11 fullscreen and
window restoration, then normal close returning to the launcher. Both bundled
GOG/CD helpers pass the original-reader input fixtures after installation.
The final installed Metal executable also reproduces the verified daytime
reflection capture and simulation state byte for byte, using an isolated home
(`build/verification/rally-reflections/installed/result.json`).

## S2 and Rally reflection comparison

The six hash-pinned indexed, 65K and 3Dfx game images run their original
normal transform, camera-relative movement accumulator and packed vertex UV
procedure in `tools/verify_series_reflections.py`. Each run advances 120
frames, with eight vertices per frame, rotating normals, camera yaw/pitch,
signed displacement, wrapped slide and transitions between the two scroll
rates. The inputs are controlled. The original car and camera do not drive
this fixture.

All three S2 executables round each component before applying the integer
offset and slide, just like Rally. The port previously sampled fractional
coordinates in S2. With the correction, each edition matches 957/960 vertices
using continuous rotation matrices. The three remaining differences are each
one packed coordinate step (half a texel on a 128-square map). Supplying
the matrix at the original fixed precision gives 960/960 on every edition.

The supplied texture libraries include 76 S2 reflective face records at 8×8
and four at 128×128 (team 2, AUTO5, indexed/high colour, day/night).
All 20 Rally car face records found use 128×128. The 32 S2 and 30 Rally
environment library records use 128×128. S2 3Dfx's original texture setup
at 0xce542 and vertex submission at 0xce048 give unit coordinate multipliers
on both face sizes. The host now scales packed UV by the sampled shared
map extent in that backend. Software S2 retains its face-size scaling.
The 180 original Glide submission checks cover both extents, three distinct
depths, signed slides, both axes and fractional directions.

Race captures cover tracks 1, 2 and 6, three conditions and external camera
angles in indexed, 65K and 3Dfx on both games. Two additional S2 setups
request team 2 AUTO5. Across those eight setups Metal and OpenGL 3Dfx images
match byte for byte, and simulation traces match across display modes within
each setup. All eleven CTest checks pass. The five S2 software 65K race
captures show no changed pixels against the previous installed build.
The stored S2 DOSBox-X chase-view capture provides a qualitative reference
for the rear-glass highlight. Full-frame comparisons at a synchronized
original pose, menu animation and camera roll remain outside this run.

Evidence under `build/verification/series-reflections/` includes
`final/results.json`, `assets.json`, `scenes.json` and `auto5.json`.

## Further S2 and Rally fidelity checks

| Priority | Area | Evidence and next acceptance check |
| --- | --- | --- |
| 1 | S2 transparent materials and smoke | In the 3Dfx patch, material 224 uses colour keying and a different RGB blend pair from the generic host path in `render_3dfx.c`. The 65K software path has its own half-blend implementation. Compare each edition against its own original on controlled backgrounds, sampling the transparent edge and centre, then repeat in a race with a known smoke frame. Include 288 glow and one non-glowing dust texture. |
| 1 | Fog, especially S2 3Dfx | Both originals generated identical tables for 16 inputs. S2 currently mixes linearly between near and far depths while Rally samples a table. Compare colour at matched depths against DOSBox-X, including the onset and far limit. Use an opaque road and a smoke face to check material-specific enablement. |
| 1 | Rally road, car and shadow draw order | The original composes ordered polygons and the native race uses depth testing. Repeat on a crest and beside a wall with overlapping cars and smoke. Record the order and visibility of those faces on an original frame and the corresponding native pose. S2 already has nine car-window/ground shadow regression pairs. |
| 2 | Camera and HUD projection | Capture matched pose and camera roll over a crest. Compare the horizon, vehicle silhouette and ground clearance. In S2 include cockpit and mirror at both supported resolutions. In Rally include the chase camera's terrain-height correction. |
| 2 | Rally audio | Compare sample IDs, trigger frames, playback pitch, left/right gain and pause/resume on a repeatable drive with an approaching opponent and a surface change. Existing ambient activation and offline PCM captures cover source triggering and output. Original mixer balance remains unmeasured. |

The repeated private Glide run under `build/verification/series-functional-audit/glide/results.json`
matched all seven original material-state sequences across games. Of 160 texture inputs,
dimensions, format and glow agreed on all, decoded pixel buffers on 106, and key words on
none. A key word affects visibility only when keying is enabled. Use a separate texture
reference for each game. Existing results for body load transfer, suspension, live AI decisions
and championship persistence justify retaining their current regression tests unless a specific
gameplay discrepancy appears. This initial review added no runtime changes or acceptance points.

## S2 3Dfx follow-up, 2026-11-17

At the upstream baseline `96109a8`, S2 has an indexed software renderer.
Its reconstructed smoke emitter and cameras feed the native scene. The 65K
path and the native 3Dfx adapter were added in this fork. The generic adapter
reused software blend rules and applied a linear distance fade. Agreement
between both GPU backends could therefore mask the same error in each.

The standalone now selects S2’s own material profile. The colour key is derived
from a central run of resized indices by the patch at `0xcec59`. It persists
through opaque records within one material bank. The 3Dfx fog colour for
foggy weather is `0xb8b8b8` at `0x37db8`, also observed in the original
DOSBox-X register trace. The background clear still uses RGB565 `0xbdf7`.

The private oracle compared every output texel, format, extent, key and glow
flag on 160 synthetic inputs and 87 distinct frame offsets across AUTO1, AUTO5,
MISC and ENV materials. Five consecutive original bank records check carried
keys and palette collisions. Seven material-state sequences and sixteen fog
tables were compared with both original patches.

On the M4, 32 pairs of Metal/OpenGL race captures match byte for byte. Nine
shadow toggles leave the tested opaque rear-window and body region unchanged
and still alter the road. At England simulation ticks 220 and 280, removing
smoke changes 9283 and 9281 day pixels respectively. At tick 220 in fog it
changes 9211 pixels. The original and native race frames do not share a
synchronized pose or particle clock. Particle lifetime, fixed-point filtering,
fog at identical projected depths and Voodoo dithering remain open.

Private evidence is under `build/verification/s2-material-parity/`.

## Matched-input follow-up on S2 and Rally

**S2 wheel smoke.** Three recorded native drives include acceleration, braking,
turns, external and focused cameras, and day, night and fog. The indexed, 65K
and 3Dfx executables each replayed 8,956 calls with the same inputs. Slot state,
position, animation phase, 1,197 births and 1,165 retirements agreed in each
edition. Original list insertion and removal were intercepted. This test covers
particle motion and lifetime. Silhouette, edge filtering and final occlusion
require raster or whole-frame evidence. Results are in
`build/verification/s2-smoke-routine/replay.json`.

**3Dfx fog.** DOSBox-X's Voodoo fog combiner operates on signed integer RGB
differences. The fork's floating-point mix rounded 1,006 out of 1,152 samples
differently on each Apple M4 backend, by at most one RGB8 unit per channel.
Both shaders now match all 1,152 sampled outputs per backend with identical
reciprocal depth and input colours. The inputs cover the two game profiles,
96 depths, night and fog, and flat, textured and smoke materials. The original
Rally fog-weather setup calls Glide with `0xb8b8b8` at `0x38056..0x38066`.
The fork had also used the framebuffer clear colour as the fog target.

In six races (two games and three weather conditions), native Metal and
OpenGL 3Dfx frames matched byte for byte. The twelve software frames matched
the previous installed version. S2's nine installed shadow toggles per GPU
preserved the sampled opaque rear glass/body and changed road pixels across
all seven tracks. Results are in `build/verification/series-fog-samples/`.
Camera-to-W conversion, texture filtering and framebuffer dithering are
separate comparisons.

**Rally Time Attack ghost.** The fork tried to create the shadow before
loading ASHADOW, using the car slot before reserving it. The race now reserves
the ghost vehicle first and allocates its shadow with the other vehicles'
shadows after loading the mesh. A validated 7,491-frame replay entered via the
ordinary Time Attack menu with a private copy of the saved ghost. Toggling only
its shadow changed zero pixels before the fix. Afterwards it changed 2,619
pixels at tick 1 and 2,978 at tick 90 on each GPU. The render observer also
verified that the shadow and vehicle occupy separate slots with the correct
owner. Results are in `build/verification/rally-shadow-audit/pixel-results.json`.
Crest and wall ordering against an original race remain open.

**Engine and ambient sound.** The five original mixer entry points tested
were S2 indexed `0xaf338`, 65K `0xcdf38`, 3Dfx `0xbc048`, Rally software
`0xa9278`, and Rally 3Dfx `0xba618`. Each supplied the sample frequency times
two raised to the pitch parameter to the driver, followed by a distance-change
correction. The S2 squared-pitch calculation was present in upstream
`96109a8`. Rally's independent fork adapter also squared the pitch, omitted
the distance-change term and used different volume and pan curves.

The adapters now use one frontend-independent positional sound calculation.
At matched inputs, 4,096 cases per executable matched all three original
driver requests and the stored previous distance, including crowd sources
with zero pitch parameter, approach/departure and the audible range boundary.
Rally passes the chase listener, uses the sample volume and rate from its own
DTR files, and starts ambient voices muted until the next update as the
original dispatcher does. The host reserves the same factor of 0.5 for mixer
headroom as the S2 adapter. This factor and the host stereo output stage are
outside the original driver-parameter comparison.
`tools/verify_series_positional_sound.py` reproduces the comparison with
private fixed-up executables. Numerical evidence and race PCM are under
`build/verification/rally-engine-audio-audit/`. Exact DOS driver output,
direct listening, other one-shot effects and pause fades remain open.

Six further drives (three per title) supplied 16,500 engine requests and 5,543
ambient requests. All 22,043 matched their respective original mixer for
frequency, volume, stereo pan and previous distance. Each drive's PCM, image
and simulation trace matched the installed audio-corrected bundle before the
subsequent texture-filter change. See `live-original.json` in the audio audit.

**3Dfx shadow placement.** S2 and Rally displace each shadow away from the eye,
truncate the result to integer coordinates and place it at ground minus two.
The fork retained fractions. At 2,012 matched poses per executable, the corrected
horizontal anchors or off-map classification matched the original in every
case. A paused DOSBox-X S2 race snapshot supplied four further object-level
checks within this set. All four visible vehicle poses matched the previous
simulation record. Using the visible mesh positions and camera from the same
snapshot reproduced the four stored shadow positions, including ground
height. Using the latest physics position would have compared different
phases of three moving cars. The original slope, draw order at a crest or wall
and triangle coverage are independent of the anchor test. Results and
coordinates are in `build/verification/series-shadow-position/results.json`.

**3Dfx texture filter.** For single-level bilinear materials the two GPU
backends now use the original four fractional bits per texture axis and
truncate interpolated RGBA8 channels after each axis. On a 2×2 texture with
independently varying colour and alpha, the four S/T clamp and wrap combinations
produced 147,456 samples per backend. The previous GPU samplers differed from
DOSBox-X's Voodoo1 bilinear calculation on 131,072 samples each, by at most
19 channel units. The corrected outputs matched all samples on Metal and
OpenGL. In six race scenes the two native backends produced identical images.
Vertex setup, mipmapped paths and RGB565 framebuffer dithering remain separate
from this comparison. Evidence is in `build/verification/series-bilinear/`.

The subsequent [race-pose and Glide audit](SR_GLIDE_REAUDIT.md) supersedes
the earlier reflection basis assumption. It includes matched original race
vertices, distance-selected geometry, the installed framebuffer-write correction
for both titles and the qualified Rally road-fog correction. Six representative game routes have passing evidence. All six routine families
remain open for complete behavior coverage; these route samples do not close them.
The current denominator review is in SCREAMER_RALLY_COVERAGE.md.
