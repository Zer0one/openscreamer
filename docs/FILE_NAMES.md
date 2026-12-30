# Old and new file names

On 24 December 2026 the files of `port/src/` got one scheme for the three games
([ENGINE_ARCHITECTURE.md](ENGINE_ARCHITECTURE.md), 3.4). The dated records (NOTES, NOTES2, the
assessments) keep the names of their day; this table leads from those to today's. `main.c` is
cut by game and task since; the second table says what went where. Names are relative to `port/src/`.

The commits from a80aa8b to 4a5de36 of that day have Rally's files as `rally/rally_...`; they are
`screamerrally/sr_...` since, with the rest of the name unchanged.

`git log --follow <new name>` shows a file's history across the move.

| Before | Now |
| --- | --- |
| `cdaudio.c` | `common/cdaudio.c` |
| `content_profile.h` | `engine/content_profile.h` |
| `controls.c` | `host/controls.c`, the rules; `host/sdl/controls.c`, SDL's controllers (until 25 December 2026 all in the second) |
| `controls.h` | `host/controls.h` (until stage A3 `host/sdl/controls.h`) |
| `drive.c` | `screamer/s1_sim_drive.c` |
| `drive.h` | `screamer/s1_sim_drive.h` |
| `fmchip.c` | `common/fmchip.c` |
| `fmchip.h` | `common/fmchip.h` |
| `glibc_227.h` | removed: the program has its own `pow`, `exp` and `log` (`common/maths.h`) |
| `glide_gpu.c` | `common/glide/glide_gpu.c` |
| `glide_gpu.h` | `common/glide/glide_gpu.h` |
| `glide_gpu_internal.h` | `common/glide/glide_gpu_internal.h` |
| `glide_rgb565.inc` | `common/glide/glide_rgb565.inc` |
| `glide_state_layout.h` | `common/glide/glide_state_layout.h` |
| `gpu_backend.h` | `common/glide/gpu_backend.h` |
| `key_state.h` | `engine/key_state.h` |
| `launcher_profile.h` | `launcher/launcher_profile.h` |
| `macos/glide_metal.m` | `common/glide/glide_metal.m` |
| `macos/glide_opengl.c` | `common/glide/glide_opengl.c` |
| `macos/glide_shader.metal` | `common/glide/glide_shader.metal` |
| `mesh.c` | `common/mesh.c` |
| `mesh.h` | `common/mesh.h` |
| `music.c` | `common/music.c` |
| `nuked/opl3.c` | `common/nuked/opl3.c` |
| `nuked/opl3.h` | `common/nuked/opl3.h` |
| `opengl/glide.frag` | `common/glide/glide.frag` |
| `opengl/glide.vert` | `common/glide/glide.vert` |
| `player_input.h` | `engine/player_input.h` |
| `port.c` | `host/port.c` |
| `port.h` | `host/port.h` |
| `rally_ai.c` | `screamerrally/sr_sim_ai.c` |
| `rally_ai.h` | `screamerrally/sr_sim_ai.h` |
| `rally_ambient.c` | `screamerrally/sr_sound_ambient.c` |
| `rally_ambient.h` | `screamerrally/sr_sound_ambient.h` |
| `rally_angles.h` | `screamerrally/sr_sim_angles.h` |
| `rally_attack_host.h` | `screamerrally/sr_race_attack.h` |
| `rally_attract.h` | `screamerrally/sr_menu_attract.h` |
| `rally_attract_draw.h` | `screamerrally/sr_menu_attract_draw.h` |
| `rally_audio.h` | `screamerrally/sr_sound.h` |
| `rally_backdrop.h` | `common/draw_backdrop.h` |
| `rally_battle.c` | `screamerrally/sr_race_battle.c` |
| `rally_battle_result.h` | `screamerrally/sr_hud_battle_result.h` |
| `rally_camera.h` | `screamerrally/sr_race_camera.h` |
| `rally_car.c` | `screamerrally/sr_sim_car.c` |
| `rally_car.h` | `screamerrally/sr_sim_car.h` |
| `rally_champ_finish.h` | `screamerrally/sr_hud_champ_result.h` |
| `rally_choice_disk.c` | `screamerrally/sr_save_choice.c` |
| `rally_choice_disk.h` | `screamerrally/sr_save_choice.h` |
| `rally_clock.h` | `screamerrally/sr_sim_clock.h` |
| `rally_collision.c` | `screamerrally/sr_sim_collision.c` |
| `rally_collision.h` | `screamerrally/sr_sim_collision.h` |
| `rally_column.h` | `common/draw_column.h` |
| `rally_competition.c` | `screamerrally/sr_sim_competition.c` |
| `rally_competition.h` | `screamerrally/sr_sim_competition.h` |
| `rally_control_sampler.h` | `common/series/control_sampler.h` |
| `rally_dos_replay.h` | `screamerrally/sr_replay_dos.h` |
| `rally_drive.c` | `screamerrally/sr_sim_drive.c` |
| `rally_drive.h` | `screamerrally/sr_sim_drive.h` |
| `rally_effects.h` | `screamerrally/sr_draw_effects.h` |
| `rally_frame.c` | `screamerrally/sr_sim_frame.c` |
| `rally_frame.h` | `screamerrally/sr_sim_frame.h` |
| `rally_frontend.c` | `screamerrally/sr_menu_state.c` |
| `rally_frontend.h` | `screamerrally/sr_menu_state.h` |
| `rally_frontend_host.h` | `screamerrally/sr_save_host.h` |
| `rally_glide.c` | `screamerrally/sr_draw_glide.c` |
| `rally_glide.h` | `screamerrally/sr_draw_glide.h` |
| `rally_grid.c` | `screamerrally/sr_sim_grid.c` |
| `rally_grid.h` | `screamerrally/sr_sim_grid.h` |
| `rally_host.h` | `screamerrally/sr_race_host.h` |
| `rally_indexed.h` | `common/draw_indexed.h` |
| `rally_instruments.h` | `screamerrally/sr_hud_instruments.h` |
| `rally_league_report.h` | `screamerrally/sr_menu_league_report.h` |
| `rally_loading.h` | `screamerrally/sr_race_loading.h` |
| `rally_local_text.h` | `screamerrally/sr_menu_text.h` |
| `rally_menu.h` | `screamerrally/sr_menu.h` |
| `rally_menu_banks.h` | `screamerrally/sr_menu_banks.h` |
| `rally_menu_fade.h` | `screamerrally/sr_menu_fade.h` |
| `rally_menu_scene.c` | `screamerrally/sr_menu_scene.c` |
| `rally_menu_scene.h` | `screamerrally/sr_menu_scene.h` |
| `rally_menu_scene_host.h` | `screamerrally/sr_menu_scene_host.h` |
| `rally_page_banks.h` | `screamerrally/sr_menu_page_banks.h` |
| `rally_particles.c` | `screamerrally/sr_sim_sparks.c` |
| `rally_particles.h` | `screamerrally/sr_sim_sparks.h` |
| `rally_path.c` | `screamerrally/sr_world_path.c` |
| `rally_path.h` | `screamerrally/sr_world_path.h` |
| `rally_pause.h` | `screamerrally/sr_pause.h` |
| `rally_pause_host.h` | `screamerrally/sr_pause_host.h` |
| `rally_positional_sound.h` | `common/series/sound_position.h` |
| `rally_projection.h` | `common/draw_projection.h` |
| `rally_race.c` | `screamerrally/sr_sim_laps.c` |
| `rally_race.h` | `screamerrally/sr_sim_laps.h` |
| `rally_race_tables.c` | `screamerrally/sr_sim_tables.c` |
| `rally_race_tables.h` | `screamerrally/sr_sim_tables.h` |
| `rally_random.h` | `screamerrally/sr_sim_random.h` |
| `rally_record_page.h` | `screamerrally/sr_menu_records.h` |
| `rally_sb16.h` | `common/sound_sb16.h` |
| `rally_scene_order.h` | `common/draw_order.h` |
| `rally_score_board.h` | `screamerrally/sr_hud_scores.h` |
| `rally_screen_clip.h` | `common/draw_clip.h` |
| `rally_session.c` | `screamerrally/sr_sim.c` |
| `rally_session.h` | `screamerrally/sr_sim.h` |
| `rally_smoke.h` | `screamerrally/sr_sim_smoke.h` |
| `rally_solo_result.h` | `screamerrally/sr_hud_solo_result.h` |
| `rally_split_hud.h` | `screamerrally/sr_hud_split.h` |
| `rally_timing_hud.h` | `screamerrally/sr_hud_timing.h` |
| `rally_trackside.h` | `screamerrally/sr_race_trackside.h` |
| `rally_transform.h` | `common/draw_transform.h` |
| `rally_viewer.h` | `screamerrally/sr_race.h` |
| `rally_visibility.h` | `common/draw_visibility.h` |
| `rally_world.c` | `screamerrally/sr_world.c` |
| `rally_world.h` | `screamerrally/sr_world.h` |
| `reflection_uv.h` | `common/reflection_uv.h` |
| `render_3dfx.c` | `common/glide/render_3dfx.c` |
| `render_3dfx.h` | `common/glide/render_3dfx.h` |
| `render_3dfx_stub.c` | `common/glide/render_3dfx_stub.c` |
| `render_format.h` | `engine/render_format.h` |
| `s2_exe.c` | `screamer2/routines/s2_exe.c` |
| `s2_exe.h` | `screamer2/routines/s2_exe.h` |
| `s2_gen.inc` | `screamer2/routines/s2_gen.inc` |
| `s2_glide.c` | `screamer2/s2_draw_glide.c` |
| `s2_glide.h` | `screamer2/s2_draw_glide.h` |
| `s2_hooks.c` | `screamer2/s2_sim.c` |
| `s2_mem.h` | `screamer2/s2_sim_mem.h` |
| `s2_menu_hooks.h` | `screamer2/s2_menu.h` |
| `s2_port.h` | `screamer2/s2_sim.h` |
| `s2_positional_sound.h` | `common/series/sound_position.h` (one file with Rally's since 26 December 2026) |
| `s2r_car.h` | `screamer2/routines/s2_routines.h` |
| `scene.c` | `common/scene.c` |
| `scene.h` | `common/scene.h` |
| `series_shadow.h` | `common/series/shadow.h` |
| `sound.c` | `common/sound.c` |
| `sound.h` | `common/sound.h` |
| `third_party/decoders.c` | `common/third_party/decoders.c` |
| `third_party/dr_mp3.h` | `common/third_party/dr_mp3.h` |
| `third_party/dr_wav.h` | `common/third_party/dr_wav.h` |
| `third_party/pod_glide/LICENSE` | `common/third_party/pod_glide/LICENSE` |
| `third_party/stb_vorbis.c` | `common/third_party/stb_vorbis.c` |
| `unr.c` | `common/unr.c` |
| `unr.h` | `common/unr.h` |
| `vehicle_lean.h` | `common/series/lean.h` |

## Where the parts of `main.c` went

Stage A2, 24 December 2026. The routines and their variables moved as they were, with their names; `main.c`
keeps `main` and a `session` that only calls the part of the game in hand (since 25 December 2026 the file is
`host/sdl/main.c`: it is the SDL host's own). To find a routine of an older
note, search its name.

The race loop that Screamer and Screamer 2 shared in `session` was divided by game on the same day. It was one
function, so here lines moved, not routines: each game has its parts in `<game>_engine.c`, a race made ready in
`<game>_race_setup.c` and the race's flow at the end of `<game>_race.c`, without the other game's branches. What
the two flows have in common is the port's own and is in `host/frame.c`, `common/viewer.c`,
`common/track_test.c` and `common/draw_report.c`.

| File | What it has |
| --- | --- |
| `host/sdl/window.c` | The window, its texture and the events every screen reads. Showing a picture (`host_show`, since A4 called by `main()`'s loop alone). Declared in `host/host.h`, which names no SDL. Going on to the next part (`os_go`) is in `engine/flow.c` since A4. |
| `host/frame.c`, `.h` | A picture's turn in a race of Screamer or Screamer 2. Its time from the fine clock, showing it, the half-second fades, the test switches that hold the time still or keep pictures, and F5's frame rate. Until the second half of stage A3 `host/sdl/frame.c`; it names no SDL. |
| `host/clock.c`, `.h` | New in stage A3: the one clock the games ask. The computer's, or a fixed one that moves by pictures and waits (`OS_CLOCK`), and the seed of what is drawn by lot. `host/sdl/clock.c` is SDL's clock and the switches read at the start. |
| `host/sound.h`, `host/sdl/sound.c` | New in stage A3: the sound device. It asks the mixer for frames (`snd_frames`): SDL's thread on the computer's clock, the program's own thread on the fixed one. |
| `host/log.c`, `.h` | New in stage A3: `OS_HOSTLOG`, a line for every picture shown and every quarter of a second of sound. |
| `engine/options.c`, `.h` | New in stage A3: the options of a run, a table in place of the environment. |
| `engine/engine.h` | New in stage A4: the contract between a host and a game, types only. |
| `engine/coroutine.c`, `.h` | New in stage A4: a routine that stops in the middle and goes on later, by the system's own calls. Removed in stage A6, when its last user (Screamer 2's own menu) went by steps. |
| `engine/flow.c`, `.h` | New in stage A4: the bridge. The games' parts one after another, a stop at each picture; `os_go`. What `main()` did until then. On a coroutine at first, by steps alone since stage A6. |
| `engine/state.c`, `.h` | New in stage A6: the form of a game's state, for the three games. A module lists its variables in `<module>_state_list`; a block has a head and one named piece a module, and is looked at whole before it is read. |
| `host/sdl/keys.c`, `.h` | New in stage A3: SDL's keys and events turned into those of `engine/keys.h`, the only ones the games know. |
| `host/settings.c`, `.h` | openscreamer.cfg and the picture's size. Reading and writing the settings, low or high resolution with the fall-back after a crash, the volumes. |
| `common/art.c`, `.h` | Flat pictures from the games' files. PCX and the run-length PKC. |
| `common/backdrop.c`, `.h` | The backdrop behind the track. |
| `common/draw.c`, `.h` | An object of the scene: placed, turned, its faces sent to the filler. |
| `common/draw_report.c`, `.h` | F12's list of what is on a picture. The track's pieces, and the race's own objects as the game in hand names them. |
| `common/draw_frame.c`, `.h` | One picture of the world. The backdrop, then the scene as the running game walks it. |
| `common/materials.c`, `.h` | MAPn.MLB, the materials and their textures, and the palettes. |
| `common/needle.c`, `.h` | The needles of the dials. Used by the three games' dashboards. |
| `common/path.c`, `.h` | The road's centre line, for the cameras and the robot driver. |
| `common/picture.c`, `.h` | The picture: its size, its memory, its palette. Where flat things are put, the fades as it is shown, and writing it to a file. |
| `common/raster.c`, `.h` | The triangle filler. The list of a scene's triangles, the two threads that fill it, the depth rules, the see-through table, and the hand-over to the 3Dfx interface. |
| `common/rumble.c`, `.h` | Each player's controller's two motors. The port's own; the strengths are Screamer's own, and one rule for the other two games. |
| `common/shadows.c`, `.h` | A car's shadow as an object of the scene. |
| `common/splines.c`, `.h` | The tables of the .DTR files and the .SPL splines. |
| `common/text.c`, `.h` | Fonts and sprites. Loading them, in 256 colours and in 65K, and drawing text and sprites with them. |
| `common/track.c`, `.h` | What is under a point of the track. The drivable ground, its height and slope, the walls. |
| `common/track_test.c`, `.h` | The track's test reports. Walls, holes, stacked pieces, what is at a point, the materials. |
| `common/view.c`, `.h` | The camera and the lens. From the world to the view, how far the view reaches, the level of detail. |
| `common/viewer.c`, `.h` | The look round a track: a ride along the lap and, with `-d`, on foot or flying, from above. The port's own, what is left of the track viewer the port began as; a race of either game runs inside it. Also the camera of a single picture (`--shot`). |
| `screamer/s1_draw.c`, `.h` | Screamer's walk through the scene with the depth buffer (the picture sizes the original does not have), and the cars' models. |
| `screamer/s1_draw_smoke.c`, `.h` | The smoke of Screamer's tyres and crashes. |
| `screamer/s1_draw_world.c`, `.h` | Screamer's walk through the scene as its DOS program does it (NOTES 34): the cells before the eye, the order, the blocks. The rules of the order are in `s1_draw_order.h`, the way back from a turn in `s1_draw_transform.h`. |
| `screamer/s1_engine.c`, `.h` | Screamer's entries for a host (since A4), and its parts, one after another: the intro or the menu, or a race on the track of the command line. |
| `screamer/s1_hud.c`, `.h` | Screamer's race screen. |
| `screamer/s1_hud_cockpit.c`, `.h` | Screamer's dashboard and the cockpit picture. |
| `screamer/s1_menu.c`, `.h` | Screamer's menu. The launcher's pages had their place in its loop until 25 December 2026 (`launcher/launcher_engine.c` since). |
| `screamer/s1_menu_intro.c`, `.h` | Screamer's introduction race with its credits. |
| `screamer/s1_menu_records.c`, `.h` | The pages with lists. Records, the name, the championship's standings. |
| `screamer/s1_menu_scene.c`, `.h` | The three-dimensional room of Screamer's menu, its letters made of cubes. |
| `common/held_key.h` | A key held in a CD player: it goes on by itself after half a second, the same in the three games. |
| `screamer/s1_pause.c`, `.h` | Screamer's CD player and its question at the end of a race. |
| `screamer/s1_race.c`, `.h` | A race of Screamer. Its state (mode, clocks and laps, the track's own numbers), starting it again, and its flow: keys, the 50 steps a second, the camera, the picture and its screens, until it is left. |
| `screamer/s1_race_order.c`, `.h` | What a race of Screamer is told: the menu's order, or the run's options without a menu; the result the race leaves for the menu, and what the menu remembers. |
| `screamer/s1_race_setup.c`, `.h` | A race of Screamer made ready: the track's set, how far it is drawn, path, backdrop, colours, scene, cars, and what the race begins with. |
| `screamer/s1_race_attack.c`, `.h` | Time attack and its ghost. |
| `screamer/s1_race_camera.c`, `.h` | Screamer's cameras. The player's views, the flight from one to the next, and the trackside cameras. |
| `screamer/s1_race_loading.c`, `.h` | The loading screen before a race. |
| `screamer/s1_replay.c`, `.h` | Screamer's replay. The controls of a race, written and read. |
| `screamer/s1_save.c`, `.h` | Screamer's records, the name and the kept replays as files. |
| `screamer/s1_save_champ.c`, `.h` | Screamer's championship. Its stages, points and leagues, and its file. |
| `screamer/s1_sim_ai.c`, `.h` | The opponents. Their splines, their speeds, the running order. |
| `screamer/s1_sim_collision.c`, `.h` | Cars against cars, and the four wheels on the ground. |
| `screamer/s1_sim_markers.c`, `.h` | The lap's markers and the gates of the slalom. Laps, the countdown and its bonus, the bends' commentary. |
| `screamer/s1_sim_player.c`, `.h` | The player's car around its physics (s1_sim_drive.c). Controls, body, wheels, walls, crashes, and what the controller feels of them. |
| `screamer/s1_sim_props.c`, `.h` | The objects beside the road that can be hit, and the moving scenery. |
| `screamer/s1_sound.c`, `.h` | Screamer's sounds. Engines, tyres, knocks, scenery, and the commentary. |
| `screamer/s1_test.c`, `.h` | The tests of a race of Screamer: the robot driver and its log, things done at a set moment, what the race prints. |
| `screamer2/s2_draw.c`, `.h` | Screamer 2's race as it is seen. Cars, smoke, sparks, obstacles, the cameras and the mirror. |
| `screamer2/s2_engine.c`, `.h` | Screamer 2's entries for a host (since A4), and its parts, one after another: the game's menu or the port's plain one, or a race on the track of the command line. |
| `screamer2/s2_hud.c`, `.h` | Screamer 2's race screen. Its texts, its dark boxes, the instruments and the end's lists. |
| `screamer2/s2_hud_attract.c`, `.h` | The texts over Screamer 2's attract race. |
| `screamer2/s2_hud_cockpit.c`, `.h` | The dashboard of Screamer 2's view from inside. |
| `screamer2/s2_menu_host.c`, `.h` | What stands under Screamer 2's own menu. The game's routines (s2_menu.h) ask here for pictures, texts, rooms, keys and time. |
| `screamer2/s2_menu_plain.c`, `.h` | The port's plain menu for Screamer 2. Track and car, the set-up page, the championship's report (OS_S2PLAINMENU=1). |
| `screamer2/s2_pause.c`, `.h` | Screamer 2's pause screen, with its CD player. |
| `screamer2/s2_race.c`, `.h` | A race of Screamer 2. Its start, its steps, what a picture needs of the state, its rumble, and its flow: keys, the game's steps, the picture and its screens, until it is left. |
| `screamer2/s2_race_order.c`, `.h` | What a race of Screamer 2 is told: the order of either menu, or the run's options without a menu; room for the second player. |
| `screamer2/s2_race_setup.c`, `.h` | A race of Screamer 2 made ready: the track's set by detail and conditions, how far it is drawn, path, backdrop, colours, the see-through and distance tables, scene, and the game's race begun on it. |
| `screamer2/s2_save.c`, `.h` | Screamer 2's championship and the cars' set-ups as files. |
| `screamer2/s2_test.c`, `.h` | Screamer 2's tests. The names of its objects for F12's list, the game's car routines run by themselves, a race run for a while before one picture, the sprites' sheet. |
| `screamer2/s2_world.c`, `.h` | What Screamer 2's routines ask of the track. Its ground and its walls. |
| `screamerrally/sr_draw_world.c`, `.h` | Rally's walk through the scene, and Screamer 2's in software (the same engine, NOTES2 S2-13). Its order, its visibility, its projection of a polygon. |
| `screamerrally/sr_engine.c`, `.h` | Rally's parts, one after another: the memory check and the race tables, then the menu or a race. |
| `screamerrally/sr_hud.c`, `.h` | Rally's race screen: its instruments, times, positions and end lists (out of `sr_draw_effects.h`). |
| `launcher/launcher_pages.c`, `.h` | The launcher's pages, the choice of the game and its options: their lines, where they stand, a click, the options changed, the game begun. |
| `launcher/launcher_engine.c`, `.h` | The launcher as an engine behind the contract: its loop, a picture a turn, in the room of letters it borrows from Screamer's menu. |
| `launcher/launcher_controls.c`, `.h` | The launcher's CONTROLS page: the two players' keys and controller inputs, the choice of a controller, the words under the page. |
| `host/control_choice.c`, `.h` | What was chosen there: the table, the change of places, whose controller is whose, the file `launcher.controls`. No SDL. |
| `launcher/launcher_settings.c`, `.h` | The launcher's choices. Game, edition, renderer and picture size, the picture's two turns, and their file. |
| `screamerrally/sr_race_order.c`, `.h` | What a race of Rally is told: the menu's choice, the entrants, a replay; or the run's options without a menu. |

Rally's headers that were compiled inside `main.c` are `.c` files with a header each: `sr_draw_effects`, `sr_hud_battle_result`, `sr_hud_scores`, `sr_hud_solo_result`, `sr_hud_split`, `sr_hud_timing`, `sr_menu`, `sr_menu_attract_draw`, `sr_menu_banks`, `sr_menu_league_report`, `sr_menu_records`, `sr_menu_scene_host`, `sr_pause_host`, `sr_race`, `sr_race_attack`, `sr_race_host`, `sr_race_loading`, `sr_save_host`, `sr_sound`.

## Names of routines

Since 24 December 2026 the functions of a game's folder begin with its prefix, with the types and constants its headers
show ([ENGINE_ARCHITECTURE.md](ENGINE_ARCHITECTURE.md), 3.4). The dated records keep the names of their day. From an old
name to today's:

| Game | Before | Now | Example |
| --- | --- | --- | --- |
| Screamer | no prefix | `s1_` before the same name, `S1_` before a constant | `cars_collide` is `s1_cars_collide`, `MODE_CONES` is `S1_MODE_CONES` |
| Screamer 2 | `s2m_`, `S2M_` (what stands under the game's own menu) | `s2_menu_`, `S2_MENU_` | `s2m_draw` is `s2_menu_draw`; `s2m_show` is `s2_menu_show_frame`, because the plain menu has an `s2_menu_show` |
| Screamer 2 | `s2p_` (the track's ground and walls) | `s2_world_` | `s2p_ground` is `s2_world_ground` |
| Screamer 2 | no prefix, in `s2_draw_glide.c` and `s2_race.c` | `s2_` | `shot_report` is `s2_shot_report` |
| Rally | `rally_`, `RALLY_` | `sr_`, `SR_` | `rally_viewer` is `sr_viewer`, `RALLY_ENTRANTS` is `SR_ENTRANTS` |
| Rally | no prefix (functions of one file) | `sr_` | `wall_event` is `sr_wall_event`; `collision_gate` is `sr_collision_gate_of`, because `rally_collision_gate` is `sr_collision_gate` |

A correction taken from the original project uses the names of the left column. In `common/`, `host/`, `engine/` and
`port/tests/` names that begin with `rally_` stay; so do the `OS_RALLY_` switches.

## Moved to the shared folders

On 26 December 2026 what more than one game used left the folder of the game it was written for
([ENGINE_ARCHITECTURE.md](ENGINE_ARCHITECTURE.md), 3.4). A name lost its game's prefix and nothing else, but for the
ones listed. The dated records keep the names of their day.

| Before | Now | Names |
| --- | --- | --- |
| `screamerrally/sr_draw_projection.h`, `sr_draw_column.h`, `sr_draw_transform.h`, `sr_draw_backdrop.h`, `sr_draw_order.h`, `sr_draw_clip.h`, `sr_draw_visibility.h`, `sr_draw_indexed.h` | `common/draw_projection.h`, `draw_column.h`, `draw_transform.h`, `draw_backdrop.h`, `draw_order.h`, `draw_clip.h`, `draw_visibility.h`, `draw_indexed.h` | `sr_` and `SR_` dropped: `sr_project_software` is `project_software`, `SR_COLUMN_GLASS` is `COLUMN_GLASS`. Not by that rule: the type `sr_rotation` is `draw_rotation`, `sr_block_eye` is `eye_of_block`, `sr_block_eye_by` is `eye_of_block_by` |
| `screamerrally/sr_hud_instruments.h` (the needle and the 3Dfx sprite rows) | `common/instruments.h` | `glide_hud_y`, `glide_sprite_row`, `needle_pixel`, `software_needle_line`, `needle_points`; Rally's own instruments stay in `sr_hud_instruments.h` |
| `screamerrally/sr_hud.c`: `sr_glide_dial`, `sr_needle_put` | `common/needle.c` | `glide_dial`, `needle_put` |
| `screamer2/s2_draw.c`: `s2_half_turn`, `s2_between`, `s2_angle_between` | `common/view.c` | `half_turn`, `value_between`, `angle_between` |
| `screamer2/s2_race.c`: `s2_track_data`; `screamer/s1_draw.c`: `s1_car_ground` | `common/track.c` | `track_data_read`, `car_ground` |
| `screamerrally/sr_sound_position.h`, `screamer2/s2_sound_position.h` (two copies) | `common/series/sound_position.h` | `voice_levels`, `positional_sound` for `sr_voice_levels`, `s2_voice_levels`, `sr_positional_sound`, `s2_positional_sound` |
| `screamerrally/sr_draw_glide.c`, `screamer2/s2_draw_glide.c`: size, resampling, material state, fog table (two copies) | `common/glide/glide_material.c`, `.h` | `glide_dimensions`, `glide_resample`, `glide_material_state`, `glide_fog_table`, `glide_rgb444`, `glide_pack444`, `glide_palette_rgb`; `sr_glide_texture`, `s2_glide_texture` and `s2_glide_bank_key` stay |
| the same lines in several files of the port's own | `host/port.c`, `common/rumble.c` | `os_slot_kept` (a slot's record made at its first use), `rumble_fade`, `rumble_give` |
