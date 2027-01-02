# Engine architecture: three games, one contract

Analysis and plan of 24 December 2026, **adopted by the maintainer on the same day**
(section 8). No code was changed for it; the state of the stages is
in [ROADMAP.md](../ROADMAP.md).

**Why now.** On 24 December 2026 the maintainer set a new weight: this fork exists for Libretro
support, the original project's code layout is too far from that goal, so staying close to it is
neither a priority nor a limit. The aim is three homogeneous engines. Fidelity to the original
*games* stays the first rule.

**Source read:** `main` at `dd35aba`. Paths are under `port/src/` unless they start with another
folder. This document builds on [LIBRETRO_READINESS.md](assessment/LIBRETRO_READINESS.md), whose
counts were taken on an earlier tree; where a number was taken again today it says so.

**How to read it.** Each statement is marked by how it was obtained:

- **Read** — seen by me in the source or in a document.
- **Mapped** — from a structural map of the sources made for this document by two read-only
  helpers (function definitions, includes, searches); I checked the points the plan rests on,
  not every line.
- **Measured** — a command run today.
- **Inferred** — my conclusion. Not verified.

## 1. Summary

- There are three separate engines in the *rules*: Screamer's physics at a fixed step (1/30 s, or 1/50 by its option),
  Screamer 2's original routines over an image of the game's memory, Rally's 19 modules with the
  race in a structure owned by the caller. None shares simulation code with another.
- They are not separate in the *files*. Screamer and Screamer 2 run through one 1,585-line
  function of `main.c`; Rally's race and menu are 4,300 lines of headers compiled inside
  `main.c`; the launcher and Screamer's menu are one loop. Going from a menu to a race passes
  through environment variables and a restore of the whole program's data.
- Proposed target: one **contract** that each engine meets in the same way (content check,
  start, one frame, sound for that frame, inputs per player, save and replay, stop); one **host
  layer** that alone knows SDL, windows, the clock, files and GPU contexts; one folder and
  naming scheme for the three games; shared code only where the originals are proven to agree.
- For Libretro the contract is per frame for all three. Behind it, races and the launcher's,
  Screamer's and Rally's menus become real step functions; a coroutine stays only inside
  Screamer 2's engine, for the game's own menu routines (until stage A6, which wrote that menu
  by steps too and removed the coroutine: 3.7, 3.9). The standalone is the SDL host and
  keeps working at every stage.
- The work is large. It starts with moves that change no behaviour and are checked against a
  recorded set of pictures, races, replays and saves.

## 2. The code today

### 2.1 The program around the games

- **Read.** `main()` (`main.c:11499-11525`) loops over `session()`. A *part* of the program (a
  menu, a race) ends by returning or by `os_go()`, a `longjmp` back into `main()`
  (`main.c:545-551`); then the sound is closed and `os_state_restore()` puts every writable
  variable of the program back to its start-up value. `os_next()` only stores the next part's
  arguments (`port.c:973-981`).
- **Mapped.** What a part tells the next goes through the process environment: 60 `setenv` and
  24 `unsetenv` in `main.c`, more in the Rally headers and `s2_menu_hooks.h` (`s2m_race`,
  **read**: track, level, laps, team, car, gearbox, name as `OS_...` variables). Only a few kept
  items (window, renderer, the triangle-filler thread, kept menu and replay state) survive the
  restore.
- **Read.** `session()` (`main.c:12508-14092`) sends Rally away at once, to `rally_menu()` or
  `rally_viewer()` (`:12530-12531`), and is otherwise Screamer's and Screamer 2's: menus, race
  set-up, test switches, and one frame loop (`while (running)`, `:13295`) with both games'
  branches in it.
- **Measured today** (lines containing the text, all of `port/src`): 43,957 lines in 129 files,
  14,092 of them `main.c`; `SDL_` in 12 files (`main.c` 279, `controls.c` 130, `rally_viewer.h`
  36, `mister.c` 33, `rally_menu.h` 21, `sound.c` 10); `SDLK_` key names in 6 (`main.c` 108,
  `rally_menu.h` 39, `rally_viewer.h` 34); 712 `getenv`, 123 `setenv` / `unsetenv`; 50 clock
  reads and 10 delays; 16 `exit(`; 5 `atexit`; 68 lines of `main.c` ask which game is running.

### 2.2 By game and task

Where each task lives today (**mapped**, line ranges of `main.c` unless a file is named).

