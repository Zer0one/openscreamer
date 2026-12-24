# Libretro readiness of OpenScreamer

Analysis of 24 December 2026. No code was changed for it and nothing here is implemented.

**Decided by the maintainer on 24 December 2026, after reading it** (recorded in
[ROADMAP.md](../../ROADMAP.md), which is the active plan):

- The staged plan is adopted: the mixed way (C), replay save states first, one core for the three
  DOS games with the game chosen by the content, B1 before the controls page and Screamer 2's two
  players, B2 before network play.
- **Open:** where the core's repository lives. It is asked after C0, when the trial has shown what
  the adapter needs from the game code.
- Screamer 4x4 is part of the project like the other three, with lower priority. Its goal is an
  engine rewritten in C and published like the others, with the translated program kept private as
  the reference. Sections 3.10, 4, 5.4 and 6 were rewritten for this; whether 4x4 shares a core
  with the other three is open.

The analysis below is otherwise as written before those decisions.

**Source read:** the working tree of `main` at `65f8627` plus the 14 uncommitted menu patches of
`.local/night-2026-12-24/`. Every `file:line` below refers to that tree; paths are under `port/src/`
unless they start with another folder.

**How to read it.** Each statement is marked by how it was obtained:

- **Read** — seen in the source or in a document, with its place.
- **Measured** — a command run in this session; the method is given.
- **Inferred** — my conclusion from the two above. Not verified.

## 1. Verdict

The code is **partly** ready. The parts that were written with a second host in mind are really
separate; the program around them is still one SDL program that owns its own loop, clock, sound
device and process.

| Area | State | Why |
| --- | --- | --- |
| Rally rules and simulation | Ready | 19 `rally_*.c` files, 3,770 lines, no SDL call, state owned by the caller, one step function with explicit inputs and ticks (`rally_session.h:48`). |
| 3Dfx renderers | Ready as a boundary | `render_3dfx.h:7-9`: an opaque context, no SDL type, the picture returned as BGRA bytes in memory. macOS only. |
| Picture | Nearly ready | Every game draws into one memory picture; one function turns it into 32-bit pixels (`main.c:528-540`). |
| Files | Nearly ready | All names go through `os_path` / `os_fopen` (`port.c:995-1040`); two directories, data and home. |
| Events, environment | Funnelled | One macro for event polling (`main.c:59-61`), three functions for the environment (`port.c:1185-1210`). |
| Control flow | **Blocks a core** | No init / step / shutdown. Ten blocking loops in the host code and 26 hand-back points inside Screamer 2's own menu routines. |
| Process lifetime | **Blocks a core** | 16 `exit()`, 5 `atexit()`, a worker thread never joined, the whole image's data put back between parts. |
| SDL in game files | **Blocks a core** | 548 `SDL_` uses in 13 files, 370 `SDLK_` key names; 288 and 174 of them in `main.c`. |
| Sound | **Blocks a core** | Pulled by an SDL callback thread (`sound.c:239`, `sound.c:313`). |
| Time | **Blocks determinism** | 52 reads of the wall clock in 22 places. |
| Save states | Absent | 1,023 global variables, 53.9 MB, and no serialiser; pointers into allocated memory. |
| Screamer 4x4 | A stage of its own | A separate program started with `fork` / `exec` (`s4x4_launcher.c:78-95`), translated from the original and not publishable. See 3.10 and 5.4. |

ChatGPT's "layout to favour a core" is real for the first two rows and for the documents that
describe the boundary (`docs/MACOS_ARM64.md:128-148`, `docs/SCREAMER2_RENDERERS.md:78-88`, which
both say that the lifecycle, clock, sound and input are still to do). It is not real for the Rally
host: 15 `rally_*.h` files, 4,277 lines, are included into `main.c` (`main.c:12520-12521`) and use
its window, picture and SDL directly. `main.c` grew from 623,599 to 711,077 bytes in the fork.

## 2. What was looked at outside this repository

**`FRAMEWORK.md`, edition 0.1.48 (read).** F01 asks for the adapter apart from the engine, small
neutral accessors only when needed, and the standalone kept usable. F03: remapping, pause,
screenshots, scaling stay with the frontend. F12: user-supplied files under `System/<core>/`,
written files under `Save/<core>/`; save states validate version and content and may be rejected.
The framework has no rule for a game with its own main loop (a search of its documents for
coroutine, thread, main loop, blocking found nothing).

