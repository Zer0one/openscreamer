# S2/Rally: reuse, adapters and actual differences

This audit precedes further routine implementation. A separate Rally C function
is not evidence of a separate algorithm. Ghidra comparisons classify operations,
control flow, callees, constants, content and state layout separately. The
machine-readable decisions are in `rally_routine_manifest.json`; its
`classification_evidence_level` distinguishes static review from executed
original-instruction fixtures. Unresolved correspondences do not authorize a
new implementation.

The two fixed images are pinned in the manifest. S2's supplied Italian executable
is not the exact build documented by the native source: e.g. its frame scans
0xcc0-byte car records while Rally scans 0xcc8-byte records; source clock label
0x4af7d corresponds to the supplied S2 entry 0x4aed1. Directly calling an S2 raw
record routine on Rally state is not a safe reuse strategy. Extract a common
numeric service where verified; otherwise adapt access/state at the boundary
without describing that adapter as a new Rally algorithm.

## Decisions established by both original executables

| Service | S2 / Rally entries | Finding | Reuse decision |
| --- | --- | --- | --- |
| Body visual load transfer | 0x1c4fb / 0x1a394 | 5,000 identical-input original cases, zero compared-field differences; 10,000 cases also preserve the previous native S2 C routine exactly | Shared `vehicle_lean.h`, called by both game adapters |
| Corner geometry | 0x1d9fc / 0x1b094 | Same geometry; 1,000 cases have maximum coordinate difference 0.00048828125 from numeric evaluation order | Common algorithm with precision/store-order adapter; do not silently erase rounding boundaries |
| Displacement/motion | 0x1e529 / 0x1b6c0 | Same core equations; 1,000 cases have maximum selected-field difference 0.0000152587890625 | Common algorithm with precision adapter |
| Body orientation | 0x1c7f8 / 0x1a624 | Rally adds previous-roll limiting: a change over +/-0.4 is limited to +/-0.2. A counterexample differs by 1.2154 radians | Preserve common geometry and implement this explicit Rally delta |
| Spline point sampling | 0x1099a / 0x10880 | Same quadratic/height formulas; 7,220 supplied-data cases, maximum cross-binary coordinate difference 0.03125 | Reuse interpolation with original precision boundaries and caller-owned data views |

These fixtures establish the compared fields and inputs, not whole-engine or
full-race equality. Their private records are in `build/verification/rally-lean`,
`vehicle-lean`, `rally-s2-body-audit` and `rally-s2-path-audit`.

## Static flow decisions

- The ordinary race frames have the same nineteen corresponding call sites:
  clock/rank, stage-major tyres/world/body, swept contact, one shortened retry,
  pair separation, then presentation and controls. Reuse that order. Native
  state ownership and callbacks are adapters, not a new Rally race algorithm.
- Wall/contact wrapping, moving-point/gate geometry and half-node path tracking
  have common structure. Their numeric/layout/callback adaptations still need
  their scoped tests; different byte counts are not evidence of new algorithms.
- Setup retains common arithmetic but changes automatic tyre selection and AI
  spring/tuning policy. S2's track-dependent AI spring reductions are absent
  from the inspected Rally branch. Car/surface tables are data differences.
- Rally rank/SKILLS extends the shared base with DISTANCER. This is an actual
  behavior delta, already tested against Rally instructions.
- Traffic has a common look-ahead/steering/overtaking structure. The live
  adapter audit found and corrected the missing Arcade flag, wrong look-ahead
  scaling/easing row, avoidance rounding boundaries and internal AI throttle
  clamping. Actual calls from thirteen complete menu races (11,432 calls) now
  match original policy/traffic flags and physical wheel angle within unchanged
  tolerances. Look-ahead and easing match exactly; path/road answers are
  prescribed from separately tested services. The expanded traffic oracle also
  passes 6,000 local and 6,000 full-world-coordinate cases. A passing isolated
  traffic oracle had not proved the live inputs were correct.
- Time Attack's independent input-driven ghost is a common mechanism, with
  native fixed-step recording/storage adapters. It is not a newly invented
  Rally algorithm. Original DOS replay interchange is excluded.
- The Rally menu's room/camera/token services can be reused, while its actual
  page graph, 7-by-4 name keyboard, setup choices, six-entrant league tables
  and reports require Rally-specific flow/data. The page families and the two cross-binary camera primitives are detailed below.

## Audit boundary

The historical manifest classified 33 roles: eleven using numerical evidence from
both originals and 22 using static flow review. The manifest now contains 54
roles, including camera, ambience, page callbacks and ghost entries whose S2 alignment remains pending.
The current software exports contain 847 S2 and 862 Rally functions, with 512
unique normalized candidates. They remain discovery leads.