| Task | Screamer | Screamer 2 | Rally |
| --- | --- | --- | --- |
| Rules and physics | `drive.c` (player's car only, state passed in); everything else over globals: opponents `6392-6929`, collisions `6931-7102`, walls and track `4041-4126`, `5772-6000`, crashes `5579-5770` | The game's routines, `s2r_car.h` (7,903 lines) inside `s2_hooks.c`, on `s2_mem` (8 MB image); track queries answered by `main.c` (`3949-4039`, `4128-4187`) | 19 files `rally_*.c`, no SDL, no file-scope state found; `rally_session.h` |
| One step | None as a function: about 15 calls in line inside the loop (`~13700-13790`), sound and rumble among them | `s2_frame(step)` (`s2_hooks.c:2147`), wrapped by `s2_race_step` (`4666`) | `rally_session_tick_players()`, called by `rally_host_tick` (`rally_host.h:374`), which also reads the controls |
| Clock | Fixed 1/30 s, or 1/50 | The game's own step, 30 a second, or 20 or 40 by its option (`s2_hz`, `s2_race.c`) | 1/100 s ticks, counted from the wall clock |
| Race flow | `session` loop, mode DRIVE | The same loop, mode RIDE | `rally_viewer.h:470-935`, its own loop |
| Scene walk | `draw_legacy_scene` (`3451-3511`) | The same, with Screamer 2's cells | `rally_draw_world` (`3376-3449`), own projection and column filler |
| HUD | `hud_draw` (`8424-8520`), dashboard `7104-7195` | `s2_hud_draw` (`8184-8422`) | `rally_timing_hud.h`, `rally_effects.h`, `rally_instruments.h` and others |
| Menu | `menu_run` (`10551-11240`), shared with the launcher; 3D room `10158-10470` | The game's own loop `0x38540` through `s2_menu_run`; the port's plain menu, report and set-up `12163-12503` | `rally_menu.h:277`, over `rally_frontend.c` (no SDL) |
| Pause | CD player and question, states of the race loop (`7625-7730`, `8424-8520`) | `s2_pause_*` (`8050-8182`), a state of the race loop | `rally_pause_host.h`, inside `rally_viewer` |
| Replay | `replay_write/read` (`7551-7623`) | `s2_replay_*` in `s2_hooks.c` | `rally_dos_replay.h` (pure), `rally_frontend_host.h` |
| Sound | `sound_load/step/world` (`9070-9333`), called inside the step | `s2_sound_*` in `s2_hooks.c` | `rally_audio.h`, `rally_ambient.c` |
| Saves | `openscreamer.records`, `.champ`, `.replays` | `.s2champ`, `.s2setup`, `.s2choice`, `.s2records`, `.s2replays` | `openscreamer.rally.profile`, `.rally.replays`, `.rally.cfg` |

### 2.3 Common, alike, different

**Truly common — services, not game behaviour (mapped; one implementation used by all):**
the picture in memory and its globals (`fb`, `zb`, `FB_W`, `g_vh`, `g_cy` ...), the triangle
filler and its worker thread, `render_frame`, palette and material loading, the present path
(`show_pixels` to one SDL texture; 3Dfx pictures are read back into the same picture), fonts and
sprites (`hud_text`, `hud_sprite_draw`), the sound mixer and device (`sound.c`), music and CD
decoding, the controls per player (`controls.c`, `player_input.h`), file names and containers
(`port.c`), the settings file's reader, the 3Dfx back end (`render_3dfx.h`).

**Common because the original programs agree (read, each with its evidence):**
- Screamer 2 and Rally: the shadow under the car (`series_shadow.h`, looked at beside DOS in
  four software programs of both games), the car's lean (`vehicle_lean.h`, included by both),
  the two banks of CONTROLS.CFG (`controls.c:114`), Screamer 2's text layer and blend
  tables used by Rally's menu and race, and the layout of two split views (read on
  24 December in both games' programs: each view rows / 2 − 2, the second half a screen down).
- Nothing of this kind was found between Screamer and the other two beyond the services above.

**Only looks alike (mapped) — same shape, different behaviour, three implementations:**
the race loops (events, controls, step, picture, HUD, present — but three clocks), the pause
screens, the replays, the end-of-race screens, the HUDs, the menus (Screamer's are the port's
pages over the game's pictures, Screamer 2's are the game's own routines, Rally's are rewritten
services with a page loop), the progress files. Screamer and Screamer 2 sharing one loop is an
accident of history, not an equivalence: the loop asks which game it is at every step.

**Different because the originals differ:** the simulations, the artificial drivers, collisions,
clocks, camera sets, sound emitters, replay and record formats, the two-player modes (Rally's
Battle has computer cars and its own result; Screamer 2's has two cars, no mirror and no times).

### 2.4 Already independent of the host

- **Mapped.** No SDL, no global of `main.c`, state passed in: `player_input.h`, `key_state.h`,
  `rally_control_sampler.h`, all 19 Rally modules, about 25 small Rally headers of pure
  arithmetic (camera, projection, clipping, order, columns, instruments, DOS replay codec),
  `drive.c`'s step, the two 3Dfx texture converters, `render_3dfx.h`'s interface.
- **Mapped.** No SDL but file-scope state: `mesh.c`, `scene.c`, `unr.c`, `music.c`, `fmchip.c`,
  `cdaudio.c`, `s2_hooks.c` with its two headers (which also need `main.c`'s `s2p_*` and `s2m_*`
  answers).
- **Mapped.** Tied to `main.c`'s window, picture or helpers: the 15 Rally host headers
  (`rally_viewer.h`, `rally_menu.h`, `rally_host.h`, `rally_effects.h` ...), which is all of
  Rally's flow, drawing and sound glue.
- **Read.** At `dd35aba` a second host existed: upstream's MiSTer core (`mister.c`, 519 lines), reached
  through `MISTER_HYBRID` conditionals (40 lines in `main.c`, 13 in `port.c`). It refused the
  fork's Rally, 65K and 3Dfx editions and could not be built or tested on this machine. It is now in
  the tag `archive/mister` only.

### 2.5 What makes the three unequal

| | Screamer | Screamer 2 | Rally |
| --- | --- | --- | --- |
| A step function exists | No | Yes | Yes |
| State in one place | No: about 320 globals of `main.c` and the locals of `session` | Mostly: one 8 MB block addressed by numbers, plus pieces outside it (code-segment variables, seed, clock, sound slots, kept replay) and 86 `g_s2*` globals of the port | Simulation yes (one structure with borrowed pointers); host side about 120 statics |
| Menu as one loop, one picture a turn | Yes, shared with the launcher | No: 26 present points inside 23 of the game's routines | Yes |
| Engine code free of SDL | No | Routines yes; the race flow no | Simulation yes; flow no |

**Inferred.** Rally is nearest to the target, Screamer the farthest, and Screamer 2's own menu
is the one place where a step function would mean reshaping routines that were checked against
the original's order.

## 3. Target

### 3.1 Rules

1. The original games define behaviour. A move or a new boundary changes no picture, race,
   replay or save; where it must, that is a decision of its own.
2. Game code never calls SDL, reads a clock, opens a window, starts a thread or ends the
   process. It asks the host.
3. Each engine owns its state in a block the caller holds. Starting, stopping and starting again
   needs no restore of the program's data.
4. Code is shared only where the original programs are proven to agree, and the proof is cited
   beside it. Two games that look alike keep two implementations. The physics, the opponents and
   the race rules of the three engines stay separate. Any other piece is merged only when it is the
   same in the original programs **and** the reference set stays identical (decision 5 of section 8).
5. The same task has the same file name, the same entry points and the same order of calls in
   the three engines, so that knowing one is knowing where to look in the others.
6. The standalone is one of the hosts. Nothing is written for a Libretro core alone.

### 3.2 The contract

One set of entry points, met by each engine and by the launcher. Described here by what each
does; the exact types are designed in stage A4.

| Entry | What it does | Today |
| --- | --- | --- |
| **Content** | Given the data directory, says which editions of the game are present and complete, without starting anything. | `content_profile.h`, `s2_available`, Rally's memory and table checks at the head of `session` |
| **Start** | Makes an instance from: the host's services, the edition (256 colours low / high, 65K, 3Dfx), the options, and where to begin (the menu, or a given race for tests and replays). | `os_init` plus the head of `session`, `s2_race_begin`, `rally_viewer`'s set-up |
| **Inputs** | For each player, what is held (`player_sample`, already there); for menus, keys as the host's neutral codes and typed letters. | `controls_read`, `SDLK_` names |
| **Frame** | One picture's worth of the game. The host says how much time has passed, in whole units of one clock; the engine runs as many of its *own* fixed steps as its original would (Screamer 1/50 s, Rally 1/100 s, Screamer 2 its frame step) and draws into the picture the host supplies — or draws nothing when asked to run ahead. Returns where the game is (menu, loading, race, pause, replay, results) and whether it wants to end or hand over to another engine. | The body of the three loops |
| **Sound** | Mixes exactly the samples that belong to the frame just run. | `snd_render`, today only for captures; otherwise an SDL thread pulls |
| **Disc** | Another disc lies in the drive for the music, or none (3.12): the game reads its tracks again and asks for the song it wants. Called after a picture. | `s1_music_changed`, `s2_music_changed`, `sr_cd_changed` |
| **Save and load** | Writes the instance to a block and reads it back; may answer "not here" (Screamer 2's own menu). Versioned; another version or content is refused. | Screamer: every part (3.9). Screamer 2 and Rally: absent; replays restart a race from its controls |
| **Replay** | A recorded race read and written through the host's files, in each game's own format. | Three implementations |
| **Stop** | Lets everything go. After it, Start can be called again, for this or another engine. | `exit`, `atexit`, `os_state_restore` |

Options (laps, level, detail, volumes, language, the test switches) are a table of names and
values given at Start, not the process environment. The hand-over from a menu to a race happens
inside the engine.

#### The types, and what reading the three engines changed (A4, 24 December 2026)

`port/src/engine/engine.h` has the types: `os_engine`, one table of entries for each game (`start`,
`frame`, `sound`, `save_size` / `save` / `load`, `stop`), `os_start`, `os_frame_in`, `os_frame_out`.
Before they were written, each entry of the table above was held against the three engines as
they stand (**read**; the counts are **measured** on `1c29ce3`, lines of `port/src` with the call):

| Entry | Screamer | Screamer 2 | Rally | So the contract has |
| --- | --- | --- | --- | --- |
| **Start**: where to begin | `s1_part`: no argument is the intro or the menu, `build/dec/MAPn n` a race; `--shot` and three numbers for the checks | `s2_part`: the same form; which menu from the options | `sr_part`: the same form, after `/NOCHECKMEM` and `/8MEGS`; up to seven arguments in the viewer | `os_start`: the arguments as they are written, `argc` and `argv`. One form serves the three; a typed "menu or race" would mean writing each part's reading of them again, which is A5's |
| **Start**: edition and options | Asked for while running, not once: 127 `getenv` | 210 `getenv`, 12 askings of colours and renderer | 93 `getenv`, 37 askings of colours and renderer | Not arguments. The edition is `os_highcolor` / `os_renderer` and the option `OS_RES`, the options the table of `engine/options.h`: services the host answers at any moment |
| **Inputs** | 7 places take events, 1 reads the car's controls | 5 and 1; its own menu asks from inside the game's routines | 2 and 4, and 4 that ask whether a key is held | Not an entry. Keys, events and controls stay services of the host (`host_poll`, `host_key_held`, `controls_read`); a host that is called once a picture has them ready before it calls `frame` |
| **Frame**: time | The picture's time from the fine clock as seconds, a tenth at most (`frame_time`); physics in fiftieths | The same picture's turn; the game's own frame step | Hundredths counted from the milliseconds, and a wait until the next one | `os_frame_in.elapsed_us`: microseconds, the unit of the one clock, which each engine cuts into its own steps. Only for a loop that has become a step: a loop still reads the clock, and Rally's waits on it |
| **Frame**: picture | Handed over with its palette, `host_picture_put`, at 6 places | 2 places, and the 26 inside its own menu's routines that come to one of them | 4 places; none without a window (the checks' captures) | `os_frame_out.picture`: one was handed over, or none. The picture itself and its size stay with `host_picture` and `host_picture_put` |
| **Frame**: drawing left out | Possible once the race is a step | Not in its own menu, which draws from inside its routines | Possible | A switch of `frame` (`os_frame_in.draw`), not an entry of its own: an entry "draw" that every engine must answer apart from "go on" cannot be met by Screamer 2's menu |
| **Frame**: what next | A part ends with nothing (the program ends), or names the next part, of this game or -- from the launcher's pages -- of another | The same; back to the launcher from its menus | The same; back to the launcher from its first page | `os_frame_out.next`: go on, the end with its code, or another game. The part that follows inside a game is the engine's own matter |
| **Sound** | The common mixer | The common mixer | The common mixer, its Sound Blaster voices | One routine for the three, `snd_frames`; the entry hands it over, and the host's device asks the entry of the engine in hand and nothing else. A device that plays by itself asks from its own thread while `frame` runs, so the entry says who keeps the order (the mixer, with `host_sound_lock`) |
| **Stop** | `atexit` for the sound; the mark of a start in high resolution | The same | `atexit` for the sound | Lets go from anywhere. Until the state is an instance (A6) that is: the sound closed, the 3Dfx pictures let go, the program's data put back |

Where the plan above was wrong or said too little, and is corrected by this:

- **Inputs are not an entry** but a service, and so are the edition and the options: all three
  engines ask for them from the middle of their work, hundreds of times, and Screamer 2's menu
  from inside the game's own routines. Handing them in at `start` or `frame` would only store
  them where the same code would then ask.
- **Content is data of the table, and the looking is the host's.** Since 25 December 2026 each
  engine's table has its lists of containers (`os_content`: those of DATA and of GFX that must
  unpack whole, those only looked for, the optional high-resolution ones, and whether the 65K
  form asks for the second set of names). The check itself stays one routine of `host/port.c`,
  because where a game's files are and how a container is read is the host's knowledge; that
  file is compiled alone in two checks, so the host's start tells it the lists
  (`os_content_tell`) and it names no engine. It answers and never ends the process. Not there
  yet: an answer in the contract's own terms ("these forms of the game are complete") in place
  of printed text, which the Libretro host will need (C1).
- **The launcher is an engine of its own** since 25 December 2026 (`launcher/launcher_engine.c`):
  a fourth table, number 0, that only the standalone host links. The host begins with it when more
  than one game is found and none was asked for (`os_flow_due`), and a game that ends by naming it
  comes back to it; it ends by naming the game chosen. It looks and sounds as before because it
  borrows Screamer's room of letters, fonts, song and sounds as a service
  (`screamer/s1_menu_scene.h`, the files of Screamer's menu), so it still needs Screamer's files:
  a launcher with a picture of its own is a separate decision. Its loop is written as a step
  already (one picture a call, its state in a structure), behind a three-line loop until A5 takes
  the bridge away. Screamer's menu no longer knows the launcher's pages, and its keys no longer
  act on them: a cheat word typed there is not Screamer's any more.
- **Stop does not yet forget what a game keeps for itself** between its parts in the program's
  kept memory (Rally's menu state, Screamer 2's menu, race and replay records, the options a menu
  left for its race). Today a game left for the launcher and chosen again finds them, and that
  stays so. Whether a stop asked by a host should clear them is a matter of behaviour, to decide
  when a host first needs it (the Libretro trial).
- **`frame` says where the game is** only as far as an engine can tell (`OS_PLACE_UNKNOWN`
  otherwise): a loop on the bridge does not know it is "the pause".

### 3.3 The host layer

The only code that includes SDL or a system header:

- window and present (software pictures and the pictures of the 3Dfx back ends), GPU contexts;
- the sound device, pulling from the engine's Sound entry;
- keyboards and controllers turned into `player_sample` and neutral key codes;
- one clock, with a fixed mode for tests and for a core;
- the two directories (game data, written files) behind logical names;
- the command line, the options table, error messages, the end of the process;
- the one loop: inputs, Frame, present, Sound.

**In place since the first half of stage A3** (24 December 2026):

- `host/host.h` is the window, its picture, the events, the keys held and the mouse; `host/controls.h` the
  controls a car is driven with; `host/frame.h` a picture's turn in a race. None names SDL, and neither do the
  files of the three games and of the launcher. `host/sdl/` answers them.
- `engine/keys.h` has the keys and events. A key's number is Libretro's (`RETROK_`); no number of a key is
  written to a file, so settings and saves are as they were.
- A picture is handed over as the engine drew it with its 256 colours beside it (`host_picture_put`): a host
  whose screen has a palette can keep the two apart (3.6).

**In place since the second half** (the same day):

- **One clock**, `host/clock.h`: milliseconds, a fine counter with its rate, a wait. The games ask it and
  nothing else. With the computer's clock it is SDL's, read where it was read before. With `OS_CLOCK=<microseconds>`
  it is a fixed clock that stands still while the program works and moves by that much with each picture shown,
  by the time of each wait, and by a millisecond after 200,000 askings in a row (a loop that waits for time to
  pass must end). Nothing waits for the real time then. `host/clock.c` has the rules and names no SDL: a host
  without SDL gives the four `host_real_` functions, or sets the fixed clock and says when a picture was shown
  (`host_clock_shown`).
- **What the games draw by lot from the clock** — the number of a championship in Rally's menu and in Screamer
  2's plain one — is asked as `host_chance()`: the clock's milliseconds as before, and on the fixed clock the same
  plus the seed the host gave (`OS_SEED`), so a run repeats and another seed gives another draw.
- **Sound on request**, `host/sound.h`: the mixer has `snd_frames(out, n)`, which makes the next n frames at
  44100 Hz and keeps no clock of its own; the device belongs to the host. On the computer's clock SDL's thread
  asks for 1024 frames at a time, as before. On the fixed clock the program's own thread makes, each time the
  clock moves, exactly the frames of the time gone by (or whole blocks with `OS_SOUND_BLOCK`), so a picture's
  sound is a known piece of the stream: what a Libretro core hands over once a frame.
  Since 25 December 2026 the host alone opens the device, and what it plays is the Sound entry of
  the engine in hand, named once at the host's start (`host_sound_from`); the mixer hands it
  nothing and only says when the game in hand begins to have sound and when it has none
  (`host_sound_begin`, `host_sound_end`). The SDL host keeps its device open between the two
  and closed otherwise. A device open for the whole program was tried on paper and left: the
  frames are counted from the device's opening, so every recorded stream would begin elsewhere
  and with silence before it, and a thread would ask for silence while a game loads. A host
  whose device is always there does nothing at either call.
- **The options of a run**, `engine/options.h`: a table of names and values. The standalone fills it once from
  the environment variables that begin with `OS_` or `OPENSCREAMER_` and from the command line; the code's
  `getenv`, `setenv` and `unsetenv` read and write the table and nothing reaches the process around the program.
  A host with options of its own fills it from those. `HOME`, `XDG_CONFIG_HOME`, `APPDATA` and SDL's own
  `SDL_VIDEODRIVER` are still asked of the environment. A part of the program linked into a check that never
  calls `os_init` has no table and asks the host (`host_switch`). Where the switches come from is the host's
  to say (`host_switches`, `host/host.h`): the program with a window has them from the environment; the
  Libretro core takes nothing from the environment and has them from one file of the frontend's System
  directory, `openscreamer/check.txt` (lines `NAME=VALUE`, read at each load, told in the log) -- which a check
  writes (the checks' frontend: its own environment's switches) and a player does not have (since 26 December
  2026; 3.8).
- `host/frame.c` (a race picture's turn) and the frames-a-second counter name no SDL and left `host/sdl/`.
- `OS_HOSTLOG=<file>` writes a line for every picture shown and every quarter of a second of sound, with the
  hash the reference set uses (`host/log.h`). The whole reference set, run on the fixed clock with the sound taken
  in blocks of 1024 frames, gives the reference's pictures, sound, files and printed text: the set no longer
  needs a library put under the program for its clock and its sound, only for the keys and for a renderer where
  there is no screen.

- **What the program prints goes to the host** (25 December 2026, `host/message.h`). The code keeps its
  `printf`, `fprintf`, `fputs` and `perror`; in the program and the core (`OS_HOST_MESSAGES`) those names
  are the host's one way out, `host_message`. The SDL host puts the text on the terminal, on the stream it was
  written for, as before; the Libretro host gathers it into lines for the frontend's log: information for
  standard output, a warning for the error stream, an error for `host_error`. A file written to, and a part
  built into a check by itself, print with the C library.

Three traps met on the way, for whoever goes on:

- What must outlive the parts and is small must come from `os_keep_calloc` or from the host's kept block. A small
  block that a file makes for itself with `calloc` and never lets go can be turned into a static by the compiler
  (clang at `-O2` did, in the options table), and the statics are put back between the parts.
- The answers remembered by `os_getenv` (one per place that asks) are statics too: an option asked before the
  program's state is saved is answered between the parts as it was then. No option read that early is changed
  later today; A4, which ends the putting back, ends this.
- Without a screen (SDL's dummy video driver) there is no renderer, no picture is ever shown and the fixed
  clock moves by waits alone. A run that must show pictures there needs a host that takes them.

**What A4 can build on.** The contract's Frame can be told the time (`host/clock.h` is the only source, and the
fixed clock already moves by pictures); its Sound entry is `snd_frames`; its options are the table; a picture
is handed over with its palette (`host_picture_put`); keys and events are the engine's own. What is missing is
the loop itself: every part still asks for events, waits and shows pictures from inside its own loop.

What still names SDL outside `host/sdl/`, and what waits for it:

| Where | What | When |
| --- | --- | --- |
| `common/raster.c` | The second thread that fills triangles. Since 25 December 2026 the thread and the two signals it sleeps on are the host's (`host/thread.h`; SDL's answer in `host/sdl/thread.c`), the numbers the two threads share are the language's (`<stdatomic.h>`), and `raster_end` lets the thread return. `OS_ONETHREAD` does without it | Done: no SDL is named outside `host/sdl/` and `main.c` |
| `host/sdl/main.c` | `SDL_main.h`: on Windows the program starts in SDL. The file moved to its folder on 25 December 2026, when the second host came; the loop it held is `host/session.c` since, the same for both | Done |

**The one loop, since the second step of A4** (24 December 2026). `main()` starts the games, then
does one thing in a loop: a picture's worth of the game (`os_flow_frame`), and the picture on the
screen (`host_show`). No other place shows a picture. The menus and races are still loops of
their own, so they stand behind a bridge, `engine/flow.c`:

- what `main()` did before (a part, the sound closed, the program's state put back, the part it
  named) runs on one coroutine (3.7), unchanged and in the same order;
- since 25 December 2026 the loop's body is `session_frame` (`host/session.c`), which every host
  calls: the program with a window in a loop, the core once for each call of its frontend;
- `host_present`, which every loop calls where its picture is finished, no longer shows it: it
  stops the coroutine there. The host's loop shows the picture and goes on;
- `os_go` and its jump moved from the SDL host to the bridge: they are the games' own way from
  one part to the next, and now run on the coroutine's stack.

Nothing a game does changed, and the calls to SDL come in the order they came before (the
reference set records them). The events are still asked for by the loops themselves, and the
clock is still asked, not told: both wait for the loops to become steps (A5).

**Parts by steps, first of A5** (25 December 2026). The sequence of the parts (a part, the sound
closed, the program's state put back, the part it named) moved from the coroutine to
`os_flow_frame` itself, on the host's stack. A part begins there and says how it goes on: by
steps (`os_flow_steps`: its step is called once a picture and returns, with a picture handed
over, with none, or with the part over), or as a loop not yet converted (`os_flow_loop`: on a
coroutine of its own, made for that part and let go at its end). `os_go` and `os_fail` jump to
whichever is running. So a loop is converted one at a time and by itself, and an engine whose
loops are all steps makes no coroutine. What a step may not do is wait for the host: where a
converted loop showed a second picture from inside (a loading picture, a blank one), the step
returns there and goes on from that place at the next call. A step still asks the clock and the
events itself, and still waits for its own next tick where the loop did: being told the time
(`os_frame_in`) comes with the Libretro host, since on the SDL host it would move every reading
of the clock and with it the reference set.

**Rally's race, the first loop by steps** (25 December 2026, `screamerrally/sr_race.c`). The
race was one function, its state the function's own variables. They are now a record made when
the part begins (`sr_race`, memory of the part, so gone with it), and the function is cut where
it showed a picture: the beginning as far as the loading picture, the rest of the beginning, and
a turn in four pieces (the clock, the keys, the race moved on and the scene drawn; what lies over
the scene; what follows the picture shown; the turn's end), since the indexed attract race shows
a black picture before and after its emblem. The pieces keep the loop's text, with the record's
name before each variable; `sr_race_step` runs them in order as far as the next picture. A race
without a screen (a test's) is a turn with no picture, and the step says so. What every loop
needs on the way to steps, as this one showed: its variables in a record; each place a picture
is shown, a return; each way out, the same clean-up as before.

**Rally's menu by steps** (25 December 2026, `screamerrally/sr_menu.c`), the same way: the
record `sr_menu_state`, and the turn cut at its pictures -- the black ones between two pages
(one, or two in 3Dfx, as the original clears both buffers), the name's page going white and
then black, the page fading out, the page as it is -- into pieces that each name the next
(`stage`). The pieces keep the loop's text inside a `do { } while (0)`, so that its `continue`
still ends the turn. A menu without a screen (a test's script) is a turn with no picture. Rally
now makes no coroutine: both its parts begin and go on the host's stack.

**Screamer's race by steps** (25 December 2026, `screamer/s1_race.c`). Its loop already kept
what it needed in one record (`run`), so the change is small: the viewer, the sky and the order
join that record, the loop's body is `s1_race_turn` (a picture; 0 where a test leaves without
one), and `s1_race_flow` is the step -- turn, picture, the wait for the screen, turn -- then the
half second in which picture and sound go down, a picture a call too, then the result for the
menu. `host/frame.c` is cut at the picture for it: `frame_picture` before, `frame_shown` after;
`frame_fade_out_begin` and `frame_fade_out_turn`. The set-up runs on the host's
stack where the part begins; the menu, and the loading picture it shows before a race, are
still a loop on a coroutine (they became steps later the same day, below).

**Screamer's menu by steps** (25 December 2026, `screamer/s1_menu.c`). The loop had five
places that show a picture -- a screen going dark, the name and the records, a championship
stage, the pages, the tracks and the cars -- each followed by its keys and the loop's next
round. So a step is: the keys of the picture that was shown (`s1_menu_keys_...`), then the turn
up to the next picture (`s1_menu_turn`, which says which of the five it is). The loop's
variables and the function's static pictures are one record, `s1_menu_state`, the program's
own data. The part around it is a step too (`s1_engine.c`): the menu, then the loading picture
(`s1_loading_begin`, `s1_loading_step`: held for a second, a picture a call), then the race
named as the next part. Screamer now makes no coroutine either.

**Screamer 2's race by steps** (25 December 2026, `screamer2/s2_race.c`), as Screamer's: the
viewer and the sky in a record `run`, the loop's body `s2_race_turn`, the step `s2_race_flow`,
the end `s2_race_close`. It has no fade. With it `host/frame.c` loses the loop forms
(`frame_show`, `frame_fade_out`): only the pieces before and after a picture are left.

**Screamer 2's plain menu by steps** (25 December 2026, `screamer2/s2_menu_plain.c`). It was
three loops, one inside another: the page, the league's report before it, and the set-up page
called from the middle of the page's keys. They are three screens of one record now, each a
picture (`..._draw`) and then its keys (`..._keys`); `s2_menu_step` takes the keys of the
picture that was shown and draws the screen they leave the menu on. Where the set-up page is
left, the page's keys go on with what is still waiting, as they did when the call returned.
Screamer 2 makes a coroutine for one part only: the game's own menu (`s2_menu3d`), which
shows its pictures from inside the program's converted routines -- until stage A6, which wrote
those routines by steps (3.9, "Screamer 2").

**The launcher by steps** (25 December 2026, `launcher/launcher_engine.c`). Its loop was
already "a picture, then its keys at the next call" (`picture`); the loop round it is the
flow's step now (`pages`), and the launcher makes no coroutine.

**The first game behind its table: Rally, third step of A4** (24 December 2026). The host no
longer calls the bridge; it holds the game in hand by its table (`os_engine`) and calls `start`,
`frame`, `stop`. `screamerrally/sr_engine.c` has Rally's: the three entries are the bridge's,
over Rally's two parts alone; `sound` is the mixer's routine; the save entries wait for A6.
Screamer, Screamer 2 and the chooser, whose pages are still Screamer's menu, shared one table
in `main.c` until each had its own. Leaving a game for the chooser, or the chooser for a game,
now goes through the host when Rally is on either side: `frame` says which game is next
(`OS_FRAME_GAME`), the host stops the one and starts the other. The calls are the ones that were
made between two parts before, in the same order.

What Rally's table had to change in Rally: its two requests to be called at the program's end
(`atexit`, to close the sound), which were made again in every part. Stop closes the sound.

Leaving each game and the chooser by the menus' own keys gives the pictures and the sound of the
code before, and the program ends; so does a closed window, which is how every scenario of the
reference set ends, in a menu, a race or a replay. In a real window (macOS, Metal, the sound
off) each game's menu and a race ran seven seconds and ended in order when the window closed;
what the window showed was not looked at.

`OS_RESTART=<pictures>,<times>` checks stop and start: the game is stopped where it stands and
started again. Twenty times in one process, from the menu and from a race, each of the three
games ends in order; what a game keeps between its own parts (Rally: the menu's choices) stays
over a stop, as the contract says.

A race takes the processor time, cycles and instructions it took before, in the three games
(seven alternated runs each, old, new and old again). The program's end has one cost more: the
last game is stopped like any other, so the program's data, 55 MB, are put back once more,
about 27 million instructions.

**Screamer behind its table** (`screamer/s1_engine.c`, the same day), on Rally's model: the
bridge over its two parts, and over the chooser's pages, which its menu shows. So the chooser
and a game chosen there are two engines now, and the host stops the one and starts the other,
for Screamer 2 as for Rally. Its request to be called at the program's end went.

**Screamer 2 behind its table** (`screamer2/s2_engine.c`, the same day), the same way. The host
now has three tables and no part of its own for any game. The three `<game>_engine.c` have the
same entries in the same order; what differs is what each part begins with and what each game
keeps over a stop, which each file says at its head.

**No game ends the program** (the same day). Where the common code finds that a game cannot go on
(a palette missing, the graphics card refusing a picture, a chosen game's files damaged, high
resolution failing where there is nothing to fall back to) it calls `os_fail`: the player is
told, the part is left as `os_go` leaves one, and `frame` answers `OS_FRAME_END` with 1. The
host then stops the game as any other, so nothing is left to be done at the program's end and
the last two `atexit` are gone. What a player must be told goes through one service of the host,
`host_error`: on the terminal as before, and on Windows, where a program started from its icon
has no terminal, in a box; until now only two of these messages had one. What a player should
know while the game goes on (a game's audio tracks not found) goes through `host_notice`: some
seconds over the picture, never in the picture itself nor in a state -- small letters of its own
at the foot of the window's, the frontend's notice in the core. These, and the few words the port
adds inside the games' own pictures, are one table, `common/own_texts.c`, in the language of the
edition being played (the `language` of its release; the frontend's notices are in English). `exit` is left in one
place: in `os_fail` itself, for a check that runs a piece of the program without the bridge.

**The start answers, and has an end** (25 December 2026, B4). `os_init` returns whether there is a
game to run; what cannot be is told by `host_error` and leaves nothing behind. `session_open` and
`session_close` (`host/session.h`) are the program's start and end for every host: the end stops the
engine wherever it stands, ends the filler's thread, closes the window, puts the program's data back
as they were saved and gives back everything the start took -- the options with every value they had,
what `os_keep_calloc` handed out, the containers, the copy of the data. Then `session_open` may come
again in the same process and begins as if for the first time. The core does so at every load and
unload. Two things a second start showed:

- the copy of the program's data (54 MB on macOS) is asked of the system, not of `malloc`, which keeps
  blocks of that size for itself after they are freed;
- a shared library that has a variable of a thread's own (`_Thread_local`) is never let go by macOS
  when it is closed, and its data stay with it. Rally's table of easing curves was the only one; it is
  a plain static now. The sources must have none.

**The controls' rules are the program's** (the same day). `host/controls.c` answers `host/controls.h`
for every host: the keys of CONTROLS.CFG and of `openscreamer.cfg`, Rally's DOS joystick bindings, the
port's controller layout, the choices of the CONTROLS page, which button is which key in a menu, who
has which controller. A host answers `host/input.h` -- is this key held, this button, where is this
axis, which controllers are there -- and tells it what happened to a controller, getting back the keys
that go down or come up with it. A key is its place (`OS_KEY_`), an input one of `OS_PAD_`, a
controller a number it keeps while it is connected. The two versions of the SDL host were given the
same 120,000 random steps of keyboards, controllers coming and going, files and calls: every answer
the same.

A folder that holds another of the three games than the one asked for (`-game 1 -data screamer2`) is
said as such, not as a list of files missing. A window that nothing can be drawn in is an error too,
told with its cause and the other backend's name, where the game ended without a word or, in the
launcher and Screamer's menu, went on unseen; a test that asks for no screen keeps its window.

**What these steps cost, and where a routine begins** (15 to 25 alternated runs of a race a game on
a quiet machine, programs in a new order each round). The two tables: nothing that can be
measured. The end of `exit`: 3 to 4 % more cycles in the three games, with the same number of
instructions, and routines that are the same to the instruction. The cause is where the linker
puts them: an unrelated change moves every routine after it. Built with each routine on a boundary
of 32 bytes (64 and 256 give the same) the programs before and after take the same cycles, so
`port/CMakeLists.txt` now asks for that. Against the program before the tables a race takes 0.3 to
1 % more instructions and, by the median, up to 1 % more cycles in Rally and 1 to 2 % in the other
two, where two copies of one program already differ by 1 to 3 %. A comparison of speed between two
programs built without it says little below 4 %.

**The passage from a menu to a race: a typed order in each engine** (24 December 2026). It happens
inside the engine as far as a host can see: menu and race are parts of one engine, and no host is
asked. Until that day the menu told the race what to do by writing options (44 names in the three
games, most of them also the switches a tester gives, six of them read by more than one game).
Now each game has a type for it, in the same place and with the same names for the same things:

| | The order | Where it is kept | What else the menu keeps |
| --- | --- | --- | --- |
| Screamer | `s1_race_order` (`screamer/s1_race_order.h`): track, car, level, laps, mode, ghost, championship, the option word of the typed words, speech, music, a saved replay | slot 4 (`s1_kept`), with the result the race leaves for the menu (`s1_race_result`) | `s1_menu_memory`: the options page, the typed words, each page's line |
| Screamer 2 | `s2_race_order` (`screamer2/s2_race_order.h`): track, conditions, level, laps, mode, league and its random numbers, ghost, the players (team, car, gearbox, name, set-up; room for the second), the cars the game's menu lists | slot 11 | slots 5 to 10 as before; the plain menu's lines start from the order it gave last |
| Rally | `sr_race_order` (`screamerrally/sr_race_order.h`): the menu's choice (`sr_choice`), the entrants, a replay | in the menu's state, slot 12 | the menu's whole state |

The same five calls in each: `<game>_race_order_now` (the order in force, taken once by a part),
`_from_options` (what a race is told when no menu told it), `_give` (a menu's order), `_done` (the
race is left for the menu) and `_end` (the engine is stopped). The four questions this needed are
settled as follows, for now and reversibly; none is a decision of section 8:

1. **One type or three.** A type for each game. The rules of the games stay separate.
2. **A tester's switch against the menu's choice.** A switch gives the first value: to a race
   without a menu, and to a menu's line or page the first time it is shown. What is chosen in the
   menu wins from there on. No menu writes a choice to the options any more, so nothing is put
   aside and back (`OS_KEEP_...` is gone).
3. **What a game leaves behind for the next one.** Nothing. Until this day MIRRO and UPDOW typed
   in Screamer turned Screamer 2's picture, music switched off in Screamer's options silenced
   Screamer 2, and the level and laps of a Screamer 2 or Rally race became the first values of
   Screamer's options page. The two turned pictures are options of the launcher instead (MIRROR,
   UPDOWN; `OS_MIRROR`, `OS_UPDOWN`), off unless chosen: Screamer's own two bits there, the port's
   own on that model in Screamer 2 and, since 30 December 2026, in Rally (`sr_turns`).
4. **An order over a stop.** The order goes, since it belongs to one race; what the menu keeps
   stays, as the contract says. Seen from outside in one case: Screamer stopped in the middle of a
   championship race opens its menu on the main page, not on the championship's.

Options that are still the flow's and not a choice: `OS_INTRO_DONE` (Screamer's intro has been
shown), `OS_GAME_CHOSEN` (the launcher's page has been left), `OS_CYCLE_AT` (a test's count).

The putting back of the program's data between menu and race stays in any case until an engine's
state is an instance (A6).

Nothing of A4 is still open here: what follows is A5 (the loops into steps).

**Under the address checker** (clang's, macOS arm64, the whole program built with it) the short
reference set and the twenty stops and starts of each game, from the menu and from a race,
report no error. It cannot look for leaks on macOS; the system's `leaks` can, on the normal build.
After 1, 20 and 60 stops of a Rally race it finds no lost memory at the program's end, and as many
blocks in use each time (4,024 or 4,025, 72.7 MB). The memory the system counts for the process goes
from 184 MB to 189 MB by the twentieth stop and stays there up to the sixtieth: it does not grow
with the stops.
Since the numbers are the same in every build (below), the checker's build gives the reference's
pictures, sound and files as it is, with no option of its own.

**The same numbers on every system.** A race driven again from its controls, a kept state and a
game over a network hold only if every sum comes out the same to the last bit, whatever compiler,
processor or C library works it out. What could differ, and what holds it:

| What | Held by |
|---|---|
| A product and a sum joined into one operation, which rounds once (ARM always could, x86 since FMA) | `-ffp-contract=off` for the whole program (`port/CMakeLists.txt`); a pragma in `common/maths.h` for clang and MSVC when a file is compiled alone |
| Sine, cosine, tangent, their inverses, powers, exponentials, logarithms: each C library rounds its own way | `common/maths.h`: the program's own, from FreeBSD's msun (Sun's fdlibm, a permissive licence), made of exact operations. Every file includes it in place of `<math.h>` and keeps the names of C. A float's function is the double's, rounded, as the games' programs did it. Square root, `floor`, `fmod`, `lrint`, `ldexp` are exact everywhere and stay the library's |
| The width a sum is worked out in: `long double` is 53, 64 or 113 bits | The games' x87 ran at 53 bits (control word 0x127f): their sums are written in `double`. No `long double` is left, and no x87 option |
| `rand()`, the sign of a plain `char`, a `long` of 32 bits on Windows, equal elements in `qsort` | Each game's own draw; `-fsigned-char`; `int32_t` where a value could pass 31 bits; every order ends on a number of its own |
| The decoders' SIMD paths (the CD's songs as MP3) | The plain C path alone (`DR_MP3_NO_SIMD`) |

Not covered: a GPU's pictures (Metal, OpenGL), whose rounding is the card's; what is worked out
before a picture reaches the GPU is. `port/tests/maths.c` (`maths` in ctest) holds the functions to
their bits without any game data. After a change, this must print nothing that is not exact:
`nm -u openscreamer | grep -E ' _?(sin|cos|tan|atan|atan2|acos|exp|exp2|log|pow|hypot|rand)f?$'`.

**Not under Rosetta with AVX.** Rosetta (macOS 26.5.1) works out a run of instructions wrongly
that clang writes for the engine step of Rally with `-mavx` or `-march=haswell`: after `vminsd` and
`vcvtsd2ss` a register loaded again keeps its old value, and the car's engine turns at another
speed. Ten instructions alone show it, and a jump put between them that does nothing makes it right.
An x86_64 build for this check is therefore the plain one, without AVX; an AVX build has to be
checked on a real x86 processor.

What rule to follow in new code: include `common/maths.h`, never `<math.h>`; write a sum of a game's
program in `double` and round it to a float where the program stores one; `common/maths.h` refuses to
compile under `-ffast-math`.

The bridge was in one file so that it could go, and with A5 it went (25 December 2026): every
menu, every race and the launcher return to the host by themselves, a picture a call, and no
longer call `host_present`, which is removed from the host's services. One thing of the plan
changed here: Screamer 2's own menu keeps its coroutine as written, but as a service of the flow
with that one user (`os_flow_loop`, `os_flow_present`), not inside its engine -- what goes with
the coroutine is the flow's own business: where `os_go` jumps to from inside the loop, and the
loop's end when the game is stopped in its middle. What stays of `flow.c` is the sequence of a
game's parts, until an engine's state is an instance (A6).

Hosts: `sdl` (the standalone on macOS, Windows, Linux), a headless one for the checks (today's
dummy video driver and test switches), later `libretro`, and `mister` if the archived host comes back
(3.6).

### 3.4 Folders and names

| Folder | Holds |
| --- | --- |
| `port/src/host/` | `host.h` (the services) and one folder per host: `sdl/`, `headless/`, later `libretro/` |
| `port/src/engine/` | The contract's header, `player_input.h`, the picture's description, the options table, the save block's envelope |
| `port/src/common/` | Services every engine uses: triangle filler and picture, palettes and materials, fonts and sprites, containers and meshes, mixer, music and CD decoders, the 3Dfx interface. And, in `common/series/`, what Screamer 2 and Rally share by proof (shadow, lean, split-view layout, text layer, the place of a sound) |
| `port/src/screamer/` | Screamer |
| `port/src/screamer2/` | Screamer 2; its translated routines in `screamer2/routines/` |
| `port/src/screamerrally/` | Screamer Rally |
| `port/src/launcher/` | Game choice, options, the CONTROLS page; standalone only |

**In place since stage A1** (24 December 2026), for the files that existed; the old names are in
[FILE_NAMES.md](FILE_NAMES.md). **Stage A2** (same day) moved the contents of `main.c` into them and
divided `session`'s race loop by game: `main.c` keeps `main` and a `session` that calls the part of the game in
hand. Each game has `<game>_engine.c` (its parts: a menu or a race) and `<game>_race_order.c` (what a menu tells
a race, since the last part of A4), and Screamer and Screamer 2 have
`<game>_race_setup.c` (a race made ready) and the race's flow in `<game>_race.c`; Rally's flow was in `sr_race.c`
already. One place still knows more than one game: `common/draw_frame.c` calls the scene walk of the running
game. Until 25 December 2026 Screamer's menu loop also showed the launcher's pages; they have a loop of their own
since (`launcher/launcher_engine.c`, 3.2), which borrows the room of letters, the music and the sounds from Screamer's menu.
What the pages say and do is in `launcher/launcher_pages.c` and `launcher_controls.c`.

A game's folder has the name of its content in `engine/content_profile.h`, and its files begin with
the game's two letters. File names are `<game>_<task>`, and `<game>_<task>_<part>` where a task has several files
(`sr_sim_drive.c`, `common/draw_projection.h`, `s1_sim_drive.c`): prefixes `s1_`, `s2_`, `sr_`,
`launcher_`; tasks from one list, the same in each folder. An `#include` names a header by its path
from `port/src` (`"screamerrally/sr_sim.h"`), so that what a file depends on can be read in it:

| Task name | Content | Today's code that becomes it |
| --- | --- | --- |
| `engine` | The contract's entry points; the only file a host sees | new |
| `race` | The race's flow for one frame: set-up, controls, steps, camera, end | `session`'s loop (split in two), `rally_viewer` |
| `sim` | Rules and physics, one step | `drive.c` and Screamer's routines in `main.c`; `s2_hooks.c`; `rally_session.c` and its modules |
| `world` | Track data and queries | `path_*`, `track_under`, `s2p_*`; `rally_world.c`, `rally_path.c` |
| `draw` | The scene walk into the common filler | `draw_legacy_scene`, `rally_draw_world` |
| `hud` | Instruments, texts, end screens | `hud_draw`, `s2_hud_draw`, Rally's HUD headers |
| `menu` | Pages | `menu_run`, `s2m_*` and the plain menu, `rally_menu.h`, `rally_frontend.c` |
| `pause` | Pause and CD player | `cd_*`, `s2_pause_*`, `rally_pause_host.h` |
| `replay` | Recording and playing back | the three replay codes |
| `sound` | Which sample, when, how loud | `sound_step`, `s2_sound_*`, `rally_audio.h` |
| `save` | Settings, records, progress | `save_*`, Screamer 2's four files, Rally's profile |
| `test` | The test switches of that game | the `OS_...` diagnostics inside `session` and the Rally headers |

The one clash is settled: Rally's lap and split rules, once `rally_race.c`, are `sr_sim_laps.c`, and
`sr_race.h` is the race's flow, once `rally_viewer.h`.

Left for the later stages, because a move changes no code: `common/sound.c` and
`host/port.c` still mix host and services; the files of A2 share
what were `main.c`'s variables through their headers, about 280 of them, until A4 to A6 give each engine its state.

**Names inside the files, first part of A4** (24 December 2026). A function defined in a game's folder begins with
that game's prefix, `s1_`, `s2_` or `sr_`, also when only its own file sees it; so do the types that a header of the
folder shows, and its constants, in capitals (`S1_MODE_CONES`). A prefix therefore says where a name is defined. One
commit of names only for each engine, with the same machine code before and after. Outside the rule, on purpose:

- `g_` stays the mark of a variable of the whole program in Screamer, Screamer 2 and `common/`, until A4 to A6 give each
  engine its state and the variable becomes a member.
- Types, constants and variables that one file keeps to itself may go without a prefix.
- Screamer 2's translated routines stay as they are: `screamer2/routines/` with its `s2r_` names, the `FUN_` and `HOOK_`
  names that carry an address of the original program, and the names of the original's memory in `s2_sim_mem.h`. Four
  functions that those routines call keep the older `s2m_`: `s2m_malloc`, `s2m_free`, `s2m_resume`, `s2m_attract_done`.
- What `common/`, `host/` and `engine/` define has none of the three prefixes, whichever game it is for: some sixty names
  there still begin with `rally_` (the Sound Blaster mixer, the projection, the fields of the scene that Rally fills) and
  say whose rule it is, not where it is.
- Local variables, members of structures, the `OS_` switches, and names kept in files the player has are not names of
  this kind and stay.

Done for the three games. Old names lead to new ones in [FILE_NAMES.md](FILE_NAMES.md#names-of-routines).

**What more than one game uses is in the shared folders** (26 December 2026). After A2 some services of the three
games were still in the folder of the game they were first written for, with its prefix: the race's drawing sums in
Rally's `sr_draw_*.h`, the dashboard's needle in Rally's HUD, a few helpers in Screamer's and Screamer 2's files. They
are in `common/` now, with names that carry no game's prefix, and no line of them changed (the two programs' machine
code is the same before and after the move of the eight drawing headers). Two pieces that existed as a copy in each of
two games are one, each with the proof that the originals are equal (rule 4): the place of a sound
(`common/series/sound_position.h`) and what the two 3Dfx programs do alike with a material
(`common/glide/glide_material.c`). What still sits in a game's folder though another game calls it, and why, is in the
roadmap's row "Pieces that are the same in the originals"; the names are in
[FILE_NAMES.md](FILE_NAMES.md#moved-to-the-shared-folders).

### 3.5 What changes for each engine

- **Rally.** The simulation stays as it is. The 15 host headers become translation units of
  `screamerrally/` that reach the picture and the window through `common/` and `host.h`. `rally_viewer`
  and `rally_menu` turn from loops into Frame functions: their local variables go into the
  instance. Medium.
- **Screamer 2.** `s2_hooks.c` and the routines stay. The Screamer 2 half of `session`, its HUD,
  pause, cars and menus leave `main.c`. The pieces of state outside the memory block are
  gathered beside it. The game's own menu keeps its shape and runs on a coroutine *inside*
  `s2_engine`: each of its 26 present points hands back to Frame. Medium.
- **Screamer.** The largest change: about 4,700 lines of `main.c` that are Screamer's alone go
  to `screamer/`; the 15 calls of a step become one step function, with sound and rumble taken
  out of it as its results; the globals become the instance (as lists of them, not as one
  structure: 3.9 says why). Large, and to be done last, when
  the other two have shown the pattern.
- **Launcher.** Separated from Screamer's `menu_run`. Medium. Done on 25 December 2026 (3.2).

### 3.6 What a MiSTer host needs

**Read** in the tag `archive/mister` (`mister.c`, `mister.h` and the places that called them), so
that the host layer (A3) and the contract (A4) leave room for its return. Nothing here was run: the
hardware is not available. The Libretro host needs most of it too.

| Need | How the archived host had it |
| --- | --- |
| **Picture in a buffer, no GPU** | Palette numbers, one byte a pixel, and 256 colours of 0xRRGGBB beside them; no window, texture or renderer. The fork's `os_pixel` has 32 bits since the 65K colours: a 256-colour edition must still be able to give bytes and a palette, or the host pays a conversion on every pixel. |
| **Sizes** | 320 x 200, 320 x 240, 640 x 200, 640 x 240, for a 15 kHz screen. Artwork is not stretched: 240 rows show more of the scene (`g_tall`), 640 columns use the high set with every second row left out (`g_yd`). The size can change while the program runs, and the host gives the distance of the instruments from the top and bottom edge (0 to 24 rows). The test switches `OS_TALL` and `OS_WIDE`, which tried these sizes on a PC, went on 25 December 2026 with the sizes the originals lack: `g_tall` and `g_yd` are still in the shared code, always 0 and 1, and a MiSTer host would set them itself. |
| **Hand-over and timing** | One picture for each field of the screen, 59.64 a second; the host waits for the field, not the engine. An option locks to every second field. Copying may be left to the second thread, so the engine must not draw on a picture until the host has given the buffer back. |
| **Clock** | Milliseconds counted in fields, so that a picture is one field of game time however long it took. The one clock of A3 covers it if the host supplies it. |
| **Sound** | 44100 Hz stereo, mixed by the program. The music chip is in the FPGA: the host takes the register writes of `fmchip_write`, each with its place inside the block being mixed (in 44.1 kHz frames), and a loudness; the software chip is then silent. |
| **Input and rumble** | One controller with named buttons, analog steering, throttle and brake. Menu confirm and back are buttons of their own, apart from accelerate and brake. Rumble has off, on and strong (1.75 times). |
| **Options and messages from outside** | Picture size, rumble, cheats (some are switches, some act once) and the rate lock come from the core's own menu and can change at any picture; the host is told which game runs, to hide the lines of the other. The game is chosen before the program starts. Missing or damaged files must be reported as a short text, and the program ends with a code the launcher reads: end, choose again, start again. |
| **32-bit ARM, two processors** | `long` and pointers of 32 bits, `long double` of 53: the ordered sums of Screamer 2 and Rally kept `-fno-fast-math`, the rest was built with `-O3 -marm -ffast-math`, which `common/maths.h` no longer allows: the whole program's sums are ordered now (3.3). The triangle filler's second thread runs on the processor the main thread is not on. Budget: 16.7 ms a picture, all included. |
| **Memory and start** | Few and small buffers: the memory bus is shared by both processors and was the limit, more than the sums. Files come from an SD card, so only what is needed is unpacked at the start. |
| **State between parts** | SDL is linked into the program, so putting *all* data back between a menu and a race would break it: the build renamed the port's own data sections and restored those only. With the state as an instance (A6) this is not needed. |

What it switched off, and why:

- 640 x 400 and ULTRA detail: the machine cannot fill them in time.
- Rally, 65K colours, 3Dfx: added by this fork and never built or measured there. The first two can be
  tried; the third needs a GPU.
- The first page with the choice of the game, the frames-a-second counter, the resolution setting: the
  core's own menu has them.
- A far plane that came nearer when a picture was late was tried and left off, because distant objects
  came and went.

Kept in the shared code, because they help every host: filling by two threads in lanes, the filling
loop without divisions in a row, the quick path for the track's pieces, the palette fades, the small mesh
limits, the sound device at 44100 Hz, the shorter start check of the files.

### 3.7 The coroutine

**Removed on 26 December 2026** (stage A6): its last user, Screamer 2's own menu, goes by steps
(3.9), so `engine/coroutine.c`, its check and the flow's `os_flow_loop` / `os_flow_present` are
gone, and with them the open work of building it for Linux and Windows and the question of C
libraries without the contexts. Every part of the three games and the launcher runs on the
host's own stack. What follows is the record of what it was.

A routine that stops in the middle and is gone on with later, on a stack of its own
(`engine/coroutine.h`): what lets a loop that shows pictures stand behind a host that asks for one
picture a call. Written on 24 December 2026, with the system's own calls and nothing to install:

| Where | By | State |
| --- | --- | --- |
| macOS, arm64 and x86_64 | The POSIX contexts of libSystem (`makecontext`, `swapcontext`) | Built and run on arm64; the file's own check also as x86_64 under Rosetta and under the address checker |
| Linux with glibc | The same calls of glibc | **Not built here** |
| Windows | Fibers of kernel32 (`CreateFiberEx`, `SwitchToFiber`) | **Not built here** |

- **Licence.** No code of another project: the calls belong to the system's C library, which the
  program is linked to anyway.
- **Why not another way.** A second thread that is handed the turn needs no change of stacks, but
  SDL and macOS want the window's work on the program's first thread, and the loops call both. The
  small library other cores use for this (libco, ISC) would do, and is code to copy in, with machine
  code written out for each processor; so would a change of stacks of our own. Either can replace
  `coroutine.c` without another file noticing.
- **What it does not cover.** A C library without the contexts: musl, and Android before API 28.
  Apple has marked the calls deprecated since macOS 10.6 and still ships them; the warning is
  silenced in the one file.
- **A trap, met and kept in the check.** A library may list its callers by walking up the stack;
  Metal does when a command queue is made. On a stack that ends where its memory ends the walk
  runs off the end. The stack therefore ends a little below, and the room above stays zero.
- The address checker is told of each change of stack.
- **Inside the Libretro core** (3.8) Screamer 2's own menu used 33 KB of the coroutine's stack; the
  frontend's own stack held 32 KB for Screamer and Screamer 2 and 94 KB for Rally, measured on a
  painted thread of 8 MB.
- **What runs on it**, since the second step of A4: the parts of the three games and the
  launcher, behind the bridge of 3.3 -- since A5 only Screamer 2's own menu, on a coroutine
  made for it. Its stack is 8 MB, the size of a program's first thread on
  macOS and Linux, of which only what is used becomes real memory. Measured with `OS_FLOWLOG=1`
  over twenty seconds of each game's menu and of a race, under the reference set's recorder:
  31 KB in Screamer, 31 KB in Screamer 2, 140 KB in Rally. In a real window, drawn by Metal: 66 KB
  in Screamer and in Screamer 2, 140 KB in Rally.

### 3.8 The Libretro host

`port/src/host/libretro/`, since 25 December 2026; at **stage C1: the three games in software**,
in development. `cmake -DOS_LIBRETRO=ON`
builds the engines with this host in place of `host/sdl/`, as one shared library
`openscreamer_libretro` that needs no SDL, with its `openscreamer_libretro.info` beside it; without
the option the build is the program's, unchanged.

| File | Answers |
| --- | --- |
| `libretro.c` | The Libretro API; the hosts' one loop (`host/session.h`) in the calls a frontend makes: `retro_load_game` is the program's one start and the engine's Start, `retro_run` one picture's worth (inputs, Frame, the picture, that picture's sound), `retro_unload_game` the engine's Stop |
| `window.c` | `host/host.h`: the picture handed over, the events and the keys held; no window |
| `clock.c` | The four `host_real_` calls; the program itself runs on the fixed clock |
| `sound.c` | `host/sound.h`: the frontend's device is always there, the adapter pulls |
| `controls.c` | `host/input.h`: the RetroPads, their motors and the keys' names; the rules are `host/controls.c`, the program's |
| `thread.c` | `host/thread.h` by POSIX threads |
| `link.c` | `host/link.h`, the packets to and from linked machines, by the frontend's netpacket interface (`host/sdl/link.c` answers that there is nobody) |
| `content.c` | What was loaded, and which game it is: the one place that decides it |
| `options.c`, `libretro_core_options.h` | The Core Options: from the frontend's values to what the program is told; the definitions and the standard template's registration |
| `disc.c` | The frontend's Disc Control, over the drive of 3.12 |
| `core.h` | The one block that holds everything of the adapter's that changes |
| `openscreamer_libretro.info.in` | The core's info file, written beside the core with the source's version |
| `libretro.h` | The API's header, copied from libretro-common (MIT, its own notice) |

- **Time.** The program runs on its fixed clock and each `retro_run` moves it by exactly one
  picture's time, 20,000 microseconds; the core declares that rate (50 pictures a second) and
  44,100 Hz. Fifty is the most Screamer and Screamer 2 show, and the port's choice for Rally, which
  may show up to a hundred: each takes a picture's time from a clock of
  1/100 s (an event of the sound library's timer) and first waits for ticks of it, two in Screamer
  (`0x1fc30`: race, introduction and menu) and in Screamer 2 (`0x4cd24`, in its 3Dfx program too),
  one in Screamer Rally (`0x400a4`), whose step is never under 0.02 s; none waits for the screen but
  the two 3Dfx programs, which also hand each picture over at the retrace of a card opened at 60 Hz.
  At fifty a picture is one step of Screamer's race (3,000 pictures of 3,000 measured), and
  Rally's race goes at 1.10 times the clock, as on a machine of its day -- at 59.9988, the rate
  until 25 December 2026, Screamer drew one picture in six without a step and Rally went at
  1.21. Screamer 2's race, 30 frames a second (17.7 until 31 December 2026) drawn in between, is the same at both. With a window
  Rally would go faster still on a faster screen, twice at a hundred pictures a second; there the
  port waits for two ticks, as the other two originals do (`SR_CLOCK_WAIT`). A wait a part made on its way to the picture has moved the clock already
  (`host_wait`): it is taken off the picture's time, and what was waited beyond it is owed -- the
  next calls show the same picture again without asking the engine. The sound is asked for one
  picture's time at every call, 882 frames, counted from the calls so that none is
  lost or made twice. For this `host/clock.h` got two entries: the fixed clock on by so much, and
  back to its beginning when a game is loaded.
  **Frame Rate** (`host_frame_rate`, `host/clock.h`) is above all this. At 60 all three games have the steps
  they have at 50 and are drawn between the last two of them: a call moves the
  clock by a sixtieth of a second and has 735 frames of sound, and `host_show` holds a window to sixty. Screamer 2's race has 30 frames a second at every rate and always
  was drawn between two (`s2_race.c`). Screamer (50 steps a second) and Screamer Rally (a frame each two ticks of
  0.01 s) do it in one place, `common/between.h`: before a step the moving objects are noted as they stand, with the
  camera, and a picture puts them on the way and back again, so that the race never reads a place in between. Rally's
  cameras had where they stood before in their own record and are drawn by that. Nothing is drawn on the way
  across a change of camera, a car put back, a race begun again, or a puff of smoke in an old one's place. What is noted
  is in a game's state, whose version it raised to 7: run-ahead and rewind give the same pictures. (The
  first 60, before 27 December 2026, was another: Screamer's and Screamer 2's steps of 50 run 1.2 times faster, Rally's one frame each tick.) At 30 a call moves the clock by a thirtieth of a
  second and has 1,470 frames. A replay of Rally runs the steps it was
  recorded with, against the time that passes. *Screamer Rally: Physics* (`rally_physics`, `sr_race_steps`) gives
  Rally's race 50 frames a second of two ticks, 40 of two and three, or 30 of three, three and four, whatever the pictures are, by
  the same drawing between two of them; at 50 the race then waits for its pictures' two ticks itself, and at Frame Rate 30 a
  picture may have two frames, one after the other (`SR_FRAME`). *Screamer: Physics* (`screamer_physics`, `s1_race_rate`) sets the
  step (`g_step`, `s1_drive_rate`): its easing row, the timer's counts and every effect follow it, and a replay holds the pace of
  each of its steps. *Screamer 2: Physics* (`screamer2_physics`, `s2_hz`) is the frames a second of Screamer 2's race, 20, 30 or 40; each
  frame is written with its time, so replays and ghosts keep their own pace. The length of a call that is no whole number of
  microseconds follows from the clock itself (`picture_us`), so a state says all. A change is told with `SET_SYSTEM_AV_INFO`, and the rate is not in a
  state. With a window, at 30 `host_show` waits for a picture's place.
- **The adapter's own data.** The core is one image, and the restore between a game's parts puts
  the image's data back: a plain static of the adapter's goes back with it. Everything that changes
  is therefore in one block from the C library, whose pointer is set before the state is saved. A
  counter kept on purpose as a plain static shows the restore reaching the adapter: put back six
  times in a run from the menu through two races.
- **Content** (`content.c`). One file: a zip of the game's folder, an image of its disc, an archive
  of its versions (3.11), or, for a folder the program with a window plays from, an empty `.openscreamer` file in it.
  A frontend names a playlist's line, the saves, the save states and a game's
  own options after it. The game is known by what is in it: the containers that tell a game apart are
  the engines' own lists (`os_content`, through `session_look`), so a name says nothing. A plain
  zip is what other cores for games that are folders take (DOSBox Pure, EasyRPG). The placeholder stands for
  a folder and no more (the maintainer, 30 December 2026: before, also for an archive), and
  from there on a folder and a zip of it go the same way. Nothing
  loaded: the one game in `openscreamer` of the System directory, a file or a folder by the game's name; none or
  more than one is said, since the program's launcher is not in the core. What the choice is lives in
  that one file: another rule replaces `core_content` and nothing else.
- **The program's start in the core's words.** The start's messages are the program's ("-data
  DIR"); while it starts the adapter keeps them from the notices (`host_error`), and a refusal is
  told again as the core's: which files are missing or damaged goes to the log, one line to the
  screen.
- **Files.** `<Save>/openscreamer/<game>` is the program's home for the game in hand; nothing is
  written in the game's folder, and the screenshot key is not passed on.
- **Core Options** (`options.c`). The launcher's RESOLUTION, COLORS, RENDER, BACKEND, MIRROR and UPDOWN lines,
  each game's version, Screamer's music and the motors. An option that is not of every game is named
  by its games, and none is hidden for the game that is loaded. Resolution, colours, the render mode and its back end are a start's, as in the program, and wait for a restart: the games
  read the size at every part, but Screamer 2's own menu keeps its whole memory, made for one size,
  over a race. Resolution's default, Auto, is the program's own for a game without a settings file:
  640x400 in Screamer Rally, 320x200 in the other two. The colours, the render mode and its back end have the best picture as their
  default: 65K, 3Dfx where the build has it, Vulkan where the build has it and OpenGL elsewhere; the launcher likewise but for the
  back end, Metal, as the program has no Vulkan (on macOS that is MoltenVK, over Metal). A version without the files falls to the best
  it has with a notice: the launcher by `os_select_game_fit`, while `-renderer` and `-colors`, asked for by name, still fail. The picture's turns are read by the next race. What a game's files cannot give is
  said in a notice at the start, and the game runs with what it has; nothing changes in silence.
- **Detail** is one option for the three games, in step with the line of the running game's own menu: `host_detail_told`
  tells the game that the player changed the option, `host_detail_chosen` tells the frontend what was chosen in the menu,
  by `RETRO_ENVIRONMENT_SET_VARIABLE` (after cannonball-libretro-modern's menu, by the same maintainer). Where a frontend
  has no such call the option stands alone and the menus have no DETAIL line. The line is in a state: one loaded sets
  the option back to it, unless the player changed the option since. A race keeps the level it began with.
- **Reset** is the game closed and opened again with the same content and the options as they are
  now; closing and opening again leaves the process as it was (memory level after a few cycles).
- **3Dfx** (stage C3, 27 December 2026). *Render Mode* and *3Dfx Backend* start Screamer 2 or Rally with
  `-renderer 3dfx -backend opengl|vulkan|cpu`, the program's own switches (it has no Vulkan itself), and the engines do what they do
  with a window: the same calls of `render_3dfx.h`, 640 x 480, menus and races, the card's picture read
  back and the flat things painted over it. Below `glide_gpu.h` it is the program's drawing too.
  - *OpenGL* is one file for both hosts, `glide_opengl.c` with its shaders. The context and the
    functions come from the host by the four calls of `glide_gl_host.h`: the program's private context
    (`glide_gl_private.c`), or here the frontend's (`host/libretro/gl.c`). It is asked for in
    `retro_load_game`, the one moment the API has for it, and only when 3Dfx is to be drawn by OpenGL.
    The frontend makes it after the load and may take it and give another at any time (full screen, another
    frame rate): what was in it goes with it (`glide_context_lost`), the fog registers are carried over, and the next picture
    makes the rest anew. The drawing leaves OpenGL's defaults after every use, nothing bound. The
    finished picture, whoever drew it, is copied into the frontend's buffer: with a context
    RetroArch takes no picture from memory.
  - *Vulkan* is `glide_vulkan.c`: OpenGL's order of draws and its shaders, `glide.vert` and `glide.frag`,
    made into SPIR-V words in `glide_vk_shaders.h` by `tools/glide_spirv.py`; the header is in the
    repository, and the build stops if the shaders changed after it. Vulkan 1.0 without extensions or
    features; its functions come by name, no library is linked, and a build needs Khronos' headers
    (`vulkan/vulkan_core.h`): without them it has no Vulkan, and says so. The device is the
    frontend's (`host/libretro/vk.c`), by the rules of the OpenGL context: asked for at the load, lost and
    given again at any time. The finished picture is shown by `set_image`, one image for each sync index.
    A draw that reads the pixel it writes over has it as the pass's input attachment, after a
    barrier wherever OpenGL has its texture barrier. *The program does not have it*: on macOS it
    has Metal, and Vulkan there is MoltenVK over Metal, a library more to bring along for the same picture.
    The drawing asks its host for a device through `glide_vk_host.h` and holds nothing of the frontend's, so
    that the program on another system can use it. `tests/gpu_backends.c` checks it too, where the
    computer has a Vulkan (`tests/vk_device.h`).
  - *CPU* is `glide_soft.c`: what the two games ask of the card, by the sums of the shaders in whole numbers,
    filled by strips on up to four threads, the same picture with any number of them. It asks the
    frontend for nothing.
  - *The 3dfx logo* (`common/glide/logo.c`) is a part of its own before a game's first (`logo_part`, asked by
    `sr_part` and `s2_part`), and it is on the CPU card whatever draws the game: its strips and faces go over each other
    one by one, which a graphics card has to stop for (200 ms a picture with OpenGL, 2 ms with the CPU).
    `fill_shaded` in `glide_soft.c` is its filler, apart from the games'. The file is where
    `host_system_dir` says.
  - What was chosen refused at the load: the next draws, from Vulkan to OpenGL to the CPU. A context that
    comes without what is needed: the CPU, since another can be asked for only at a load. A Restart
    that asks for a context after a load without it, or with the other: what is there goes on. A notice says
    each, and the option keeps its value.
  - Metal is not here: `OS_GPU_METAL` is the program's, since RetroArch gives a core no Metal context
    (1.21, 1.22.2).
  - *Run-ahead's second instance* is a copy of the core whose pictures are to be shown, and the context is
    the first one's: RetroArch 1.22.2 (nightly of 9 October 2026) refuses the copy one, 1.21 says yes,
    never makes it, and ended. So a copy loaded beside one that has the context refuses its game, and
    RetroArch runs ahead with the first alone; beside one without the context it asks for none and draws by the
    CPU. The first tells by a variable of the process's environment, from its load to its unload
    (`core_mark`, with the process's number); `front --second` checks it.

  Of the card a state holds its fog registers alone, which the next picture begins
  with (`glide_state_list`), and beside them the picture's rows (Rally's 3Dfx menu goes from 400 to
  480); textures are made again from the files, every picture is drawn whole. So a state goes from one back end to
  the other. On systems where the program has no 3Dfx the core has none either, and says so.
- **What the core is not.** No launcher. Not released.
- **The controllers.** A frontend does not say whether anybody holds one: a port counts as connected
  from the first time something is pressed on it, with the ports before it, so that port 1 is always
  the first player's. A motor goes on until the frontend is told otherwise: the core stops it when
  the game has said nothing for a second, and when the game is unloaded. With the Gamepad Rumble
  option off the motors are told nothing but to stop, and the game goes on as before; the program's
  controllers do the same with the launcher's RUMBLE (`host_pad_rumble`). Each button's
  meaning is told for two ports (`core_pads_tell`).
- **The keyboard twice.** A frontend's default keyboard binds make RetroPad buttons of keys the
  games use themselves (Z, X, A, S, Enter ...): the game would get the key and the button's key.
  A key the keyboard already holds is not made again by a button; the rest is the frontend's Game
  Focus, which the registered keyboard callback lets it turn on by itself. F5, F11 and F12 are the
  frontend's.

What the trial measured, and what it showed the contract and the host layer still lack for a
core, is in [LIBRETRO_READINESS.md](assessment/LIBRETRO_READINESS.md), section 8; stage C1's
checks are its section 9.

### 3.9 A game's state, kept and put back (A6)

Stage A6, begun on 25 December 2026 with Screamer, ahead of the order of section 5: the maintainer
wants save states, fast forward and rewind to judge Screamer's driving, and states made by
replaying a race (B6, C2) would give no rewind and be thrown away afterwards. **Screamer has its
states since 25 December 2026, Screamer 2 and Screamer Rally since the 26th ("Screamer 2" and
"Screamer Rally" at the end of this section), with one format, one set of helpers and one
check.** This
section was written as the design before the code and says where the code came out otherwise.

**What was measured first.** `OS_IMAGE="<picture>:<file>,..."` writes everything the program can
write into a file at a chosen picture: its writable sections, every block a part allocated, every
block that is kept (`os_image_dump`, `host/port.c`). `tools/state_image.py` holds two such files
against each other and names the variables they differ in; a word that is an address in both and
points at the same place is not a difference. Nineteen of Screamer's scenarios of the reference
set (menus in both sizes, the intro, races by keys, by the robot and on a controller, a whole race
with its results and replay, a crash, the special modes, a championship and its resuming, a kept
replay) were each cut at nine pictures:

| | |
| --- | --- |
| Writable variables of the program without 3Dfx | about 930 names, 56 MB |
| Of them, changing while a part of Screamer runs | 218 names in 46 files, 8.8 MB |
| The same without what a picture is drawn with and thrown away (the triangles' queue, the faces' list, what was seen of an object, the host's picture) | about 180 names, 4.3 MB, of which the menu's structure is 3.8 MB and most of that its pictures |
| Blocks that change | the picture and its depths, the race's record of controls (1.7 MB, filled as the race goes), the moving objects' corners |
| Variables holding addresses that change | five: the FM chip, the song in hand, the music's tracks, the mixer's voices, the triangles' queue |

So Screamer's state is small and scattered: a few thousand bytes in forty files, two large
pieces, five places with addresses.

**What state is.** Everything the next picture and the next sound depend on that the files and the
start do not give again:

- where the game is: the part in hand with the arguments and the marks it was begun with, the
  marks as they stand, what a menu tells a race (`s1_race_order`);
- the part's own variables: the menu's page, choices and motion; the race's cars, clocks, laps,
  markers, props, smoke, camera, results, record of controls and replay; the pause and the CD
  player;
- the sound: the mixer's voices and filters, the music's player, the FM chip, what the race's
  sound was told;
- the clock (the fixed one's time) and each random draw;
- what the game holds of its files in memory (records, name, championship, settings), and the
  keys and buttons as they are held.

**What is not state.** Every other writable variable is of one of three kinds, and
`tools/state/not_state.txt` names each one that two runs standing at the same place may differ
in:

- *drawn*: what one picture, or one call's sound, is made with and does not outlive it (the
  triangles' queue, the depths, what was seen of an object, the name of the file being opened);
- *cache*: work kept for the next time with its own check of when it is stale, a check that
  still holds after a state is loaded because it compares what the work was made from (an
  angle, the palette's sum) or a mark that no state sets;
- *host*: the host's and the C library's own, and addresses of such memory.

Models, textures, tables, palettes, sounds, songs and pictures read from the game's files are
none of these: a part's begin reads them, the same in every run, and they do not change after.

**The form.** A module that has state lists it in one routine, `<module>_state_list`, in a
fixed order, and the same routine serves for the size, for writing and for reading
(`engine/state.h`, written once for the three games):

```c
void s1_player_state_list(os_state *io)
{
    os_state_var(io, g_pc);
    os_state_var(io, g_susp);
    ...
}
```

A variable inside a function that is state moved to the file's top so that it can be listed. A
place that holds an address is written as what the address means, never as the address:
`os_state_row` (which row of a table), `os_state_place` (how far into a block), `os_state_self`
(a record with addresses of its own parts: the FM chip), `os_state_outside` (a record with
addresses of things its part's beginning gave it: they stay as the beginning set them),
`os_state_block` (the bytes an address points at, or nothing); what has no such meaning is written by its module as a number (which
page's lines the menu shows, which song is in hand). An engine names its modules' routines in
one table (`state_pieces` in `s1_engine.c`) and `engine/flow.c` writes them into one block:

- a head: a mark, the format's version (`OS_STATE_VERSION`), the game, the edition (colours,
  size, render mode; none in a state from before the first part, which chooses them; a core that is
  given a state before its own first picture, as RetroArch's second instance for run-ahead is, tells
  what its first part would take: `res_asked`), the content's identity
  (taken from the files a game is known by), the number of pieces, the block's length and a sum
  of what follows;
- one piece a module, each with its name and length, so that a block that does not fit is
  refused by the name of what differs. The first piece is the flow's: the arguments, the marks
  and the inputs the part in hand was begun with, the marks as they stand, the part that was
  named to follow.

Whole numbers of fixed size in the order of the machine the three systems share (little end
first), every byte set. `os_malloc` gives cleared memory since this stage: what a part does not
fill of a block is then the same in every run, and a block can be written whole.

**The picture.** `fb`, the picture a part draws into, is state only while a part says so. A part
draws its whole picture anew for each one it shows: every case of the check, run with the
picture spoilt as soon as it was shown, differed from the plain run in two places only -- the
loading picture, which stands a second, and the half second in which a race's last picture goes
dark. Those two say `picture_stands()` before the picture they keep is shown, and from there to
the part's end the picture is in the state; anywhere else its room holds zeros. The reason is
what a frontend's rewind keeps, which is what differs between one picture's state and the
next: with the picture always in the state that was 130 KB of every race picture, 50 KB once
`os_state_planes` wrote it byte place by byte place, and 3 KB without it. The room is the
largest picture's (640 x 480, four bytes a pixel) whatever the size in use: a frontend asks a
state's size before the first part has chosen the picture's, and the size must not change after.

**Loading.** A block is looked at whole before anything is touched (`os_state_fits`): the mark,
the version, the game, the content, the edition, the length, the sum, every piece's name and
length, and the same for the inputs inside the flow's piece. A block that fails any of these is
refused with a notice that says which (`os_state_refused`) and the game goes on as if nothing
had been asked: the check loads ten wrong blocks into a running game (cut short,
empty, a byte changed in the middle and at the end, another version, game, edition and content,
not a state, a state made in the game's other picture size) and holds the run against the one that was never
asked. Before the first release the version goes up with every change of a list and older
states are not read.

Then, if the part in hand was begun with what the state's part was begun with (arguments,
marks, inputs), the listed variables are copied back and nothing else is touched: the case of
rewind and of running ahead. In any other case -- another part, another race, another run of
the program -- the part in hand is ended as between two parts, the state's inputs are put back
(for Screamer what the menu and a race keep for each other, and the settings: what a part's
set-up reads), the state's part is begun from its arguments and marks, which reads its files as
any start does, and then the variables are copied in. While that part is begun nothing is
written (`os_writes_held`). A part whose beginning takes more turns than one -- Rally's race is
made ready in steps, with its loading picture shown between them -- says where the beginning
starts and ends (`os_flow_beginning`); a state holds how many turns into it it was made, and
the part is begun again as far as that, or to the beginning's end for a state from after it.
The one failure left after the look is a part that cannot be begun
again because the game's files have gone since the start; the game then ends with a message.

A state can also be asked before the first picture, when no part is begun: RetroArch's rewind
keeps one then, as the oldest of its history. Such a state says that nothing is begun and holds
the marks, the inputs and the lists as they stand; loading it ends the part in hand as between
two parts, sets the listed variables back (the clock and the random numbers among them) and
leaves the flow as the start left it, so that the next picture begins the first part again. It
has no edition and fits whichever picture size the game was started with.

**The game's own files.** Records, the name, the championship, the settings, kept replays and
ghosts are files in the Save directory, written by the game when it saves, as a console's game
writes its memory card. They are not in a state, and loading a state writes none of them (the
check holds the folder's files, sizes and times before a load against after). What follows a
state therefore depends on the state *and* on those files as they are: Screamer reads its
records and championship again when a menu or a race begins and before it enters a race's
result, and writes them from memory in between. For a player:

- a record or a setting written after a state was made stays when that state is loaded -- the
  game finds it at the next menu or race;
- what the game holds in memory until then is the state's: a championship in hand goes on from
  the state's stage, and its next save replaces a later one;
- going back over a moment the game saved in (rewind) does not take the save back, and pictures
  made ahead (run-ahead) may save a moment early. The one thing seen of it: the intro's track
  goes round the six by a number in the records' file, so the next intro can be the one after.
  Rewind held back to the session's first picture is that case: the game begins again as a new
  start on the files as they then are (in RetroArch the session went on, picture for picture, as
  a plain start whose records' file named that track).

That is the way of the cores whose games write their own files or cards (the card of a
PlayStation core, the disk of a DOS one are outside a state); the cores that hand the frontend a
battery memory have it inside the state instead, and RetroArch's "Don't Overwrite SaveRAM on
Loading Save State" is for those. Putting the small save files inside the state -- everything
that follows a state then follows from the state alone, and an older state brings older records
back -- is the other way, open as a decision of the maintainer (roadmap). Until then
`tools/state_check.py` treats the Save folder as part of what a state is kept with: it copies
the folder beside each state and puts it back before the state is loaded, in another process
and in the same one, as a person who keeps both would.

**Where.** In every part of Screamer -- intro, menu, loading picture, race, pause, results,
replay -- since all of them are steps. The size is one number for the game, the same in every
part and in both picture sizes, as rewind and run-ahead need.

**Size and time, measured** (Screamer, an M-series Mac, 25 December 2026; the test frontend
alone on the machine, then RetroArch 1.21 apart from the user's):

| | |
| --- | --- |
| A state | 12,509,408 bytes, in 320 x 200 and in 640 x 400 alike: 8.2 MB the two time-attack recordings, 1.7 MB the race's record of controls, 1.2 MB the picture's room, 1.4 MB everything else |
| Keeping one | mean 2.7 ms, longest 4.4 ms, over 3000 pictures of a race |
| Loading one into the part it was made in | mean 5.2 ms, longest 6.5 ms; the one from before the first picture 7 ms |
| A picture of that race, for comparison | 0.5 ms |
| What differs between one picture's state and the next, as a rewind keeps it | in a race 2.7 KB (at most 6.4 KB); over a whole round with its menus 13 KB, in 640 x 400 47 KB (the menus' share was not looked into) |
| RetroArch, a race shown as fast as it goes | 8.3 ms a picture, which is its display's rate; the same with rewind and with run-ahead on a second instance; 12.0 ms with run-ahead of one picture, 12.7 ms of two. All of them inside a 60th of a second |
| How far back rewind goes in a race, RetroArch's own buffer size (20 MB) | 48.7 s, to the race's start, when asked 50 s into it; 14.7 s when asked 70 s into it |
| The same with 30 MB, with 40 MB | the whole 99 s; the whole 60 s that were asked |

RetroArch keeps the room of one whole state free in its buffer, which leaves 8 MB of the 20 for
history: 54 s of a race at 2.7 KB a picture. The two figures at 20 MB fit a history that starts
over when the buffer comes round and holds less than two states (RetroArch's code was not
read for it). A buffer of two states and what the wanted time needs -- 30 MB and more -- does
not: Settings, Frame Throttle, Rewind, Rewind Buffer Size (roadmap, "Smaller states, a
longer rewind").

Since 26 December 2026 a state of Screamer is 8,189,504 bytes: a frame of a time attack's
recording keeps six numbers of how the car stood (the wheels' turn and steer, the body's
pitch, roll and drop, the reflections' place) where it kept the whole record of the car's
pose, 64 bytes a frame for 136, and the two recordings are 3.8 MB for 8.2; they are as long as
before, and the ghost is drawn from the same numbers (the nine cases and the reference set's
time attacks). Kept in 1.8 ms, loaded in 3.5 ms. With RetroArch's own buffer rewind went back
34 s when asked 130 s into a race: being under 10 MB did not give the buffer's whole room to
the history, which at 2.7 KB a picture would be a minute and a half.

**How completeness is proved.** Not by reading the code for what was forgotten.
`tools/state_check.py` runs the cases of `tools/state/cases.py` (for Screamer nine: a round of
intro, menu, race, PLAY AGAIN? and menu again; the intro left to its end; a championship with
its results; time attack with its ghost; cone carnage; a race with a crash and the CD player;
a whole race by the robot with its results and replay; 640 x 400; a controller) through the
core under a small frontend of its own (`tools/state/front.c`):

1. *Two runs, held against each other.* One run goes from the start to picture M and keeps a
   state at each picture N of the case's list. For each N another process -- started in another
   race, so that its memory is not the run's -- loads the state and goes on to M. Their pictures
   and sound from N to M are the same, the files they leave are the same, and their images at M
   (`OS_IMAGE`) differ in nothing but what `not_state.txt` names. Any other variable is printed
   by name with its size: a piece of state that is in no list. The first whole run of the nine
   cases named eleven that way and the second two more; each is now in a list or written down
   with its kind.
2. *Poison.* At every load the loading process fills all that is *drawn* with a pattern
   (`OS_STATE_FILL`): the pictures stay the same, so nothing depends on it. And the whole case
   is run once more with every picture that is not said to stand spoilt as soon as it was shown
   (`OS_PICTURE_FORGET`): a part that reads its last picture without saying so shows other
   pictures than the plain run.
3. *The same process.* For every N, and for the state from before the first picture, the run
   goes on 150 pictures and comes back (rewind's case); a state is made and loaded around two pictures run ahead, at every picture; a state
   is kept at every picture.
4. *Refusals,* as above, and no file written by a load.
5. *In RetroArch,* apart from the user's: a state kept and loaded from its menu, loaded again
   after RetroArch was closed, rewind, run-ahead of one and two pictures in the same instance,
   as preemptive frames and on a second instance (the two cores' logs each), each with its
   pictures held against a run without them (the core's `OS_HOSTLOG`, by the game's clock);
   rewind held back to the session's start; how far back the rewind's buffer reaches in a race.
6. *The reference set* stays equal: the lists change nothing that runs.

The short form (`--short`: the round's eleven states, each loaded in another process, and the
round with its pictures spoilt) is a test
of the core's build: `ctest` there runs it and names a variable that was added to the game and
to no list; it is skipped where the games are not found. The format and its helpers have their
own test without a game (`port/tests/state.c`).

**Screamer 2** (26 December 2026). The same format, helpers, check and limits; what is its own:

- *The game's memory is one block.* The converted routines work on `s2_mem`, 8 MB that stand
  for the DOS program's memory. A state holds one constant room of it, 4.5 MB
  (`S2_STATE_ROOM`): the program's data and stack and what it allocated, in three forms the
  piece tells apart -- a race, the menu, the menu kept while its race runs. What the game
  reads from its files into that memory (models, textures, tables) is in there too: it is
  the game's own memory, the routines write into it, and telling the read from the written
  would need every routine known. The port's own tables beside it (materials, the track,
  sounds) are read again by a part's begin, as in Screamer.
- *The menu by steps.* The game's menu is loops within loops inside the converted routines,
  showing a picture from 26 places; until this stage it ran as a loop on a coroutine, whose
  stack cannot be in a state. Each routine on the way to a picture now returns there and is
  called again to go on (`S2M_SHOW`, `S2M_CALL`, `S2M_END` in `s2_menu.h`): where it stands
  and the numbers it holds across the picture are in a record of its own, and the records
  are bytes of the state. Nothing of the menu is on the machine's stack between two
  pictures. The reference set's 87 Screamer 2 scenarios showed the same pictures and sound
  after each batch of routines and after the coroutine was taken out.
- *What the menu has read.* A room's models, the material libraries a page loads on top of
  them and the menu's sounds depend on where the menu stands, not on the part's arguments. A
  state names them (the room, the libraries in order, the sounds' table) and a load reads
  again what differs from what is in memory -- nothing, in rewind's case.
- *The network game* (`s2_link.c`; Screamer's in its kept record, `s1_kept.link`) is in no list of its own: its record is one of the
  program's kept blocks, and a state is refused while machines are linked.
- *The port's plain test menu* (`OS_S2PLAINMENU`, from before the game's own menu was in) is
  a loop's worth of variables in no list: while it is on the screen a state is refused with
  a notice. A race started from it has its states.

| | |
| --- | --- |
| A state | 6,864,176 bytes in every part and both picture sizes: 4.7 MB the game's memory, 1.2 MB the picture's room, 0.5 MB what the menu keeps over a race, 0.4 MB everything else |
| Keeping one | mean 1.5 ms, longest 2.2 ms |
| Loading one into the part it was made in | mean 3.0 ms; 45 to 62 ms the few times a room's files are read again |
| What differs between one picture's state and the next | in a race 1.2 to 2.9 KB; in the menus 3.6 to 12.8 KB |

In RetroArch (26 December 2026, the core built from the published commit, apart from the
user's): a state kept and loaded in the menu, in a race and with two players on one screen,
the menu's state loaded after RetroArch was closed, rewind in the menu, run-ahead of one and
of two pictures from the menu into a race and of one with two players show the pictures of a
run without them. With RetroArch's own rewind buffer (20 MB) rewind went back 51.7 s of a race
when held for 125 s.

The check's cases for Screamer 2 are eleven: a race by keys with the pause, a whole race
with its end screen and replay, two players, time attack with its ghost, a league race in
640 x 400 and 65K colours; and from the game's menu: its pages, rooms and settings, an
arcade race from the menu and back with the results, a league in 640 x 400 with its report,
the two players' pages and their race, the attract race, the MULTIPLAYER page. What the
first runs named and what became of it: the menu's view and see-through tables (state); a
closed file's record that kept its length (cleared); two caches of the drawing that were
keyed by a piece's number alone and went stale from one room to the next (`draw_scene_forget`);
material libraries read twice and never given back, and a room's models never given back
when the next room was loaded (freed now: `scene_release`); a mark of the triangles' list
left set by the menu (cleared). For the rooms the check learned to follow a block to the
variable it is reached from through other blocks (a model's versions for a distance).

**Screamer Rally** (26 December 2026). The same format, helpers, check and limits; what is its
own:

- *Records, not file-level variables.* Rally's race and its menu each keep what they need in
  one record that the part allocates (`sr_race`, `sr_menu_state`). A record is written whole,
  as its bytes; the places in it that hold an address of what the part's beginning gave it
  (a file's bytes, a table, the picture's room) are named by where they lie and stay as the
  beginning of the loading run set them (`os_state_outside`). A choice among known things is
  written as a number (which of the kept choices a menu page is changing).
- *A beginning of several turns.* The race is made ready in steps with the loading picture
  between them, so a state can be made inside the beginning; see "Loading" above
  (`os_flow_beginning`).
- *What Rally keeps between its parts* (the choices, the profile, what a race handed back) is
  one kept record, and a race begun without the menu makes none: the state says whether it is
  there, and a load makes it or lets it go.
- *A race's recordings are in memory while it goes.* The port's replay of a race, 24 bytes a
  frame, was written to its file frame by frame. It is now held in a room of 2.4 MB and the
  file is written whole when the race is over -- under another name first and then renamed, as
  before -- so that a state holds the frames and a load writes no file. The file's bytes are
  the same. The game's own form of the recordings (the records seen again, the race in hand:
  3.0 MB) and the ghost's room (2.4 MB) are in the state too: 7.8 of a state's 9.3 MB, nearly
  all of it zeros outside a long race. A state's race begun again reads none of those files:
  frames, counts and the proof of a ghost come with the state.
- *What the menu has read.* As in Screamer 2: the geometry banks, the material libraries in
  their order, the room with its team and the page's picture are named in the state, and a
  load reads again what differs from what is in memory -- nothing, in rewind's case; about
  130 ms when the menu's banks are read again.
- *The name's page* darkens the picture it drew once: it says `picture_stands()`.
- *The CD's song, for the three games.* A state holds the track and the frame of it that is
  playing; the file is the game's (`track_NN.ogg`, `.mp3`, `.wav`). Going back in an MP3 file
  is decoding it from its start, and the player kept one decoded block of a tenth of a second:
  with Rally's MP3 tracks every third load of a frontend that runs ahead two pictures took 30
  ms half a minute into a race and 80 ms two minutes into it. The last second and a half of
  the song now stays decoded (`g_cd_ahead`, 256 KB), and a place outside it is looked for from
  a second before, so that a rewind reads the file once for every second it goes back. A
  whole arcade race run ahead by two pictures: 4.0 ms a load, 13.1 before.
- *The mirror's art, the easing table, the menu's shaded pixels* are made from the files or
  drawn anew, and are named with their kind in `not_state.txt`.

| | |
| --- | --- |
| A state | 9,312,744 bytes in every part, picture size and colour depth: 5.4 MB the race's recordings in both forms, 2.4 MB the ghost's room, 1.2 MB the picture's room, 0.3 MB everything else |
| Keeping one | mean 2.0 to 2.2 ms over the eleven cases, longest 2.8 ms |
| Loading one into the part it was made in | mean 3.9 ms, longest 4.8 ms, over 1500 pictures of a race; mean 4.0 to 4.2 ms over the cases that cross the menus, where a state from before a change of part or page is loaded after it and the game's files are read again: 115 to 165 ms, a few times a case |
| What differs between one picture's state and the next | in a race 3.4 KB, and a rewind would keep about 8.5 KB a picture (at most 12.5 KB); 3.6 to 9.2 KB over the cases with whole races; 35 KB in the menus; the most 768 KB, a page's picture drawn anew |

In RetroArch (26 December 2026, apart from the user's): a state kept and loaded in the menu,
in a race and in a battle of two, a state loaded after RetroArch was closed, rewind in the
menu and in a race, run-ahead of two pictures from the menu through a race and back
show the pictures of a run without them. With RetroArch's own rewind buffer (20 MB) rewind
went back 9 s of a race, and with 60 MB the 125 s that were asked: a state of 9.3 MB leaves
little of 20 MB, and a picture adds 8.5 KB to the history (roadmap, "Smaller states, a longer
rewind"). Looked at again the same day: the reach is not one number. Asked at 45 s, 90 s and
130 s of one race, rewind went back 12.8 s, 27.2 s and 9.0 s: the buffer keeps the room of a
whole state free and begins again when full. Over a race of three laps (6,410 pictures) a
picture adds 8.8 KB on average and 12.7 KB at most; by piece, the race's record about 6 KB,
the objects 1.4 KB, the race part 1 KB, the other cars 0.3 KB, the sound 0.2 KB. Of the
state's 9.3 MB, 5.4 MB are the race's recordings in both forms, 2.4 MB the ghost's room and
1.2 MB the picture's (640 x 480 always).

The check's cases for Rally are eleven: a race the frontend starts (`sr-race`) and the menus
with their pages (`sr-menu`), which are also the short form's; a race from the menus
(`sr-drive`), the same in 320 x 200 (`sr-low`), in 640 x 400 with 65 thousand colours
(`sr-high65`) and with a controller (`sr-pad`); an arcade race to its end with the pause, the
CD player, the results and the replay (`sr-arcade`); two players on one screen (`sr-battle`);
a championship with two races and the table between them (`sr-champ`); time attack, three laps
and then again against the ghost they left (`sr-attack`); a best time's replay from the
high scores (`sr-ranked`). That last one begins with the Save folder of a race a person drove
(a case's `home` key: a folder of the game's own files, private, and the case is passed over
where it is absent): the game keeps a best time's replay only from a race whose controls it
recorded in its own form, and the autopilot's are not. What the first runs named and what became of it: a
race begun again one turn short of its beginning (the count of the beginning's turns); the
kept record made by a load where the state had none; the mirror's "art is ready" mark inside
the race's record (moved out: it is a cache); the address of the program's arguments in the
record (read at the beginning instead); the bytes after the end of a palette's name (cleared);
the name's page (above); the menu's room after it is let go (what was left of it is cleared
whole: a state has no room for a room that is gone).

Two differences the check named were its own, each in one run of `sr-race` and in none before
or after it, with pictures, sound and files the same. A block of memory that two variables
reach (there the race's scene and an opponent's model) had as its owner whichever of the two
the tool came to first, which follows from where the blocks lie in memory, and was counted
under one name in the run and under the other after the state: the owner is now the first of
the names in order (`tools/state_image.py`), the same wherever the blocks lie. And a block
that no variable points at the start of (the file of a circuit's objects, which Rally's world
record points into) was named after the samples' table in the image after the state, where a
word left over in that table happened to be the address the block came to lie at: where the
two images do not agree on whose the blocks of one length are, the check now pairs those
blocks by their length alone (`tools/state_check.py`; tried on kept images with the mistaken
owner put in, which gave the same three lines before the change and none after it). The two
images of a moment that differs now stay in the case's folder.

The check itself changed with Rally's size: the memory images of a run, about 100 MB each,
are made a few states at a time (`--room`, 900 MB a case if not given), so that a case's files
stay under 1 GB whatever its number of states; before, a case of 24 states held 2.2 GB at
once.

**How the putting back of the program's data between parts goes away.** It is not needed for
states, and it stays until the states are proved: the load in another part uses it, as a part's
start does today. It goes away after that, with the same lists and the same tool. Before the
first part the engine keeps a state of its modules as they stand, untouched; between parts it
loads that state instead of copying the program's 56 MB back. What is not listed must then be
either made again by the next part's begin or written down in `not_state.txt`, and the tool says
which variable is neither: the image at a part's begin with the new way is held against the
image with the old one, over the reference set's scenarios, until they differ only in what is
written down. That is a stage of its own after the three games have their states, because the
variables of `common/` are shared by the three.

**"The globals become the instance" (3.5), corrected.** That sentence meant one structure
holding all of a game's variables, handed to every routine. The measure says how many there
are: about 240 names change in Screamer between one picture and the next. Listing them where
they are gives everything the stage was for -- states, rewind, run-ahead and, later, parts
without the putting back -- and a check that names a forgotten one. Moving them into one
structure would touch every line that names them, in `common/` for the three games at once,
with the reference set as the only guard, and would add one thing: two games of Screamer in one
process at the same time, which no host asks for. So a game's instance is what its modules
list; the move into a structure is an optional row of the roadmap, to be taken module by module
under the proofs above if a use for it appears.

### 3.10 The releases of a game

A game was sold on more discs than one. A **release** is a set of game files -- the containers of
`DATA` and `GFX` an engine's `os_content` lists -- that at least one disc holds; two discs with
the same game files are one release, and a folder copied from a disc is that disc's release.
(`edition` in the code is taken: it is a picture's size and colours.)

- **The table** is `engine/releases.c`, a row a release: the game, an `id` that names the folder
  of what it keeps and never changes once published, the name the player reads, the discs by
  Redump's names, the language, the original program it follows where a game has two
  (`OS_S2_PROGRAM_A`, `_B`), and two kinds of sums.
- **Known by content.** The check at the start already reads every container through and takes
  one sum over them all, `os_content_identity()`, which is also what binds a saved state to its
  files (3.9). That sum is the row's key: nothing is read twice, and a state of one release is
  refused by another without more code. Beside it a row has the sums of the game's few *telling*
  containers alone, those that differ between two releases at all (`os_release_telling`).
- **Files of no row** start: `port.c` (`release_take`) finds the row with most telling containers
  the same, says so with its name -- the game goes by its rules -- and prints the row to add,
  sums filled in. The core shows the same as a notice. Nothing is taken in silence. Files
  unpacked for the tools have no sum and no release.
- **What a release keeps** is in `<home>/<id>/`: `os_path` sends the games' own files there, and
  Rally's, which build their paths themselves, ask `os_release_dir()`. The port's settings, the
  launcher's files and the music folders stay in the home directory (`os_home_dir()`).
  `<home>/openscreamer.releases` notes, a game a line, which release took the copy of the files
  kept before releases were told apart; they are copied, never moved.
- **A rule of a release** is asked of the row (`os_release_now()`), not of the game's files and
  not of a build switch: one engine, the table decides.
- **A disc under a release** (`os_pressing`, the second table of `engine/releases.c`). The music
  is no file of the game but the disc's audio tracks, and two discs with the same files may have
  another cut of it. Read from an image (3.11), a disc is known by its release and by a sum of
  its tracks' lengths (`os_source_toc`: no sound is read for it), and is named by its own name at
  the start. Each has a `version`, what a disc is chosen by and its music kept under; two discs
  share one only where their music was measured to be the same samples but for where the silence
  lies -- the measurements are in the table's comment. What a release keeps is for all its discs.
  A folder has no tracks and is its release's first disc.

To add a disc: start the program on its files, copy the printed row, give it its `id`, name,
discs, language and program.

### 3.11 Where a game's files are: the source

A game is read from the folder it was installed in or straight from an image of its disc, where
the files lie as on an installed copy (ISO 9660 on the first track) and the music is the audio
tracks after it. `host/source.c` answers the same questions for either -- is this file there,
its bytes, how many audio tracks and their samples -- and whoever asks does not know which it
is. It has no engine and no window in it and is tested by itself on discs made by the test
(`tests/source.c`: every form must give the same files and the same sound to the byte).

- **Three parts.** A *disc* is sectors by number with the table of its tracks, whatever keeps
  them (`source_disc.h`); the *files* are the first data track's file system, read once into a
  list; a *source* is a folder, a disc with its list, or one version of an archive. A new way of keeping a disc is one more
  keeper of sectors and nothing above it changes.
- **Two keepers, and a third for the packing tool.** A cue sheet's files (`source.c`), and a CHD
  (`source_chd.c`, libchdr), whose tracks are cut as a cue sheet's are, so that a CHD made from a
  Redump set gives the same samples; a CHD is entered anywhere, a few sectors at a time. An
  image is one of these two and nothing else (the maintainer's decision, 26 December 2026): one
  track by itself, an `.iso`, has no music and is refused with a line that says so, and so is a
  disc packed in a zip. The third keeper reads that zip -- the same cue sheet and files, as a
  Redump set is passed on (`source_zip.c`, miniz): the sheet's reader is the same and only where
  its files' bytes come from differs (`os_disc_store`). It is for the tool that packs archives
  alone, which says `os_disc_zip_allow()` before it opens anything; the program and the core do
  not hold the file. A packed file of a zip cannot be entered in the middle, so what is unpacked
  of it stays in memory, which a tool that reads a disc once through can afford and a game that
  plays from it could not well.
- **A game's folder in a zip** is that folder (`OS_SOURCE_FOLDER`, form "zip"): `os_archive_open_folder` reads the zip's
  directory, takes the folder nearest the top with `DATA` and `GFX` in it, and answers for its files as an archive of one
  version without a name does; two such folders as near are refused, not chosen between. What is read at the start is
  what is read of a folder: the containers of `DATA` and `GFX`, whose sums tell the release; `ANIMS` is only looked for, and
  the rest is not touched. A track of its `music` folder is unpacked whole when it begins to play.
- **An archive** (`source_archive.c`, its form in `source_archive.h`) holds the versions of one
  game: an ordinary zip, named `.gamepak` (the maintainer, 30 December 2026; `.zip` before, and still read, since the list in it tells what it is), every member stored as it is -- or the folder it was unpacked into,
  which is the same archive read by the same code, a member being a file of the folder in place
  of a stretch of the zip; nothing above `source_archive.c` knows which of the two it has
  (the maintainer, 26 December 2026: "as in MAME", a zip or a folder, the same content and the
  same behaviour; a folder of an installed game's files is so an archive of one version, for
  the launcher's list and the core's option, which are made by the same two routines of
  `host/port.c`: `os_game_places`, the four names a game is looked for by in a folder, in
  their one order, and `os_versions_from`, a place's versions added to a list with a version
  found before counted once). It has a list `openscreamer.txt` that names
  for each version its files and its tracks, `files/<sum>-<NAME>` for each distinct file and
  `music/<sum>.flac` for each recording. A track is kept as the samples between its first and
  last that is not silence, and a version's line says where in its own track they lie. The
  same music is kept once by one rule (the maintainer's, 26 December 2026): per game and track
  number, a track whose *sound* -- its longest stretch without half a second of silence, so
  that neither the silence at the ends nor a click after the music counts -- is as long as a
  kept one's to a tenth of a second is that recording, and its line names the kept member and
  where its own sound begins. Nothing of the samples is compared; the real discs need 2718
  frames of that tolerance, and the nearest tracks that are other recordings lie 9398 apart. A
  track the table marks as its disc's own (`os_pressing.own_tracks`: as long as another's, and
  measured to be another transfer) is never shared. Read from an archive, a track has the
  disc's length and the kept recording in it. FLAC is written by a small encoder of the program's own
  (`common/flac_write.c`, whole numbers, the same bytes everywhere) and read by dr_flac straight
  from the stored member. A source opened on an archive answers as its first version until
  another is taken (`os_source_version_take`); `port.c` takes the one asked for (`-version`) and
  the music's own reader the same. A version asked for that the archive has not is an error
  that names what it has, never another version.
- **The packing tool** (`host/pack/pack.c`, `openscreamer-pack`; `tests/pack.c` runs it on discs
  the test makes) is the program's own readers, look (`host/content_look.c`) and table
  (`engine/releases.c`) without an engine or a window. A version is a row of the table's discs;
  a disc with no row is reported with the row to add and not packed. An archive is written
  beside its name, read back version by version against the discs, and only then renamed.
- **Told by content.** What a file is, is read from it, not from the ending of its name; the
  game's folder on a disc is the one nearest the root that holds `DATA` and `GFX`.
- **A track of sound** begins at the cue sheet's INDEX 01 and ends where the next track begins,
  as a drive's table of contents has it; what lies before INDEX 01 in a track's own file, as
  Redump cuts them, is the end of the track before.
- **`host/port.c` asks a source for every file of the game** (`source_get`): the containers, the
  check at the start, the files of `CONFIG`. The few sources asked for stay open while the
  program runs; nothing is written to one and nothing is unpacked beside it. A release is known
  from an image as from a folder (3.10), since the sums are of the same bytes.
- **The music** of a game read from an image is the image's tracks (`common/cdaudio.c`, kind
  `CD_DISC`); the sound's thread opens its own way into the image (`os_source_open_music`), so
  it shares no handle and no place with the game's reading. A state finds its place in a track
  by the frame, with nothing to decode. A game read from a folder plays `track_NN` files as
  before; an image without audio tracks has no music of its own.
- **In the core** content may be the image (`content.c`); the program with a window takes one
  with `-data`.

### 3.12 The drive, for the music

`host/music_disc.c`, since 29 December 2026: the player may put an audio CD of their own in the drive,
and the three games play its tracks for theirs. The game's files are read from what was loaded (3.11) and from
nothing else, so that no game ever asks for its disc.

- **What lies in it**: the game's own disc, at every load; a disc image put in, `.cue` or `.chd`; or
  nothing. For an archive or a folder "its own disc" is the music that came with it. The program's
  way in is the eject button of a game's CD player, the core's the frontend's Disc Control
  (`host/libretro/disc.c`: disc 1 is the game's own, the others are added to the list, an index past the last is no
  disc, a restart leaves the disc in; no initial image, so a game loaded always has its own).
- **It takes its time**, as a PC's drive did, so that a game shows what it has for it: 2 seconds for the drawer to
  open, with the disc still in; 2 to close; 3 to come up to speed and be read (`OS_DRIVE_OPENS`, `_CLOSES`, `_READS`).
  The numbers are ours: the programs wait for no time, they ask the drive at every picture (MSCDEX: has the disc
  changed, is there one, Screamer `0x25e90`, Screamer 2 `0x4d0d4`, Rally `0x40a78`) and take "not ready" and "changed"
  for no disc. Screamer then says PLEASE EJECT DISK, PLEASE INSERT DISK or NO DISK in its CD player; the other two have
  no words for it, only no track numbers and dead buttons. The race or the menu goes on, without music. The time is the
  game's own, told by `session_frame`; a game loaded or restarted finds its disc ready. A frontend's Disc Control
  is answered at once, and the program's file window opens when the drawer is open.
- **Which track a song is**: `cd_audio_song` in `common/cdaudio.c`, one rule for the three games. The game's own disc has a
  song where the game says. On another the game's first song, track 2, is the first track of sound, and past the
  last it begins again from the first. A game keeps the song it asked for beside the track that plays.
- **A change** is told to the engine once, after a picture (its Disc entry), and not at the frontend's call:
  RetroArch closes the tray on the old disc for a moment while it adds a new one.
- **In a state** is the song asked for and which disc it played from, not the disc: a state goes on with the disc
  that is in the drive now, and where that is another one the song starts from its beginning. The drive's time is in
  it too, for a state of the same disc with nothing asked of the drive since (rewind, running ahead).
- **Run-ahead's second copy** of the core offers no Disc Control: RetroArch would talk to that copy from then
  on, and what is heard is the first one's. Its pictures of the CD player have the game's own disc.

## 4. The Libretro decision, looked at again

**Decided earlier on 24 December (LIBRETRO_READINESS, section 4), replaced by what follows:** way C — the existing flow on a
coroutine, single race loops converted later, save states by restarting a race and replaying its
controls. Its reasons, and what the new weight does to each:

| Reason then | Now |
| --- | --- |
| Near-zero diff in the files where upstream merges land | No longer counts |
| MiSTer lines untouched, since they cannot be tested | Depends on decision 3 |
| Screamer 2's menu routines keep the original's order | Still holds: fidelity to the game |
| Low risk: nothing in the flow is touched | Weaker: the flow is being moved out of `main.c` anyway, and the cheapest moment to turn a loop into a step is when it is moved |
| A core soon | Still holds |

**Adopted: per-frame steps as the contract for all three games; a coroutine only where a
game's own routines need it.** In detail:

- Hosts see the contract of 3.2 and nothing else. Whether an engine meets Frame with a real step
  or by switching into a coroutine is the engine's own matter.
- Real steps: the three races, the launcher, Screamer's and Rally's menus. Each of these is
  already one loop that shows one picture a turn (LIBRETRO_READINESS 3.1), so the change is
  "locals into the instance, the loop's body becomes Frame", not a redesign.
- Coroutine for good: Screamer 2's own menu, as a service of the flow that it alone uses
  (`os_flow_loop`).
- Coroutine for a while: any loop not converted yet. This keeps the early core of way C: once
  every engine answers the contract (stage A4), a core can be tried even if some of them still
  switch into their old loop.

**What it costs.** About 4,000 lines of loops reorganised (`session` 1,585, `menu_run` 704,
`rally_viewer` 723, `rally_menu` 709, the small ones 283), on top of the moves. With way C this
was avoided at first and paid later, loop by loop, for every game that wanted instant states.

**Save states.** A converted engine whose state is one block can be saved as it is:
- Rally: the session structure and the host side's variables; its borrowed pointers are set
  again on load.
- Screamer 2: the memory block is already position-independent (numbers, not pointers); the
  pieces outside it must be gathered first. 8 MB a state.
- Screamer: only after its globals are an instance.
- In Screamer 2's own menu there is no state to take: load answers "not here" or returns to
  the menu's start.
Replay states (B6) stay useful as the first form for Screamer and as a check of the snapshots:
a race saved and loaded must end as the replayed one.

**Rewind and run-ahead.** Possible in races once snapshots exist and Frame can run without
drawing. Rally and Screamer are small; Screamer 2's 8 MB a frame makes rewind costly.
**Inferred**, not measured.

**Network play.** The games' own network modes give each machine its own view, so they need the
core to exchange the players' controls itself (the frontend's packet interface; sockets in the
standalone), in lock-step. That depends on two machines computing the same race, which is the
roadmap's measurement row and is not changed by this plan. Rally and Screamer 2 have their network games in the core since 28 December 2026 that way
(`sr_link.c`, `s2_link.c` over `host/link.h`), tried on one machine so far (`tools/link_test.py`). Screamer's (`s1_link.c`,
`s1_race_link.c`) is another kind, as in the original: each machine drives its own car alone and tells where it stands, so it asks
for no equal sums. The frontend's own rollback netplay
shows one picture to everybody; it would fit only the split-screen modes and is not a goal.

**B2 to B6 and C0 to C4.**

| Stage | Becomes |
| --- | --- |
| B2 One clock | Part of the host layer (A3): engines are told the time, they never read it |
| B3 Settings table | Part of A3 and A4: options given at Start; the environment as a message bus disappears with the parts |
| B4 Leave without `exit` | Part of A4: Stop; no `atexit`, no restore of the program's data |
| B5 Sound per frame | Part of A3: the Sound entry |
| B6 Resume from controls | Stays, as the first save state of Screamer and as the check of the snapshots |
| C0 Trial | After A4. No substitute `SDL.h`: the adapter is a host. Made on 25 December 2026, in the repository (3.8) |
| C1 Core, software | Smaller: it implements `host.h` |
| C2 States | From snapshots where they exist, from B6 elsewhere |
| C3, C4 | Unchanged |

## 5. Stages

Sizes as in the roadmap: **S** up to about 300 changed lines, **M** 300 to 1,500, **L** more;
moved lines are counted as changed. Every stage leaves the **identity set** of A0 unchanged
unless its row says what may differ.

| # | Stage | Checks | Size | Recommended AI |
| --- | --- | --- | --- | --- |
| A0 | **Identity set.** One command that records from the present build, for each game and edition: scripted menu pictures, race pictures at fixed steps (software headless; 3Dfx in a window, Metal and OpenGL), each kept replay run to its end, the whole Rally races against their DOS recordings, the bytes of every settings and progress file after a scripted session, the sound of a scripted race. And compares a later build with it. | Two runs of the present build agree with each other; what does not repeat is listed and left out with its reason. **Done, 24 December 2026:** `tools/identity_set.py`; everything repeats, nothing was left out. The Rally races are the port's own recordings, one lap on each circuit: those against DOS stay with their own private checks. | S–M | Opus, high |
| A1 | **Folders and names.** Files moved and renamed to 3.4, includes and CMake adjusted. No line of code changes. | Identity set; ctest; the three packages build. | S (many files) | Opus, medium |
| A2 | **`main.c` cut by game and by task**, in separate commits: host pieces; the common picture and filler behind a header; Screamer 2's parts; Rally's headers as translation units; Screamer's parts; `session`'s loop split in two, each half losing the other game's branches; launcher apart from Screamer's menu. Functions only move; their names wait for A4. | Identity set after each commit. | L (each M) | Opus, high; Fable, high for the split of `session` |
| A3 | **Host layer.** `host.h`; SDL only under `host/sdl`; neutral key codes; one clock with a fixed mode; sound pulled per frame; the options table. | Identity set in real time; at the fixed clock two runs of a menu script and of a race give the same pictures, replay files and sound in the three games. | L | Fable, high |
| A4 | **The contract.** Each engine's functions first get its prefix (3.4). Each engine and the launcher answer Content, Start, Frame, Sound, Stop; the host has one loop; menu-to-race hand-over inside the engine; unconverted loops on a coroutine; no `exit`, no `atexit`, no restore of the program's data for an engine whose state is an instance. | Identity set; menu, race, menu, another game, quit under the address checker with no live thread and no leak; start and stop each engine twenty times in one process. | L | Fable, high |
| A5 | **Loops into steps**, one at a time: Rally's race, Rally's menu, Screamer 2's race, launcher, Screamer's race, Screamer's menu. | Identity set; for races also the whole-race comparisons. | M each | Fable, high |
| A6 | **State as an instance, and snapshots**: Rally, Screamer 2, Screamer. | A race saved at step N and loaded in a new process ends as the uninterrupted one and as its B6 replay; a state of another version is refused. | M, M, L | Fable, high |

Then, on the new layout:

| Work | After | Size | Recommended AI |
| --- | --- | --- | --- |
| Screamer 2: two players (design of 24 December) | A4, better A5 for Screamer 2's race | Built on 24 December 2026 in Screamer 2's own files (NOTES2 S2-12); the split view has the same sums as Rally's Battle and is still written twice -- one routine in `common/series` for both is left for the move | Fable, high |
| CONTROLS page in the launcher | A2 (launcher apart) and the two players | M | Opus, high |
| Libretro C0, C1 | A4 | S–M, then M–L | Fable, high |

**Rough total (inferred, not a promise):** A0 to A2 about 15 to 20 hours of my work and already
worth having by themselves, because they make the tree readable by game; A3 and A4 about as
much again; A5 and A6 are six and three independent pieces that can be spread out. The first
core can be tried after A4.

## 6. Upstream

- **Measured before this session's work:** `upstream/main` is still at `96109a8` of 23 October,
  the merge base; the fork is 61 commits ahead and `port/src` went from 35 to 142 tracked files.
- After A1 a full merge would conflict in every moved region, and `main.c`, where upstream
  works, would no longer hold the code. A later integration therefore looks like this: fetch
  before each roadmap item as today; read upstream's new commits; carry each *correction* by
  hand to its new place, one commit each naming the upstream commit; record in `UPSTREAM.md`
  every upstream commit as taken (with the fork's commit) or left out (with the reason).
- New features of upstream are judged like any other proposal, against the roadmap.
- A pull request to the original project has to be written against its layout; only corrections
  of game behaviour are worth that effort.

## 7. AGENTS.md

Changed with the adoption of this plan, in two points only: upstream corrections are ported one at a
time with their source recorded in `UPSTREAM.md`, no full merges; and the three engines share the same
structure, file names and contract, with separate simulations and shared code only where the originals
are proven equal. The general convention of the maintainer's projects ("upstream: full merges only")
has this repository as a stated exception. `UPSTREAM.md` does not exist yet: it starts with the first
correction that is ported, since upstream has published nothing after the merge base.

## 8. Decisions of the maintainer

1. **Libretro way.** A per-frame contract for the three games, real steps for races and for the
   launcher's, Screamer's and Rally's menus, a coroutine only inside Screamer 2's engine for its own
   menu. **Decided: yes.**
2. **Upstream.** Corrections carried one at a time instead of full merges. **Decided: yes.**
3. **The MiSTer host.** It was upstream's, could not be built or tested here, and refused the fork's
   Rally, 65K and 3Dfx editions; its 53 conditional places in `main.c` and `port.c` would have been
   moved blind. Either keep it compiling, untested and at risk, or archive it under a tag and
   take it out of `main`, as was done for Screamer 4x4. **Decided: archive, under the tag
   `archive/mister`; it can come back as a host folder** (3.6 says what it needs).
4. **Order.** A0 to A4 before Screamer 2's two players and the CONTROLS page. **Decided: yes.**
5. **Merging.** The three engines stay separate for physics, opponents and race rules. Another piece
   is merged only when it is the same in the original programs and the reference set stays identical.
   **Decided: yes** (24 December 2026). The search for such pieces comes after A4.

6. **Where the core lives.** **Decided on 25 December 2026: in this repository.** One repository,
   `Zer0one/openscreamer`, for the program and the Libretro core; the adapter is one more host,
   `port/src/host/libretro/`, beside `host/sdl/`; release tags are shared and each release carries
   both. This is a reasoned exception to the rule that a core made from a standalone program gets
   an independent repository: here the adapter is a host among the hosts of one contract, the
   engines still change every day, and a second repository would either copy them or pin them as a
   submodule and trail behind. The trial of 3.8 showed the adapter needs nothing of the engines
   but the contract and the host headers, so nothing in it asks for a place of its own.

## 9. Limits of this analysis

- The map of the sources was made by helpers from definitions, includes and searches; the plan's
  key points were checked by me, the line ranges of section 2.2 were not checked one by one.
- "No file-scope state" in the Rally modules rests on a search of declarations; variables
  declared `static` inside functions were not looked for, in any engine.
- Nothing was built, run or measured for this document beyond the counts of 2.1. Sizes and hours
  are estimates.
- The whole program was not run as x86_64 (SDL2 is installed for arm64 only). (The coroutine
  this line was about is gone since A6: 3.7.)
- The identity set repeats for every part it covers (A0). It says nothing about a real screen's
  timing, physical controllers or how the sound is heard.
