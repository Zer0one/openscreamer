# Rally R3/R4: fixed scope and progress

> **F0.1:** nuovi conteggi e stato corrente nel [rapporto F0](SCREAMER_RALLY_F0.md). I conteggi precedenti sotto sono storici; F0 e la chiusura semantica restano aperti.

> **Stato corrente, 2026-11-17:** R3/R4 riaperti per ripristino fedele delle routine originali. Percentuale complessiva **N/D**; le accettazioni sotto riportate sono evidenze storiche limitate ai rispettivi casi. R5 richiede ricertificazione dopo il ripristino. Roadmap e criteri attivi: [revisione della recomp](SCREAMER_RALLY_RECOMP_ROADMAP.md), [registro v2](SCREAMER_RALLY_RECOMP_REVIEW.json).

Overall audit **open**. Overall completion percentage is undetermined. Historical checklist v1 retains 32/32 recorded gates.

The 32 historical gates do not establish coverage of all original single-player routines, indirect dispatch, variants and integration paths. Camera, HUD, page graph and ordering cases remain open. See [coverage reconciliation](SCREAMER_RALLY_COVERAGE.md).

Historical checklist only: eight equally weighted groups, four binary gates per group; checklist percentage = 100 * recorded closed gates / 32. Preserve these historical measurements. Overall function and behavior completion remains undetermined during the coverage review.

The group percentages below describe the historical checklist. Overall routine and behavioral coverage remains subject to the scope review.

## Scope

Standalone Rally R3/R4, original single-player behavior on the seven supplied tracks and three render profiles; caller-owned services, no Libretro core

Historical exclusions from this denominator: Screamer 4x4; Libretro core; multiplayer/network; DOS save/replay format interchange; full Voodoo pixel accuracy; R5 user installation and physical gamepad certification.

A = S2/Rally comparison and reuse decision; B = implementation; C = scoped original/numeric/contract verification; D = integrated acceptance. Each group has equal weight in the historical checklist.

| Group | Work | A | B | C | D | Historical checklist completion |
| --- | --- | --- | --- | --- | --- | --- |
| G1 | Ciclo gara, inizializzazione e primitive comuni | closed | closed | closed | closed | 100% |
| G2 | Avversari, traiettorie e handicap | closed | closed | closed | closed | 100% |
| G3 | Collisioni, separazione e danni | closed | closed | closed | closed | 100% |
| G4 | Presentazione di gara, effetti e audio | closed | closed | closed | closed | 100% |
| G5 | Menu 3D, nome, garage e assetti | closed | closed | closed | closed | 100% |
| G6 | Modalità, campionato, sblocchi e ghost | closed | closed | closed | closed | 100% |
| G7 | Profili, record e replay persistenti | closed | closed | closed | closed | 100% |
| G8 | Regressioni, launcher e confine host | closed | closed | closed | closed | 100% |

## Acceptance details

### G1: Ciclo gara, inizializzazione e primitive comuni

- [x] **A** — Classify the owning S2/Rally frame, constructor and geometry/clock primitives and record the reuse decision.
  Evidence: `docs/assessment/rally_routine_manifest.json`, `build/assessment/rally-re/g1-s2-roster.log`, `build/assessment/rally-re/systematic-s2-init-effects.log`, `docs/assessment/SCREAMER_RALLY_REUSE.md`.
- [x] **B** — Apply the mapped common services/adapters and Rally deltas in the real multi-car frame, including countdown and one contact retry.
  Evidence: `port/src/rally_host.h`, `port/src/rally_frame.c`, `build/verification/rally-grid/results.json`, `build/verification/rally-initializer/results.json`, `build/verification/rally-coupled-frame/results.json`, `build/verification/rally-g4-pose-races/results.json`.
- [x] **C** — Constructor, physical primitives and coupled-frame original-instruction comparisons pass with explicit bounds.
  Evidence: `build/verification/rally-initializer/results.json`, `build/verification/rally-coupled-frame/results.json`, `build/verification/rally-s2-body-audit/results.json`, `build/verification/rally-lean/results.json`.
- [x] **D** — Seven-track complete races, deterministic restart and input replay exercise the integrated frame.
  Evidence: `build/verification/rally-systematic-full/results.json`, `build/verification/rally-g2-final-full/results.json`.

### G2: Avversari, traiettorie e handicap

- [x] **A** — Classify S2/Rally path, traffic, rank and DISTANCER differences, including live input fields.
  Evidence: `docs/assessment/rally_routine_manifest.json`, `docs/assessment/SCREAMER_RALLY_REUSE.md`, `build/assessment/rally-re/systematic-s2-roles.log`, `build/verification/rally-s2-path-audit/results.json`.