**Finished cores under `~/dev` (read-only survey; only xrick2 was checked by me line by line).**

| Core | How `retro_run` gets one frame | Save states | Picture |
| --- | --- | --- | --- |
| xrick2-libretro | **Coroutine (libco)** round a blocking loop | Snapshot at a frame head plus the input since | Software |
| xrick-libretro, cannonball | Step function / state machine | Per module / none | Software |
| vitaquake3 | Step function (`Com_Frame`) | None | OpenGL |
| Nuance, m2-hle, sm2-emu, Supermodel, Model2EmuEx, odin | Step function, some with a lock-step worker | Mostly yes; m2-hle, sm2-emu and Supermodel use the netpacket interface | OpenGL / Vulkan / software |
| xemu, xenia, rpcs3 | Free-running OS threads | None usable for rewind | Vulkan / OpenGL |
| pod-recomp, moto-racer-recomp | No adapter | – | – |

xrick2 is the direct precedent: a C game whose loop never returns, with nested waits, an SDL sound
callback and `exit()`. Read in `xrick2-libretro/src/libretro/libretro.c`: the design note (`:10-12`),
the coroutine created (`:820-821`), one switch per `retro_run` (`:1161`), sound rendered
synchronously and pushed once per frame (`:1170`), and why the coroutine's stack is not saved
(`:465-476`). Its platform files are swapped for adapter versions of the same symbols instead of
being patched. No finished core gives a Metal picture to the frontend, and none combines a coroutine
with a frontend-owned GPU context.

`pod-recomp/docs/FRONTEND_ARCHITECTURE.md` lists, for a translated Windows game, the same blockers
found here, and its `AGENTS.md` says the standalone comes first.

**`~/dev/open-screamer-libretro` (measured: `ls -la`, `git status`).** An empty folder made on
15 November 2026. Not a Git repository, no file. Nothing useful in it; nothing was written there.

**Upstream (measured: `git ls-remote upstream`, 24 December).** `ItsDanik/openscreamer` `main` and
`mister` are both still at `96109a8` of 23 October, the fork's merge base. The fork is 41 commits
ahead; `port/src` went from 35 to 143 files, +16,705 / −731 lines.

## 3. Map of what blocks a core

### 3.1 Loops that keep control

A core must return from `retro_run` once per picture. Today control is given back nowhere.

**Program level (read).** `main()` loops over `session()` and restores the program's data between
parts (`main.c:11514-11539`). A part ends by returning or by `os_go()`, a `longjmp` back into
`main()` (`main.c:545-550`). The parts tell each other what to do through environment variables.

| Game | Loop | Place | Shape |
| --- | --- | --- | --- |
| Screamer, launcher | `menu_run` | `main.c:10551-11254` | One loop, one picture per turn, 5 present points, 13 `continue`. 704 lines. Calls the 4x4 helper and waits for it (`main.c:11058`). |
| Screamer | `loading_show` | `main.c:11585-11594` | Holds the loading picture for one second. |
| Screamer, Screamer 2 | race, in `session` | `main.c:13310-14055` | One loop, one picture per turn; pause, question and CD player are inside it. `session` is 1,585 lines with its state in local variables. |
| Screamer, Screamer 2 | fade at the end | `main.c:14074-14083` | Half a second. |
| Screamer 2 | the game's own menu | `s2_hooks.c:781-793` | The original loop `0x38540`, run to its end. It shows a picture through one hook (`s2_menu_hooks.h:366` → `s2m_show`, `main.c:12045`). **26 calls of that hook in 23 of the game's routines** (`s2r_car.h`), each a loop of its own. |
| Screamer 2 | the port's plain menu, report, set-up | `main.c:12421`, `12202`, `12314` | Three small loops, 283 lines together. |
| Rally | `rally_menu` | `rally_menu.h:277` | One loop for all pages, 709 lines, 42 `continue`, 35 `return`. Waits for the next 1/100 s (`:281`). |
| Rally | `rally_viewer` (the race) | `rally_viewer.h:470-935` | One loop, 723 lines. Waits for the next 1/100 s (`:479`). Loading picture `:99`, two blank pictures in the demo `:861`, `:903`. |
| 4x4 | `os_s4x4_launch` | `s4x4_launcher.c:78-95` | Waits for another process. |

