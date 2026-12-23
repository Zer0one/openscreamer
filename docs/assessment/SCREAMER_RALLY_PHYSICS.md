# Rally R2: native player driving

R2 is complete for **single-player free driving** on the seven supplied tracks
and five car models. The standalone connects Rally's setup, powertrain, tyres,
four-wheel contacts, suspension, body integration, wall response and damage.
Physics runs at 25 Hz with interpolated presentation. This satisfies the R2
player-driving gate; it does not constitute a full Rally race implementation.
Opponent cars, lap/route progression, rules, effects and audio are integrated
by the subsequent [R3 race session](SCREAMER_RALLY_RACE.md). This document retains
the R2 numerical scope. Original menus/championships/persistence remain R4.

## Implementation boundary

`port/src/rally_car.c/.h` supplies typed numerical services;
`port/src/rally_drive.c/.h` owns their orchestration and content parsers. Every
simulation instance belongs to its caller. Ground and nearest-road/wall queries
are injected through `rally_world` callbacks. These modules have no SDL, GPU,
audio, S2 raw-record bridge or original executable dependency. Content bytes,
controls and time are host inputs. FMA contraction and fast math are disabled.
`rally_host.h` and `rally_viewer.h` provide the standalone SDL/scene adapter.
This keeps a future Libretro frontend possible without implementing a core.

The runtime parses CAR_PARAMS, TRACK_DATA, DAMAGES values and the model's
four wheel positions. It obtains dimensions, surface grip, roughness, gearing
and damage factors from content rather than embedding game tables. Parsing uses
a private numeric locale; malformed data and invalid numerical steps fail
transactionally. Numerical stages adapt existing hand-written S2 routines only
where original Rally instructions establish compatibility and deltas.

The frame order is tyres, walls/ground contacts, suspension/body integration,
collision velocity correction and damage, then engine, pedals and steering.
The original easing factory's 5,000 float coefficients match bit for bit.
The host uses row 25 for a 0.04-second step, advances the race clock before
physics and enables the engine when that clock exceeds three seconds.
Roughness uses all six original masks, including the level used by track 7.
Wall projection, damage-dependent spring stiffness, wheel rotation and skid
feedback are part of the native state. The road heading service supplies the
physical direction; original route checkpoints and lap progression are excluded.

## Reference and repeatable checks

The private reference is the supplied Italian CD's `START0/STARTL.EXE`, SHA-256
`a8822060bfa54141952d051afd0efc05a0f1ae97dc23e78dea6cce9192f9e9de`.
Its fixed-up LE image has SHA-256
`87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67`.
Decoded instructions and x87 stores establish field mapping and rounding.
Executables, extracted content, generated research output and captures stay
private under ignored `build/`; none is linked or shipped with the game.

Developer-only Python runners execute the original x86 in Unicorn at x87
precision control `0x127f`. `rally_reference_bridge.c` translates test records;
it is not a runtime component. The original car stride is `0xcc8`, distinct
from S2's `0xcc0`; no raw-record alias is used in production.

| Runner | Coverage | Current Apple M4 result |
| --- | --- | --- |
| `verify_rally_car.py` | 440 parameter words; 5,600 setups; 6,400 engine, 600 pedal, 9,600 steering cases; 5,000 engine-bench frames; 1,600 contact, 2,000 suspension and 2,000 damage cases | Compared numerical outputs match bit for bit |
| `verify_rally_tyre.py` | 8,000 tyre fixtures | Maximum position error 0.0001221 units; slip error zero; 174 position non-bitmatches; limit 0.002 units |
| `verify_rally_body.py` | 1,000 corner, 1,000 orientation, 1,000 motion fixtures | Maximum absolute error 0.0001221; 276 non-bitmatches; limit 0.002 |
| `verify_rally_walls.py` | 2,000 wall fixtures | Maximum spin error zero |
| `verify_rally_driving.py` | Four independent 300-step traces: acceleration, turning, braking, walls/damage; original easing factory | Position error zero over 1,200 steps; maximum speed error 0.00000763 km/h, RPM error 0.002442, heading error 0.000001669 rad |
| `verify_rally_road_traces.py` | 300 steps on each actual track, independent original physical state, recorded scene-query responses | All seven pass; maximum coordinate error 8 units (2 cm), speed 0.412652 km/h, RPM 4.65137, heading 0.000337 rad |
| `verify_rally_drive_scenes.py --gpu` | 600 steps per case: all 7 tracks × 5 cars in RGB565, one indexed case, 7 Metal and 7 OpenGL cases | 50 captures pass; physics traces agree across renderers and paired GPU captures agree exactly |

The actual-road replay supplies the native scene service's answers to the
original routines. It verifies physical integration against original x86, **not**
the fidelity of the scene-query implementation. Tracks 2–6 have zero coordinate
error; track 1 reaches one unit. Track 7 accumulates the reported drift after
collisions. The declared continuous-trace bounds are 16 units (4 cm) per
coordinate, 16 Manhattan units for query matching, 0.65 km/h, 10 RPM and 0.001
rad over 12 seconds. These are measured acceptance bounds, not a bit-identical
claim or a guarantee over arbitrary driving durations. Primitive checks retain
their tighter limits. Audio, particles, opponents and original route/lap tracking
are bypassed in these comparisons.

Example invocation (repeat for the other numerical runners):

```sh
build/assessment/rally-re/venv/bin/python tools/verify_rally_driving.py \
  --image build/assessment/rally-re/rally-fixed.bin \
  --data build/assessment/series/rally-dec
python3 tools/verify_rally_drive_scenes.py --gpu \
  --data build/assessment/series/rally-cd
```

Content-free CTests cover parser failures, immutable inputs, independent
instances/world callbacks, start gating, contacts and transactional rejection.
All seven GPU-build tests and four software-only tests pass. The 126-case S1/S2
regression matrix preserves indexed images and simulation traces against the
pre-R2 reference; four representative Rally inspector captures also remain
unchanged across indexed, RGB565, Metal and OpenGL modes. Sanitizer checks
cover the numerical host and actual track driving. The interactive Metal check
verifies keyboard acceleration/steering, pause/resume, reset, fullscreen/window
and return to the launcher. Physical gamepad behavior and full-lap gameplay have
not been verified. The common controller service is wired into the driving host.