- [x] **B** — Integrate all mapped opponent policies using original content fields and correct per-car ordering.
  Evidence: `port/src/rally_ai.c`, `port/src/rally_session.c`, `port/src/rally_car.c`, `build/verification/rally-g2-signed-engine/results.json`.
- [x] **C** — Original path, traffic and rank/distance differential fixtures pass.
  Evidence: `tools/verify_rally_path.py`, `tools/verify_rally_traffic.py`, `tools/verify_rally_competition.py`, `tools/verify_rally_live_competition.py`, `build/verification/rally-g2-precision-traffic/results.json`, `build/verification/rally-g2-world-traffic/results.json`.
- [x] **D** — Trace actual AI inputs on complete races and verify mode/difficulty variants against original policies.
  Evidence: `build/verification/rally-g2-signed-live/captures.json`, `build/verification/rally-g2-signed-live-ai/results.json`, `build/verification/rally-g2-signed-frontend/results.json`.

### G3: Collisioni, separazione e danni

- [x] **A** — Classify common contact geometry and Rally response/dispatch deltas against S2.
  Evidence: `docs/assessment/rally_routine_manifest.json`, `build/assessment/rally-re/systematic-s2-roles.log`, `build/verification/rally-g3-gate-cross/results.json`.
- [x] **B** — Use the verified swept response, damage, single retry, separation and every supplied-content contact trigger.
  Evidence: `port/src/rally_frame.c`, `port/src/rally_collision.c`, `port/src/rally_session.c`.
- [x] **C** — Gate, sweep, separation and wall-side-effect original-instruction comparisons pass.
  Evidence: `tools/verify_rally_collision_gate.py`, `tools/verify_rally_collision_sweep.py`, `tools/verify_rally_collision_separate.py`, `build/verification/rally-systematic-wall-effects/results.json`.
- [x] **D** — Coupled multi-car contacts occur in full race/restart/replay runs without invalid state.
  Evidence: `build/verification/rally-coupled-frame/results.json`, `build/verification/rally-systematic-full/results.json`, `build/verification/rally-g2-final-full/results.json`.

### G4: Presentazione di gara, effetti e audio

- [x] **A** — Classify pose, smoke, sparks, supplied animation catalogue and audio activation against S2.
  Evidence: `docs/assessment/SCREAMER_RALLY_REUSE.md`, `build/assessment/rally-re/systematic-s2-init-effects.log`, `docs/assessment/rally_routine_manifest.json`.
- [x] **B** — Integrate original effect lifecycles and presentation ordering, positional ambience and impact events; document host rendering/mixing adaptations.
  Evidence: `port/src/rally_drive.c`, `port/src/rally_effects.h`, `port/src/rally_audio.h`, `port/tests/rally_drive.c`, `build/verification/rally-g4-presentation/results.json`.
- [x] **C** — Original lean/smoke/spark/ambient/state/fog comparisons and asset inventory pass.
  Evidence: `build/verification/rally-lean/results.json`, `build/verification/rally-smoke/results.json`, `build/verification/rally-ambient/results.json`, `tools/verify_rally_particles.py`, `tools/verify_rally_glide.py`.
- [x] **D** — Visible effects/shadows on both GPU backends and non-silent bounded PCM from the actual mixer.
  Evidence: `build/verification/rally-systematic-effects/results.json`, `build/verification/rally-systematic-audio/results.json`, `build/verification/rally-g2-final-effects/results.json`, `build/verification/rally-g2-final-audio/results.json`, `build/verification/rally-g4-presentation/results.json`, `build/verification/rally-g4-pose-audio/results.json`.

### G5: Menu 3D, nome, garage e assetti

- [x] **A** — Classify original page graph, layouts, navigation and animation against the owning S2 pages.
  Evidence: `docs/assessment/SCREAMER_RALLY_REUSE.md`, `build/assessment/rally-re/systematic-s2-roles.log`, `build/verification/rally-g5-camera/results.json`.
- [x] **B** — Integrate original single-player page choices, scene placement, slots, component editor and transition/report behavior.
  Evidence: `port/src/rally_menu_scene_host.h`, `port/src/rally_menu.h`, `build/verification/rally-accepted-bundle-frontend/results.json`.
- [x] **C** — Original camera, garage, component navigation, token motion and keyboard release comparisons pass.
  Evidence: `build/verification/rally-garage/results.json`, `build/verification/rally-setup-editor/results.json`, `build/verification/rally-menu-tokens/results.json`, `tools/verify_rally_menu_motion.py`.
- [x] **D** — Observe readable native name/garage/editor/results scenes and transitions, including fullscreen; automated flows pass.
  Evidence: `build/verification/rally-accepted-bundle-frontend/results.json`, `build/verification/rally-g8-native-final/observations.md`, `build/assessment/rally-re/g8-ui.log`, `build/assessment/rally-re/g8-award-ui.log`.