[SCREAMER_RALLY_COVERAGE.md](SCREAMER_RALLY_COVERAGE.md) records the complete-scope
reconciliation and current gaps. The 32/32 in
[SCREAMER_RALLY_PROGRESS.md](SCREAMER_RALLY_PROGRESS.md) is a historical checklist,
and does not establish overall R3/R4 completion. Each group requires its full
original behavior and integration criteria to be accounted for.

## Live AI precision and control contract

Rally `0x163c4` stores each predicted-to-target difference as a float while
retaining its wider value for the first denominator factor, then stores the
squared denominator as a float. Its expanded numerator retains the original
addition order. In `0x16434`, interpolation retains `1-share` wider than a float;
its X displacement subtracts the opponent position before rounding the summed
interpolation, while Z rounds the sum first. These boundaries matter on actual
track coordinates. The original `0x17f38` physical wheel calculation also uses
the policy's signed accelerator. Clamping negative AI values before that stage
changes steering and the following tyre/engine stages. The typed engine accepts
that internal state; public player input remains bounded independently.

The corrected original-policy live comparison has maximum errors 0.00000953675
in requested steering and 0.00000305474 in physical wheel angle; accelerator,
handbrake, easing and look-ahead match exactly. Its original image and trace
hashes are recorded in `build/verification/rally-g2-signed-live-ai/results.json`.
The original engine comparison includes negative AI throttle in 6,400 engine
cases; it is separate from the policy and world/path fixtures.

## G3 collision comparison

All 12,000 inputs to S2 0x2348b and Rally 0x1e9f4 produced the same hit/miss decision. Of these, 4,078 hit. The returned fractions matched exactly in 10,679 cases and the maximum difference was 0.000001848. The native Rally geometry stays within its existing tolerance.

Both frame dispatchers advance tyres, ground and body by stage, test the earliest swept contact, refresh the world and retry affected vehicles once, then separate overlapping pairs. The per-car stride changes from 0xcc0 to 0xcc8. Both swept response functions emit a spark and apply damage to both vehicles. Both select samples 15–17, passing 4 in S2 and 6 in Rally as the third sound-call argument. Reuse the dispatch order and geometry with Rally record, sound and arithmetic adapters. The overlap response and damage comparisons are static across games and separately tested against Rally machine code.

## G1 grid and constructor

S2 0x3399b fills four single-player Arcade slots by cycling models modulo four. Rally 0x2b0b1 fills six and applies its own league and fifth-car rules. Constructors S2 0x2f4cc and Rally 0x272a8 place the first physical actor at slot count minus one, use a 1000-unit lateral offset and 2000-unit stagger, and suppress the longitudinal stagger in Time Attack. Keep the shared placement geometry with Rally roster data. Setup 0x14e20/0x14388 covers the uncontrolled branch as well as player tuning. The native race consumes the actual roster, setup, OPP anchor and road heading before settling suspension. Original fixtures cover 360 rosters, 6000 grid slots, 2000 Time Attack starts, 1680 AI setups and the constructor's 2000 numeric settle cases.

## G6 progression and ghost

Both games use a mode dispatcher, league rows, race-indexed weather draws and an input-driven Time Attack opponent. S2 0x3399b sets four Arcade entrants. Its league rows specify 4/5/6/6 rounds. Rally reads 4/5/6/7 at 0x112dcc and assigns the six finishing positions 10/6/3/1/0/0 points. The unlock path in 0x38a44 reads the team's car prize and track/league increments from those rows and checks all four team flags for Stadium. The Rally weather branch indexes 0x112f48 by round before applying its remaining-weather quota. The host stores the selected team, points and weather seed in its own profile.

The original recorder 0x3dd28 writes simulation time, elapsed time and six control words to a separate Time Attack buffer. Playback 0x3dc60 restores both global time values and the designated ghost's controls, then clears that actor's controls and marks it finished at the end. The instruction test alternates fixed and variable time values and verifies the live driver's control record is preserved. Native replays use a fixed 40 ms step, advance a separate session per actor and validate the ghost's finish CRC. This contract comparison covers the native fixed-step subset.

## G4 vehicle presentation and ambient effects

Both games advance separate 8-slot smoke banks and two 30-slot spark banks. S2 0x2aeb9/0x2cc74 and Rally 0x23378/0x24c5c share capped emission, seeded scatter, gravity, elapsed-time lifetime and scene registration. S2's PTH/DTR sound rows and Rally's supplied 60 crowd sources use per-axis 52000-unit proximity and lap filtering. Rally's supplied catalogues have no moving mesh rows. The host computes voice gain and stereo pan.

