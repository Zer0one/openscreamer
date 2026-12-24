# Screamer Rally and Screamer 4x4: integration assessment and roadmap

Screamer 4x4 was archived on 24 December 2026: what this page says about it is history, and the files it names are in the tag `archive/screamer4x4`.

> The active roadmap is [ROADMAP.md](../../ROADMAP.md). This assessment stays as a reference.

Verified locally on 2026-11-15, for the standalone macOS ARM64 fork. This is an
integration roadmap, not a claim that either additional game runs in OpenScreamer.
The initial assessment implemented no new game. The follow-ups below record R0–R4 implementation; no Libretro core has been added; the current R4 record includes the Rally launcher entry.

## Decision

Prioritize Rally as an extension of the reconstructed Milestone engine. The
current loaders already accept its containers and geometry. Keep a distinct game
profile and verify the simulation before reusing Screamer 2 driving routines.
Milestone itself describes Rally as an improvement of Screamer 2 using the same
engine ([developer page](https://milestone.it/games/screamer-rally/)).

Treat 4x4 as a separate engine project with possible reuse of platform and GPU
services. The supplied Windows executables, archive format and asset types are
different. A common series name or a Glide/OpenGL renderer does not make its
terrain, vehicle physics or gameplay compatible with OpenScreamer.

## Evidence collected

The supplied Rally covermount ZIP was read as an ISO9660 data track inside its
raw CD image, without executing its installers. Files used for assessment were
extracted only under ignored `build/assessment/series/`. The bundled `S2/` patch
and the unrelated `VIVA/` game are not Rally engine evidence.

| Check | Observed result | What it establishes |
| --- | --- | --- |
| Rally containers | 69 DATA/GFX/CONFIG DAT containers, 746 entries; every entry decodes to its declared length with existing XOR-directory/LZW tools | Container reader reuse is verified |
| Rally geometry | 182 `.3DX` + 30 `.UNR` files accepted by the unmodified C `mesh.c`/`unr.c` loaders; 41,452 model instances, 1,376,266 vertices and 973,114 faces, zero failures | Geometry parsing is verified, not every face's rendered semantics |
| Geometry capacity | Largest loaded model: 1,251 vertices / 1,449 faces | These samples fit the existing 3,072 / 2,048 limits |
| Material libraries | 84 MLB files; observed nonzero routines 16, 64, 128, 160, 208, 256 and 288; HIC/palette set-2 files present | Known material dialects are a strong reuse candidate; full rendered verification remains |
| Data schema | `CAR_PARAMS`: 440 typed tokens in both S2 and Rally, with different values; `CRUSCOTTI`: 176 identical tokens; `DAMAGES`: 3 identical tokens | Several table shapes persist; changed vehicle parameters and executable code still require analysis |
| Asset families | All Rally suffixes also occur in supplied S2, except `.SR`; seven `MAP1..7` DATA families are present | Most asset families overlap; `.SR` semantics and the complete original menu/unlock catalogue remain open |
| Rally executables | 16 distinct DOS/4GW LE programs across START0/START1, including indexed/65K/3Dfx/other accelerator builds | Select and checksum a single reference build; do not assume addresses or layouts match S2 |
| 4x4 executables | GOG D3D, OpenGL and Glide programs are x86 PE32 Windows executables | A DOS/4GW/S2 program path cannot run them |
| 4x4 archives | `Game.cod`: 4,100 entries; `Patch12.cod`: 3 entries, all offsets/sizes inside archive bounds | Its archive index is independently readable; its engine assets are not yet parsed |
| 4x4 formats | COD signature `->Unique Pc HUNGARY<-`; 28-byte header, 128-byte names + offset/size in 136-byte records; terrain `.height/.vert/.cell`, objects `.vrt/.fce`, `.tex`, `.snd`, `.cfg` and other families | Requires different content/scene loaders, rather than aliases for DAT/UNR/3DX |
| 4x4 host services | PE imports include Win32, DirectInput, DirectSound, WinMM, Winsock and XAudio; renderer-specific imports include Glide2, DDRAW or OpenGL/GLU/WGL | Graphics translation is only one part of a native port |

Rally's official developer page mentions eight tracks, while this supplied edition
has seven numbered MAP families. Reconcile the original selection/unlock logic
before promising a specific playable track count; directory counting is not a
complete game catalogue. The CD contains extra software and an S2 patch, so do
not count all CD executables as Rally builds.

The 4x4 Glide executable imports 42 Glide/utility functions. Notably it uses
`grAlphaCombine`, alpha tests, colour/depth masks, point/line/polygon drawing,
LFB regions, `guFogGenerateExp2` and fog tables. The present scene-to-GPU adapter
is not a drop-in implementation of this binary ABI. Its OpenGL executable uses
fixed-function matrix, vertex-array, alpha/fog and GLU calls, plus WGL. Our core
GLSL backend does not provide a Win32/WGL or fixed-function compatibility layer.
The original GOG readme also identifies separate renderer launch options and
DirectX requirements; the [GOG product page](https://www.gog.com/en/game/screamer_4x4)
is a distribution reference, not proof of native macOS compatibility.

No 4x4 executable or Rally race was run for this assessment. There is no evidence
here of working additional-game physics, sound, controller behavior or saves.

## Rally implementation sequence

| Stage | Work | Acceptance gate |
| --- | --- | --- |
| R0: content contract | Add a distinct Rally game identity, explicit path/profile rules and manifest validation; choose one LE build as the private reference; inventory `.SR`, track/menu assets and unlocks | All supplied assets validated without renaming S2 folders or accepting missing files silently |
| R1: static scene | Reuse DAT/LZW, mesh/UNR, material and SDL/GPU services; adapt Rally MAP/H/L, car and menu content patterns; add a viewer without S2 physics | Every supplied map and car loads with bounded memory; camera/background/material fixtures pass on software, Metal and OpenGL |
| R2: player driving | Compare Rally's car setup, integration, road kinds, grip, transmission, damage and collision routines with S2; hand-write only established deltas | Deterministic traces for acceleration, braking, steering, four-wheel contact and collisions match a chosen reference within explicitly measured tolerances |
| R3: full race | Adapt opponent paths/behavior, lap/timing rules, race camera, particles, reflections, weather, moving objects and audio events | A complete race on every catalogued circuit; targeted effects/sound checks; replay and deterministic restart verification |
| R4: frontend/gameplay | Port Rally menu/setup/championship/unlocks, records, replays, CD audio and separate save namespace; add launcher entry only after a playable baseline | Menu → race → results → menu, championship progression and save/reload tested without S1/S2 regressions |
| R5: packaging | Original-content discovery/import documentation, application packaging and input/fullscreen checks | Standalone user installation and controller validation; no game files or converted reference code distributed |

R0/R1 and R2 player free driving have passed their gates (see the current
completion record below). R3 is now functionally integrated; original full-race
fidelity remains unqualified. A compatible `CAR_PARAMS` record size does not prove that
the integration equations, collision response or race rules are identical.
Do not implement a generic engine rewrite before identifying those deltas.

## 4x4: staged feasibility before implementation

The 4x4 roadmap and phase log (`docs/assessment/SCREAMER_4X4_ROADMAP.md` in the tag) tracks the original F0–F4 plan against measured acceptance criteria. The technical assessment (`docs/assessment/SCREAMER_4X4_REA.md` in the tag) records the underlying REA, POD, macOS and Windows evidence. The following list preserves the initial feasibility plan.

1. **F0 — executable and subsystem map.** Pin GOG version/language, identify
   archive precedence (Patch12 over Game and language/texture packs), map entry
   points and host-service dependencies. The COD index and PE-import work above
   are complete for the sampled English executable set; geometry, compression
   semantics and runtime behavior are not.
2. **F1 — independent asset viewer.** Decode one terrain height/cell/vertex set,
   one vehicle model and its texture/material configuration. Verify dimensions,
   coordinate systems and limits against original data and reference formulas.
   This is the first meaningful gate for deciding whether to invest in a port.
3. **F2 — choose an execution strategy.** A hand-written engine reconstruction
   offers the cleanest eventual platform/Libretro boundary but requires new
   terrain, suspension, drivetrain, contact, checkpoint and event systems.
   Static recompilation with a Windows HLE service could retain more original
   behavior, but adds PE relocation, Win32, DirectInput, audio/network and old
   graphics ABI work. Choose after F0/F1; neither route is already available from
   the current GPU adapter. A Wine/wrapper launch is a separate compatibility
   route and does not implement a native OpenScreamer engine.
4. **F3 — one drivable scene.** Require stable vehicle/terrain contact and one
   event before expanding terrain, weather, opponents, menus or multiplayer.
   Stop expansion if the first scene still depends on unresolved host services.
5. **F4 — integration decision.** Prefer a sibling standalone engine with shared
   platform services over embedding Windows-specific assumptions into the S1/S2
   simulation. A series launcher may later dispatch it explicitly. Share opaque
   render/audio/input interfaces only where their contracts actually match.

This is substantially larger and less certain than Rally. No fixed completion
date or percentage is justified by static archive and import checks alone.

## REA as an analysis aid (follow-up)

[REA](https://github.com/morluto/rea#how-rea-works) connects an agent to native
analysis providers such as Ghidra/Hopper/IDA. Its documented output is pseudocode,
assembly, references, calls and evidence, not an automatically runnable ARM64
recompilation or a Windows compatibility layer. It is a useful candidate for
mapping 4x4's terrain loading, vehicle routines and host-service boundaries in
F0/F1, and for comparing Rally's routines with S2 in R2. It does not eliminate the
separate engine/Win32 work identified above. No MCP setup or installation was
performed merely to answer this tooling question; no 4x4 implementation is being
started while Rally is prioritized.

## Shared architecture and later Libretro work

Preserve explicit content identity, per-game saves and renderer selection.
Native GPU contexts are created with an explicit backend, dimensions and resource
lifetime; no SDL/CGL/Metal types belong in simulation interfaces. An eventual
Libretro hardware frontend must supply its context lifecycle rather than call
standalone window creation. Keep software framebuffer output available.

The remaining core requirements are unchanged: explicit init/step/transition/
shutdown, externally driven time, neutral input, pulled PCM, worker shutdown,
persistent resource cleanup and removal of process-wide exit/reset assumptions.
Implement no `retro_*` entry points in these standalone milestones. See
[macOS boundaries](../MACOS_ARM64.md) and [GPU backend details](../SCREAMER2_RENDERERS.md).

For Voodoo fidelity, use original Glide headers/source and existing implementations
as the first reference, with numeric tests for table fog, RGB565/dithering and
TMU sampling precision. Use original-game/DOSBox-X captures to resolve actual
state ordering and final visual ambiguities; repeated emulator playthroughs are
not a prerequisite for implementing well-specified API behavior. The
[original Glide source mirror](https://github.com/sezero/glide) is an available
primary reference. Respect source licences when reusing code.

## Private evidence and reproducibility

Evidence is in `build/assessment/series/`: `rally-cd-files.json`,
`rally-containers.json`, `rally-mesh-results.json`, `rally-executables.json`,
`rally-materials-and-sections.json`, `4x4-gog-list.txt` and `4x4-formats.json`.
The mesh probe compiles the current `mesh.c`/`unr.c` with `OS_PORT_IMPL` solely to
use ordinary file/memory access, then loads every extracted 3DX and every object
in every UNR. Counts include repeated model instances in separate asset variants,
not unique deduplicated meshes. The assessment is specific to the supplied Rally
Italian covermount and the English GOG 4x4 installer; other editions were located
but not exhaustively compared. Extracted assets, executable bytes and reference
images are private and excluded from publication.


## Historical Rally R0/R1 implementation follow-up

The standalone now recognizes Rally as content identity 3 (`-game 3`), independently
of the four launcher variant values. A supplied packed or extracted Rally folder
is recognized by MAP11/GRAF2, not by its directory's spelling. The runtime checks
68 DATA/GFX containers and 732 entries used by this profile; the earlier 69/746
assessment additionally covered the 14 CONFIG/SETUP entries. All seven `NEW.SR`
assets are empty placeholders in this edition. They are not a missing road loader.

`content_profile.h` names Rally's MAP<track><colour>/MAP<track><L|H> scene files,
car libraries and environment maps explicitly. `scene_load_named` shares the
existing parsers and preserves the previous numeric scene wrapper. No files or
folders are renamed to imitate S2. Configuration writes use
`openscreamer.rally.*`; no S1/S2 simulation, menu, audio or record code is called
by the viewer. Backend and framebuffer interfaces remain opaque C.

The content viewer renders all seven supplied maps with a static car. It supports
indexed and RGB565 software rendering, Metal and OpenGL, both video sizes and
L/H track geometry. Page Up/Down selects a map, C selects one of the five car
models, arrows move the inspection point, A/D orbits, W/S changes eye height,
Space starts/stops the camera tour, F11 toggles fullscreen and Escape exits.
This is inspection movement, not Rally vehicle simulation. Weather, shadow/particle
emission, race UI, opponent behavior and gameplay audio await later milestones.

The 140-case integration suite `tools/verify_rally.py` passed: 112 map/detail/
resolution/renderer combinations, 16 additional car cases and 12 additional
viewpoints. Native Metal/OpenGL images match for these fixtures on Apple M4.
All five CTests and the existing 126-case S1/S2 matrix pass; software images and
simulation traces remain equal to the pre-Rally reference. A real window test
confirmed map/car transitions and fullscreen with OpenGL. Private evidence is
in `build/verification/rally-content/`, `rally-ui.log` and `renderers-rally-profile/`.

Capacity was measured independently from all 14 MMPs: 948..2,974 placements
and at most 21 records per cell, inside existing 4,096 / 64 limits. Thus the
current viewer is not silently discarding placements at those caps.

At the R0/R1 checkpoint, R2 started as static code analysis. The selected private reference is
`START0/STARTL.EXE`, SHA-256
`a8822060bfa54141952d051afd0efc05a0f1ae97dc23e78dea6cce9192f9e9de`.
Ghidra 12.2 and Temurin 25 ARM64 were prepared below `../ghidra`,
with the native decompiler built for macOS ARM64 from included source. The Watcom
extension now accepts an explicit macOS settings directory. LE fixups are applied
before analysis. Decoded function candidates, relocated operands and call edges
are being compared with the supplied S2 reference; a fingerprint match alone is
not evidence that driving semantics are equal. No reuse of S2 physics for Rally
has been enabled.


### R2 static findings recorded

Decoded instructions in Rally race setup `0x261ac` establish a car array at
`0x11906c` with stride `0xcc8` (`IMUL` at `0x26760`, `0x267b9`, `0x2687f`).
S2's current bridge uses `0x119300` with stride `0xcc0`. Rally's `CAR_PARAMS`
loads to `0x11dd1c`, while S2's bridge uses `0x11c600`; both request `0x58` bytes
per row. This proves that direct reuse of the raw record bridge is invalid,
without establishing which driving equations differ. The Rally table loader is
`0x25ddc`, track loader `0x26c1c` and race setup `0x261ac`, found through decoded
references to the actual table strings, then verified in assembly.

A candidate pass over the discovered functions exports 847 S2 and 846 Rally
functions. Masking known LE relocation sites/direct branch displacements while
retaining branch topology yields 512 unique structural candidates, 49 ambiguous
entries and 286 S2 entries without a match. These are candidate relationships,
not an instruction-complete coverage count or semantic proof. In particular the
shared engine/library candidates do not validate the player-physics routines.
The output retains callees and relocated operand targets for the next manual
comparison; no runtime game code was generated from it.

R0/R1 also pass a sanitizer capture on the largest placement map (track 4,
2,974 objects) with car 5, RGB565/OpenGL and ASAN/UBSAN (leak detection disabled).
Negative checks cover wrong-game selection, invalid track, unsupported weather
and preserved S1/S2 configuration; autodetection without `-game` also passes.
At this earlier analysis checkpoint, R2 required record/field mapping and
driving reference checks. The viewer was not promoted to a playable entry on
the strength of static hashes.

The original Rally menu entry `0x2fcd4` calls race entry `0x23670`, which calls
setup `0x261ac` and frame routine `0x23868`. This call path is established from
the analyzed program; `0x260ec` is shutdown, not a physics step. Keep that
distinction when extending the per-frame mapping.

### Historical R2a checkpoint: typed vehicle services

The next implementation step is complete at the subsystem boundary:
`rally_car.c/.h` now supply Rally's player setup, engine/transmission, accelerator,
brakes and steering with caller-owned state and no SDL, rendering or S2 memory
bridge. CAR_PARAMS is decoded into typed, validated fields. No original executable
is required by the native service. It is linked into the standalone build and
covered by a content-free CTest.

The developer-only Unicorn runner executes the original Rally routines and their
math library. It checks all 440 data words, 5,600 setups, 6,400 engine cases,
600 brake cases, 9,600 steering cases and 5,000 engine-bench frames. The current
M4 result is zero bit differences in compared outputs. Road tracking is bypassed
for the steering test; speed/traction and easing coefficients are prescribed.
This establishes numerical stage behavior, not a playable vehicle integrator.

### R2 complete: native player free driving (2026-11-15)

R2b/R2c now connect four-wheel contacts, tyres, suspension, body motion,
wall collision response, damage, content-derived model dimensions and terrain,
original timing/easing and the standalone driving host. No S2 raw-record bridge
or original executable is used at runtime. State and world callbacks remain
frontend-neutral for a future Libretro host, without implementing a core.

The acceptance gate passes original-code primitive tests, four 300-step
controlled driving traces, seven actual-road replays and 50 native driving
captures across software/Metal/OpenGL. Continuous original-code comparison has
measured nonzero drift after collisions on track 7 (maximum 2 cm and 0.413 km/h
in 12 seconds); see [full evidence and bounds](SCREAMER_RALLY_PHYSICS.md).
Keyboard driving, reset, pause and fullscreen were checked interactively.
The local `Screamer Rally.command` opens free driving. Original route/lap
progression and race rules belong to R3, not this physical heading service;
opponents/effects/audio remain R3 and original menus/championship flow R4.
No full-race or physical-gamepad validation is claimed.

### Historical R3 checkpoint: native race-rule service

The lap/split/record/finish component now exists in `rally_race.c/.h`, with
8,000 isolated original-x86 comparisons and 192 stateful transitions passing
bit for bit. At this historical checkpoint it was linked but not yet called by
the host, awaiting path tracking and full-race integration. Those dependencies
are now integrated; see [current R3 evidence and limits](SCREAMER_RALLY_RACE.md).


## Current R3 completion record (2026-11-16)

The standalone now defaults to a native four-car race for interactive `-game 3`.
R3 integrates independent physical entrants, original spline tracking and
lap/split/finish rules, numeric AI control, native traffic/contact handling,
chase camera/HUD, day/night/fog, shadows/reflections, smoke/dust and gameplay
sounds. All seven supplied circuits and five selectable models are supported.
`Screamer Rally.command` launches the race; `OS_RALLY_FREE=1` retains R2.
The earlier free-driving/unwired statements above describe historical checkpoints.

The full acceptance matrix covers 91 physical-autopilot race/restart/replay/model/
backend/condition cases, supplemented by numerical original-code comparisons,
targeted effects/audio checks and S1/S2 regressions. See
[R3 integration, verification and fidelity limits](SCREAMER_RALLY_RACE.md).
Functional integration does not certify the complete original AI, continuous
collision timing, race-loop ordering or pixel/audio parity. Adaptations are
explicitly documented rather than described as original-code equivalents.

The supplied animation tables contain 12/9/10/11/12/3/3 sound-only `@folla`
entries, with empty OST obstacle paths. There is no moving bus/train geometry
in this edition to validate. Crowd ambience is currently a nonpositional bed.
R4 retains menus/championships/unlocks, persistence, user-facing replays, CD music
and the Rally launcher entry. No Libretro core or 4x4 engine is implemented.


## Current R4 completion record (2026-11-16)

The native standalone now provides menu → race → results → menu, Arcade,
Championship/Resume and Time Attack, team/car/track/conditions, transmission,
custom tuning, damage/music/name options, persistent best times and unlocks,
completed-race replay playback and streaming original CD music. SCREAMER RALLY
appears before the common launcher's final Backend row; the chosen backend is
preserved across game defaults. Original Rally league/order/points tables were
verified rather than copied from Screamer 2.

See [R4 frontend implementation and measured limits](SCREAMER_RALLY_FRONTEND.md).
The frontend is native and uses original artwork/fonts/localized strings; original
animated 3D menu rooms are not reconstructed. Saves/replays use distinct native
formats, preserving DOS files and the other games' namespaces. Four-entrant R3
race fidelity limits remain. R5 covers packaging/installation refinement and
physical-controller validation; no Libretro core or 4x4 engine is added.


## R3/R4 acceptance

The historical prototype reports above preceded the fixed scope. All eight groups now meet their four criteria. The [acceptance history](SCREAMER_RALLY_PROGRESS.md) links the scoped comparison, implementation and in-game evidence. The common launcher includes all three Rally variants. The [3Dfx report](SCREAMER_RALLY_3DFX.md) covers original conversion, material state and fog. R5 retains physical-controller and installation acceptance.

## R5 installation and launcher

The [R5 report](SCREAMER_RALLY_R5.md) records the installed ARM64 bundle, external-drive content, global Options menu and Finder race/fullscreen checks. SDL found zero connected controllers, so physical controller acceptance remains pending.
