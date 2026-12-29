# Screamer Rally standalone

> **2026-11-17: R3/R4 riaperti.** Il port attuale contiene omissioni e sostituzioni del comportamento originale. Vedere la [roadmap di ripristino fedele](assessment/SCREAMER_RALLY_RECOMP_ROADMAP.md); completamento complessivo non determinato. Le prove e istruzioni sotto non certificano la fedeltà completa.

The standalone implements seven circuits, five selectable car models,
and six-car Arcade/championship races with countdown, three laps, timings, positions, finish order,
traffic, contacts, four player camera views, HUD, conditions, effects and gameplay audio.
The [complete original-behavior audit](assessment/SCREAMER_RALLY_COVERAGE.md) remains open; the historical acceptance checklist does not establish overall R3/R4 closure.
Opponents use the original model roster and separate vehicle parameters. The native frontend adds
Arcade, Championship, Time Attack, tuning, persistent records/progress, replay
playback and CD music. Menus use original artwork/fonts with native navigation;
original room, car and map meshes are integrated, alongside the original keyboard, garage and championship trophy. Native page controls and timing adaptations are documented in the closure checklist.
See [R4 frontend, file formats and verification](assessment/SCREAMER_RALLY_FRONTEND.md).
See [R3 evidence and fidelity limits](assessment/SCREAMER_RALLY_RACE.md).

Use original Rally DATA/GFX folders, including both graphics sets. The supplied
Italian covermount folders work directly; unrelated S2/VIVA files are not needed.
Original executables are private developer references, never runtime requirements
or bundled files.

```sh
build/macos-arm64/openscreamer -game 3 -data /path/to/screamerrally \
  -res high -renderer 3dfx -backend metal
```

Open the installed `OpenScreamer.app` in Finder. Select **SCREAMER RALLY** on the main launcher. **OPTIONS** sets Resolution, Colors, Render and Backend for all games. Use Software with 256 or 65K, or select 3Dfx, which uses 65K automatically. **BACK** returns to the game list. The menu uses GRAF2 RGB565 artwork and restores the chosen race profile. See [installation and R5 verification](assessment/SCREAMER_RALLY_R5.md).
See [original 3Dfx arithmetic and measured limits](assessment/SCREAMER_RALLY_3DFX.md).
`-game 3` discovers `screamerrally` beside the executable; `-data` also recognizes
Rally automatically. Configuration uses `openscreamer.rally.cfg`; `-home DIR`
isolates it. A fresh Rally profile defaults to high resolution; an existing
configuration or explicit `-res low|high` still takes precedence, in software.
3Dfx has one size, 640x480, for menus and races, as STRT3FX has (`grSstWinOpen`
at 0x55077); a request for 320x200 starts at 640x480 and the log says so.
Software is 320x200 or 640x400. `-colors 65k` selects RGB565 software rendering; `-renderer 3dfx
-backend metal|opengl|cpu` selects what draws it.

| Key | Action |
| --- | --- |
| Up / Down | Accelerator / brake |
| Left / Right | Steering |
| A / Z or Alt / Ctrl | Gear up / down; automatic shifting is enabled |
| F1 / F2 | In-car / attached camera, following the original Rally view order. |
| F3 / F4 | Near / far chase camera. A race from the menu starts in the view used last, kept in the profile as the race is left (CHOICE.DAT +0x78: 3 after F4, DOSBox-X, 29 December 2026); one started without the menu in the far view. |
| Space or controller Start | Open the race pause menu or resume. Nothing after the finish and in a replay. Controller Back does nothing in a race, as in Screamer 2; in the pause menu it resumes, in a replay it goes back to the results the replay was begun from. |
| R | Restart race |
| Page Up / Page Down | Previous / next circuit and restart |
| C | Cycle F1–F4 views while driving; next car model in the content viewer |
| N | Cycle day/night/fog and restart |
| L | Cycle 1/3/5 laps and restart |
| F11 / F12 | Fullscreen toggle / screenshot |
| Escape | Open the pause menu during a frontend race. In Arcade, choose Exit to return to the current circuit in Circuit Selection. Escape in the pause menu resumes the race. Nothing after the finish; in a replay it goes back to the results. |

Existing content bindings are honored. The shared controller adapter accepts
left stick/D-pad, triggers or A/B and shoulder shift buttons. In Battle the first
controller is player 1's and the second is player 2's, beside the two sets of keys; a
DOS joystick configuration in `CONTROLS.CFG` decides instead when there is one.
Physical gamepad operation has not been verified. Physics runs at 25 Hz with interpolated drawing.
A rejected physical step pauses safely; R restarts.

In menus use arrows and Enter; select Arcade/Championship/Time Attack, configure
the race and choose GIOCA. Choosing a league begins it from its first race, as the
original does: a league left half way is not taken up again. The first three circuits are initially open, with later circuits and the
fifth team car unlocked through championship wins. Records, progress and tuning
use `openscreamer.rally.profile` in the configured home. A latest completed replay
per circuit is available from results or REPLAY. These files are native formats;
DOS saves/replays are preserved separately.

Music uses the original CD mapping and `music/track_NN.mp3` (or Ogg/WAV) in the
Rally data directory. The local Italian covermount tracks have been imported
from the user-supplied Redump ZIP; they are not bundled.

`OS_NOMENU=1` starts the direct R3 race. `OS_RALLY_FREE=1` retains R2 free driving. `OS_RALLY_VIEWER=1` opens the earlier
static inspector: Left/Right moves the inspection point, Space tours, A/D orbits
and W/S adjusts eye height. The tour does not simulate a race.

Developer `--shot` captures stay static unless `OS_RALLY_RUN=N` requests N
physical steps. Add `OS_RALLY_RACE=1` for a race capture; without it that headless
mode retains R2 free driving. `OS_CAR=0..4`, `OS_DETAIL=0..3`, `OS_COND=0..2`,
`OS_RALLY_LAPS` and `OS_RALLY_ENTRANTS` select test fixtures. Record/replay and
state fingerprint switches are private diagnostics, not a public save format.

```sh
python3 tools/verify_rally_session.py --gpu --extended --data /path/to/screamerrally
python3 tools/verify_rally_effects.py --data /path/to/screamerrally
python3 tools/verify_rally_drive_scenes.py --gpu --data /path/to/screamerrally
```

Traffic/contact response, presentation and ambient sound contain native
adaptations; full original-race fidelity is not claimed. Engine/skid/impact/crowd
sounds and streaming CD music are supported. The simulation/path/AI/rules remain
caller-owned frontend-neutral C with world callbacks, ready for a future
Libretro host; no core has been implemented.
