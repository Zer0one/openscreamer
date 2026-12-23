# Rally R3: native race integration

> **Stato corrente, 2026-11-17:** R3/R4 riaperti per ripristino fedele delle routine originali. Percentuale complessiva **N/D**; le accettazioni sotto riportate sono evidenze storiche limitate ai rispettivi casi. R5 richiede ricertificazione dopo il ripristino. Roadmap e criteri attivi: [revisione della recomp](SCREAMER_RALLY_RECOMP_ROADMAP.md), [registro v2](SCREAMER_RALLY_RECOMP_REVIEW.json).

The native race met the historical fixed R3 criteria; those criteria were insufficient to close faithful original-game integration. R3 is reopened.
See [R3/R4 closure](SCREAMER_RALLY_CLOSURE.md). Direct `-game 3` with `OS_NOMENU=1` starts
a six-car, three-lap race with independent physical entrants, countdown,
continuous path tracking, lap/split clocks, positions and finish order. Seven
circuits and five selectable car models from the supplied Italian edition work.
The opponents use the original model roster, staggered grid and separate AI
parameters. Menu/championship flow is supplied by the R4 frontend.

## Simulation and frontend boundary

`rally_path.c/.h` validates and borrows immutable SPL bytes, samples the original
quadratic B-spline, tracks signed progress and advances look-ahead targets.
All race cars follow OPP, not DIR (the latter catalogues bends/arrows).
`rally_ai.c/.h` implements the original numeric steering/throttle/handbrake stage.
`rally_session.c/.h` owns up to six independent cars, route cursors, race rules,
traffic targets, contacts and deterministic particles. The caller owns every
instance and supplies world-query callbacks. There is no SDL, GPU, file I/O,
original executable or mutable global state in these services.

`rally_race.c/.h` keeps current and furthest lap/split counters separate.
Backward crossings cannot award the same boundary twice. Timed entrants update
personal bests and eligible shared records. Split timing uses the supplied player
lap clock; leader comparisons use race time. Finish order is stable. Finished
cars roll out for the place-dependent delay and then brake; their physical state continues to advance after finishing. Records are session-local at R3.

The standalone adapters (`rally_host.h`, `rally_effects.h`, `rally_audio.h`)
provide a fixed 25 Hz race with interpolated chase view, HUD, conditions,
shadows/reflections, smoke/dust, original contact sparks and
engine/skid/event-driven impact/crowd audio.
The countdown advances neutral engines and suspension; race/lap clocks wait for GO. The content-free regression checks neutral gears, engine activity and bounded grid settling. Rally driving
uses reciprocal-depth testing on Metal/OpenGL, with opaque depth writes and
translucent drawing afterward. This prevents road tiles repainting the car;
Screamer 2 retains its existing rendering mode. The camera is clamped above the
ground. Font placement resets its origin/clip across condition reloads.
No Libretro core or public save-state format is implemented.

## Original numerical evidence

The developer-only Italian fixed-up LE reference SHA-256 is
`87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67`.
Unicorn executes original instructions only in private verification tools;
production C uses named fields, never raw executable records or x86 code.

| Runner | Verified scope | Result |
| --- | --- | --- |
| `verify_rally_race.py` | Original lap/split rules, prescribed clocks | 4,000 lap + 4,000 split cases + 192 stateful transitions, compared fields bit-exact |
| `verify_rally_path.py` | Original spline sampling, all supplied paths/seven tracks | 7,220 x/z/height samples bit-exact |
| `verify_rally_tracking.py` | Stateful nearest-path tracking | 3,456 cases; point/lateral exact, maximum progress error 0.000015258789, share error 0.0000076293945 |
| `verify_rally_path_advance.py` | Original look-ahead advancement | 2,436 cases, node/half/share/point exact |
| `verify_rally_ai.py` | Numeric AI stage, prescribed target and no traffic | 2,000 cases, compared steering/throttle/handbrake exact |