### G6: Modalità, campionato, sblocchi e ghost

- [x] **A** — Classify original scoring/unlock/weather/Time Attack policies and identify native format adaptations.
  Evidence: `build/assessment/rally-re/g1-s2-roster.log`, `build/assessment/rally-re/r4-champ.log`, `build/assessment/rally-re/r4-report.log`, `docs/assessment/SCREAMER_RALLY_REUSE.md`.
- [x] **B** — Integrate Arcade, championship resume/progression, Time Attack isolated-input ghost and free driving.
  Evidence: `port/src/rally_frontend.c`, `port/src/rally_attack_host.h`.
- [x] **C** — Check original league/order/points/grid and ghost control/clock isolation contracts.
  Evidence: `tools/verify_rally_ghost_clock.py`, `build/verification/rally-g6-ghost-clock/results.json`, `build/verification/rally-grid/results.json`, `build/verification/rally-g2-signed-frontend/results.json`.
- [x] **D** — Complete/reload all four rounds of league one; test replacement cancellation, ghost reload and replay without duplicate awards.
  Evidence: `build/verification/rally-systematic-frontend/results.json`, `build/verification/rally-g2-signed-frontend/results.json`.

### G7: Profili, record e replay persistenti

- [x] **A** — Explicitly distinguish native persistence from original DOS structures; define migration and compatibility rules.
  Evidence: `port/src/rally_frontend.c`, `port/src/rally_frontend.h`.
- [x] **B** — Atomic versioned profile/record/setup/replay/ghost files, with other-game namespace isolation.
  Evidence: `port/src/rally_frontend_host.h`, `port/src/rally_attack_host.h`, `build/verification/rally-g2-live/captures.json`, `build/assessment/rally-re/group-g2-g7-frontend.log`.
- [x] **C** — Codec, bounds, legacy migration and corruption-preservation checks pass.
  Evidence: `port/tests/rally_frontend.c`, `tools/verify_rally_frontend.py`.
- [x] **D** — Cross-process reload, replay verification, per-car custom setups and record/progression isolation pass.
  Evidence: `build/verification/rally-systematic-frontend/results.json`, `build/verification/rally-g2-signed-frontend/results.json`.

### G8: Regressioni, launcher e confine host

- [x] **A** — Define original-content and host/simulation boundaries, preserving future Libretro preparation.
  Evidence: `docs/MACOS_ARM64.md`, `port/src/rally_drive.h`, `port/src/rally_session.h`.
- [x] **B** — Expose indexed/65K/3Dfx Rally variants and last Backend row through restart; no core or unrelated project changes.
  Evidence: `port/src/launcher_profile.h`, `tools/verify_rally_launcher.py`.
- [x] **C** — C/GPU tests, all Rally race/effect/launcher fixtures and 126 S1/S2 renderer cases per backend pass on recorded builds.
  Evidence: `build/assessment/rally-re/systematic-final-ctest.log`, `build/verification/rally-systematic-full/results.json`, `build/verification/rally-systematic-launcher/results.json`, `build/verification/rally-systematic-s1s2-metal/results.json`, `build/verification/rally-systematic-s1s2-opengl/results.json`, `build/assessment/rally-re/group-g2-signed-ctest.log`, `build/verification/rally-g2-final-full/results.json`, `build/verification/rally-g2-final-launcher/results.json`, `build/verification/rally-final-closure-races/results.json`, `build/verification/rally-g4-pose-effects/results.json`, `build/verification/rally-g4-pose-audio/results.json`, `build/verification/rally-final-s1s2-metal/results.json`, `build/verification/rally-final-s1s2-opengl/results.json`, `build/verification/rally-closure-glide/results.json`.
- [x] **D** — Rebuild the final macOS bundle, observe the corrected UI and record final build identities and limitations.
  Evidence: `build/verification/rally-g8-native-final/observations.md`, `build/verification/rally-accepted-bundle-frontend/results.json`, `build/verification/rally-accepted-launcher/results.json`, `build/assessment/rally-re/g8-ctest.log`.

## Activity history