Delays (read): `SDL_Delay` 5 times in `main.c`, 3 in `rally_menu.h`, 1 in `rally_viewer.h`, 1 in
`s4x4_launcher.c`, 1 in `mister.c`.

What is already well shaped: the three races and the Screamer and Rally menus are each **one loop
with one picture per turn**. They are not nested waits. Only Screamer 2's own menu is deeply nested,
and it is the game's code, not the host's.

### 3.2 Process lifetime

- **`exit()` (read): 16.** `main.c:652`, `1220`, `2118`; `port.c:585`, `1130`; eleven in the
  command-line reading of `os_init` (`port.c:739-896`). Plus `_exit` in the 4x4 child.
- **`atexit()` (read): 5.** `main.c:716`, `4596`, `9117`; `rally_audio.h:89`; `rally_menu.h:253`.
- **`setjmp` / `longjmp` (read): 2 / 3.** `main.c:11521`, `549`; `s2_hooks.c:784`,
  `s2_menu_hooks.h:81`, `366`.
- **Worker thread (read).** The triangle filler is created once (`main.c:2087-2089`) and never
  joined.
- **Whole-image restore (read).** Between parts the program copies its `.data`, `.bss` and common
  sections back (`port.c:1115-1177`). On macOS it finds them through the image's own handle
  (`port.c:1124`). On Linux it uses the linker's `__data_start`, `_edata`, `__bss_start`, `_end`
  (`port.c:101`); the MiSTer build renames the port's sections so that only they are restored
  (`port.c:85-93`, `port/CMakeLists.txt:59`).
- **Inferred.** Inside a core the restore would also cover the adapter's and the coroutine library's
  variables, and in a Linux shared object the linker symbols may resolve to the frontend's. The
  MiSTer answer (own sections) is the model; it must be checked on macOS before anything else is
  built on it.

### 3.3 SDL outside a host layer

Read: six files include SDL (`main.c:21`, `sound.c:22`, `controls.h:14`, `mister.c:6`,
`s4x4_launcher.c:3`, `port.h:82` for MiSTer only). `SDL_` uses: `main.c` 288, `controls.c` 143,
`rally_viewer.h` 36, `mister.c` 33, `rally_menu.h` 21, `sound.c` 10, seven others 17. Key names
(`SDLK_`): `main.c` 174, `rally_menu.h` 94, `rally_viewer.h` 62, `controls.c` 28, others 12.

Already funnelled (read):

- Events: every `SDL_PollEvent` in `main.c` is `poll_event` (`main.c:59-61`, `10502`), and the
  controller's buttons arrive as keys (`controls.c:554`).
- The race's six controls: `controls_state` (`controls.h:16-25`), one read per step.
- Present: for MiSTer the three renderer calls are already macros (`main.c:435-437`).
- Clock: for MiSTer `SDL_GetTicks` is already replaced by a count of fields (`port.h:84`,
  `mister.h` "the clock").

The MiSTer core is a second host that already exists: it takes the picture, the palette, the
options, the game choice and a fatal message from outside (`mister.h`). It is reached through
65 `MISTER_HYBRID` conditionals (40 in `main.c`, 13 in `port.c`). It is upstream's, the fork's
Rally, 65K and 3Dfx editions are refused there (`port.c:892-896`), and this machine has no MiSTer
toolchain (inferred: not looked for), so those lines cannot be tested here.

### 3.4 Global state

Measured on the test build of 24 December (`size -m`, `nm -n` on
`build/try/OpenScreamer Prova.app`): `__bss` 45.5 MB, `__common` 8.4 MB, `__data` 924 bytes.
1,144 data symbols, 1,023 of them the project's; the 40 largest hold 95.7 % of the bytes and are
pictures, materials and scenes.

| File | Variables (of which inside functions) | Bytes |
| --- | --- | --- |
| `main.c` | 612 (190) | 35.3 MB |
| `s2_hooks.c` | 53 (11) | 9.0 MB, 8 MB of it `s2_mem` |
| `controls.c`, `music.c`, `sound.c`, `port.c` | 35, 30, 23, 19 | under 40 KB each |
| Rally host headers | about 120 | over 9 MB, picture buffers |
| Each Rally `.c` service | 0 to 6 | under 21 KB |

