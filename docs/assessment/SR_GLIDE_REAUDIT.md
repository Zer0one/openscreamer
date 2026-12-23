# Screamer Rally and Glide follow-up

The four Rally software editions address a 128-square reflection map at one texel per packed unit and use directed column spans. The Glide scale on this page applies to STRT3FX. [Software original and installed-frame measurements](SCREAMER_RALLY_F0.md#software-projection-and-reflective-columns-30-november)

## Scope correction, 2026-11-17

The overall systematic audit remains open. The six families below organize
recorded comparisons. Their six representative game routes do not establish
complete coverage of the original routines, branches and integration paths.
The previously reported 6/6 (100%) completion is withdrawn. Existing passing
measurements remain valid within their recorded inputs.

A defensible overall percentage requires a reconciled inventory of original
routines and their native equivalents, supported variants, relevant branches,
integration checks and unresolved differences. That denominator has not been
established by this follow-up report. Overall completion is currently
unquantified. Extend the existing systematic inventory to establish it.

| Group | Routine families (two each) | Game routes (two each) |
| --- | --- | --- |
| Rally integration | Camera and vehicle pose. Race scheduling and transitions. | Chase camera during a turn. Race to replay or menu transition. |
| Glide geometry | Reflection coordinates and material submission. Depth and object ordering. | Rear glass in a Rally race. A car shadow alongside competing geometry. |
| Glide output | Filtering and fog. Framebuffer dithering and blended writes. | Textured road in fog. Overlapping transparent faces. |

A matched arithmetic fixture alone does not close a game route. A whole-frame
comparison requires matching camera, vehicle, track, weather and animation time.

## Race evidence and acceptance

| Routine family, all open for complete coverage | Evidence and remaining scope |
| --- | --- |
| Camera and vehicle pose | Verified for near and far chase through the recorded Italy turns. All 250 native camera records match the original, with a separate full-render replay below. |
| Race scheduling and transitions | Verified for the Arcade pause, resume and retirement to the selected circuit on Italy. Completed-race replay and championship transitions have native regression coverage. |
| Reflection coordinates and material submission | Verified for the sampled race path at a tolerance of one packed UV unit (half a texel in the Glide path on the 128-square map). Original input comparison, material submission, original bank selection and the integrated rear-window regression are recorded below. |
| Depth and object ordering | Verified for the recorded Italy grid pose. Matched road, shadow and player-body samples agree on visibility on both GPUs. Crest, wall, overlapping cars and smoke remain required checks. |
| Filtering and fog | Verified for a single-level foggy road at matched projected inputs in the Arcade China race below. Mipmapping and whole-frame geometry remain unverified here and require scope reconciliation. |
| Framebuffer dithering and blended writes | Verified for the original opaque and source-alpha race writes replayed below, including destination subtraction, 4×4 dither and overlapping layers. |

Six representative game routes have passing evidence. Family completion
requires addressing their remaining coverage. In particular, the earlier
integration audit already required shadow ordering at a crest and beside a
wall with overlapping cars and smoke. Those cases remain in scope.

### Reflections and vehicle detail

The private Rally 3Dfx race ran in the diagnostic build of DOSBox-X with
its software Voodoo. A breakpoint after the original reflected-vertex
loop supplied 48 distinct camera/vehicle poses across four vehicle models.
The stored camera angles independently identify the original X/Y/Z view
basis as left/up/backward in the host's coordinate system. The largest
difference between the floating camera basis and the recorded matrix
was 0.00277. The original reflection loop reads X and Z. The previous
host read right and up, and its synthetic tests permuted the original
inputs to fit that convention. These fixtures have been corrected.

With identical positions, transformed normals and scroll values, the native
routine matched 4,225 of 4,225 original packed UV pairs. The previous
calculation matched zero. Of the captured vertices, 1,442 belonged to
reflective faces in the supplied car assets. All 1,442 matched.
The startup-independent six-edition test matched 5,760 of 5,760 pairs using
the original fixed matrix. The same tests with unquantized rotations
differed by at most one packed unit. Reproduce the limited-input comparisons
with `tools/verify_rally_reflection_capture.py` and
`tools/verify_series_reflections.py`.

For the integrated replay, a diagnostic build supplied camera and body
transforms derived from the recording to the normal Rally race renderer.
It did not supply expected UVs to the game. Of the 48 poses, 47 submitted
visible reflective polygons. At the triangle submission site, 939 of 976
corner UV pairs matched exactly, including 173 of 176 corners on reflective
rear faces above the beltline that cross the vehicle centerline. The
remaining deviations were at most half a texel. Rounding only the port's
floating view positions before reflection reduced exact matches to 935.
The production build keeps the higher-agreement result. The fixture
compares coordinates upstream of texture sampling. It supplies the pose
externally and does not test how the chase camera chose that pose.

Rally selects geometry separately for each moving model block at
`0x828c4..0x829ef`. It measures the posed primary block's bounding center,
rounds its distance to the eye and indexes one of three block lists, 52
bytes apart in the 3DX header. A zero entry omits that block. The fork had
read only the first list. The observed four vehicles used both the first
and second lists. Two of them crossed between the lists during capture.
The third list contains the distant silhouette. Its boundary was checked
against the original instructions, separately from the recorded car poses.

All six executables selected the same banks as the native distance selector
in 752 cases per executable, including both threshold equalities and the
alternate view flag. In this race path the thresholds are 2,000 and 8,000
units for Rally and S2 3Dfx. Indexed and 65K S2 use 2,000 and 6,000.
The second list is the nearest choice in the alternate view. Menus load
their own models. Race vehicle rotation axes now bypass world translation,
preventing the loss of normal precision at large track coordinates.

### Framebuffer writes

The private fixture drew 32 opaque colours, each followed by three translucent
layers, across an 8×8 target. It used the S2 Voodoo trace's 4×4 ordered
dither and source-alpha blend state, including destination dither subtraction.
The reference compiled the alpha-blend and dithering operations from the
local DOSBox-X source. In both native backends, the RGB565 output differed
on 1,188 of 2,048 opaque samples and 1,532, 1,496 and 1,400 samples after
one, two and three translucent layers respectively. The largest channel
error was one RGB565 step after an opaque write and two after blending.
This fixture isolates the write stages. It does not measure the fraction
of different pixels in a game frame.

Private results, native and original pose records, replay and acquisition
drivers are under `build/verification/sr-pose-audit/`. Original content
and captures stay outside the source distribution.

### Scope of the remaining error and shader reuse

For the 37 submitted corners with a one-unit UV discrepancy, substituting
the recorded normal alone resolved 23 cases, the recorded position alone
resolved three, either substitution resolved five, and both were needed for
six. These are counts for the matched-pose replay. Reconstructing an entire
live camera trajectory introduces additional variables. The native loader
also read all three vehicle geometry lists from 80 S2 and 20 Rally supplied
model entries. Each block's vertex count and face indices were checked.
All twelve indexed Screamer 1 track/resolution captures retained their
previous image hashes.

### Reciprocal depth at matched inputs

The Rally 3Dfx projection loop at `0x7aae0..0x7ab29` subtracts 128 from
signed camera Z before projecting. Its Glide submission loop at
`0xcc61c..0xcc638` applies the same offset to its depth input. A private
fixture executed the original submission loop on the integer camera depths
of all 976 recorded reflective corners. The resulting reciprocal W matched
the float32 value of `-1/(guest_z-128)` in every case. With the reconstructed
native camera depths, the installed `1/z` formula had a median relative
deviation of 3.9254% and a maximum of 14.9194%. Evaluating `1/(z+128)`
on the same native inputs reduced these to 0.0103% and 0.0533%.
This is a matched-input vertex measurement. An integrated change still
needs coverage of screen projection, near clipping, fog and intersecting
surfaces. At this stage the installed projection had not changed. The reproducer and
measurement are `depth.py` and `depth.json` in the private audit directory.

In a separate check against the original projected point arrays in two
DOSBox-X race memory dumps, the signed integer projection reproduced all
146 screen-coordinate pairs exactly (86 and 60 vertices). Both captures
used a logical center of (319, 260). Reading the original Glide submission
lookup tables gave X unchanged and Y scaled by 1.2 for every sampled row.
The check and counts are in `projection.py` and `projection.json`.

### Framebuffer prototype and shader reuse

The diagnostic Voodoo triangle-state logger recorded 29 distinct register
tuples during the sampled Rally startup and race. A separate S2 recording
contained 66. RGB dithering was enabled in 28 and 65 tuples respectively.
These are unique configurations, not occurrence counts or proof of
exhaustive game-state coverage.

A private prototype reads the current pixel in Metal and uses ordered
same-pixel reads in OpenGL through `GL_NV_texture_barrier` on the Apple M4.
It performs integer blending, destination dither subtraction and an RGB565
write for each covered pixel. Across 32 colours, one opaque layer and six
further layers using different blend factors, both GPU outputs matched the
DOSBox-X software calculation in all 14,336 samples per backend. The two
backends also produced identical images for one S2 and one Rally race scene.
A matched original set of translucent racing triangles, including the input
framebuffer and screen-row origin, remains to be captured.

Two runs of 80 repeated renders of the same Rally scene, after warmup,
averaged 1.77 ms/frame for the installed OpenGL path and 7.14 ms for the
strict per-primitive barrier. Grouping nonintersecting screen regions
preserved the image and reduced the prototype to 6.68 ms. The Metal sample
averaged 2.10 ms for the installed path and 2.68 ms for the prototype. These
are two specific race scenes on the M4 and measure rendering time alone.
At the prototype stage the installed shaders still used the earlier write path.
The prototype, inputs, state listings and measurements are under
`build/verification/sr-pose-audit/fb-candidate/` and its parent.

DOSBox-X already generates OpenGL fragment shader code from Voodoo register
state. OpenGlide translates the Glide API to OpenGL. Both can inform backend
work. The current port also derives shader logic from the POD renderer. The
software Voodoo pipeline is the numerical reference used for the write
comparison above. [DOSBox-X OpenGL renderer](https://github.com/joncampbell123/dosbox-x/blob/master/src/hardware/voodoo_opengl.cpp),
[OpenGlide](https://github.com/voyageur/openglide),
[OpenGL texture barrier specification](https://registry.khronos.org/OpenGL/extensions/NV/NV_texture_barrier.txt).

### Installed race projection and framebuffer writes, 2026-11-17

Rally 3Dfx now projects ordinary race geometry at integer screen coordinates
and uses reciprocal depth with the 128-unit offset. Points introduced by
near clipping follow the original edge routine, which uses a different
horizontal scale at the plane. Both edge directions were checked.
`tools/verify_rally_projection.py` executed the original instructions for
2,048 ordinary vertices and 2,048 clipped edges. In the 48-pose race replay,
the median error of the 966 submitted reflection corners fell from 5.27 pixels
to below 0.001 and the largest from 34.60 to 1.20 pixels. Ten former corners
were entirely outside the original viewport. 929 of 966 UVs matched exactly,
with the remainder within half a texel.

The software Voodoo captured 198,537 Rally race writes in 24 frames.
1,024 contiguous same-pixel sequences retained 4,883 writes across all
16 dither positions, including repeated source-alpha blending. With the
original incoming colour, alpha and starting destination, the older
production GPU path differed in 2,932 writes. The updated Metal, OpenGL
texture-barrier and OpenGL snapshot paths each matched all 4,883 RGB565
results. This compares the framebuffer operations independently of shading
and triangle coverage. A regression in the regular GPU test retains two
successive translucent writes at one pixel.

Metal and OpenGL agreed on all six S2/Rally 3Dfx race captures across three
tracks and weather conditions. Physics traces and the twelve indexed/65K
reference images were unchanged. Both backends passed the nine S2 shadow
pairs across seven tracks, with additional camera, mirror and low-resolution
checks. The signed bundle under `~/Retro/Apps/OpenScreamer/` reproduced the
build output on both backends for one circuit per game. OpenGL remains
more expensive than the previous renderer. Two timed 80-render runs on the
sixth Rally track averaged 3.66 ms with geometric batching versus 1.75 ms
with the former write path on this machine.

Private diagnostics are under `build/verification/sr-projection/`, including
`oracle.json`, `projected/`, `pixel-cases.json`, `write-production.json` and
`writes/installed.json`.

### Independent S2 reference and Rally fog observations

An independent capture used the original S2 3Dfx executable and OVL in
DOSBox-X with software Voodoo. Its attract sequence yielded 214,525 writes
in 24 displayed frames. Of these, 4,289 writes in contiguous same-pixel
sequences were replayed on both backends. All matched the original, also
with the forced OpenGL snapshot fallback. The pre-correction path differed
on 2,509 of the same writes. A second run stopped at the return of the
original reflection loop (image offset `0xbd22c`). Its 48 poses covered two
identified vehicle bodies and 48 different first-vertex positions. Using
the recorded positions, normals and scroll, the native S2 3Dfx coordinate
calculation reproduced all 4,182 original UV pairs, including 1,068 on
vertices belonging to reflective faces. This measures the calculation at
the recorded pose, independently of the host camera and final rasterization.
The original screenshot, inputs and results are under
`build/verification/sr-projection/s2-original/`.

In Rally's attract path the original weather setting was changed to fog
before loading the track. The engine prepared the 64-entry fog table and
colour 0xb8b8b8 but all 215,581 sampled writes had Voodoo fog disabled.
A trace of the guest API showed the full-screen overlay explicitly disabling
fog. The game's cached setting remained enabled, so the ordinary state
comparison could skip restoring it. A separate positive control invalidated
that cache once in private memory and allowed the guest to restore fog.
Of 1,961 resulting fogged writes, 847 opaque single-level texture samples
could isolate both stages. Feeding the original four texels, filter weights,
W and fog table to the production shaders matched all 847 intermediate
RGB values after filtering and all 847 after fog on each backend. 423
samples had a texture neighbourhood uniquely identified as MAP3 material 9
among the inspected level, vehicle and miscellaneous assets. The control
does not establish when a player-selected race should enable fog. The
capture, shader replay and material identification are recorded under
`build/verification/sr-projection/voodoo/`, `fog_replay.json` and
`cache-identified.json`.

### Fog in a player-started Arcade race

The original Italian Rally menu was driven with keyboard events confined to
DOSBox-X. Arcade, China, Motrail and automatic transmission were selected
normally. Arcade sets clear weather on this path. Immediately after that
assignment at `0x3d835`, the private fixture changed only the weather word
to 2 before the game loaded the race. The original loader reached
`0x38061` with fog enabled. Accelerating from the grid produced 133,433
fogged and 480 unfogged pixel writes over 24 frames. The live Voodoo colour
was 0xb8b8b8. No write to the colour, table, fog cache or GPU was needed.
An earlier change of weather from the in-race pause screen did not recreate
this startup sequence.

The original range setter at `0x5527a` caches far and near distance. On a
cache miss it reads the colour register as it stood before the race sets
the new target via `0x54e99`. The native Rally path used the incoming target
for both operations. In the captured race the 64 original entries exactly
match the table for a -25,000 far limit generated while the prior register
is black (effective reach 37,500). The corrected renderer keeps table
selection separate from the colour applied at each pixel. The standard GPU
test exercises cold selection, repeated frames and a changed range.

For the comparison, original opaque writes in the lower central viewport
were identified by their four-texel neighbourhoods in the level assets.
The native draw received each original material's indexed image and palette,
its projected UV, reciprocal W and screen dither position. With the same
inputs the older build reproduced 500 of 2,697 final RGB565 values. The
installed correction reproduces 2,692 on Metal and the same 2,692 on OpenGL.
Of the 1,987 samples from the two stone road materials (MAP3 entries 0 and
9), 1,983 are exact. All five remaining differences across the three
materials are one RGB565 channel step. The third material includes
trackside scenery. Sampling a write does not require that it survives later
overdraw. The race shots on both GPUs and the software editions were run
separately, without supplying reference values to the game. The corrected
fog changed only Rally 3Dfx in the six-scene renderer regression. The
installed bundle reproduced the built China fog scene on both GPUs.

Inputs and results are under `build/verification/sr-projection/rally-menu/`,
including `china-fog-drive.png`, `fog-race.json`, `road-before.json`,
`road-after.json`, `scenes.json` and `installed.json`.

The 30 November captures also record call order before geometry is submitted. The live Arcade route and two consecutive High Scores replays call the colour setter before the camera's distance setter. In the foggy and night replays both native backends reproduce the full 64-entry table at submission. The 17 November pixel counts above describe their captured inputs. The reason for the earlier Arcade cache contents remains unverified. See [the recorded routes](SCREAMER_RALLY_F0.md#consecutive-ranked-replays-and-65k-glass-30-november).

### Installed SST-1 perspective lookup, 2026-11-17

Both macOS GPU backends now apply the SST-1 reciprocal to texture coordinates
for the S2 and Rally 3Dfx profiles. At matched projected inputs, Metal and
OpenGL each reproduced all 2,697 Rally Arcade China RGB565 writes above.
The five residuals on the previous build are resolved. A separate S2
comparison used the original software-Voodoo recording and six identifiable
opaque P8 materials from MAP5. The candidates were selected by four-texel
neighbourhood and sample count before comparing output colours. Both
backends reproduced 6,078 of 6,078 original writes, versus 6,074 on the
previous shaders. These figures apply to the sampled materials and poses.

An instrumented build advanced the race each frame and used the regular
camera, scene renderer, GPU readback and HUD. The comparison build used the
Metal and OpenGL shader strings from the previously installed executable.
Four sequences (two per game) were run twice per build and backend in
alternating order. After a twelve-frame warmup, none of the 1,920 corrected
render times exceeded 16.67 ms on the Apple M4. The highest per-run 95th
percentile was 4.30 ms. This measurement excludes presentation and simulation.

Separately, in normal SDL windows with VSync on the Mac's 60 Hz display,
the corrected presentation medians were 16.66–16.67 ms for the four
game/backend pairs. The short runs included three presentation intervals
above 40 ms with the correction and one on the comparison build. Longer
paired repeats on Rally/OpenGL and S2/Metal, in the reverse build order,
had no intervals above 25 ms in 1,440 corrected and 1,440 comparison
intervals. These are application presentation timings with a scripted race
and muted audio. They do not measure the display's scanout or input latency.

In production builds, the 14 race captures across seven circuits per game
agreed pixel-for-pixel between Metal and OpenGL, and 28 indexed/65K images
were unchanged from the previous bundle. The moving Rally night sequence
showed one pixel differing by one RGB565 channel step in one of 132 frames
between the corrected backends. The previous shaders produced one-pixel
differences in two frames of the same sequence. Both backends passed the
S2 body/window and ground-shadow checks. All 11 tests passed, including a
synthetic perspective/filter boundary that distinguishes the SST-1 reciprocal
from ordinary division.

The standalone ARM64 bundle under `~/Retro/Apps/OpenScreamer/` passed strict
recursive signature verification. For each game, the installed executable
matched the build on the first circuit in daylight and the third in fog,
on Metal and OpenGL. The audit stays at three of six families and three of
six game routes. This release strengthens the existing filtering/fog result.
Private measurements and capture reports are under
`build/verification/glide-perspective/`.

### Chase through a turn, 2026-11-17

The original Italian Arcade race supplied 150 consecutive F3 samples and
100 consecutive F4 samples. Key events went to the DOS guest. The two
routines at 0x246a8 and 0x2494c use distances of 1,040 and 1,300 and aim
heights of 240 and 200. Both ease yaw toward a heading derived from vehicle
heading, direction of travel and speed. The greatest separation between
vehicle and eye heading exceeded one radian in each recording. The
standalone previously used a fixed distance of 1,300, aimed at the body
and followed its yaw immediately.

The native camera reproduced integer XYZ, all three angles and distance
exactly at all 250 calls, using the recorded body inputs and easing rows.
The camera routines in the indexed high-resolution and 65K high-resolution
originals also reproduced all 250 records in x86 execution. In the
standalone, camera history belongs to the viewer and advances with the
25 Hz race tick. Both rendering and positional sound use this eye, with
interpolation for display. F3 and F4 snap on a view change. The default
remains the far exterior view.

A second fixture fed only the original vehicle inputs and easing rows to
the ordinary chase update in an Italy race. It rendered all 250 poses
on each GPU. At the rendering boundary integer position was exact and the
largest angular difference after conversion of axes was 0.00000022 radians.
Each backend produced 250 distinct frame hashes. Every corresponding hash
matched between backends. This checks the camera response independently
of reproducing the original vehicle's steering and timing from key presses.
Private input and reports are in `build/verification/rally-camera/`,
including `poses.json`, `far-poses.json`, `editions.json` and `integrated.json`.

### Arcade pause and return, 2026-11-17

In the original Italy race, Escape opened a four-item pause menu. The CD
player closed back to the race. Selecting Exit returned to Circuit Selection
with Italy highlighted. The previous port left the race on the first Escape
and returned to the top-level menu. The Rally host now uses the shared pause
menu and CD controls, the Rally text and sprites, and its own audio and race
state. The Arcade return carries the circuit selection across the session
change. Retiring discards the current incomplete input recording.

The installed ARM64 app received SDL key events in its own macOS window.
The test selected Italy, changed from F4 to F3, opened pause, highlighted
Exit, cancelled, entered the CD player, resumed, then retired through Exit.
It returned to Italy in the 256-colour, 65K and both 3Dfx backend runs. The
tests captured the presented menu and race frames. These checks cover
navigation and selection. The native HUD and pause artwork can still differ
in placement and scale from the DOS display. The tests used dummy audio. On each 3Dfx backend a completed Italy replay retained
its SHA-256 after a second race was abandoned. The final installed build
passed all 23 frontend scenarios, including replay after process restart.

### Shadow crossing the player body, 2026-11-17

The DOSBox-X software Voodoo trace recorded 24 frames on the Italy grid.
The two faces in ASHADOW.3DX select MISC material 3. Four-texel
neighbourhoods in the original trace identified the shadow and the MAP5
and AUTO1 textures. Frame 12 supplied 208 distinct screen positions with
track, a shadow write that changed the framebuffer, and then an opaque
player-body write. The native race renderer received the original camera,
visible car transform, suspension height and shadow pose. Four renders
isolated the car, shadow, both and track alone.

On both Metal and OpenGL, disabling the shadow left the visible body
unchanged at all 208 positions. Removing the body exposed the shadow at
all 208. Eight sampled road pixels retained the player's visible shadow.
Five further road pixels belonged to a separate triangle beside another
car and were outside the single-player pose replay. Across the four
native layer combinations the two backends produced identical images.
This case required no change to the GPU ordering logic. It covers the
sampled player on the grid. Ordering beside a wall or at a crest and
precise triangle-edge coverage remain independent questions.

The pose records, material matches, Voodoo writes and the paired images
are in `build/verification/rally-order/`. The ordinary installed Rally
race also passed the existing effect checks at ticks 600, 900 and 1500.
The S2 regression passed nine shadow pairs per GPU across seven circuits,
including the body and window check.

| Recorded comparison | Passing evidence | Complete family status |
| --- | --- | --- |
| Reflections, filtering and blending | Previously recorded fixtures and race samples | Open, reconcile remaining branches and variants |
| Chase through a turn | 250 matched near/far poses | Open, including crest, roll and other supported view paths |
| Arcade race to circuit selection | Italy pause, resume and exit | Open, original comparison of remaining race, replay and championship transitions |
| Player shadow crossing competing geometry | Italy grid player-body overlap | Open, crest, wall, other cars, smoke and edge coverage |

## Player camera update, 2026-11-17

See [the camera audit](SCREAMER_RALLY_CAMERA_AUDIT.md) for eight additional
original helper correspondences, the F1/F2 integration, shared S2 in-car math,
own-shadow visibility correction and installed frontend checks. The ten
pose handlers form a bounded inventory; original trackside, mirror composition
and lifecycle remain open. Overall R3/R4 completion is still undetermined.

## Name re-entry and reflection composition, 2026-11-17

[Follow-up report](RALLY_NAME_AND_REFLECTION_RECHECK.md): the second name-entry
visit is fixed, and the requested two-Escape exit route preserves name entry.
A new original Seat menu capture exposes a shared native depth/composition
defect despite near-matching reflection UVs. The reflection family stays open;
the demonstrated same-object material overlap is now corrected with
owner-aware depth composition on both GPUs. See the follow-up for bounded results and limits.

### Software follow-up, 2026-11-17

The additional 65K defect was an opaque fast-path eligibility error for type-256
half-transparent glass. It is corrected independently of the GPU path; original
256-colour HUD label colours were also restored in the native Rally overlay.
See [targeted report](RALLY_SOFTWARE_REFLECTIONS_AND_HUD.md) for failing-before /
passing-after raster tests, software/GPU regression scope and installed evidence.
This does not close the full renderer-fidelity perimeter.
