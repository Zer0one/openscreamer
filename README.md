# OpenScreamer

A reimplementation of *Screamer* (Graffiti / Virgin Interactive, 1995, MS-DOS) and *Screamer 2*
(Milestone / Virgin Interactive, 1996, MS-DOS) for Linux, Windows and macOS ARM64, written by reading the
original programs.

- **Screamer**: the whole game — the six tracks and their reversed versions, the championship,
  time attack, cone carnage and slalom, replays, records, the menus and the intro, with the
  original's sound and its music, from the disc's audio tracks or the sound card's FM songs as the
  original's SETUP chose. Its races are drawn by the original's own sums, in 320 x 200
  as STARTL does and in 640 x 400 as STARTH does, wavering textures included.
- **Screamer 2**: the game's own 3D menu with its rooms, arcade, the championship's four
  leagues, time attack with its ghost car, the seven tracks with their weather, the car set-ups,
  damage, replays and best times, the attract race, its sound and the CD's music — in 320 x 200
  or 640 x 400. In software its races are drawn by the original's own sums, wavering textures
  included. This fork also reads the original RGB565 assets for the 65K software renderer
  and provides an experimental native 3Dfx-style renderer using Metal or OpenGL on macOS, at
  640 x 480, the one size of the original 3Dfx program, for its menus and its races. Two players on one screen (MULTIPLAYER, first row) race as
  in the original: the first with the arrow keys, the second with W, X, A, D and 2 / 1 for the
  gears, or each with a game controller; views on F1, F3, F4 and F5, F7, F8. The network game
  (GIOCO IN RETE) of the three games works in the [Libretro core](#linked-machines); in this
  program it says, as the original does without a network, that none was found.

**Beta.** Version numbers look like `0.4.12b`; `openscreamer --version` prints it.

## You need the original games

OpenScreamer contains no part of either game. Both are still sold (GOG, Steam): buy them and copy
each game's folder — the one that holds `DATA` and `GFX` — next to the program, *Screamer*'s as
`screamer` and *Screamer 2*'s as `screamer2` (or name one with `-data DIR`). The games' own files
are read as they are; nothing has to be unpacked. At every start the files are checked and
anything missing is listed by name.

With both folders there, a first page asks which game to play (the last one chosen is lit);
`-game 1` or `-game 2` starts one straight away.

### From an image of the disc

A game can also be read straight from an image of its disc: `-data "Screamer 2 (Italy).cue"`.
Two forms are read:

| Form | What it is |
| --- | --- |
| `.cue` with its `.bin` files | a file a track as Redump has them, or one for the whole disc |
| `.chd` | MAME's packed form of the same |

The image is known by what is in it, not by its name; nothing is unpacked or written beside it,
and the disc's audio tracks are the game's music as they are. The same disc gives the same game
and the same sound to the sample in either form. One track by itself (an `.iso`, a lone `.bin`)
and a disc packed in a zip are not opened: unpack the zip and open its `.cue`, or make a `.chd`.
(A zip of an installed game's folder is another thing, and is read as that folder.)

### An archive of a game's versions

`openscreamer-pack`, built beside the program, makes one archive a game out of a folder of disc
images:

```
openscreamer-pack ~/discs --out ~/games
```

It looks through the folder, and the folders in it, for images of the three games' discs: `.cue`
with its `.bin` files, `.chd`, and -- this tool alone -- a zip that holds a cue sheet and its
files, as Redump's sets are passed on. A disc is known by what is on it, not by its name, and
anything else is passed over. For each game found it writes `Screamer.gamepak`, `Screamer 2.gamepak`
or `Screamer Rally.gamepak` with every version of the game that was found:

- a version is a disc as its buyer got it: a release's files (the table below) with its music.
  Each distinct file is kept once, and what comes out is the disc's to the byte;
- the same music is kept once, as FLAC. The discs of a game have their tracks in one order, and
  a track is the same recording as another disc's track of that number when its sound is as long
  to a tenth of a second -- the silence at its ends, and a click of a few samples in it, are not
  counted. The version that comes first in the table keeps its samples; the others play that
  recording from where their own begins. So from an archive a version may play another
  pressing's samples of its music, and from the disc's image it plays its own. A track that is
  longer or shorter is another recording and kept as it is: *Screamer (USA)* has two such, and a
  third (track 7) that is as long as Europe's but another transfer of it, which the table marks
  as that disc's own. Every version is read back and set against its disc before the archive
  takes its name: files to the byte, each track's length, and its samples or its length of
  sound. The seven versions of Screamer 2 make 0.46 GB, the four of Screamer (from five discs)
  0.41 GB, Rally's two 0.42 GB;
- a disc the table does not know -- files of no release, or a known release with tracks of no
  known disc -- is reported with the line to add to the table and **not** packed. The program
  still starts such a disc from its image, with a notice;
- the same version found twice is taken once; an archive that is there is added to and keeps
  what it has; nothing is written over a file that is no archive unless `--force` says so;
  `--dry-run` only says what would be done. The folder of images is never written to.

`-data "Screamer 2.gamepak"` plays from the archive: its first version (the English one, below), or the one `-version` names
(`-version s2-italy`; the start prints the names it has). The launcher finds an archive that
lies where it looks for the game's folder, and the [Libretro core](#libretro-core) loads one as
content. An archive is an ordinary zip with a list in it (`openscreamer.txt`), the files and the
music as they are; only its name ends in `.gamepak`. Those made before 0.6.280b end in `.zip`: they still
open, and renamed they are archives like the others, which `openscreamer-pack` adds to.

**A zip or a folder, the same thing.** An archive unpacked into a folder -- with any unzip (some want it named `.zip`) -- is
the same archive and is read by the same code: `-data "Screamer 2"` for the folder plays as
`-data "Screamer 2.gamepak"` does, picture for picture and sample for sample. And a folder of an
installed game's files (`DATA`, `GFX`), zipped or not, is an archive of one version. Wherever a game
is looked for, the program and its launcher take either form alike, and so does the core (a folder by a [placeholder](#libretro-core)).

### The releases of a game

The games were sold on more discs than one: other countries, other languages, later printings.
The program knows a copy by its files and says which release it is at every start:

| Game | Release | Discs with these files (Redump's names) |
|---|---|---|
| Screamer | Europe (1995-10) | Screamer (Europe); Screamer (Europe) (Rerelease); Screamer (Europe) (Sold Out Extreme) |
| | Europe (1995-11, Rev. 1) | Screamer (Europe) (Rev 1); Screamer (Europe) (Rev 1) (Alt); Screamer (Europe) (Sold Out Software) |
| | USA (1995-11) | Screamer (USA); Screamer (USA) (Alt); Screamer (USA) (Alt 2) |
| | Italy (1995-11) | Screamer (Italy) |
| Screamer 2 | Europe (1996-10) | Screamer 2 (Europe) |
| | Europe (1997-01) | Screamer 2 (Europe) (Rerelease); Screamer 2 (Europe) (Sold Out Software) |
| | USA (1997-01) | Screamer 2 (USA); Screamer 2 (Brazil) (Covermount) |
| | Italy (1996-10) | Screamer 2 (Italy) |
| | Poland (2001-11) | Screamer 2 (Poland) |
| Screamer Rally | Europe (1997-10) | Screamer Rally (Europe); Screamer Rally (Europe) (Sold Out Software); Screamer Rally (Europe) (Sold Out Software) (Rev 1); Screamer Rally (Europe, Australia) (Sold Out Software) (Rev 1) |
| | Italy (1997-10) | Screamer Rally (Italy) (Covermount) |

The date is the year and month of the newest file of the game on the disc; no program or text of the games has a version number.

The discs on one line have the same game data (`DATA`, `GFX`) to the byte. Files that are on no
line still start: the program says that the release is not a known one, names the nearest and
goes by its rules, and prints the line to add to its table (`port/src/engine/releases.c`).

Read from an image, a disc is also known by its table of tracks -- and, where two discs have
the same tracks, by a file of its own -- and named by its own name. The twenty-two discs are
fourteen versions, which is what an archive holds and what is chosen among:

- *Screamer 2 (Europe) (Sold Out Software)* beside *(Europe) (Rerelease)*: the same data and
  the same recordings, but in places a few thousandths of a second of the music are missing or
  there twice. Two versions, *Europe (1997-01)* (`s2-europe-rerelease`) and *Europe (1997-01, Sold Out Software)*
  (`s2-europe-soldout`).
- *Screamer 2 (Brazil) (Covermount)* beside *(USA)*: the same data and tracks, and a program
  that differs in four bytes. Two versions, *USA (1997-01)* (`s2-usa`) and *Brazil (1997-01)* (`s2-brazil`), told apart by the
  program's file; a folder that has the data without it is called *USA (1997-01)*.
- *Screamer (Europe) (Sold Out Software)* beside *(Rev 1)*: the same data and the same
  recordings, but up to a thousandth of a track's samples differ. Two versions, *Europe (1995-11, Rev. 1)*
  (`s1-europe-rev1`) and *Europe (1995-11, Rev. 1, Sold Out Software)* (`s1-europe-soldout`).
- *Screamer (Europe) (Rerelease)* and *(Sold Out Extreme)* beside *(Europe)*: everything the
  game uses is the same, the music to the sample, only a moment later on the disc. One version,
  *Europe (1995-10)* (`s1-europe`).
- *Screamer Rally (Europe)* and its *(Sold Out Software)* discs: the same data, and the same
  music to the sample but for the last half second of some fades, too faint to hear, that the
  later discs cut. One version, *Europe (1997-10)* (`sr-europe`).
- The discs Redump calls *(Alt)* and *(Alt 2)* have the tracks of the disc they are named after,
  a few samples earlier or later: they are that disc's version.

A disc of a known release whose tracks are no known disc's is said so, with the line to add.

**A release plays as its own program did.** Where the programs of two releases of a game differ,
the port does as the one of the release in hand; nothing of either is put right. Screamer 2 has
two: the first, of October 1996, on *(Europe)* and *(Italy)*, and that of January 1997 on every
later disc. By the first the attract race has no music until a race was run from the menu with
MUSIC on, and none with MUSIC off; a free run started with RACE AGAIN no longer takes a quicker
lap's times for the best; a race without music leaves a track of the pause screen's CD player
playing into RACE AGAIN; and the room of a new league opens with the menu's music playing on. By
the second the attract race always has its song, MUSIC off too. What else differs in the two --
a joystick's sensitivity, the network game, the video card's mode -- the port has not
([the ten routines](docs/NOTES2.md#s2-16-the-two-programs-october-1996-and-january-1997--2026-12-26)).

Best times, leagues, ghosts and replays are kept a version, in a folder of the home directory
named after it (`s1-italy`, `s2-europe-soldout` ...; a folder of files no disc is known of: its
release's): they only hold on the files they were made with. What was kept before releases
were told apart is copied, once, to the first of its game that is started; the old files are
left where they are. Settings are for every version.

### Choosing a version, opening an image

The launcher's first page has the games that were found, then **OPEN DISC IMAGE** and
**OPTIONS**. A game's versions are looked for in one fixed order: its folder (`screamer2`),
then, where that folder is looked for, a folder by the game's name (`Screamer 2`), then the
archive by it (`Screamer 2.gamepak`), then a zip by it (`Screamer 2.zip`). Each may hold the game's files or an archive, and
their versions make one list; a version that is in two places counts once, the first's, and the
start says so. The list stands in one order wherever the versions were found: the English ones
first, *Europe* at their head, then *Italy* and *Poland*; files of no known release come last.
**The first of the list is the one played until another is chosen**, so English where it is
there. The [Libretro core](#libretro-core) has the same list and the same default.

**OPTIONS** has the core's four categories, a page each. Enter or Right takes a line's next value; Left takes a
version or a volume back; BACK or Esc returns to the page before. The foot of the page says what the lit line's value means. Where a page has more than
eight lines the list moves with the lit one, and a small arrowhead at the right says where there is more.

- **SYSTEM OPTIONS.** **NET FIXES** is the core's *Network Game Fixes* ([below](#linked-machines)), for when the network game works in this program too. **SCREAMER**, **SCREAMER 2** and
  **RALLY** say which version of each game is started, by a short form of its name ("ITALY", "SOLD OUT"; "UNKNOWN" for files
  of no known release); the whole name is at the foot, and which it is where more were found. A game that was not found has `-`.
  **PHYSICS 1**, **PHYSICS 2** and **PHYSICS R** are the pace of the race in Screamer (30HZ or 50HZ), Screamer 2 (20HZ, 30HZ or 40HZ) and Screamer
  Rally (30HZ, 40HZ or 50HZ), that of a faster or of a slower PC of the time ([below](#physics)). **CAR FIX** keeps a damaged car on the
  track in Screamer 2 and Screamer Rally ([below](#damaged-car)).
- **VIDEO OPTIONS.** **RESOLUTION** is the picture's size. **FRAME RATE**, 3DFX too: 50HZ, the speed of the original;
  60HZ, or 60Hz (Interpolated), the same speed with pictures drawn in between ([below](#frame-rate)); 30HZ, the speed of 50 with fewer
  pictures. Music and sound never change. **DETAIL** is how much scenery the three games draw and how far ([below](#detail)). **VIEW** is the view every
  race starts in, LAST, ROAD, COCKPIT, NEAR or FAR, the core's *Default View* ([below](#default-view)). **MIRROR** and **UPDOWN** turn the race's picture.
  **COLORS**, **RENDER** and **BACKEND** are said below. **3DFX LOGO** is the logo before the game in 3DFX, AUTO or OFF ([below](#3dfx-logo)).
- **AUDIO OPTIONS.** **MUSIC** is Screamer's choice of music, **CD VOLUME**, **FX VOLUME** and **FM VOLUME** are the DOS mixer (both below).
- **INPUT OPTIONS.** **CONTROLS** opens the page of the keys and the game controllers (below). **RUMBLE**, ON or OFF, is the controllers' vibration.

**OPEN DISC IMAGE** asks for a `.cue` or `.chd` file in
the system's own window and starts that disc's game; a file that is no disc of the three games
is said so and the launcher stays. The last folder looked in is remembered; the launcher does
not search for images by itself. The line is there on macOS; on Windows and Linux an image is
named with `-data`.

**COLORS** (256 or 65K) and **RENDER** (SOFTWARE or 3DFX, on macOS) are for Screamer 2 and Screamer Rally, which start
in 3DFX with 65K colors until you choose otherwise; a choice made before is kept. Files of a version that has no
3Dfx or 65K graphics play with the best they have, and a notice says so.
**BACKEND: METAL / OPENGL / CPU** says what draws 3Dfx and shows the window (with
CPU the processor draws and Metal shows), with Enter, Right or Space, and remembers the choice. Metal is the first
choice: the program has no Vulkan, which on macOS draws by Metal anyway.
Started without the launcher (`-game 2`), a game is in software with 256 colors unless `-renderer 3dfx` or `-colors 65k` says otherwise. See
[renderer implementation and limits](docs/SCREAMER2_RENDERERS.md).
The [DOSBox-X reference comparison](docs/assessment/SCREAMER2_DOSBOX_COMPARISON.md)
records original 65K/3Dfx observations, the fog/background and shadow corrections,
and the 3Dfx resolution/presentation changes.
[ROADMAP.md](ROADMAP.md) lists the open work on every game. The
[series assessment](docs/assessment/SCREAMER_SERIES_ROADMAP.md) records the verified Rally format reuse.
[Rally native races](docs/SCREAMER_RALLY.md) (`-game 3`) support six physical cars in Arcade and Championship, seven tracks and five selectable models. In software they too are drawn by the original's own sums. [Race verification](docs/assessment/SCREAMER_RALLY_RACE.md) covers traffic, collisions, restart and replay. The [standalone frontend](docs/assessment/SCREAMER_RALLY_FRONTEND.md) uses the original rooms, garage, keyboard, localized settings and league trophies with native controls and persistence. The common launcher lists each game once. Its global Options page selects resolution, colour depth, renderer and backend. [R5 installation and verification](docs/assessment/SCREAMER_RALLY_R5.md) covers the installed macOS bundle.
The [Rally 3Dfx implementation](docs/assessment/SCREAMER_RALLY_3DFX.md) uses
original texture, material-state and fog arithmetic with native Metal/OpenGL rasterization.
The fixed [R3/R4 scope and completion percentage](docs/assessment/SCREAMER_RALLY_PROGRESS.md) separates the [S2 reuse audit](docs/assessment/SCREAMER_RALLY_REUSE.md) from implementation and game verification.
A [Libretro core](#libretro-core) plays the three games from the same engines, Screamer 2 and
Screamer Rally as their 3Dfx versions too. It is in development and not released yet; its first release will be for macOS on ARM64
([Download](#download)).

**Screamer 2's music** was the CD's audio tracks. Put them in a folder `music` inside
`screamer2`, one file a track, named by the track's number on the disc: `track_02.ogg`,
`track_03.ogg` ... (`.ogg`, `.mp3` or `.wav`). Without them the game plays without music.

**Screamer's music** was one of two, chosen in the original's SETUP with the music card: a sound
card's songs (FM), or -- music card "CD ROM" -- the disc's own audio tracks, 2 to 8: track 2 for
the intro, 3 for the menu, 6, 4, 5, 7, 8 and 2 for the six tracks. The disc's tracks are there
when the game is played from a disc image or from an archive, or as files `track_02` to
`track_08` (`.ogg`, `.mp3` or `.wav`) in a folder `music` inside `screamer`. The choice is
**MUSIC** in the launcher's AUDIO OPTIONS (`music_from=auto`, `cd` or `fm` in
`openscreamer.cfg`; `OS_MUSICFROM` for one run): **CD** plays the disc's tracks alone and **FM** the
songs alone, as in the original; **AUTO**, as it starts, plays the tracks, or the songs where the
tracks are not found. With the disc's tracks the race's CD player (P)
lists the tracks that are there, its CD volume is theirs and its MU volume the FM songs' alone,
as in the original.

Screamer 2 and Screamer Rally have the disc's tracks only: there are no FM songs of theirs on the
discs, and nothing to choose. Where a game's tracks are not found, a line at the foot of the
picture says so for some seconds, once at its start, and what plays instead.

<a id="your-own-music-cd"></a>**Your own music CD.** While a game runs, put a disc image with audio tracks (`.cue` or `.chd`) in
its CD drive: in the program (macOS) with the eject button of the game's CD player, in RetroArch with
*Quick Menu > Disc Control > Load New Disc*. Its tracks play in place of the game's and the CD player shows them, up to 20.
A game that asks for more tracks than the disc has begins again from the first. A disc without audio plays no CD music. The game itself never needs
its own disc again. The program's eject button opens the tray and asks for the image; with the tray open it closes it on the game's own disc.
RetroArch's list has that as disc 1, and there the game's eject button only opens and closes the tray, on the disc the list stands at. As on a PC, the drive takes some seconds to open, to close and to read the disc; the game goes on meanwhile.

**The DOS mixer.** On top of the games' own volumes, as a sound card's mixer was in DOS: **CD VOLUME**, **FX VOLUME**
and, for Screamer's FM songs, **FM VOLUME** in the launcher's AUDIO OPTIONS (`mixer_cd=`, `mixer_fx=`
and `mixer_fm=` in `openscreamer.cfg`, for the three games; `OS_MIXER=cd,fx,fm` for one run), *DOS Mixer: CD Volume*,
*DOS Mixer: Effects Volume* and *DOS Mixer: FM Volume (Screamer Only)* in the core. 0 to 200 percent, by tens; 100, as they start, changes
nothing. A change is heard at once. With one of them over 100 the loudest moments are limited
softly instead of cut.

## Libretro core

`openscreamer_libretro` is the same three engines behind the Libretro API, without SDL
([how it is made](docs/ENGINE_ARCHITECTURE.md#38-the-libretro-host),
[what was measured](docs/assessment/LIBRETRO_READINESS.md#9-the-core-for-the-three-games-stage-c1-25-december-2026)).
It is in development, and tried only with scripted input. 3Dfx is there on macOS alone so far. It is not
in a release yet: the first will be for macOS on Apple's ARM64 processors (macOS 11 or later);
Windows and Linux follow in a later one.

```sh
cmake -S port -B build/core -DOS_LIBRETRO=ON
cmake --build build/core -j
```

writes `openscreamer_libretro.dylib` (`.so` on Linux) and `openscreamer_libretro.info` in
`build/core`. Nothing is installed: name the core to RetroArch with `-L`, or copy the two files
into its cores and info folders yourself. *3Dfx Backend: Vulkan* is in it where Khronos' Vulkan headers
are installed (`vulkan/vulkan_core.h`, Homebrew's `vulkan-headers`); no library is needed.

- **Content.** One file, of four kinds:
  - a **zip of the game's folder**, made with any program: `DATA` and `GFX` may be at its top or inside
    a folder, and other files in it do no harm. Music, where the folder has it, is as in a folder
    (`music/track_02.ogg` ...; a `.wav` in a zip holds the picture for a moment when it begins). One game a file;
  - an [image of the game's disc](#from-an-image-of-the-disc), a `.cue` file with its `.bin` files or a `.chd`;
  - an [archive of the game's versions](#an-archive-of-a-games-versions) (`Screamer 2.gamepak`), made by `openscreamer-pack`;
  - for a **folder** the program plays from, an empty file with the extension `.openscreamer` made in it, beside
    `DATA` and `GFX`, and named as the game should be in RetroArch (`Screamer 2.openscreamer`). The folder is then
    read as a zip of it is. Or beside the games' folders: `Screamer 2.openscreamer` next to `screamer2` or
    `Screamer 2` is that game.

  The game and its version are known by the files, not by the name; the content is only read, and nothing else
  is looked for beside it. RetroArch names a playlist's line, the saves, the save states and a game's own options
  after it. A game that lacks a file it needs is not started, and a notice names the file.
  Without content the core starts the one game it finds in the `openscreamer` folder of the frontend's System directory, as
  `Screamer.gamepak`, `Screamer 2.gamepak` or `Screamer Rally.gamepak` (or `.zip`, `.cue`, `.chd`), or as a folder (`screamer`, `screamer2`, `screamerrally`). The program's launcher is not in the core: the frontend is one.
- **Files.** Settings, records, ghosts and replays go to `openscreamer/screamer`,
  `openscreamer/screamer2` and `openscreamer/screamerrally` of the frontend's Save directory,
  all but the settings in a folder for the release there.
- **Core Options.** In four groups; an option that is not of every game begins with the names of
  its games, and none is ever hidden.
  - *System*: *Network Game Fixes*, read when a network game starts ([below](#linked-machines)). *Screamer: Version (Restart)*, *Screamer 2: Version (Restart)* and *Screamer Rally:
    Version (Restart)*, which version is played. The loaded game's lists the versions found
    in the content, the English ones first; the first is the default, also when the version chosen before is
    not among them. A disc image and a game's folder, zipped or not, have their own version alone. The options of the two games that are not loaded list every
    known version. *Screamer: Physics*, 30Hz or 50Hz, *Screamer 2: Physics*, 20Hz, 30Hz or 40Hz, and *Screamer Rally: Physics*, 30Hz,
    40Hz or 50Hz, at once ([below](#physics)). *Screamer 2 / Rally: Damaged Car Fix*, from the next race ([below](#damaged-car)).
  - *Video*: *Resolution (Restart)*, Auto (320x200 in Screamer and Screamer 2, 640x400 in Screamer
    Rally, as the program starts them), 320x200 or 640x400, all 4:3. *Detail*, from the next race ([below](#detail)). *Frame Rate*, 30Hz, 50Hz (as it
    starts) or 60Hz (Interpolated) for the three games, at once ([below](#frame-rate)). <a id="default-view"></a>*Default View*, the view
    every race starts in, from the next one: Last Used (Original Game), or Road, Cockpit, Near or Far, the games' F1 to F4.
    In Screamer Rally Cockpit is the bonnet view, and in Screamer 2 Near is; with two players on one screen a view
    the game does not have there is Road. The view can still be changed in the race, and with a view chosen here
    the one used last stays as it was. *Mirrored Picture* and
    *Upside-Down Picture* for the three games, from the next race: the instruments stay as they are, and with the
    mirrored one the steering is reversed. *Screamer 2/Rally: Colors (Restart)*, 65K (the default) or 256. *Screamer 2/Rally: Render Mode*,
    3Dfx (the default on macOS) or Software, when the content is closed and loaded again: the picture of the games' 3Dfx versions, menus and races, 640x480 in
    65K colors, the one size those programs have, whatever Resolution and Colors say. *Screamer 2/Rally:
    3Dfx Backend*, Vulkan (the default, where the core is built with it), OpenGL or CPU, likewise: what draws it ([below](#core-3dfx)). *Screamer 2/Rally: 3Dfx Logo
    (Restart)*, Auto or Disabled ([below](#3dfx-logo)). A choice the game's files cannot
    give is said in a notice and the game starts with what it has.
  - *Audio*: *Screamer: Music*, Auto (the default), CD (the disc's audio tracks) or the sound card's songs, by
    the card: OPL2 (FM), mono, OPL3 (FM), stereo, or AWE32 (FM) and Gravis UltraSound (FM), stereo, with files of yours
    ([AWE32](#awe32), [Gravis](#gravis)); each with the original's own driver for it. From the next song that begins
    (**Screamer's music**, under [Choosing a version, opening an
    image](#choosing-a-version-opening-an-image)). Where a game's audio tracks are not found, a
    notice says so once at the start: Screamer in Auto plays its FM songs on the OPL3, in CD no music, as the other two.
    *DOS Mixer: CD Volume*, *DOS Mixer: Effects Volume* and *DOS Mixer: FM Volume (Screamer Only)*, 0% to 200% by tens, at once: on top of
    the game's own volumes (**The DOS mixer**, in the same section).
  - *Input*: *Gamepad Rumble*, for knocks, grass and skids, each player's on his own controller. *Screamer Rally: Steering Sensitivity* and *Steering Sensitivity (Player 2)*, Low, Medium
    (the default) or High, from the next race: how far the analog stick turns the wheels, as in the original's SETUP.
- **Disc Control**: [your own music CD](#your-own-music-cd). It stays in the drive after a restart, and a save
  state goes on with the disc that is in. If an image cannot be read RetroArch leaves the tray open: *Insert Disc* puts the one before back.
- **RetroPad**, for two players (Screamer 2 and Screamer Rally have a second):

  | RetroPad | In a race | In a menu |
  | --- | --- | --- |
  | D-pad, left stick | steer (the stick by degrees) | move |
  | B | accelerate | choose |
  | A | brake | back |
  | R2, L2 | accelerate, brake, by degrees | |
  | R, L | gear up, gear down | |
  | X | change view (two players: each his own half's) | |
  | Y | radar zoom (Screamer), mirror (Screamer 2, Screamer Rally) | |
  | Start | pause (Screamer: its CD player), and back to the race | choose |
  | Select | Screamer: ask whether to leave; the other two: nothing | back |

- **Keyboard.** The games' own keys work (`openscreamer --help` lists them), names and menus too.
  RetroArch's default keyboard binds are on the same keys: Z, X, A, S, Q, W and Enter are also
  RetroPad buttons, and Space, P, M, N, F1 and others are its hotkeys. Turn on *Game Focus*
  (Scroll Lock by default) to give the keyboard to the game alone; the core registers a keyboard
  callback, so *Auto Enable 'Game Focus' Mode: Detect* turns it on by itself. F5, F11 and F12 are
  left to the frontend.
- <a id="linked-machines"></a>**Linked machines**: the game's own network game, two to eight players in Screamer, two to four in
  Screamer 2, two to six in Rally, each with their own copy of the game, screen and car, on a local network. One hosts with RetroArch's *Netplay > Host > Start Netplay
  Host* and the others join it, each with the game loaded; then everybody goes to MULTIPLAYER, GIOCO IN
  RETE (in Screamer it is in the main menu; in your version's language). The list shows who is there and ENTER of any of them starts.
  In Screamer one of them, drawn by lot, then chooses the track, with his own laps and difficulty; there are no computer cars, and the
  race ends with a table of the times. In the other two the one who hosts chooses for all: Arcade or Championship, the circuit, the laps, computer cars or none (NEMICI
  MULTIGIOCATORE of the game's settings). It is the
  frontend's packet interface, not its rollback netplay: nothing of one machine's picture is
  sent. All need the same version of the core, and should play the same version of the game: like the
  original, it does not compare them. Software and 3Dfx may be mixed. As in the original every picture of a race waits for
  the word of all, so over a slow line, as the Internet is, there are fewer of them; whoever leaves in a race is out of it
  and the others go on. Save states, rewind and run-ahead do nothing while linked, and a race
  goes on while one has the frontend's menu open. Without a session the entry says that the
  network could not be started. Tried on one Mac only, up to eight copies of RetroArch.
  *Network Game Fixes* corrects faults of the originals' own network game: a game that waits forever
  when players leave, standings that differ between the PCs, two cars on one place of the grid. It also sends each player's
  word as early as it is known, so that a wireless network costs no pictures. It is on; off plays the original's
  rules and timing, faults included. All follow the choice of the one who starts the game. What it corrects, one by
  one, and what stays corrected without it: [MENU_ENTRIES](docs/MENU_ENTRIES.md#the-network-games-faults).
- **Save states, rewind, run-ahead** in the three games. A state can be made anywhere: intro,
  menus, a race, the pause, the results, a replay. It holds the whole game as it stands, with
  the keys that are held; it is 8.4 MB in Screamer, 6.9 MB in Screamer 2 and 9.3 MB in
  Screamer Rally. How far rewind goes back depends on RetroArch's Rewind Buffer Size (Settings,
  Frame Throttle, Rewind) and on where its buffer stands, so it rises and falls during a race.
  With the default 20 MB it is from a few seconds to half a minute in Screamer Rally, whose
  state is the largest and changes most from one picture to the next (9, 13 and 27 seconds
  were measured in one race), and more in the other two (34 seconds measured in Screamer, 52
  in Screamer 2). For Screamer Rally set 60 MB: it then went back the two minutes that were
  asked. In 3Dfx a state is 6.9 MB in Screamer 2 and 10.5 MB in Screamer Rally.
  A state of another game, of other files of the game, of another picture size, number of colors or
  render mode, or of another version of the core is refused with a notice and the game goes on: a
  state made in Software is not loaded in 3Dfx, nor one made in 3Dfx in Software; between 3Dfx's
  two back ends states go both ways. Until the first
  release a new version of the core does not read older states.
  The game's own files -- records, name, championship, settings, kept replays -- are not in a
  state and loading one writes none of them; they change when the game itself saves, and the
  game reads them again at every menu and race. So a record made after a state stays when that
  state is loaded, and going back with rewind does not take a save back. A championship in hand
  is the exception: it goes on from the state's stage, and its next save replaces a later one.
  Keep a copy of the Save directory's `openscreamer` folder if in doubt.
- <a id="awe32"></a>**The AWE32's music.** Screamer could play its songs on a Sound Blaster AWE32, with the sampled
  instruments in the card's memory, and the core plays them so with *Screamer: Music* on AWE32 (FM). It needs two files:
  - `awe32.raw`, the card's 1 MB sound ROM (md5 `30b76c45ca0712418239d2b15c65881a`), in `openscreamer` of RetroArch's
    System directory. It is not part of this project; 86Box and DOSBox-X use the same file;
  - `HMIMDRV.386`, the game's own music driver, whose tables of instruments are read. It is on every Screamer disc,
    and beside the `DATA` folder of an installed game. An archive made before this
    choice was there lacks it: make it again with `openscreamer-pack`.

  Without either a notice says so and the OPL3 plays; the choice stays as it is. With the AWE32 rewind goes back less far, as
  the card's reverb changes some 78 KB of the state a picture, against 2 or 3 KB with the other two: about 5 seconds with a
  Rewind Buffer Size of 20 MB, 15 with 60.
- <a id="gravis"></a>**The Gravis UltraSound's music.** With *Screamer: Music* on Gravis UltraSound (FM) the songs are played with the
  instruments that came with the card, the `.PAT` files of its `ULTRASND` folder. They are not part of this
  project and can be taken from the card's install disks or CDs. In `openscreamer` of RetroArch's System directory put one of:
  - the `ULTRASND` folder of an installed card;
  - `ultrasnd.zip`, that folder in a zip, or MAME's `ultrasnd.zip` with the images of the install disks (version 3.53);
  - MAME's `ultrasnd_cd.chd` or `ultraexp.chd`, the card's CDs.

  The first of them that has all the instruments of the songs is used. Without any a notice says so and the OPL3
  plays; the choice stays as it is.
- <a id="3dfx-logo"></a>**The 3dfx logo.** On a PC with a 3dfx card, Screamer 2 and Screamer Rally begin with the turning
  3dfx logo. It is not the games': the card's library draws it, and its shapes are in that library's file. The
  file, `VOODOO.OVL`, is not part of this project. It can be taken from the Screamer Rally disc, `HOTCGL` folder, in
  every edition, or from the disc *Screamer (Europe) (Rerelease)*, `PATCHES/S2/3DPATCH/HOTCGL` folder; the Screamer 2 discs do not
  have it. One file serves both games. Its places are
  - `openscreamer/VOODOO.OVL` in RetroArch's System directory, for the core, whose information
    file names it as optional firmware;
  - the program's home directory (`~/Library/Application Support/openscreamer` on macOS, beside `openscreamer.cfg`), for
    the program.

  Capital and small letters in the name do not matter. The file is only read, never run. Without it, or with a file
  that is not that library, the game starts without the logo and nothing is said but a line in the log. The logo
  lasts two and a half seconds at every frame rate, and as in the original no key skips it. *3Dfx Logo*: Disabled, or
  3DFX LOGO: OFF in the launcher, never shows it.
- <a id="core-3dfx"></a>**3Dfx Backend.** With *Vulkan*, the default, and *OpenGL* the graphics card draws in a
  context that RetroArch gives the core; the picture is the same. RetroArch switches to its `glcore` or
  `vulkan` video driver for that by itself and goes back to yours when the content is closed; shader presets
  are then the Slang ones. If you have turned that switching off (*Settings > Core > Allow Cores to
  Switch the Video Driver*), choose the driver and the back end that go together, or *CPU*. A back
  end that cannot be had gives way to the next, from Vulkan to OpenGL to CPU, and a notice says so.
  RetroArch gives a context only as content is loaded: after changing *Render Mode* or *3Dfx Backend*, close
  the content and load it again. *CPU* works with every video driver, and uses more of the processor.
  On macOS RetroArch's Vulkan is MoltenVK, which draws by Metal.
  **A grey window after closing, with RetroArch's `gl` driver.** With *OpenGL* and `gl` set as the video driver,
  RetroArch (1.22.2, macOS) cannot start `gl` again after `glcore` when the content is closed, whatever the core: quit
  and open it again. *Vulkan* and *CPU* do not have this, nor has *OpenGL* with `glcore` or `metal` set as the driver.
  **Run-ahead with OpenGL or Vulkan uses one instance.** RetroArch gives a second copy of a core no context, so
  with *Second Instance* on the core refuses that copy: RetroArch says that it could not create the
  second instance and runs ahead with the first alone. With CPU both kinds of run-ahead work.
  The program has no Vulkan, since on macOS it has Metal itself. Metal is not in the core: RetroArch gives cores no Metal
  context, up to 1.22.2 (its development version has begun to).
- <a id="frame-rate"></a>**Frame Rate.** Pictures a second. The games keep one speed; music and sound never change.
  - *50*, the default, is the original's speed: the most that Screamer and Screamer 2 show, and the
    core's choice for Screamer Rally, whose program may show more on a fast PC. On a screen of 60 Hz a
    frontend shows one picture in five twice.
  - *60Hz (Interpolated)*: the game of 50, with its cars, its clocks and its lap times, in 60 pictures a second.
    The race is worked out as often as at 50 (30 times a second, or as *[Physics](#physics)* has it),
    and each picture is drawn between the last two of these steps: cars, wheels, cameras, moving scenery and
    smoke. A cut from one camera to another, a car put back on the road and a race begun again stay sharp. Figures and
    instruments, menus and videos change as often as at 50.
  - *30* is the game of 50 with fewer pictures.

  A state made at one rate is loaded at the others.
- <a id="physics"></a>**Physics.** How many times a second the race is worked out. The originals do it once a picture, so their
  cars drive a little differently on a slow and on a fast PC. These options choose the PC, whatever the *Frame Rate*. The
  default is 30, about the pace of a good PC of each game's own year:

  | | 20Hz | 30Hz (default) | 40Hz | 50Hz |
  | --- | --- | --- | --- | --- |
  | *Screamer: Physics* | - | Pentium 133 | - | Pentium II |
  | *Screamer 2: Physics* | Pentium 100 | Pentium 166 | Pentium 200 | - |
  | *Screamer Rally: Physics* | - | Pentium 166 | Pentium MMX 233 | Pentium II |

  The PCs are approximate: the originals at 320x200, measured in DOSBox-X at the speeds its menu gives for each processor (beyond
  the Pentium MMX 200 by proportion). In Screamer Rally a lower pace gives a higher top speed: on the flat the original's car
  reaches 114 km/h at 30, 108 at 40 and 100 at 50. Screamer 2 at 40Hz starts slowly on some tracks, Switzerland above all, and linked
  it slows down with less of a delay between the machines.

  Pictures are drawn between two steps, and are then up to one step behind the race. Replays and ghosts keep the pace they
  were driven at; the best times are in one table. The opening races have a pace of their own, 50. In a network game the choice of whoever starts it holds for all; linked
  Screamer Rally at *Frame Rate* 30 has a step a picture.
- <a id="detail"></a>**Detail** is one value for the three games: DETAIL in the launcher, *Detail* in the core, and the line of that name in each
  game's own options. The last choice counts everywhere, from the next race. **Low**, **Mid** and **High** are the originals'. **Ultra
  (Auto)**, the default, and **Ultra+ (Aggressive)** are this port's (ULTRA and ULTRA+ in the games) and draw half as far again. In Screamer 2
  and Rally the authors also listed, for every place, the scenery to draw there. Ultra draws what they show from there or from
  close by, but for six places that keep their choice, Ultra+ everything: the tracks have no land far from the road, so trees and houses may stand in the sky there, and some buildings
  have no back. In Screamer the two are the same picture, and its menu has one ULTRA. The race, its times, replays, ghosts and network
  games are the same at any value. In a frontend that does not let a core change an option, the games' menus have no such line.
- <a id="damaged-car"></a>**Damaged car.** In the original Screamer 2 and Screamer Rally a car with a badly damaged wheel can be
  thrown off the track, the player's or another's, and often it does not come back. It is a fault of the original programs, seen in
  DOS too. *Screamer 2 / Rally: Damaged Car Fix* corrects it and is on; damage is felt as before. Off, the race is the original's.
  Replays and ghosts are driven as their race was, those made before without it. In a network game of Screamer 2 the choice of
  whoever starts it holds for all; Screamer Rally's have no damage.
- Fast forward, reset and closing the content are the frontend's.

## Download

The Libretro core of this fork will be on its
[releases page](https://github.com/Zer0one/openscreamer/releases) from its first release; none
is out yet, and until then the core is built from this source ([Libretro core](#libretro-core)):

- **macOS** (ARM64, macOS 11 or later): `openscreamer_libretro-<version>-macos-arm64.zip` will hold
  `openscreamer_libretro.dylib`, `openscreamer_libretro.info` and the licences (`LICENSE`,
  `LICENSE-LGPL-2.1`, `THIRD-PARTY-NOTICES.md`). Copy the first into RetroArch's `cores` folder and the second into
  its `info` folder, then load a game as [Libretro core](#libretro-core) says. The core is not
  notarised by Apple: a browser's download is held back by macOS until the file's quarantine mark
  is taken off (`xattr -d com.apple.quarantine openscreamer_libretro.dylib`).
- Windows and Linux: not yet; the core is built from this source as shown above.

The program with a window is not in this fork's releases: on macOS it is built from this source
([Building](#building)). The original project's programs, without Screamer Rally and without the
core, are on its [releases page](https://github.com/ItsDanik/openscreamer/releases):

- **Linux** (x86-64): `openscreamer-<version>-linux-x86_64.tar.gz`. It needs SDL2 installed
  (`libsdl2-2.0-0`, `SDL2` or `sdl2`, by distribution) and runs on any distribution of 2018 or
  later. Unpack it, put the games' folders next to the program as `screamer` and `screamer2`, start
  `./openscreamer`.
- **Windows** (10 or 11, 64-bit): `openscreamer-<version>-windows-x86_64.zip`. Unpack it, put the
  games' folders next to `openscreamer.exe` as `screamer` and `screamer2`, and double-click the
  program. Settings and saves go to `%APPDATA%\openscreamer`.

## Building

SDL2, CMake and a C compiler:

```sh
cmake -S port -B port/build && cmake --build port/build
port/build/openscreamer
```

### macOS ARM64

With CMake, pkg-config, SDL2 (or SDL2-compat with SDL3) and the Apple command-line tools:

```sh
cmake -S port -B build/macos-arm64 -DCMAKE_OSX_ARCHITECTURES=arm64 -DOS_PLATFORM_TESTS=ON
cmake --build build/macos-arm64 -j 6
ctest --test-dir build/macos-arm64 --output-on-failure
python3 tools/bundle_macos.py
open build/macos-arm64/OpenScreamer.app
```

Place `screamer` and `screamer2` next to `OpenScreamer.app`, or pass `-data DIR` to the
command-line executable. Symbolic links to existing game folders work too. The bundler
copies the dynamic SDL runtime and its licences, signs the local app ad hoc, and never
includes game data. It requires the runtime packages' `LICENSE.txt` files beside their
`lib` directories. The tested Homebrew runtime requires macOS 26; older systems are not
validated. This local build is not notarised.

On macOS, new settings and saves go to `~/Library/Application Support/openscreamer`.
An existing `~/.config/openscreamer` is retained; `-home`, `OPENSCREAMER_HOME`, the existing
current-directory save convention, and `XDG_CONFIG_HOME` still take precedence.
See [macOS implementation and verification](docs/MACOS_ARM64.md) for coverage and remaining
Libretro boundaries. No Libretro core is included in a release.

`openscreamer --help` lists the options, the keys and the game controller's buttons.
Settings and saves go to `~/.config/openscreamer` (or `-home DIR`).

The picture's size is RESOLUTION in the launcher's VIDEO OPTIONS: 320 x 200 or 640 x 400 in software, both
shown 4:3, the two sizes of the original programs. It also applies to a game or a race started from
the command line; `-res low|high` sets it for one run. 3Dfx has one size, 640 x 480, as the
original 3Dfx programs have: with RENDER on 3DFX the row shows it and is not a choice, and a
setting or a `-res low` that asks for 320 x 200 starts at 640 x 480 and says so.

CONTROLS, in the launcher's INPUT OPTIONS, changes the keys and the game controller's buttons of the
six driving controls, for one or two players and for the three games together: ENTER, then the new
key or button; ESC keeps the old one. A key that is in use changes places. CONTROLLER says which
controller a player has: automatic, a given one, or none. ORIGINAL CONTROLS puts everything back.
What is not touched stays as each game's own `CONTROLS.CFG` has it. The keys of views, mirror and
pause are fixed.

## What is in here

| | |
|---|---|
| `port/` | the program (C, SDL2) |
| `tools/` | what was used to read the original: unpackers for its files, Ghidra scripts, viewers |
| `CLAUDE.md` | the summary of the whole project: the working rules, the file formats, where to look |
| `docs/NOTES.md`, `docs/NOTES2.md` | the full record for each game: every file format, where each rule of the game is in the original program, how it was checked, what is exact and what is the port's own |
| `VERSION`, `tools/version.sh` | the version: the number in `VERSION`, its last part raised by one with every commit since |

The original project also runs on the MiSTer FPGA as a hybrid core:
[openscreamer_MiSTer](https://github.com/ItsDanik/openscreamer_MiSTer). This fork no longer carries the
code for it: its last state here is the tag `archive/mister`.
`tools/release_linux.sh` and `tools/release_windows.sh` (MinGW-w64, on Linux) make the original
project's releases; `tools/release_libretro_macos.sh` makes the core's package for macOS,
with `openscreamer-pack` in it.

## Credits

- *Screamer* is by Graffiti (later Milestone), *Screamer 2* and *Screamer Rally* by Milestone, all
  published by Virgin Interactive Entertainment. This project is not affiliated with them.
- Written by Danik with Claude (Anthropic); the first day's groundwork with DeepSeek. That is
  the original project, [ItsDanik/openscreamer](https://github.com/ItsDanik/openscreamer). This
  fork, by Zer0one, adds the macOS program, Screamer Rally, the 3Dfx editions and the Libretro
  core.
- The music's FM chip is [Nuked OPL3](https://github.com/nukeykt/Nuked-OPL3) by Nuke.YKT
  (`port/src/common/nuked/`, LGPL 2.1 or later). The AWE32's chip (`port/src/common/emu8000.c`) and the Gravis
  UltraSound's (`port/src/common/gf1.c`) are made from those of [86Box](https://github.com/86Box/86Box) (GPL 2 or later), with the AWE32Emu project's measurements of a card.
- The sine, cosine and power functions (`port/src/common/maths.h`) are those of FreeBSD's
  [msun](https://github.com/freebsd/freebsd-src/tree/main/lib/msun), once Sun's fdlibm, under
  Sun's permissive licence: the same numbers on every system.
- *Screamer 2*'s music files are read with [stb_vorbis](https://github.com/nothings/stb) by Sean
  Barrett and [dr_mp3 / dr_wav](https://github.com/mackron/dr_libs) by David Reid
  (`port/src/common/third_party/`, public domain or MIT-0).
- A disc kept as a CHD is read with [libchdr](https://github.com/rtissera/libchdr) by Romain
  Tisserand and others (BSD 3-Clause), which brings the LZMA SDK's decoder (public domain),
  Zstandard's (BSD 3-Clause), dr_flac (public domain or MIT-0) and
  [miniz](https://github.com/richgel999/miniz) (MIT)
  (`port/src/common/third_party/libchdr/`).
- The 3Dfx editions' Metal and OpenGL drawing on macOS is adapted from sp00nz's Glide code for
  POD (`port/src/common/third_party/pod_glide/`, MIT). The Libretro core has the OpenGL one.
- The Libretro host includes the API's header, `libretro.h`, by the RetroArch team
  (`port/src/host/libretro/`, MIT).

## License

GPL-3.0, see `LICENSE`. That covers this source only, not the games or their data.
`port/src/common/nuked/` keeps its own licence (LGPL 2.1 or later, its text beside it),
`port/src/common/third_party/` its own (public domain, MIT-0, MIT or BSD 3-Clause) and
`port/src/host/libretro/libretro.h` its own (MIT), stated in their files.
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) lists them with their notices and goes with
every built package.