The R2 coupled driving oracle also passes its 1,200-step regression after the
surface metadata extension. These comparisons do not certify the complete
original race loop: clocks and AI targets are prescribed in the isolated tests.
See [R2 physics evidence](SCREAMER_RALLY_PHYSICS.md) for its world-query limits.

## Integrated acceptance checks

`tools/verify_rally_session.py --gpu --extended` runs physical autopilot races;
it does not teleport cars around the route. Its final matrix covers:

- Seven circuits, three laps: baseline, deterministic restart and recorded-input
  replay, requiring identical native state and same-backend capture (21 races).
- Every other selectable model on every circuit, one lap (28 races).
- Every circuit on both Metal and OpenGL, one lap (14 races).
- Night and fog on every circuit, both GPU backends, one lap (28 races).

Every entrant must finish (four in the historical diagnostic matrix; the
runner now defaults to six, with `--entrants 4` for those fixtures), with plausible race duration and over 1,000
physical frames. Backend state comparisons are exact. Cross-backend images allow
at most one RGB565 code per channel and 0.01% differing pixels, accommodating
isolated GPU rounding; restart/replay image hashes remain strictly equal.
Private results are under `build/verification/rally-r3-complete/`.

`verify_rally_effects.py` checks 12 in-race captures at three physical times.
Hiding smoke/dust or shadows must affect visible output without changing native
state. Metal/OpenGL use the same bounded image comparison. A dedicated CTest
checks a far road triangle cannot overwrite a nearer opaque triangle.
GPU and software-only builds have eleven and eight CTests respectively. ASAN/UBSAN,
S1/S2's 126-case regression, R2 driving captures, WAV metrics and native window
checks are recorded separately in the local consolidated verification report.

Recorded inputs and pointer-free session fingerprints are developer fixtures,
not user-facing replay files or a stable serialization contract. Assets,
executables, traces, WAV files and screenshots stay private under ignored
`build/` and are never bundled.

## Fidelity boundaries and deferred work

Original traffic, continuous contacts, shortened retry and
separation are integrated and numerically tested. The current audit distinguishes
common S2 algorithms from Rally changes. G2 is closed after fixing the live
mode/look-ahead/easing inputs, avoidance rounding and signed AI throttle:
11,432 actual calls from thirteen complete menu races match original controls,
traffic flags and physical steering, with prescribed path/road responses.

The chase camera, HUD and final mixer output remain native host adaptations.
Engine and ambient driver parameters are compared against the original mixer
in [the standalone audit](STANDALONE_INTEGRATION_AUDIT.md). Smoke
uses the original 16-puff-per-car emitter/phase/position services; wall and swept
contacts emit the original spark events. All seven supplied PTH/DTR catalogues
have positional `@folla` sound anchors (60 total) and empty obstacle sections;
there are no supplied moving-mesh catalogue rows to implement. The PTH loader
parses complete numeric MV_10..12 identifiers instead of reproducing the original
first-character indexing bug. Original activation tests cover 7,000 fixtures.

The native body-load service is shared by S2/Rally after direct original and
native-source comparisons. Full Voodoo raster/filter/dither precision and exact
whole-race pixel/sound equivalence are not certified. PCM captures prove an
active mixer, not subjective playback quality. Physical controllers remain R5.

Current integrated evidence: 91 six-car race/restart/input-replay/model/condition/
GPU cases, 12 effect/shadow captures, three 30-second PCM captures, 24 frontend
cases, eight launcher/restart cases and 126 S1/S2 renderer cases per backend.
Build identities are recorded in the private results; later changed groups must
be reverified as required by the checklist.

See [SCREAMER_RALLY_PROGRESS.md](SCREAMER_RALLY_PROGRESS.md) for the fixed groups,
acceptance criteria, evidence, percentage and exclusions, and
[SCREAMER_RALLY_REUSE.md](SCREAMER_RALLY_REUSE.md) for actual S2/Rally differences.
