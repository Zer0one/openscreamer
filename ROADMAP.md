# Roadmap

🟢 Done and verified · 🟡 In progress · 🔵 Pending · ⚪ Optional

The original MS-DOS and Windows programs define the behaviour of the port. A row is 🟢 only when the behaviour was checked on the current source, or its evidence was read again. Rows accepted earlier and not checked again say **to confirm**.

Discuss any game- or track-specific behaviour, and any departure from the original, with the maintainer before implementing it. Apply a solution to the other editions and games it concerns, or say why not.

This is the only active roadmap. The earlier ones stay as references for addresses, measurements and history: [series](docs/assessment/SCREAMER_SERIES_ROADMAP.md), [Screamer Rally](docs/assessment/SCREAMER_RALLY_RECOMP_ROADMAP.md) with its [requirement register](docs/assessment/SCREAMER_RALLY_REQUIREMENTS.md), [Screamer 4x4](docs/assessment/SCREAMER_4X4_ROADMAP.md).

**Open work in priority order**

| Status | Integration | Acceptance | Recommended AI |
| --- | --- | --- | --- |
| 🟡 | **Screamer Rally: race pictures against DOS** | The driving of a whole race is the same on the seven circuits (see below). Pictures were compared at eight points of a lap: START65H and STRT3FX on six circuits (Wales, Sweden, Canada, Italy, Arizona, Stadium), and START65H at night on Sweden and Italy and in fog on Canada and Arizona. Scenery, colours, instruments and times agree. STARTL, STARTH and START65L were compared on two circuits each. China was compared earlier, standing still. Left to do: a whole lap at the DOS program's full speed, since these captures draw one picture every few updates. | Opus, high |
| 🟡 | **Screamer Rally: requirements to confirm** | The register holds 88 mandatory behaviours, all accepted earlier. On the source of 24 December 2026 the cited comparisons were run again where their inputs were at hand: see [the state below](#screamer-rally-requirements). Run the others again, or replace the evidence. | Opus, high |
| 🟡 | **Screamer Rally: functions still to reconcile** | [The census of native functions](docs/assessment/SCREAMER_RALLY_NATIVE_DECISIONS.json) lists 27 functions with edges to correct, 34 with composition to correct, 4 to replace (the menu path) and 61 host contracts to review, out of 483. Several have been corrected since; bring each entry up to date, then correct what is left, starting with what a player can see. | Opus, extra high |
| ⚪ | **Screamer Rally, 3Dfx: second joint at the left edge of the garage floor** | On the setup page, Save / Exit view, at the DOS camera pose the port leaves about 30 pixels open along a second joint at the left edge of the screen (rows 299 to 315), where STRT3FX draws the floor. They take the dark clear colour and are hard to see. Find which of the two faces DOS draws wider there. | Opus, high |
| 🔵 | **Screamer Rally: Glide splash** | The DOS 3Dfx edition opens with the 3dfx logo, drawn by the Glide library, not by the game. The port does not show it. Decide whether to leave it out. | Opus, medium |
| 🟡 | **Screamer 2, 3Dfx: see-through materials and fog** | On the grid of England, in the first seconds of a race and on eight places of a lap of California the picture agrees with S2_3DFX: view, backdrop, instruments, texts, order of objects, shadow, smoke. The cyan edges of the trees on Finland are in the original too. Left to do: material 224, the fog curve and the other tracks beside DOS. | Opus, high |
| 🔵 | **Screamer 2, 3Dfx: view over a crest** | Compare the horizon, the cockpit and the mirror at the top of a hill with the original at 640 x 480. | Opus, high |
| 🔵 | **Menus: what is left beside DOS** | The pages of Screamer and Screamer 2 were compared on 24 December 2026 (NOTES 33; NOTES2, "the menus beside the original"). Left: Screamer's reversed tracks and its intro at 640 x 400; Screamer 2's name, car and circuit pages for two players, together with the split screen. While waiting on the serial line DOS looks for an opponent before it gives up; the port gives up at once. ULTRA DETAIL, the port's own value, is in English among translated lines: ask the maintainer. | Opus, medium |
| 🔵 | **Screamer 2: two players** | Split screen is not implemented. Read the original's rules, then build it on the same controls and drawing as Rally's Battle where the two games agree. | Opus, extra high |
| 🔵 | **Controls page in the launcher** | Decided on 24 December 2026 ([menu entries](docs/MENU_ENTRIES.md), choice C). One CONTROLS page for the three DOS games: keys and controller, two players, kept between runs, with a way back to the original keys. The game's own CONTROLS.CFG still counts when nothing was chosen. Medium. After the Libretro readiness analysis: input belongs at the host boundary. | Opus, high |
| 🔵 | **Network games: do two machines compute the same race?** | Before the row below. Run the same recorded race of each DOS game on two different machines (Apple silicon and x86) and compare every update of every car. The result decides between sending only the controls and sending the cars' state. Small. | Opus, high |
| 🔵 | **Network games of the three DOS games** | Choice A. One shared layer at the host boundary, Rally first (up to 6 players), then Screamer 2 (4) and Screamer (8). A race between two copies on a local network ends with the same result on both, and a lost connection is reported. Until then the entries keep the original failure texts. Large. After the row above, the Libretro readiness analysis and Screamer 2's split screen. | Opus, extra high |
| 🔵 | **Serial connection of Screamer 2 and Rally** | Choice B. Hide the entry in the same change that makes network play available, not before. Small. | Opus, medium |
| 🔵 | **Screamer 4x4: input, sound and pages** | Reported: the pad moves the pointer in the menus, Fn+Cmd+F11 does nothing, the wait cursor appears when the page changes. The correction passes its automatic checks on both editions: a virtual pad goes through seven menu pages, drives, pauses and resumes, full screen is kept, and the longest gap without serving the window was 0.6 s. To be tried by the maintainer with a real pad. Add an analogue stick (now turned into keys), the launcher's video options and the F5 / F12 keys of the other games. | Opus, high |
| 🔵 | **Screamer 4x4: the rest of the game** | Verified: English GOG 1.2 and European CD 1.0, OpenGL, one championship event. Play every event, vehicle and terrain, saves included. | Opus, high |
| 🔵 | **Screamer 4x4: multiplayer** | Choice E. Host and join between two copies on the local network, by name and by address, one race in each of the five modes; correct what fails. Medium, uncertain until tried. After the Libretro readiness analysis. | Opus, high |
| 🔵 | **Screamer: open judgements** | Smoke lighter than the original, the engine's timbre, music against effects, the heading snapped to 5 degrees, grey backs of the signs, the lop-sided skid. Compare each with a DOS recording, then keep or correct. | Opus, high |
| 🟡 | **Screamer: high-resolution program** | `STARTH.EXE` was run beside the port on every page of the menu, the loading, a race start, the question and the championship's table: the room between letters and the choice of the track's set were corrected. Its code was read only for those two. Compare a lap on each track. | Opus, high |
| 🔵 | **Windows and Linux** | The packages were not tried on a real Windows PC or on a second Linux distribution since the Rally work. | Opus, medium |

**Final checks**

| Status | Integration | Scope |
| --- | --- | --- |
| 🔵 | **Final checks** | **Screamer Rally, look** — In each edition: a race in the four views, the garage, the car page, a replay followed on another car (F), a Battle.<br>**Screamer Rally, physical controller** — Menus, a race with analogue steering, the pause menu, the Battle result, two controllers in Battle.<br>**Screamer Rally, listening** — Engine, tyres, knocks, ambient sounds, menu cues, CD music in the menu and in a race, against DOS.<br>**Screamer Rally, long session** — Several races in a row, one with a replay, one left unattended until the demo starts.<br>**Screamer** — One race after the shared drawing changes.<br>**Screamer 2** — One race in each edition and one in 3Dfx, smoke, shadow and pause included.<br>**Launcher** — The options page and the names on it.<br>**Screamer 4x4** — Pad and pointer in the menus, page changes, full screen, audible sound. |

<a id="screamer-rally-requirements"></a>
**Screamer Rally requirements, state on 24 December 2026**

The register has 88 mandatory requirements, all accepted earlier. The checks it cites were run again on the current source where their inputs were at hand.

| Status | Requirements | Meaning |
| --- | --- | --- |
| 🟢 | **43** — F1.02, F1.03, F1.05–F1.08; F2.01, F2.02, F2.04–F2.06, F2.08–F2.10, F2.13, F2.14, F2.16, F2.19, F2.22–F2.24, F2.28, F2.29; F3.01, F3.02, F3.04–F3.07, F3.10–F3.13, F3.17, F3.18, F3.21; F5.01, F5.05, F5.08, F5.09, F5.12, F5.18, F5.20 | Every automatic check cited passed again. |
| 🟡 | **32** — F2.07, F2.11, F2.12, F2.27; F3.03, F3.09, F3.16, F3.19, F3.20, F3.22, F3.24; F4.01–F4.09; F5.02–F5.04, F5.06, F5.07, F5.10, F5.11, F5.13, F5.14, F5.16, F5.17, F5.19 | Some of the cited checks passed again; the others need a DOS capture made first. To confirm. |
| 🔵 | **13** — F1.01, F1.04, F2.03, F2.15, F2.20, F2.21, F2.25, F2.26, F3.08, F3.23, F4.10, F4.11, F5.15 | No cited check was run again. F1.01, F1.04, F2.20, F2.21 and F2.25 were looked at beside DOS and agree. To confirm. F3.08 and F3.23 are supported by the seven whole races below. |
| 🔵 | F2.17, F2.18, F3.14, F3.15 | LAN and serial games: see "Network games" and "Serial connection" above. The original failure texts are in place. |

**Completed integrations**

| Status | Integration | Evidence |
| --- | --- | --- |
| 🟢 | **Rally: whole races against DOS** | One recorded race on each of the seven circuits (China in four of the programs, the others in STARTL), 39,627 updates, six cars: position, height, heading, speed, laps, finishing update and race time are all equal, and so are the player's fifteen driving fields. These recordings use one car and one level, with damage off. Fourteen more, two on each circuit, use the four teams, the four regular cars, the three levels and damage, with more contacts: 84 cars of 84 have the same path and times too. One heading differs by one float step after a finish. Two races of three laps are equal as well. All of them are arcade races in clear weather. |
| 🟢 | **Rally, 3Dfx: joint of the garage floor** | The light dots on the setup page were the open joint between one large and two small ground faces, which STRT3FX leaves open too: with the camera pose read from the DOS program (eye 55841, 338, 736; angles 2026, 1013), 64 of its 70 open pixels are open in the port. What differed was the colour behind them. The original clears below the horizon with the colour of the last circuit loaded, kept in one word that only the circuit loader writes (0x38163 by day, 0x3819d at night, fog leaves it); the port began every menu with white. The 3Dfx rooms now take the colour of the last race or demo, so the joint shows the same dark pixels as DOS. The software editions read another word (0x123744) and were not changed: their picture is equal before and after. |
| 🟢 | **Rally: course tracking and car contacts** | Two arithmetic differences made opponents drift from DOS after a tie between two course segments (Arizona) or a contact between two cars (Stadium). Course progress is now equal in 10,368 cases of STARTL and the separation of two cars in 2,000 cases on each of the five programs, without tolerance. Replays made before the change still run as recorded. `verify_rally_tracking`, `verify_rally_collision_separate`. |
| 🟢 | **Rally: walls and damage** | A computer car that touches a wall below 30 now turns back along the road, as in DOS: before, it could turn the wrong way and change the race. The speed limit after a contact and the damage from a wall were also one bit off at times. Walls, damage, speed limit and car contacts agree without tolerance on the five programs. `verify_rally_walls`, `verify_rally_body_limit`, `verify_rally_collision_sweep`. |
| 🟢 | **Rally: dust behind the car** | The rear view showed more dust than the DOS captures. Both place a puff from the car position of the last picture drawn. The emulated DOS drew one picture every four to six updates, so its dust stayed far behind, often behind the camera. With the DOS positions the extra dust goes in seven of ten pictures. The rest is one picture of uncertainty in the capture. Not compared with DOS at full speed. |
| 🟢 | **Rally: Battle result keys** | Left and Right pressed together, then released one at a time, leave the choice where DOS leaves it. 973 key sequences on each of the five programs, six sequences in the game on six profiles. `verify_rally_result_chord`, `verify_rally_result_keyboard`. |
| 🟢 | **Rally: solid and cut-out textures in software** | Drawn by the column writers of the four software programs: 480 random polygons, every pixel equal (`verify_rally_texture_columns`). In a replayed DOS race the share of equal pixels rose, for example from 52 to 83 in 100 in STARTH. |
| 🟢 | **Rally: car panels turned away** | The bonnet view and the near view no longer show strips of the hidden panels. Looked at beside DOS on China in the four views. |
| 🟢 | **Rally: place over the leader** | "1ST" is drawn over the leader at the original's distance and height, in four editions looked at beside DOS. |
| 🟢 | **Rally: replay instruments** | F follows another car and the instruments follow it, as in DOS. Looked at beside STARTL in one position. |
| 🟢 | **Rally: menus** | The pages were walked beside DOS, some of them in one edition only; the arcade result was reached in 3Dfx alone. The Battle result, the fades and the sounds were compared with the original's code, not by picture. Corrected: letter spacing, room camera, garage lists, icons, shadows, 3Dfx pages on 480 lines, pause and CD player, loading texts, the network and serial failure texts, the next demo circuit kept between sessions. |
| 🟢 | **Rally: league prizes** | 32 outcomes and unlocks of 32: four leagues, won and lost, three editions, OpenGL too. |
| 🟢 | **Rally: menu sounds and fades** | Order and samples of the cues, five fading routes on six profiles, against the original's code. Not listened to. |
| 🟢 | **Rally: race clock and replay clock** | Variable frame times, pauses, a replay shown at another rate and the ghost advance on the original's ticks. `verify_rally_race_clock`. |
| 🟢 | **Metal and OpenGL** | Runtime choice for software and 3Dfx presentation. Rally and Screamer 2 race pictures in 3Dfx have no different value between the two (Screamer 2: six tracks by day, at night and in fog). The 3Dfx menus were not compared this way. |
| 🟢 | **Screamer 2: race pictures against DOS** | Compared with S2_3DFX, START65H, STARTH and STARTL on the England grid in the four views, then corrected in all editions: the lens (the original divides by the depth + 128), the backdrop, the places of texts, instruments and needles, the inside dashboard, the pause and the CD player, the side and the order of the wheel smoke. The pieces drawn in the distance are the original's, from the track's own lists. In 3Dfx also the 480 rows and the drawing order of objects and of their faces. The menu texts stand on the original's columns. |
| 🟢 | **Screamer 2: menus against DOS** | Pages compared with S2_3DFX, and the arcade path and Time Attack with START65H. Corrected: 480 rows in 3Dfx (the letters were too tall), the drawing order of the circuit maps in all editions, the message when there is no network, the two halves of the two-player team page. Not compared: the league report, the set-up editor. |
| 🟢 | **Shadow under the car, Rally and Screamer 2** | The software editions step the shadow evenly along the screen, as DOS does. It was too light before. Looked at beside DOS in the four software programs of the two games. |
| 🟢 | **Launcher: options page** | Lines of fifteen letters instead of twenty, so the letters are half as large again. "RESOLUTION" became "SCREEN" to fit. The words stand still while the letters of a value turn. `verify_launcher_options`. |

Screamer (1995) and Screamer 2 single-player were completed upstream; their record is in [NOTES.md](docs/NOTES.md) and [NOTES2.md](docs/NOTES2.md) and was not verified again here.

**Optional**

| Status | Integration | Scope |
| --- | --- | --- |
| ⚪ | **Screamer: demo from a replay file, CD eject, OPL3 music driver** | Read the remaining code of the original, then evaluate. |
| ⚪ | **Screamer 4x4: Direct3D, Glide** | Outside the first scope. |
| ⚪ | **Libretro core** | Follow the shared framework once the standalone is stable. Rules, simulation and drawing already keep their state in the caller. |