| Activity | Closed / total | Historical checklist | Evidence/qualification |
| --- | --- | --- | --- |
| Baseline after integration tests and start of explicit S2/Rally reuse audit | 18/32 | 56.25% | Existing tests do not close unresolved classification, live-input, page choreography or final-bundle gates. This is acceptance accounting, not a fraction of lines or estimated effort. |
| G1/G2 original-binary audit: shared lean, geometry/motion precision, Rally roll limiter and spline reuse classified; live AI input defects identified | 18/32 | 56.25% | No extra gate credited: remaining classification and live-input integration still open. |
| G2 comparison/reuse gate A closed: shared path/traffic structure, Rally handicap/tuning policies and missing live mode/easing inputs documented | 19/32 | 59.38% | G2 implementation and integrated original-policy tracing remain open. Structural/static review is distinguished from numerical fixture evidence. |
| G7 B reopened: extended G2 menu campaign found an unused WLB file incorrectly required by replay content identity on Sweden/Stadium | 18/32 | 56.25% | Fix and seven-track menu race/replay acceptance required before reclosing. Existing bounded codec/restart checks remain recorded. |
| G7 B reclosed: content identity follows files actually consumed, all seven menu tracks and 13 complete race/replay pairs pass, plus 19 frontend cases | 19/32 | 59.38% | The original-policy AI oracle remains a separate open G2 gate; successful native replay does not prove original AI equivalence. |
| G2 live-integration correction: original avoidance precision and signed internal throttle restored; 6000 local and 6000 full-world traffic fixtures pass | 19/32 | 59.38% | B/D stay open until new complete-race captures, policy/wheel comparison and affected integration regressions pass. Engine comparison now includes negative AI throttle. |
| G2 B/D closed: live mode/lookahead/easing/hint, avoidance rounding and signed AI throttle integrated; 11432 actual calls from 13 complete menu races and their replays match original policy and physical steering | 21/32 | 65.63% | All seven tracks, five selected models, three difficulty levels, Arcade/Championship/Time Attack; 12000 local/world-coordinate traffic fixtures and signed-throttle engine fixtures pass. Path/road responses are prescribed in the policy oracle, not a whole original-race comparison. |
| G4 regression after G2 corrections: twelve effect/shadow/backend fixtures and three thirty-second actual mixer captures pass | 21/32 | 65.63% | G4 remains 50%: numerical/integrated checks do not close the owning S2 classification or unresolved presentation ordering. |
| G8 and dependent-group regression: 91 six-car races, 19 frontend flows, eight launcher/restart runs and eleven native/GPU tests pass on corrected build | 21/32 | 65.63% | G1/G3/G6/G7 existing race/contact/mode/persistence acceptance reconfirmed. G8 remains 75%; final bundle and UI gate stays open. S1/S2 shared-service regression evidence remains from the unchanged shared-service build. |
| G3 comparison completed for wall wrapper, swept contact and overlap response | 22/32 | 68.75% | Both executables agreed on 4078 hits and 7922 misses. Frame retry and damage dispatch were compared statically. |
| G1 A/B accepted after reviewing S2 roster/constructor/AI setup against live Rally wiring and seven-track race matrix | 24/32 | 75.00% | Grid/roster/settling and coupled frame tested separately against original Rally. All 91 standalone race cases passed. |
| G6 original progression and ghost clock/control contracts reviewed | 26/32 | 81.25% | Original record/playback verified for 96 fixed and variable time pairs, six control words, isolation of the other driver and the end marker. The standalone profile uses the documented fixed 40 ms convention. |
| G4 presentation and effect classifications accepted, wheel phase, shown steering, material flags and road-kind reflection selection integrated | 28/32 | 87.50% | Native driven/free axle order test, twelve GPU effect captures and three mixer captures. Camera projection and ambient gain/pan are host adaptations. |
| G5 owning menu pages and shared camera math classified | 29/32 | 90.63% | Both original binaries agreed on all 4000 integer rotations and 4000 integer interpolations. Native page routes and presentation have separate acceptance gates. |
| G5 single-player page routes, garage return, settings/high scores, league win/loss and cup transitions integrated | 30/32 | 93.75% | Native profile v4 and replay v6 carry race settings with v3/v5 compatibility. |
| G5 accepted in the macOS window and 24 bundle frontend cases | 31/32 | 96.88% | Observed keyboard, fullscreen, garage/editor, standings, settings/high scores, cup and return to the unlocked league picker. Both final award branches tested with seeded point reserves. |
| G8 signed arm64 bundle verified; all eight fixed R3/R4 groups accepted | 32/32 | 100.00% | The gameplay matrix and shared S1/S2 regressions identify their tested builds. Native window acceptance and the frontend suite cover the final packaged executable. Physical controllers and installation belong to R5. |
| G4 camera inventory and static-vehicle culling audit, 2026-11-17 | 32/32 | 100.00% | Historical gate count unchanged; not overall completion. Camera output roles mapped 50/50 across five profiles, native calculations 5/10, integrated player views 4/10. F1/F2 added, own-shadow hiding and zero static-car radius corrected; scoped original, renderer and installed checks in SCREAMER_RALLY_CAMERA_AUDIT.md. |

Update the owning group after each activity, preserving the denominator and recording which evidence changed. Gate changes require evidence, not an estimate of remaining effort.