Screamer 2's game state is one block addressed by numbers, not pointers (`s2_mem.h:16-34`); the
menu already copies the whole block away and back round a race (`s2_hooks.c:643-654`, `750-763`).
Rally's race is one caller-owned structure (`rally_session.h:19-41`) with six borrowed pointers.
Screamer's race state is spread over `main.c`'s globals and `session`'s locals.

### 3.5 Files and saves

Read: the code names files logically (`build/dec/...`, `openscreamer.*`) and `os_path` maps them to
the data and the home directory (`port.h:13-37`, `port.c:995-1018`). The game's containers are read
in place (`port.c` `packed_open`). About 28 functions write files or make folders, all through
those names. Directories
are chosen once, in `os_init`. Inferred: mapping data to the content or `System/<core>/` and home to
`Save/<core>/` is a change in one function.

The environment is the program's message bus (read): 711 `getenv` calls, 279 different `OS_` names,
113 `setenv` / `unsetenv` calls; 40 names are set while running to pass the track, car, laps and
mode from a menu to a race. All of them go through three functions (`port.h:106-108`,
`port.c:1185-1210`). Inside a frontend they would change the frontend's own environment.

### 3.6 Sound

Read: one file owns the device (`sound.c`, 10 SDL calls). The mixer is pulled by SDL's thread
(`sound.c:239`); every `snd_` call locks against it (`sound.c:257`). A synchronous path exists for
tests: `snd_render(seconds)` (`sound.c:334`). The music player and the FM chip have no clock read of
their own (measured: none in `music.c`, `fmchip.c`, `cdaudio.c`), so they advance with the mixer.

Inferred: a core needs the test path as the normal one, a frame's worth per `retro_run`. With the
callback, `snd_playing` answers depend on the thread's timing; pulled per frame they do not.

### 3.7 Time

Measured (search for `SDL_GetTicks`, `SDL_GetPerformanceCounter`, `time`, `clock`): 52 reads in
22 places; 11 of them in MiSTer code. The rest: `session` 8, `rally_viewer` 7, `rally_menu` 5,
`menu_run` 4, the triangle filler 4, `rally_race_hud` 3, `loading_show` 2, `cd_draw` 2, six
functions 1 each.

Read: none is inside a rules or physics routine. Screamer steps at a fixed 1/50 s (`drive.h:92`),
Screamer 2 at its own step (`main.c:4634`), Rally by the number of 1/100 s ticks since the last
picture (`rally_viewer.h:462-485`), which is the original's behaviour. Each loop has its own way of
replacing the clock for tests (`rally_menu.h:279`, `rally_viewer.h:476`, `main.c:12127`).

### 3.8 Who owns the GPU context

Read: the 3Dfx renderers draw off screen and copy the picture back to memory
(`macos/glide_opengl.c:280`, `macos/glide_metal.m:204`); the standalone then shows it like a software picture. OpenGL uses a private
CGL context taken and given back in every call (`macos/glide_opengl.c:50-56`, `209-214`). They are
built on macOS only (`port/CMakeLists.txt:100`, `OS_3DFX` defaults to `${APPLE}`).

Inferred: a core can deliver software frames for all editions and needs no frontend-owned context
at first. A private CGL or Metal context inside RetroArch's process is untried. On other systems
3Dfx needs a context provider that does not exist yet.

### 3.9 Save states and determinism

Measured in this session, headless, game files read only, home in a scratch folder:

- Screamer, track 1, `--shot` at sample 300: two runs, the same picture (SHA-1 `22488dc5`).
- Screamer 2, England, 250 race steps then a picture: two runs, the same picture (`40e847a2`).
- Both paths run with a 128 KB stack and overflow with 64 KB (`ulimit -s`). Menus, Rally and 3Dfx
  were not measured.