S2 0x16878 and Rally 0x157c4 place wheel presentation before per-car engine/control refresh. Rally selects one drive share per axle and retains the unwrapped float phase of each wheel. Visual steering eases the prior control request. Brake lights and wheel blur latch the prior pedal and axle speeds. Rally 0x1575c selects the alternate environment picture and fast camera-relative reflection scroll on surface 11. S2 uses a table covering six surface kinds. The standalone shares the camera-space scroll projection and uses the Rally selector for the live cars and ghost.

## G5 menu ownership and reuse

| Page family | S2 native-source addresses (NOTES2, S2-5zq) | Rally fixed image | Decision |
| --- | --- | --- | --- |
| Dispatch / main room | 0x38540 / 0x38d8d | 0x2fcd4 / 0x30610 | Shared page dispatch and scene services. The supplied S2 dispatch is 0x384ec. Follow Rally's five choices and mode destinations. |
| Player name | 0x3ff37 | 0x34d60 | S2 rotates letter tyres. Rally uses 28 moving tokens with three replacement slots. Retain Rally construction, input and exit motion. |
| Track, car, transmission | 0x4189f / 0x40a67 / Arcade family | 0x36994 / 0x35b14 | Reuse BKK, mesh and sprite presentation with Rally's track order, unlock bounds and page composition. |
| Track preview, garage and editor | 0x3cbb8 / 0x3d234 / 0x3e161 | 0x34658 / 0x31ff4 / 0x333dc | Reuse room/model rendering and three MCM grids. Rally owns slot/action navigation, six components and transitions. |
| League, report, settings and scores | 0x431b3 / 0x43914 / 0x4254f | 0x382d8 / 0x33f4c / 0x38a44 / 0x37528 / 0x37944 | Preserve Rally's seven-track league table, six entrants, report and award branches. Native profile utilities use host persistence. |

S2 0x10388 and Rally 0x10280 rotate integer coordinates about Y. S2 stores the two trigonometric results to float where Rally retains the x87 intermediates. The integer outputs were identical for all 4000 tested rotations. S2 0x3380f and Rally 0x2add8 produced identical results for all 4000 position interpolations. Both sets use identical inputs in the two original executables. The page mappings above identify owning roles, without claiming identical binary layouts.

## 3Dfx profiles

The software exports and the two 3Dfx images have separate address spaces. The latter are pinned in the manifest and exercised by `tools/verify_rally_glide.py --s2-image`. For texture conversion (S2 0xce542, Rally 0xccae2), all 160 identical inputs produced the same dimensions, format and glow. The colour-key words differed in all cases and 106 pixel buffers matched in full. Keep the Rally conversion. For materials (0xcdde8, 0xcc388), the seven complete captured Glide sequences matched. For fog (0x56ca6, 0x5527a), all sixteen complete tables matched. These fixtures stop at the rasterizer boundary.


## Camera reconciliation, 2026-11-17

The supplied S2 software image uses dispatcher 0x12dff and far view 0x13f38;
Rally uses 0x12874 and 0x139e0. A new original-to-original comparison supplies
the same 100 consecutive recorded Italy far-camera inputs and executes both
original math libraries. All positions, pitch, roll and distance match exactly.
Ninety-nine complete records match; one heading differs by
0.000000014901161193847656 radians. The Rally outputs also match all 100
recorded reference outputs. This supports a shared far-view calculation with
precision boundaries for this input sequence.

View numbers do not establish equivalence. S2 view 6 (0x13cbd) places the camera
at the body with a height offset of 300. Rally view 6 (0x1373c) follows from 1040
units with aim height 240. This is an original behavioral difference, and its
relationship to the far-chase calculation is reflected in the manifest.

Reproduce with `tools/verify_series_camera.py`. The pinned images, input hash,
output fields and numeric bounds are in
`build/verification/scope-reconciliation/far-camera-cross-original.json`.
This evidence does not close camera dispatch, all input branches, the remaining
view kinds, replay/finish camera transitions or rendering integration.

## Player camera update, 2026-11-17

See [the camera audit](SCREAMER_RALLY_CAMERA_AUDIT.md) for eight additional
original helper correspondences, the F1/F2 integration, shared S2 in-car math,
own-shadow visibility correction and installed frontend checks. The ten
pose handlers form a bounded inventory; original trackside, mirror composition
and lifecycle remain open. Overall R3/R4 completion is still undetermined.
