# OpenScreamer — porting *Screamer* (1995, MS-DOS) to Linux, Windows and the MiSTer

@AGENTS.md

Reverse-engineering + reimplementation. A native SDL2 port (Linux x86/ARM, Windows), and
a MiSTer hybrid core (game on the ARM, FPGA for 15 kHz video / audio / input / FM chip).

**This file is the summary. `docs/NOTES.md` is the full record** (this file as it stood
on 2026-10-12, before compaction): every address, proof, measurement and dead end, in
sections numbered 1–32. **Before working on an area, read its section there** (the index
below gives the numbers). New findings: detail into `docs/NOTES.md`, one line here.

---

## Working agreement — read this first

**Danik does not write code or decompile.** He is the domain expert on the MiSTer and on
these ports, and he does verification and game-feel judgement. Do not hand him code to
review, patches to apply, or compiler errors to triage.

- **Claude:** all code, tooling, decompilation, builds, debugging. This machine has
  Ghidra 12.1.2 (`/opt/ghidra`), python3, wine, objdump. The `Read` tool opens PNGs:
  *look at rendered output yourself*; verify every change with `--shot` before handing over.
- **Danik:** real hardware, whether it looks / feels like the original (his original runs
  in DOSBox, not on this machine), scope / licence / target decisions.

Prefer "here is a build and a screenshot" over "please check this function". Keep
everything buildable with one command. Plain language, not jargon.

---

## The game's files

`screamer/` holds what the project uses: `STARTL.EXE` (decompiled), `STARTH.EXE` (the
hi-res program, a separate link, **unread**), `DATA/` (GEN LOCAL MAP1-6 + `I` variants
MUSIC SOUND `.DAT`), `GFX/` (GAME GRAF MENU MAP1-6{L,H} `.DAT`), `CONFIG/CONTROLS.CFG`
`DEFCTRL.CFG`, and `HMIDRV.386` / `HMIDET.386` / `HMIMDRV.386` (read for the mixer and the
music driver; the port does not use them). In older notes `DATA/…` means `screamer/DATA/…`.

- **The port reads the containers directly** (`port.c` `packed_open`): code asks for
  `build/dec/<CONTAINER>/<FILE>` and `os_fopen` answers out of the `.DAT` (LZW in C,
  `fopencookie` stream; a temp file on Windows). **Trap:** `fmemopen(NULL,n,"w+")` gave
  subtly different pictures — do not go back to it. `OS_PACKDUMP=<dir>` dumps what is read.
- **Start-up check** (`game_check`): 16 DATA + 9 low-res GFX containers needed, six
  `MAPnH` optional; every file must unpack to its listed size; else exit 1. The lists are data
  of each engine's table (`os_content` in `<game>_engine.c`), told to `port.c` at the start.
- `build/dec/` (unpacked files, for the Python tools) is made by `tools/extract.sh`.

**Legal: the game is still sold (GOG, Steam). Never publish `screamer/` or anything made
from it** (`build/dec`, `build/png`, `build/screamer_flat*.bin`, `build/decomp`). Check
`git status` before every commit.