Read: the three games already record a race as its controls and run it again (NOTES 22; NOTES2
S2-5zp; Rally's versioned replays). ROADMAP reports 23 whole Rally races equal to DOS update by
update. Random numbers are the games' own generators with their state in the session; the
exceptions are one `rand()` for the commentary (`main.c:9132`) and the Rally championship seed taken
from the clock (`rally_menu.h:738`).

Not known: whether two different processors compute the same race. Screamer 2 uses the x87 on
Intel and doubles elsewhere (`s2_mem.h:56-73`). ROADMAP already has that measurement as a row.

Read: `docs/MACOS_ARM64.md:18-22` says the image snapshots are not save states and must not be used
as such. Inferred: they hold host addresses, so they cannot be written to disk and read by another
run.

### 3.10 Screamer 4x4

Read: 4x4 is the original Windows program translated to ARM64 with POD's lifting environment and
Windows services supplied by an adapter; the translated code is private and built per edition from
the player's own executable (`docs/assessment/SCREAMER_4X4_REA.md:655`). The launcher starts it as
another application. It runs on macOS ARM64 only.

Inferred: what stands between today's 4x4 and a core is of another kind than for the DOS games.

- **Another process.** A core is one library inside the frontend's process. The translated program
  would have to be loaded there, or the core would have to show the picture and sound of a child
  process, which frontends on locked-down systems do not allow.
- **Code that cannot be published.** A core is distributed as a built binary. The translated code
  comes from the player's executable, so a published core could only contain the adapter and would
  have to build or load the translation on the player's machine.
- **Its own OpenGL context.** The original draws through OpenGL calls answered by the adapter. In a
  core the context belongs to the frontend, and the frame must end where the frontend expects.
- **A Win32 layer.** Window, messages, timers, DirectInput, sound and files are Windows services
  supplied by the adapter, with their own threads and clock. Each has to be driven once per
  `retro_run`, as sections 3.1, 3.6 and 3.7 ask of the DOS games.

The engine rewritten in C removes the second point and, piece by piece, the fourth.

## 4. The ways compared

| | A. State machines everywhere | B. Existing flow on a coroutine | C. Mix |
| --- | --- | --- | --- |
| What changes | 4,046 lines of host loops rewritten as init / step / close with their locals moved into structures, and the 23 Screamer 2 menu routines reshaped | Nothing in the flow. The adapter switches to the game once per `retro_run`; "present" switches back | B first. Later, only the race loop of a game that needs it becomes a step function |
| Risk | High. Every page and transition of three games is touched | Low to medium. The technique is in use in xrick2 | As B now; the later part is small and optional |
| Fidelity | Screamer 2's menu routines were checked to the bit against the original's order; reshaping them goes against "prefer the original routine" | The code that runs is the standalone's | As B |
| Diff against upstream | Large, in `main.c`, where upstream merges land | Near zero in shared files if SDL is answered by a small substitute header and `controls.c` / the sound device are swapped | As B |
| MiSTer lines | Rewritten untested | Untouched | Untouched |
| Save states | Still needs a serialiser for 1,023 globals | The coroutine's stack cannot be saved: states are "restart the part and replay the controls" | Replay states first; real snapshots per game later |
| Rewind, run-ahead, rollback netplay | Possible after the serialiser | No | Per game, after its race loop is converted |

An OS thread instead of a coroutine gives the same result with more to go wrong (locking, the
thread that owns the CGL context, shutdown). In-house it appears only in the large emulators that
were already multithreaded. Keep it only as a fallback for a platform without a coroutine backend.

**Recommendation: C.** Run the existing flow on a coroutine and hand back at "present". Give the
core save states by restarting the race and replaying its recorded controls, which the three games
already do for replays. Convert a race loop to a step function only when a game needs instant
states, Rally first because its simulation is already a caller-owned step. Leave Screamer 2's own
menu on the coroutine for good.

**Screamer 4x4** is another engine in another process and exists for one system today, so it is
not part of stages C0 to C4. It has a stage of its own after them (5.4), and the boundary stages
apply to it in the ways listed there. Its multiplayer row does not wait for anything in this
document.

## 5. Stages

Sizes: **S** up to about 300 changed lines, **M** 300 to 1,500, **L** more. Each boundary stage
leaves the standalone better by itself and is checked on the standalone.

### 5.1 Boundary stages, in the fork

| # | Stage | Useful to the standalone because | Acceptance | Size | Recommended AI |
| --- | --- | --- | --- | --- | --- |
| B1 | **Controls for N players at the host boundary.** One table of bindings per player and device; the games read `controls_state` per player and nothing else. Rally Battle moves onto it. | It is the data the launcher's controls page edits, Screamer 2's second player reads and a network game sends. | Rally Battle with two virtual pads as today; the replay checks of the three games unchanged; `CONTROLS.CFG` still counts when nothing was chosen. | M | Opus, high |
| B2 | **One clock.** The 41 non-MiSTer clock reads go through one function with a fixed-step mode. | Scripts, pictures and replays repeat without a special case in each loop. | Fixed step: two runs of a menu script and a race give the same pictures and replay files in the three games. Real time: the existing picture checks are byte-identical. | M | Opus, high |
| B3 | **Settings table instead of the process environment.** The three `os_*env` functions keep their own table, filled from the real environment at start. | Nothing leaks into the 4x4 helper or other children; test runs cannot disturb each other. | ctest 13/13; headless pictures byte-identical; the 4x4 full-screen setting still reaches the helper, passed explicitly. | S | Opus, medium |
| B4 | **Leave without `exit`.** Running-path `exit()` (5 places) becomes an error shown in the window; the 5 `atexit` become an explicit shutdown; the worker thread is joined; the GPU context closed. | A missing file shows a message instead of a silent quit from Finder. | A missing container shows the message; menu → race → menu → quit under ASan ends with no live thread and no leak report from the port's allocator. | S–M | Opus, high |
| B5 | **Sound mixed per frame on request.** The mixer gets a public "mix n frames"; the SDL callback uses it; a synchronous mode feeds the device from the frame loop. | `OS_SNDWAV` captures become the mix that is heard; `snd_playing` answers repeat. | The WAV of a scripted race is identical in both modes; MiSTer path textually unchanged. | S | Opus, medium |
| B6 | **Resume a race from its controls.** Race set-up record plus the controls so far, written and read back; loading restarts the part and runs the steps without drawing. | A race can be resumed after a crash or a quit; a whole-race check becomes a one-line test. | Save at step N, load, drive to the end: final places, times and positions equal an uninterrupted run, in the three games, same build. | M per game | Fable, high |

### 5.2 Order against the roadmap

| Roadmap row | Must come first | Should come first |
| --- | --- | --- |
| Screamer 2: two players | B1 | B2 |
| Controls page in the launcher | B1 | – |
| Network games of the three DOS games | B1, B2, the two-machines measurement | B6 (rejoining), B5 |
| Screamer 4x4: multiplayer | Nothing here | B1 for the pad, B3 for the settings passed to the helper |

One constraint on the network row itself: write its transport as "send a packet to a player, poll
received packets", so that the standalone answers it with sockets and a core with the frontend's
netpacket interface, as m2-hle, sm2-emu and Supermodel do. With replay states there is no rollback
netplay; lock-step on the controls is the only mode, which is why the two-machines measurement
decides it.

B3, B4 and B5 are needed only by the core. They are small and can wait.

### 5.3 Core stages, after the decisions of section 6

| # | Stage | Acceptance | Size | Recommended AI |
| --- | --- | --- | --- | --- |
| C0 | **Trial outside the repository** (`.local/`, uncommitted). The game objects as a shared library, a coroutine, a substitute `SDL.h`; Screamer in software only. | In RetroArch: menu → race → menu twice; the image restore leaves the adapter intact on macOS; frame time and stack use written down. A stop here costs nothing. | S–M | Fable, high |
| C1 | **Core for the three DOS games, software editions.** Picture, sound per frame, pad and keyboard, System / Save directories, launcher options as Core Options, quit through the frontend. | Each game: menu, a race, results, back to the menu, saved settings kept in Save; the standalone builds and its checks pass unchanged. | L | Fable, high |
| C2 | **Save states from B6.** | A state made in a race loads in a fresh RetroArch session and the race ends as the uninterrupted one; a state from another version or content is refused. | M | Opus, high |
| C3 | **3Dfx editions on macOS** through the existing private contexts. | Race pictures equal the standalone's 3Dfx pictures; context loss and core unload leave no GPU object. | M | Fable, high |
| C4 | **Two pads, then network**, once the standalone has them. | Rally Battle and Screamer 2 split screen on ports 1 and 2; a two-instance race ends equal on both. | M–L | Fable, high |

### 5.4 Screamer 4x4

**What the boundary stages mean for it.** Each is done with, or right after, the stage of the DOS
games; none is skipped.

| Stage | For 4x4 |
| --- | --- |
| B1 | The bindings table feeds the DirectInput device the adapter presents to the game, with real axes for the stick instead of keys. The game's own Controls page (22 commands) and Calibrate page stay the original's. One local player: its multiplayer is by network. The launcher's controls page shows 4x4 with the commands it has. |
| B2 | The timers supplied by the Win32 layer read the one clock. With the fixed step two runs of an event are equal, which every comparison below needs. |
| B3 | Every setting reaches the helper explicitly (full screen, video options), not through the environment. Already part of B3's acceptance. |
| B4 | The helper ends with an exit code and a message that the launcher shows. The rewritten engine lives in the main program and follows B4 as the DOS games do. |
| B5 | The adapter's sound is mixed per frame on request, so a recording is the mix that is heard and a core can pull it. |
| B6 | An event restarts and replays its recorded controls. It is also the tool that compares a rewritten piece with the translated program. |

**4x4 core stage, after C4.**

| # | Stage | Acceptance | Size | Recommended AI |
| --- | --- | --- | --- | --- |
| X0 | **What a 4x4 core would need.** An analysis, no code, written once the plan of the rewritten engine exists. | The four obstacles of 3.10 are measured on the current source; the ways are set out with what each can and cannot do: (a) the rewritten engine in a core, by itself or beside the DOS games; (b) the translated program behind a core that builds or loads it on the player's machine, with the frontend's OpenGL context; (c) no core until the rewrite covers a whole event. No conclusion is drawn in advance; whether 4x4 shares a core with the other three is a decision for the maintainer at the end of it. | S | Fable, high |

**Reference.** The original's behaviour is observed on the maintainer's Windows machine,
only on his word. ROADMAP lists which captures need it and which checks do not.

## 6. Decisions for the maintainer

1. **Which way.** Keep the existing flow and run it on a coroutine, converting single race loops
   later (C), or rewrite the loops as state machines (A). *Recommended: C.* **Decided: C.**
2. **What a save state is, at first.** A race restarted and replayed from its controls: small,
   survives a restart of the frontend, but no rewind, run-ahead or rollback netplay, and nothing
   to save in a menu beyond "back to this menu". Or wait for real snapshots, which need the
   serialiser. *Recommended: replay states first; they are not final before the first release
   anyway.* **Decided: replay states first.**
3. **Where the core lives.** The convention for a core made from a standalone is an independent
   repository that keeps the upstream history; `open-screamer-libretro` exists, empty. The game
   code is still changing daily in the fork, so a second copy would have to be kept in step.
   Options: that independent repository; the same name holding only the adapter with the fork as
   a submodule, as the MiSTer core does with upstream; or `port/src/libretro` inside the fork.
   *Recommended: the adapter-only repository with the fork as a submodule. It departs from the
   letter of the convention, so it needs an explicit yes.* **Open: to be asked after C0.**
4. **One core, which content.** One core for Screamer, Screamer 2 and Rally, the game chosen by
   the content that is loaded, the launcher's page not shown and its options offered as Core
   Options; or the launcher shown inside the core as in the standalone. *Recommended: content per
   game, as the MiSTer core already does with its two menu entries.* **Decided: one core, content
   per game.**
5. **Screamer 4x4.** **Decided:** it is part of the project like the other three, after them in
   priority; its goal is an engine rewritten in C, published like the others, with the translated
   program private as the reference; its Libretro work is stage X0 after the DOS core. Its
   multiplayer row lost the "after the Libretro readiness analysis" condition. **Open:** whether it
   shares a core with the other three.
6. **Order of the roadmap.** Insert B1 before the controls page and Screamer 2's two players, and
   B2 before the network rows. *Recommended: yes; B1 is the first step of both rows anyway.*
   **Decided: yes.**

## 7. Limits of this analysis

- The counts come from text searches and from one arm64 build; a different compiler places
  variables differently.
- The survey of the other cores was a read by a helper; only xrick2's lines were checked again.
- The MiSTer build, Linux and Windows were read, not built.
- The coroutine was not tried with this code. C0 exists to find out.
- Nothing was listened to, played or looked at in a window.