**Screamer 2** (`screamer2/`, ignored; the same legal rule, also for `build/dec2`,
`build/screamer2_flat.bin`, `build/ghidra2`, `build/decomp2`) is the work in hand: its record is
**`docs/NOTES2.md`** (sections S2-n: decisions, files, what stayed the same, tools, DOSBox,
plan). Containers, `.3DX` and the track files are Screamer 1's formats; the game logic is new.
`openscreamer -game 2` (or `-data screamer2`) is a race on its tracks (`OS_TRACK=1..7`). The race routines
are the game's own, converted to C by `tools/s2c.py` into `port/src/screamer2/routines/s2_gen.inc` (NOTES2 S2-5g..j).
**`s2_gen.inc` is made from the game's program: git-ignored, never published** (it was in four unpushed local commits;
Danik's go-ahead 2026-10-16: the history rewritten without it, backup bundle `build/w/gitbak/`; NEVER commit it); never edit it, change
the tool, `tools/s2c_fix.txt` or `s2_sim.c`; it is now only the developer's REFERENCE build (cmake `-DS2_REFERENCE=ON`): the normal build takes the hand-written routines alone and needs no converted file. **The interpreter is gone (2026-10-15, Danik: "discard the interpreter build ... when everything is done, we will rewrite manually any routines so that we conform to the law AND don't need the original binary or any interpreter")**: every routine of `s2_gen.inc` is written again by hand (DONE 2026-10-15: `port/src/screamer2/routines/s2_routines.h`, `#define HOOK_xxxxx` + the `--hook` list; each checked to the bit against a reference built from the converted routines alone, and against DOSBox; `tools/x87sym.py` writes a routine's sums out in the machine's order; a constant its type cannot hold is written with a cast, `(float)3.14159274f`, `(double)0.8`; `s2_sim.c` needs `-fno-strict-aliasing`; NOTES2 S2-8; the test workspace is `build/w/rw`); the converted routines are the reference; the game's program is not read either: the menu starts from the port's `s2r_strings` / `s2r_tables` / `s2r_menu_tables` (`STARTL.EXE`, `s2_exe.c`, only for the reference; S2-7, S2-8); the decompiler drops ST0 results and prints some statements out of order -- `tools/s2_sigs.txt`, `tools/s2order.py`, S2-5m; `(float)*(undefined4 *)` is a copy of the bits, not a conversion, S2-5z; every store of a float is a rounding, shown as `f32()` / `f64()` by the language variant `tools/ghidra-ext/install.sh` builds (run it again after a Ghidra update), S2-5za;
The controller's rumble in Screamer 2 (knocks from `0x19aaa`, grass, skids: `s2_rumble_step`, NOTES2 S2-11). Both games found and no `-game`: the launcher, an engine of its own in Screamer's room of letters (`launcher/launcher_engine.c`), first shows a page choosing the game (`PAGE_GAME`, `os_select_game`, NOTES2 S2-10). High resolution (STARTH.EXE: 640 x 400, the same game with doubled places, 'H' files; `-res high` or the launcher's SCREEN, `s2_screen_hi()`, `S2_HI` / `S2K` / `S2_SET` in `s2_routines.h`): NOTES2 S2-9. `OS_COND=1|2` = night / fog, NOTES2 S2-5d; `OS_DIFF=0|1|2` = pro / normal / rookie, rookie if not given, S2-5n; the game's four views on F1-F4 / C, S2-5k; the race frame runs 25 times a second, not 50 -- the game cuts positions to whole numbers and a short step turns that into a sideways pull, S2-5l). The championship is in (S2-5zl: four leagues, 10/6/3/0 points, weather drawn per race, winning opens leagues, tracks and the fifth car; `OS_S2GAME=2`, `OS_UNLOCK=1`, state in `openscreamer.s2champ`; the report screen is the port's plain one; the CUSTOMIZE screen is not done; two players on one machine (mode 0x40, split screen: `s2_menu_two`, `s2_render_two`, `s2_hud_two_draw`, `OS_S2GAME=64`) are in NOTES2 S2-12; **what an `os_slot` points at must be made with `os_keep_calloc`** -- the port's `malloc` is freed between parts, and three slots that were not wrote into the next race's track objects: S2-5zm, which also has F12's `shot_NNN.txt`, the list of what is on the screen). The car's set-ups and CUSTOMIZE (SET-UP line, `openscreamer.s2setup`, `OS_S2SETUP`) and the settings' first values ("MIL"): S2-5zn. Smoke and the road: a puff's lower half shows over the road between it and the camera, not over a crest or wall (`over_ground`, from 64 units over a puff's middle -- from the middle itself it left a one-pixel line through each puff); `g_smg`'s check is "64 rows", not its size (Screamer 1's blend table was lost since ed49408): S2-5zo. Time attack (the ghost = a second car driven again from the best race's controls; `0x2c132`), its free run, and the fifteen best times a track are in (S2-5zk; `OS_S2GAME=1|4|8`, `OS_S2GHOST`; files `openscreamer.ghosts/s2attack<n>.rpl`, `openscreamer.s2records`); `s2c.py` had two faults, now mended: `._1_1_` is a byte of the word, a whole number into a float is its bits. Every track's moving objects face along their paths as the game turns them, and the kinds of game (mode word `0x130d10`: 1 arcade, 2 championship, 4 time attack, 8 free run, 0x40 two players) are surveyed: S2-5zj; `OS_S2ANIMLOOK`, `OS_S2MODE`. The race screen, the trackside cameras, the end's RACE AGAIN / EXIT, view 6's dashboard, the bends' arrows, "1ST" over the leader, tyre smoke, sparks and the obstacles (cones) are in (S2-5q, S2-5r, S2-5zb, S2-5zc, S2-5zd, S2-5ze: the see-through table is MADE from the palette and TRACK_DATA's two smoke colours, not read from `MAPn.SMG`; `OS_LAPS`; a race's picture: `OS_S2RUN=<frames> ... -game 2 build/dec/MAP1 1 --shot f.ppm 1`); the race's sound is the game's own calls answered by the port's mixer (engines, tyres, knocks: S2-5zf); a plain menu of the port's own picks track, car, conditions, level and laps (`s2_menu`, S2-5zg; `OS_NOMENU` skips it); the track's animations with their ambient sounds and the mirror (key M, the game's; R too) are in (S2-5zh); the replay is in (S2-5zp: the race run again from its frames' controls, REPLAY on the ends, the band, ESC / F9 / F11; `os_slot` ids go to 15 now -- 8 used to be the window's; `OS_S2REPLAYTEST`); the CD's music plays from files `track_NN.ogg/.mp3/.wav` (in a race too: MISC.DTR's CD_TRACKS). The game's OWN menu is the default (S2-5zq: its routines converted from 0x38540 with every page, the engine under them answered in `port/src/screamer2/s2_menu.h` -- only while it runs; `OS_S2PLAINMENU=1` the port's plain one; `OS_S2MENU3D=1` forces the game's where a test switch would go straight to a race; tests `OS_S2MSHOT OS_S2MKEYS OS_S2MLOG`; team, name, the rooms, arcade and championship pages, the race from them and back with its results (`s2_menu_race`, `s2_menu_keep`, os_slots 9 / 10), the LEAGUE REPORT; its settings file CHOICE.DAT is the game's own load / save into `openscreamer.s2choice`, also saved before every race and on a closed window; the game itself restarts a league each time it is picked; a race takes the menu's whole race record (damage, set-ups, ...) and its result is kept at the end screen's ENTER, not from a replay; damage (`0x19aaa`: engine power, springs; the look = a car texture's picture flags >> 9 of 128: dents, brake lights, wheel blur, `OS_S2LOOKFLAGS`) is in NOTES2 S2-5zq; the track maps need up to 2599 corners / 1886 faces a model (`MESH_MAX_*`; California's towers were lost), `OS_S2MAPYAW` holds a map's turn to match a picture of the original's; the menu's sounds and the CD's music are in -- the music as files `track_NN.ogg/.mp3/.wav` (the game's `music` folder; `cdaudio.c`, decoders in `port/src/third_party`), the sound device at 44100; the attract race is in -- the menu opens with it, ENTER skips it (`0x37ea9`'s screen: `s2_attract_draw`); ESC in a race is the game's pause screen with its CD player (`0x49f8e`, `0x49aaf`: `s2_pause_*`); the cars' glass draws the reflections' map (`envp*` / `envm*`: a library loaded with flag 4 lends routine 160 its pixels, wraps at 128, reads 16 times as far; `g_env_mat`, `s2_env_slide`; the clip boxes `0x50d6c` / `0x50fb9`: `s2_menu_clip`; the rooms' shadows through the see-through table `0x504f2` makes: `s2_menu_blend`; a game controller in the menu, the game's joystick path `0x31888`/`0x38b2c`: `s2_menu_pad`, `OS_PADTEST6`; replays as the game's files in `openscreamer.s2replays/`, VIEW REPLAY: `s2_rpl_*`, `OS_S2REPLAYLOG`)); `tools/JoinFunc.java` joins a routine Ghidra cut in two, `tools/s2_sigs.txt` takes `...` (sprintf), `tools/s2regargs.py` hints a routine's register arguments. What is still the port's own or unread there: NOTES2 S2-5t. `tools/s2emu.py` runs the program's own machine code against the converted routines (S2-5u), and `tools/s2dos.py` + `s2replay.py` read a race out of the ORIGINAL running in DOSBox and put it through the port (S2-5w): measure against those before believing or doubting the driving -- the port's player car is the original's to the unit on England. The track's set is H (the detail's), the sums are x87 at 53 bits, an arcade race's record is as S2-5w lists it. `tools/s2dec.sh <addr>...` decompiles into `build/decomp2`.
Its image is made with `tools/unle.py --fixups` (real relocation records, no
`RelocateRefs.java`). `screamer-dos [1|2]` runs the originals in DOSBox (`~/dosgames`).
**The MiSTer port has Screamer 2 since 2026-10-16** (Danik: both games in one core, a menu entry each; the core's four sizes and no 640 x 400; analog steering, gas and brake; rumble; the OSD's cheats): its notes are in the core's repository (`~/MiSTer-openscreamer/CLAUDE.md`, "Screamer 2 on the MiSTer"). What it changed here: `s2_screen_hi()` is the H set (`g_s == 2`), the rows from `g_yd`; the steering control a joystick's with a controller there (`s2_controls_pad`, the PC too); START / BACK in the game's menu; the game's menu in the middle of a taller picture (`g_s2m_band`).

---

## The binary and how to decompile it

`STARTL.EXE`, md5 `a83834098e965ebc4bde48d0162542b1`, 1,034,919 bytes. Watcom C/C++32,
DOS/4GW stub + **LE** image. Objects: 1 code at `0x010000` (898,979), 2 BSS at `0x0F0000`,
3 data+stack at `0x100000`. Entry `0x2FEB8` (Watcom CRT). No symbols.

**Relocation (settled empirically):** references in the file are object-relative —
data target = stored + `0x100000`, code target = stored + `0x010000`. This holds for
`push` immediates and for tables too (e.g. filler table "0x722e0" is at flat `0x822e0`).
The transform cannot tell a pointer from a coincidental constant (`0xFF` → a string):
where it matters, require the target to be a known string start / function entry.
Never conclude anything from raw byte-pattern scans; enumerate real operands via Ghidra.

```bash
tools/ghidra-ext/install.sh       # once: Watcom __watcall cspec as x86:LE:32:watcom (user-level)
python3 tools/unle.py screamer/STARTL.EXE -o build/screamer_flat.bin --map build/screamer_layout.json
/opt/ghidra/support/analyzeHeadless /tmp/ghix screamer -import build/screamer_flat.bin \
    -processor x86:LE:32:watcom -loader BinaryLoader -loader-baseAddr 0x0 -noanalysis \
    -scriptPath tools -postScript CreateEntry.java
/opt/ghidra/support/analyzeHeadless /tmp/ghix screamer -process screamer_flat.bin -analysisTimeoutPerFile 1800
/opt/ghidra/support/analyzeHeadless /tmp/ghix screamer -process screamer_flat.bin -noanalysis \
    -scriptPath tools -postScript RelocateRefs.java
/opt/ghidra/support/analyzeHeadless /tmp/ghix screamer -process screamer_flat.bin -noanalysis \
    -scriptPath tools -postScript DecompFunc.java 0x10bfc
```

`__watcall`: args in EAX, EDX, EBX, ECX, then stack; return EAX; caller cleans.

**For the FPU-heavy game logic:** `python3 tools/patch_fpu.py build/screamer_flat.bin
build/screamer_flat_fpu.bin` (inlines Watcom's helpers), import as its own project
(`/tmp/ghix2`, `-noanalysis`), decompile with `tools/DecompAt.java <entry>...`.
**`0x4d7b4` truncates, it does not round**: Ghidra's `ROUND()` is a `(int)` cast.
Ghidra drops stack-passed float args to `0x22b60` / `0x22bcc` / `0x220fc` and to `pow`:
read those from `objdump -D -b binary -m i386 -M intel`. A label `_LAB_00018fe4_4` means
`0x18fe4 + 4`. A table in the data object may be overwritten at start-up: look for its
loader before trusting the image's values.

Pitfalls: Ghidra has no LE loader (import the flat image, never the EXE); no PyGhidra in
headless (scripts are Java, need `-scriptPath`); never pipe headless output through `tail`
(log to a file); keep `unle.py`'s short-page assert.

Decompiled text is kept in `build/decomp/*.c` (player_update, collision, camera,
opponent, hud_text_sprites, timers, race_end, props_and_animations, smoke, sound, menu,
menu_scene, modes, time_attack, championship, replay, records, cheats, demo_camera,
remaining_logic, hmi_fmmidi). All of the game-logic range `0x10000`–`0x30000` has been
read; unread: the network code's insides, the 3D engine / drivers the port replaces.

---

## File formats (all solved; details in NOTES "Asset files", "How the track is built")

- **`.DAT` container:** data, then directory of 32-byte records (16-byte name XOR `0x3A`,
  offset, stored size, unpacked size, method), then uint32 directory size. Method 0 =
  stored, 1/2/3 = **LZW** (LSB-first, 9–12 bits, clear 256, end 257, no header).
  `tools/dat_container.py list|extract`, `tools/lzw.py`.
- **`.3DX` / objects in `MAPn.UNR`:** header `+0x14` count, `+0x18` offsets; block header
  `+0x00` bounding radius, `+0x0C` position record, `+0x10` vertices, `+0x14` faces,
  `+0x18` flags (`0x2000` reflective, `0x800` hub, `0x1` tyre, `0x200` body), `+0x1C`
  vertex array (int16 xyz), `+0x20` per-vertex normals or −1, **`+0x24` per-vertex UVs**
  (int16 u, v, 0), `+0x28..+0x44` eight per-octant face-order rows. Face = 36 bytes:
  `+0x02` flat colour, `+0x04` material (byte offset in MLB), `+0x06` n, `+0x08` closed
  loop of vertex byte offsets (/6), `+0x14` normal (16384 = 1, points AWAY from the
  visible side). Local Y is up. Use the stored winding as is.
- **`MAPn.UNR`:** blob size, object count, offsets. **`MAPn.MMP`:** two-level 256×256 grid;
  cell = five (base, count) pairs; runs 0/1 = 64-byte piece records (`V`, X, HEIGHT, Y,
  heading `T`, 2048 = a turn); **run 0 = the drivable area**; array 2 = road centre
  points (angle, x, y), array 3 = wall segments (angle, mid, two ends).
- **`MAPn.MLB`:** 16-byte material = filler routine (16 solid, 64 colour 0 transparent,
  224 see-through via SMG, 128 flat colour from the face, 160 reflection), texture
  record, U / V extent; texture = frame count + frame offsets; pixels are 256 bytes a
  row always. **`MAPn.SMG`:** 64 × 256 blend table (row 0 identity). `.COL` = VGA palette.
  `.BCK` = 512×256 PCX backdrop.
- **`.SPL`:** SEVERAL splines per file: `count, start_node, count × 56 bytes`. Follow
  `next` (`+0x10`). The game's curve is a quadratic B-spline over the HANDLES (`+0x14`,
  `+0x20`), two pieces a node. `OPP` = 9 opponents + player (start nodes = the grid);
  `ANM` moving scenery; `CAM` intro cameras; `RPL` trackside cameras; `OST` / `CNG` /
  `SLA` = PROP LAYOUTS by game mode (height field = prop kind).
- **`.MRK`:** 32-byte lap markers: radius, kind (1 tunnel), `+0x08` opponents' pace,
  `+0x0C` slip, flags (2 line / checkpoint, 4 "bend" commentary), x, y. `SLA.MRK` = gates.
- **`.DTR`:** plain text tables, values prefixed `d` `f` `x` `s`. `CARS.DTR`, `MAPn{A..E}.DTR`
  (letter = difficulty), `MAPnDAT.DTR` (`OSTACLES` — the typo is the data's — `ANIMATIONS`,
  `SOUND_FX`), `SFXSBASE.DTR`, `MENU.DTR`. Texts: `LOCAL.DAT` `.TXT`.
- **`.PKC`** run-length pictures; **`.FNT`** multi-font, 2 pixels a byte, 16-colour ramps;
  **`.SPR`** sprite sheets; `GRAF.DAT` plain PCX. Sound: `.RAW` 8-bit unsigned 11025 Hz.
  Music: `MUSICn.HMP` (HMI MIDI) + `MELODIC.BNK` / `DRUM.BNK` (AdLib banks).
- Tools: `render3dx.py`, `render_track.py`, `mmp_dump.py`, `mlb_dump.py`.

---

## The port (`port/`)

```
(old names in the notes: `docs/FILE_NAMES.md`; the scheme: `docs/ENGINE_ARCHITECTURE.md` 3.4)
port/src/host/session.h   the hosts' one loop: which engine has the game in hand, a picture's worth of it a call, the change from one to another
port/src/host/sdl/main.c  main(): the program with a window: the start, and the session's pictures one after another
                     (`<game>_engine.c`; a race made ready in `<game>_race_setup.c`, its flow in `<game>_race.c`;
                     what a menu tells a race: `<game>_race_order.c`, docs/ENGINE_ARCHITECTURE.md 3.3)
port/src/engine/engine.h  the contract between a host and a game; flow.c: the games' parts behind it, by steps (the three games, the launcher; Screamer 2's own menu too: `S2M_SHOW` / `S2M_CALL` in s2_menu.h; no coroutine since stage A6)
port/src/common/     raster.c picture.c materials.c view.c draw.c track.c text.c ...: what the three games draw with
                     (what came from main.c and where it is: the second table of `docs/FILE_NAMES.md`)
port/src/common/mesh.c unr.c scene.c   objects, MAPn.UNR, MAPn.MMP
port/src/screamer/s1_sim_drive.c     the player's car (header comment lists every game routine)
port/src/common/sound.c music.c fmchip.c nuked/   mixer, HMI music player, OPL chip (Nuked OPL3, LGPL)
port/src/common/maths.h   sin, cos, pow ... of the program's own, in place of <math.h>: the same bits on every system (docs/ENGINE_ARCHITECTURE.md 3.3)
port/src/host/host.h controls.h frame.h  window, picture, events, keys held; the car's controls; a race picture's turn: no SDL
port/src/host/clock.h sound.h log.h thread.h   the one clock (fixed with OS_CLOCK), the sound device, OS_HOSTLOG, the filler's second thread: no SDL
port/src/host/message.h  what the code prints (printf, fprintf(stderr ...)) goes to the host: the terminal, or a frontend's log
port/src/host/controls.c  the controls' rules, for every host: CONTROLS.CFG, the CONTROLS page, the controller's layout, which button is which menu key, the two players; a host only says what is held (input.h)
port/src/host/sdl/   window.c keys.c controls.c clock.c sound.c thread.c: SDL's answer to them (controls.c: its game controllers)
port/src/host/libretro/  the Libretro core's answer to them, and the API (libretro.c): the three games in software (stage C1), cmake -DOS_LIBRETRO=ON, no SDL; content.c what was loaded, options.c the Core Options
port/src/engine/options.h  the switches of a run, a table filled from the environment at the start (getenv / setenv in the code)
port/src/engine/keys.h    the keys and events the games know (OS_KEY_, os_event)
port/src/engine/player_input.h  from what is held to the six controls; no SDL, no state of its own (NOTES 31)
port/src/host/port.c      one-program glue, directories, containers, Windows differences
port/src/screamer/ screamer2/ screamerrally/   the three games, prefixes s1_ s2_ sr_, `<game>_<task>[_<part>]` in each
port/attic/          dead first versions, kept as a record only
```

```bash
cmake -S port -B port/build && cmake --build port/build
port/build/openscreamer                       # intro, menu, race
port/build/openscreamer build/dec/MAP1 1      # straight into a race on track 1
port/build/openscreamer build/dec/MAP5 5 --shot out.ppm 300   # one headless frame
SDL_VIDEODRIVER=dummy OS_DRIVE_DEMO=3000 port/build/openscreamer build/dec/MAP1 1   # robot lap
tools/release_linux.sh ; tools/release_windows.sh             # dist/ packages
```

**Headless tests must set `OPENSCREAMER_HOME` to a scratch directory** — they can
overwrite records, ghosts and the name. `openscreamer --help` lists options, keys, files.

**Design:** 320×200 software framebuffer of palette numbers, 8 bits a pixel as the game's
own (since 2026-10-16; shown through `g_pal` with the fades as palette fades: `show_palette`)
(HIGH = 640×400, the game's two sets, both shown 4:3; the MiSTer's sizes and their test switches `OS_TALL` / `OS_WIDE` are not in this fork); SDL2, linked **dynamically**
(the state restore between parts puts the program's `.data` / `.bss` back — a static SDL
would be inside it; on Windows SDL2 must stay a DLL); a depth buffer, not the engine's
painter's sort (but the three games' software races: by the engine's own sums, NOTES 34, NOTES2 S2-13, S2-14); fixed 50 Hz physics; triangles filled by two threads.
Lens: `screen = centre + coord × 128 / (depth + 128)` (not Rally's), eye line 65 % down. 1 m = 328 units.
One process: the session (`host/session.c`) has the one loop that shows pictures; behind it (`engine/flow.c`) a game's parts run one after another, and parts hand over with `os_next` / `os_go`.
Data directory: `-data`, `$OPENSCREAMER_DATA`, `./screamer`, … ; home: `-home`,
`$OPENSCREAMER_HOME`, cwd if it holds the port's files, else `~/.config/openscreamer`
(`%APPDATA%\openscreamer`). Files: `openscreamer.cfg`, `.records`, `.champ`,
`.replays/`, `.ghosts/` — the port's own formats, never the game's `CHOICE.DAT`.

**Keys:** arrows drive, A/Z gears, C / F1–F4 views, F5 FPS, F11, F12 shot, M radar zoom, R the mirror (Screamer 2),
P CD player, BACKSPACE back on the road, ESC = PLAY AGAIN?. `-d` developer mode: TAB /
1–4 (DRIVE RIDE WALK FLY), mouse look, `[` `]` HOME, V, I, G, K, L, N.

**Test switches** (environment; more in NOTES by section): `OS_DRIVE_DEMO=n` robot,
`OS_CAR`, `OS_VIEW`, `OS_LAPS`, `OS_TIMER`, `OS_DIFF=0..4`, `OS_MODE=cones|slalom|attack`,
`OS_GHOST`, `OS_CHEAT=<bits>`, `OS_MIRROR=1`, `OS_UPDOWN=1` (the launcher's two turned pictures), `OS_UNLOCK=1`, `OS_RES=low|high`, `OS_DETAIL=0..3`,
`OS_INTRO=1`, `OS_NOINTRO`, `OS_NOPADS=1` (no controllers: always set it for an automatic run with a window; the dummy video driver implies it), `OS_MENU_SHOT=screen,pick,file`, `OS_MENU_PAGE`,
`OS_MENU_KEYS="UDLREXS"`, `OS_MENU_STEPS`, `OS_POS=x,y,z` + `OS_HEADING`, `OS_YAW`,
`OS_PITCH`, `OS_OVERHEAD`, `OS_INSPECT`, `OS_ANIMCLOCK`, `OS_SNDWAV=<file>`, `OS_SNDLOG`,
`OS_MUSIC=n`, `OS_MUSICVOL`, `OS_SFXVOL`, `OS_SFXLP`, `OS_MUSICLOG`, `OS_PADTEST`,
`OS_REPLAYCHECK`, `OS_CYCLETEST`, `OS_LOAD_SHOT`, `OS_FRAMELOG=1` (frames a second and the port's work on one),
`OS_CLOCK=<microseconds a picture>` (the fixed clock: a run repeats; with it `OS_SEED`, `OS_CLOCK_END=<ms>`, `OS_SOUND_BLOCK=<frames>`), `OS_HOSTLOG=<file>`, `OS_RESTART=<pictures>,<times>` (the game stopped and started again); off-switches `OS_NOCARS NOOPP NOHUD
NOTIMER NOPROPS NOANIMS NOSOUND NOMUSIC NOSPEECH NOREPLAY NOCRASH NOLEAN NOSNAP NOTIE
NORUMBLE`; dumps `OS_WALLCHECK HOLES TRACKMASK WHATAT HITDUMP GROUNDDUMP OPPDUMP PROPDUMP
MODELOG TILTCHECK STACKED DOPPLERLOG INTRO_LOG`.

---

## What was read out of the game — index into `docs/NOTES.md`

| § | area | the essentials |
|---|---|---|
| 1–5 | track | The track IS the MMP-placed UNR pieces; UVs per vertex; no lighting; Bezier / B-spline paths |
| 6–7 | cars, `.DTR` | 12 blocks a car, each with its own position; nose towards local −Z; 13 cars = 7 models × 2 |
| 8 | driving | player record `0xf918`; race frame `0x2002f`; engine, brake, steering, skid, grass, ground contact |
| 9 | walls | run 0 = drivable; wall segments; four body corners at the wheels; wall response `|sin|⁴` |
| 10 | cameras | view table `0x1da0`, player gets rows 0, 1, 2, 6; fly-across on change; cockpit `.PKC` + needles |
| 11 | opponents | follow their spline at `max_spd × pace`; two-circle car collisions; one overtaking rule |
| 12 | race screen | fonts, sprites, clocks, countdown (15 s, + left/5 + bonus), radar, start lights, end screen |
| 13 | backdrop | copied 512×256, twice round per turn |
| 14 | props, moving scenery | props from the mode's layout spline; scenery moves only within 52000 units |
| 15 | animation | clock 3.33 s; texture frames; car frames (paint / brake / slow); moving parts; wheels, shadow, smoke, lean, reflections, crash |
| 16 | heading snap | stored `T` slightly short; the port snaps to 5° (its own; not in the software races, nor in Rally) |
| 17 | sound | sample = row of `SFXSBASE.DTR`; engine pitch; commentary events and triggers; Doppler; pan; song order from `CD_TRACKS` |
| 18 | menus | pages, items, assets; mesh limits 2560 / 1792 ("array full" is never harmless) |
| 19 | gameplay | difficulty = data-file letter (default B); what the cameras follow |
| 20 | special modes | cone carnage, slalom, time attack + ghost (`.ATK`) |
| 21 | championship | 53 stages, four leagues, points 9/7/5, targets 42/46/50/54 |
| 22 | replay | the game records CONTROLS and re-runs the race; PLAY AGAIN? |
| 23 | records, name, unlocks | five laps + five totals a track; name before every game; level unlocks tracks |
| 24 | reversed tracks | 7–12 = `MAPnI.DAT` + road direction turned |
| 25 | cheats, menu sounds | TAZOR VTELO INVER ABURN MONTY JOINT CLOCK MIRRO UPDOW; saved replays |
| 26 | menu scene, intro | one 3D scene, letters are cubes; attract race with credits and per-car cameras |
| 27 | hi-res, settings | hi-res = low doubled (STARTH read for the race screen only, §34); `openscreamer.cfg`; crash fall-back |
| 28 | CD player, last pass | every race fades 0.5 s; listener = player's car (camera in the intro); tick = 1/100 s |
| 29 | one program | state save / restore, directories, developer mode |
| 30 | the audit | DETAIL = far plane (27808 / 27808 / 43808; ULTRA is the port's); `track_under` = first face in the game's order; running order; lop-sided skid; smoke; props tilt; carpets and same-place objects; HMI mixer read (no filter in it) |
| 31 | loading, controls | loading screen; `CONTROLS.CFG`; controller layout (port's own); revving on the grid |
| 32 | music | HMI player in STARTL + `fmmidi.com` from `HMIMDRV.386` → OPL2 register writes; nine voices |
| 33 | menus beside DOS | lens + 128, STARTH's letter room, fly at the end, replay screen, championship order, what the menu keeps |
| 34 | race picture as DOS | in software Screamer's races are drawn by STARTL's / STARTH's own sums (`s1_draw_world.c`): what is shared with the sequels, what is its own, 24 moments of 24 the same to the pixel |

## Hard-won rules — do not rediscover

- **When a format question stalls, find the code that consumes the field.** Statistics
  and plausible pictures agreed on wrong answers for days.
- **If you are adding a knob, a per-material table or a "skip these pieces" rule, stop:**
  the data already says it.
- Dead ideas (never resurrect): textures as 256×16 strips; lit/shaded colour pairs;
  world-space UVs; reordering face corners; `T` "is not a heading"; a road built from
  splines; the port's own road-edge measurement; a car's size from its model (track 4's
  includes the headlight beam); skid marks (there are none); view-table row 5 as a
  driving view; the striped wall `V81` "missing half" (it is right).
- Sign traps: the game's wheel `track` is negative (car leans the wrong way otherwise);
  the port's lean is + when the RIGHT side is higher; the skid really is lop-sided.
- Moving scenery (objects with frames) is modelled Z-up; a frame is the block's whole matrix on
  (x, y, z) as stored (NOTES2 S2-5b). Check such an object from four sides, in both games.
- Only the hub disc spins, not the tyre block. A car drawn anywhere needs a `car_pose`.
- Per-FRAME quantities in the game (Doppler, lean kicks, prop lift, wheel turn): the port
  assumes 30 frames/s.
- Opponents: no smoke, no suspension, never hit props. Opponents never swap places among
  themselves. `beat` and `well` commentary have no trigger in the game.
- Overlaps in the data (two objects in one place, grass "carpet" tiles above the road)
  are settled in `raster_tri`, not by editing data.
- Orbit a car with `OS_POS` / `OS_HEADING` shots from eight sides; one side-on shot
  misses things.

## The port's own (not the game's)

By necessity: depth-buffer renderer (menus, 3Dfx, sizes the originals lack), SDL mixer and pan law, the 3.2 kHz output filter on
effects, chip loudness against effects (2.6 × `OS_MUSICVOL`), 50 Hz step, save formats,
the CD player's stand-in songs. By decision: heading snap; the wall put-back (30 units
INSIDE the line, never outwards); ULTRA detail; hi-res layout = low doubled; BACKSPACE;
developer mode; one-second loading hold; controller layout; rumble.

## Open

1. Danik to judge: a real controller (§31); the lop-sided skid, the signs' grey backs,
   the heading snap, the music's loudness (§14, 16, 17, 30); smoke "a bit darker" in the
   original and the engine's timbre — both unexplained, a DOSBox recording would help.
2. Not built: network game, the attract mode that plays a replay file (mode bit `0x80`),
   the CD's eject, replays kept with the game's records; STARTH.EXE unread; `fmmidi3.com`
   (OPL3) unread; the 84 MB of static arrays.
3. Windows build never tried on real Windows; Linux release not on another distribution.

---

## Repository, version, releases

`github.com/ItsDanik/openscreamer` (public, GPL-3): `port/`, `tools/`, `docs/`, this file,
`README.md`. `.gitignore` keeps out the game, `build/`, Ghidra's project and what the
program writes. Version = `VERSION` + one per commit since it changed
(`tools/version.sh`; `openscreamer --version`); nobody edits a number to commit.
Releases: `tools/release_linux.sh` (Debian 11 container, glibc 2.27, SDL2 ≥ 2.0.9) and
`tools/release_windows.sh` (MinGW-w64, tested under wine only; under wine's dummy video
use `SDL_RENDER_DRIVER=software`); GitHub release `v<version>`, pre-release while beta.

**MiSTer:** the core is `ItsDanik/openscreamer_MiSTer` (`~/MiSTer-openscreamer`, released;
its own CLAUDE.md), taking this source as a submodule. Branch `mister` is kept equal to
`main`: work on either, fast-forward the other. The FM chip is in the framework
(`~/Hybrid_MiSTer`, host version 10, jtopl); there only `fmchip.c` is replaced.
**In this fork the MiSTer host is archived** (24 December 2026): tag `archive/mister`, not in `main`;
what it needs to come back is in `docs/ENGINE_ARCHITECTURE.md` 3.6.


## macOS fork follow-up (2026-11-15)

Metal/OpenGL runtime selection, regression evidence and the opaque C GPU boundary:
`docs/SCREAMER2_RENDERERS.md`. Rally asset and executable assessment with staged
integration gates: `docs/assessment/SCREAMER_SERIES_ROADMAP.md`. Research binaries,
extracted assets and captures remain private under ignored `build/`.

Rally R0–R2 are implemented; R3/R4 remain partial (see
`docs/assessment/SCREAMER_RALLY_CLOSURE.md`); see `docs/SCREAMER_RALLY.md`
and `docs/assessment/SCREAMER_RALLY_RACE.md` for launch, evidence and limits.
`sr_sim_car`, `sr_sim_drive`, `sr_world_path`, `sr_sim_ai`,
`sr_sim_laps` and `sr_sim` are caller-owned frontend-neutral C services. Keep world queries
injected, borrowed path bytes immutable, and UI/audio/files in standalone adapters
(`sr_race_host.h`, `sr_race.h`, `sr_draw_effects.h`, `sr_sound.h`). Never alias
S2 raw records or link original x86. All race entrants track OPP, not the DIR
bend-arrow catalogue. Use reciprocal scene depth only for Rally driving; preserve
S1/S2 rendering defaults. Test foreground car/background road occlusion on both
GPU backends when changing this boundary.

Developer-only original-code oracles are `tools/verify_rally_*.py`; content,
original executables, derived research and captures remain private in `build/`.
Numerical rule/path/AI checks are scoped comparisons, not full race equivalence.
Six-car Arcade/Championship races use integrated original traffic, contact,
roster/grid/AI setup and spark services. Full-frame ordering, initial settling,
camera, HUD, smoke and audio mixing retain open comparisons/adaptations. Never claim complete
original AI/collision timing, original pixels/sound, subjective listening or
physical controller validation from automated results. Restart/replay must keep
same-backend state and capture exact; cross-backend image rounding tolerance is
explicit in `tools/rally_image_compare.py`. Session fingerprints are private
fixtures, not a public save-state format.

R4 adds `sr_menu_state.c/.h` (caller-owned choices/profile/championship/codecs)
and standalone `sr_save_host.h`/`sr_menu.h`. See
`docs/assessment/SCREAMER_RALLY_FRONTEND.md`. Native menus use Rally text/fonts/BKK
art plus original room/car/map meshes and checked camera arithmetic. Five main
choices and separate mode paths are integrated; native garage controls, setup
slots, name keyboard and choreography still prevent R4 closure. Profile/replay formats
are versioned little-endian native contracts, not DOS formats or save states.
Protect malformed profiles from overwrite and replace completed files atomically.
Watching a replay must never award progression/records. Backend choices made in
the launcher must survive per-game defaults (persistent keep.backend_selected).
Original Rally data uses 4/5/6/7 league races, six entrants and 10/6/3/1/0/0 points; do not reuse
S2's different tables. CD music maps through Rally MISC.DTR; media stays private.
No Libretro core is released; retain caller ownership and opaque boundaries. The core (stage C1, 25 December 2026: the three games in software, content = an empty `.openscreamer` file in the installed game's folder, Core Options, two RetroPads; since stage C3, 27 December 2026, Screamer 2 and Rally in 3Dfx too, macOS, by the program's own `glide_gpu.h`: OpenGL or Vulkan in the frontend's context, `host/libretro/gl.c` and `vk.c`, or the CPU, `glide_soft.c`; save states, rewind and run-ahead in the three games since stage A6 (Rally's race and menu keep theirs in one record each, written whole but for the addresses its beginning gave it: `os_state_outside`; a part whose beginning takes more turns than one says so: `os_flow_beginning`): a module lists its state in `<module>_state_list`, format and helpers in `engine/state.h`, every other variable that may differ is named with its kind in `tools/state/not_state.txt`, and `tools/state_check.py` -- `ctest` in the core's build runs its short form -- loads states in another process and prints by name a variable that is in no list; `OS_IMAGE`, `OS_IMAGE_CHANGES`, `OS_STATE_FILL`, `OS_PICTURE_FORGET` are its switches; the picture is in a state only from where a part says `picture_stands()` -- a part that shows its last picture again or draws over it must say so, and the check's run with pictures spoilt tells which does not; docs/ENGINE_ARCHITECTURE.md 3.9) is one more host, `port/src/host/libretro/`, built with `-DOS_LIBRETRO=ON` (docs/ENGINE_ARCHITECTURE.md 3.8, README "Libretro core"). The core takes no switch from the environment: a check's go, as lines `NAME=VALUE`, into `openscreamer/check.txt` of the frontend's System directory (`tools/state/front.c` writes its own environment's there).


Rally's 3DFX profile is separate from S2: `sr_draw_glide.c` reconstructs original
texture conversion (private original oracle: `verify_rally_glide.py`); since 26 December 2026
texture size, resampling, material state and fog tables, proven equal in the two original 3Dfx
programs, are one file for both, `common/glide/glide_material.c`. Preserve explicit native scene visibility depth
until original painter subdivision is integrated; do not claim Voodoo pixel
parity. Launcher stable saved IDs 5/6/7 mean Rally indexed/65K/3DFX; Backend stays
last and letter height must not shrink. Menu GRAF2 RGB565 must restore the chosen
race variant. See `docs/assessment/SCREAMER_RALLY_3DFX.md`.

macOS fork, 2026-11-17: shared 65K glass fast-path and same-object translucent-layer fixes; targeted S2/Rally menu/race coverage and remaining limits in `docs/assessment/SERIES_65K_WINDOW_SEAMS.md` (NOTES2 follow-up).
