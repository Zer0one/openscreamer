# Changelog

What changes for someone who uses OpenScreamer, newest first. The work in hand and what is still
open are in [ROADMAP.md](ROADMAP.md); every commit is in the repository's history.

## Unreleased

### The games

- Launcher: **OPTIONS** is in four pages, SYSTEM, VIDEO, AUDIO and INPUT OPTIONS, the core's categories; CONTROLS stays on the first page. Names are whole where
  there is room (RESOLUTION, FRAME RATE, CD VOLUME ...). What a line means is always at the foot of the page, in smaller letters and one form, for every line.
- Launcher: **VIEW**, the view every race starts in, and **RUMBLE**, the controllers' vibration, as the core's *Default View* and *Gamepad Rumble*.
- The three *DOS Mixer* volumes go by steps of 10% all the way from 0% to 200%, in the core and in the launcher. The core has no 25% and 175%
  any more: RetroArch puts a volume kept at one of them back to 100%.
- ***Detail***, one setting for the three games: Low, Mid, High (the originals' highest), **Ultra (Auto)**, the new default, and **Ultra+ (Aggressive)**.
  The two Ultras draw half as far again as the originals; Ultra+ also shows scenery the authors left out, so some buildings may look wrong.
  It is a Core Option, a line of the launcher and the DETAIL line of each game's menu, and the last choice made in any of them counts.
  Only the picture changes. A detail lower than High chosen before in a game is kept.
- Launcher: Screamer 2 and Screamer Rally start in 3DFX with 65K colors (macOS) until you choose otherwise; it was software with 256. A choice
  made before is kept. Where a version has no files for them the game starts with the best it has, and a notice says so.
- Screamer 2's race is worked out 30 times a second, as on a fast PC of its day; it was 17.7. *Screamer 2: Physics* has 20 and 40 too. The controls answer sooner, and the
  cars leave the grid as they do in the original on a Pentium 200. Best times stay, but were driven at the other pace. Ghosts and
  replays kept before still play, at their own speed; save states made before are refused.
- Screamer 2: a time attack's new ghost is kept with RACE AGAIN too, as in the original; it was with EXIT alone.
- Screamer 2's menu rooms are drawn as in the original, in every edition. The arcade machine's screen and the time attack's
  clock move again, and in the last league's film the garage door opens and the car's wheels turn.
- Screamer's menu is drawn as in the original, in every edition: the letters, the cars and the tracks. As a page is left the letters turn away from
  upright, no longer from upside down, and they no longer vanish for an instant between two pages, in the launcher too.
- Launcher: OPEN DISC IMAGE and lines of the OPTIONS page keep their words after the CONTROLS page has been open; they showed that page's.
- Launcher: CD VOL, FX VOL and LOGO count in Screamer Rally too; there the volumes stayed at 100 and the logo at AUTO.
- Screamer Rally's menu rooms, cars and cups are drawn as in the original, in every edition, and the cars' reflections move as there.
- Screamer 2 and Screamer Rally: the "1" of the countdown, and Rally's Italian heading IMPOSTAZIONE AUTO, lie where the
  original has them.
- Screamer 2 in 3Dfx: the road's pieces lie as in the original, no longer turned to the nearest 5 degrees.
- Where Screamer 2's menu says ACCELERATE TO CONTINUE, the accelerate key does so, as the original; it also ends the opening race of
  Screamer and Screamer 2, as a controller's trigger does.
- Screamer Rally in 3Dfx: the dotted line at the left edge of the garage floor is gone; the menu's rooms are drawn from the
  race's whole numbers.
- The archives `openscreamer-pack` makes are named **`.gamepak`** (`Screamer 2.gamepak`), in the program, its launcher and the
  core; `.zip` is the zip of a game's folder. An archive made before still opens as `.zip`; rename it to add versions to it.
- The Libretro core loads a **zip of the game's folder**, made with any program: the game and its version are known by the
  files, wherever the folder is in the zip. The launcher and `-data` take one too. With disc images (`.cue`, `.chd`) and
  `openscreamer-pack`'s archives it is what the core loads; the empty `.openscreamer` file now stands only for a folder of the
  game's files, no longer for an archive beside it: load the archive ([README](README.md#libretro-core)).
- COLLEG. SERIALE, two PCs on a serial cable, is no longer in the MULTIPLAYER pages of Screamer 2
  and Screamer Rally, in every edition and language: it only ever said that no connection could be made. The
  pages have two rows, the game on one screen and GIOCO IN RETE.
- **Your own music CD**: the eject button of the three games' CD player, which did nothing, asks for a disc
  image (`.cue` or `.chd`) whose audio tracks then play in place of the game's ([README](README.md#your-own-music-cd)).
  Where the disc has fewer tracks than a game asks for, it begins again from the first; the CD player shows the
  track that is playing. The pause of Screamer 2 and Screamer Rally always has CD PLAYER, also without audio tracks.
- The CD drive takes its time in the three games, as a PC's did: some seconds to open, to close and to read the disc.
  Screamer's CD player says PLEASE EJECT DISK, PLEASE INSERT DISK and NO DISK, as the original.
- Screamer 2's CD player opened with no song playing has a track chosen again, as the original: its buttons did nothing.
  In RetroArch a disc loaded while the game's eject button holds the tray open is the one that plays once it is closed.
- Screamer's Bullet has its own engine sound, and another in tunnels, the opponents' too when they drive it, as the original.
- Screamer's list of the players of a network game has its own background.
- Screamer Rally begins a new league when one is chosen, as the original: the port's own page asking whether to
  replace the league in progress is gone.
- Screamer Rally's page before a network game says WAITING FOR OPPONENTS while it waits.
- Screamer and Screamer Rally begin with the view used last also after they were closed, as the originals and as Screamer 2.
- Screamer keeps the radar's zoom (M) also after it was closed, as the original.
- Screamer Rally keeps the volumes changed in a race's CD player, and the circuit of its next demonstration, also after
  it was closed, as the original.
- Screamer's FM songs can be played as on a Sound Blaster 16, in stereo: *Screamer: Music* in the core, OPL2 (FM), as
  before, or OPL3 (FM).
- Screamer's songs can be played as on a Sound Blaster AWE32: *Screamer: Music*, AWE32 (FM), in the core. It needs the
  card's sound ROM, `awe32.raw`, in `openscreamer` of RetroArch's System directory ([README](README.md#awe32)); without
  it a notice says so and the OPL3 plays. `openscreamer-pack` now keeps the file of Screamer's disc this
  needs: for the AWE32 an archive made before has to be made again.
- Screamer's songs can be played as on a Gravis UltraSound: *Screamer: Music*, Gravis UltraSound (FM), in the core. It needs
  the card's instruments, as `ultrasnd.zip`, the `ULTRASND` folder or MAME's images, in `openscreamer` of RetroArch's System
  directory ([README](README.md#gravis)); without them a notice says so and the OPL3 plays.
- In some of Screamer's FM songs a part began 1/120 of a second late, which could also give a note another voice.
- Screamer Rally's *Steering Sensitivity*, a choice of the original's SETUP, is in the core for each player: Low, Medium
  (as before) or High, for the analog stick.
- Screamer Rally's three code words work in its main menu, typed on the keyboard, as in the original.
- The mirrored and the upside-down picture are in Screamer Rally too, as in the other two games: MIRROR and UPDOWN in
  the launcher, *Mirrored Picture* and *Upside-Down Picture* in the core, whose names no longer begin with the games.
- Screamer 2 with two players and the upside-down picture: each player's view stays in its own half of the screen.
- The controller vibrates in Screamer Rally too, as in the other two games: knocks, grass and skids. With two players on
  one screen, in Screamer 2 and Screamer Rally, each one's controller vibrates for his own car.
- Screamer 2: the controller no longer vibrates all along the circuits whose road is sand or snow, which were taken for grass.
- Screamer 2 drives as the original in every update of the races compared: the ground under the wheels was now and then one
  unit off. A replay or a ghost saved before drives its race again by the player's controls, and may end differently.
- Screamer's camera behind the car moves as the original's: on climbs and descents, after a bend and from one view to another.
  Save states made before do not load.
- Screamer's car looks as the original's: the body leans more in bends and no longer dips after a skid or a hit, tyre smoke has the
  original's size, place and moments, the skid's sound goes with it, and the views from inside shake at a start with
  spinning wheels. The driving is unchanged.
- Screamer's hit cones and signs fly as in the original at its full speed of 50 pictures a second: higher and longer. The
  hubs turn, the engines' pitch bends as cars pass and a knock at a wall sounds as they do there. The driving is
  unchanged. Save states made before do not load.
- ***Screamer: Physics***, ***Screamer 2: Physics*** and ***Screamer Rally: Physics*** (System; PHYS 1, PHYS 2 and PHYS R in the
  launcher) choose the pace of the race, that of a faster or a slower PC of the time: 30Hz or 50Hz in Screamer, 20Hz, 30Hz or 40Hz in
  Screamer 2, which at 40Hz starts slowly on some tracks, and 30Hz, 40Hz or 50Hz in Screamer Rally, whose cars have a
  higher top speed at the lower ones ([README](README.md#physics)). 30Hz is the default: Screamer's and Screamer Rally's races ran at 50
  before, and Screamer Rally's cars now reach 114 km/h on the flat where they reached 100. For the races of before choose 50Hz.
  Replays and ghosts keep the pace they were driven at; best times stay, but were driven at the other pace.
- Screamer 2 and Screamer Rally: a damaged car is no longer thrown off the track for good, a fault of the original games.
  ***Screamer 2 / Rally: Damaged Car Fix*** (System; CAR FIX in the launcher) is on; off, the race is the original's. Replays and
  ghosts are driven as their race was. Save states made before are refused.
- Screamer's front wheels turn to the side the car turns to: they were drawn turned the other way.
- Screamer's championship table shows a race's time as the end of the race did: it could be a hundredth of a second apart.
- Screamer with the picture upside down has no cockpit view on F2 either, as the original: the view from the bumper comes instead.
- What the port itself says inside a game or over its picture is in the language of the game's edition.
- **The 3dfx logo** before Screamer 2 and Screamer Rally in 3Dfx, as on a PC with the card, for who has the card's
  library: `HOTCGL/VOODOO.OVL` of the Screamer Rally disc, copied to the program's home directory or to
  `openscreamer` in RetroArch's System directory ([README](README.md#3dfx-logo)). Without it the games start
  as before. LOGO in the launcher and *3Dfx Logo* in the core turn it off.
- One archive a game holds its versions. The new tool `openscreamer-pack` looks through a folder
  of disc images -- `.cue` with `.bin`, `.chd`, and zips of a cue sheet with its files, which
  only the tool reads -- and writes `Screamer.gamepak`, `Screamer 2.gamepak` and `Screamer Rally.gamepak`,
  each with every known version found, a distinct file once and the music once as FLAC, checked
  against the discs before it is kept. A disc the table of releases does not know is reported
  and not packed. `-data "Screamer 2.gamepak"` plays from it, `-version s2-italy` chooses the
  version.
- The same music is in an archive once: a track whose sound is as long as another disc's track
  of that number, to a tenth of a second and without the silence at its ends, is that recording,
  and the versions share it. From an archive a version may so play another pressing's samples of
  its music; from the disc's image it plays its own. Screamer 2's seven versions are 0.46 GB,
  Screamer's five 0.42 GB, Screamer Rally's two 0.42 GB.
- The versions are named by country and date: *Europe (1996-10)*, *Europe (1997-01)*, *USA (1997-01)* ..., with the revision or the
  publisher where the date does not tell two apart ([README](README.md#the-releases-of-a-game) has the discs' names beside them). The version chosen, the saves and
  the archives made before stay as they are.
- The twenty-two discs are fourteen versions: *Screamer 2 (Brazil) (Covermount)* is its own, told
  from *(USA)* by its program; *Screamer (Europe)*, its *(Rerelease)* and *(Sold Out Extreme)* are
  one, and so are *Screamer Rally (Europe)* and its *(Sold Out Software)*
  discs; *Screamer (Europe) (Sold Out Software)* has the files of *(Rev 1)* and is its own, some
  samples of its music being others.
  What a game keeps is kept a version.
- Screamer plays its music from the disc's audio tracks where they are there, as the original
  did with "CD ROM" for its music card in SETUP: track 2 for the intro, 3 for the menu, 6, 4, 5,
  7, 8 and 2 for the six tracks, each round and round. They are there from a disc image, from an
  archive, or as files `track_02` to `track_08` in the game's `music` folder. The choice the
  original's SETUP had is **MUSIC** on the launcher's OPTIONS page and *Screamer: Music* in
  the core, there with the sound card by name: CD or the FM songs, each alone, or Auto, as it starts, the port's own: the
  CD's tracks, or the FM songs (in the core on the OPL3) where the tracks are not found. With
  the disc's tracks the race's CD player lists the tracks that are there, goes on from where the track stopped unless another
  was chosen, and its CD and MU volumes are each one music's alone.
- A game whose audio tracks are not found says so on the screen, once at its start, and what
  plays instead: Screamer in Auto its FM songs, else no music.
- Screamer 2 plays by the program of its disc. *(Europe)* and *(Italy)* have the first, of October
  1996: the attract race has no music until a race was run from the menu with MUSIC on; after
  RACE AGAIN a free run keeps the best lap's times it had; a race without music leaves a track
  started on the pause screen's CD player playing into RACE AGAIN; a new league's room opens with
  the menu's music playing on. The later discs have that of January 1997, where the attract race
  always has its song. Nothing of either is put right.
- In Screamer 2 a race's song begins anew with RACE AGAIN and with a replay, as in both
  programs; it used to play on.
- A zip or a folder is the same thing: an archive unpacked into a folder is read by the same
  code and plays the same, and a folder of an installed game's files counts as an archive of
  one version -- in the program, the launcher and the core.
- A game's versions are listed in one order everywhere, the English ones first (*Europe* at their
  head), then *Italy* and *Poland*, and the first that was found is the one played until another
  is chosen: in the program, the launcher and the core, whatever the frontend's language is.
- A mixer on top of the games' own volumes: *DOS Mixer: CD Volume*, *DOS Mixer: Effects Volume* and *DOS Mixer: FM Volume
  (Screamer Only)* in the core's options, CD VOL, FX VOL and FM VOL on the launcher's OPTIONS page, 0 to 200 percent by tens.
  100, the default, leaves the sound as it was; a change is heard at once, and over 100 the
  loudest moments are limited softly.
- **Frame Rate**: 30, 50 or 60 pictures a second for the three games, *Frame Rate* in the core's
  options and FRAMES on the launcher's OPTIONS page, for 3DFX too. 50, the default, is as before
  and the speed of the original. *60Hz (Interpolated)* is the game of 50, with its cars, clocks and lap
  times, and pictures drawn between two steps of the race: cars, wheels, cameras, moving scenery and
  smoke, never across a cut or a car put back on the road. 30 is the speed of 50 with
  fewer pictures; Screamer Rally's cars have a top speed about a tenth higher there, by the
  original's own rule. The
  core tells the frontend the new rate at once, and a state made at one rate is loaded at the
  others. States of earlier builds are not read.
- Screamer: a new press of a view key or of the controller's view button is taken while the camera still
  flies to the last view, and it goes on from where it is; the original ignores it until the camera has
  arrived. The flight takes the original's time, about half a second less than before.
- Screamer beside its original, played and measured in DOS on 27 December 2026:
  - The disc's music is as loud beside the effects as in the original: twice what it was. That is the
    100% of *CD Volume*.
  - ENTER YOUR NAME: LEFT or RIGHT held goes on turning the alphabet, about nine letters a second. On
    the tracks and the cars a key still held when the arrow can move again is taken, one step a press.
  - The five seconds after the finish take no Esc, P, M or Backspace (on a controller Select, Start or
    a button): they opened PLAY AGAIN? and lost the replay. The replay after them, and a record's, can
    be skipped as before.
  - P in a replay opens the CD player over it.
  - In the CD player a held key goes on by itself, after half a second and about eleven times a second,
    the volume too.
  - Only the menu's pages fade out as they are left; every other screen, forward or back, goes black at
    once and the next one fades in, the championship's pages too. Esc is taken while a page fades out.
  - Only the main page gives way to the intro after 30 seconds alone.
  - The name's letters no longer run ahead with a key held on displays above 200 Hz.
  - The menu's effects are at their full loudness whatever the FX volume is. ENTER on the name, the
    track and the car makes no sound; the pages make theirs as they come.
  - The cameras of the intro and of the replay stand at the place the original chooses, and the intro's
    flights take its time.
  - Kept as it is, on purpose: Esc leaves a championship's result and its table, where the original
    waits for ENTER.
- Screamer 2 beside its original, read in its program and measured in DOS on 27 December 2026:
  - The disc's music is twice as loud as it was and the effects 2.67 times, as in the original. That is
    the 100% of *CD Volume* and *Effects Volume*. Full effects together reach the output's limit, as the
    original's do.
  - The view chosen in a race is the one the next race starts in, after RESTART, RACE AGAIN and the menu
    too, and so are the CD player's volumes after RESTART. The view key and button go on from the view
    on the screen and leave none out.
  - M, C and Esc held act once in the program, where the keyboard's repeat had them act again and again.
    M does nothing in a replay.
  - The texts at the end of a race, the list of times and the texts of the attract race go a tenth
    faster, at the original's pace, and a choice there is lit at once as it is moved to.
  - The effects die away as the choices at the end of a race come up; the engine went on under them.
- Screamer Rally beside its original, in the same way:
  - The disc's music is twice as loud as it was.
  - A key held as a page gives way to the next counts on the page it was pressed on only.
  - After the finish Esc, Space and Start (Select on a RetroPad) do nothing until the results are there.
    In a replay Esc and Select go back to the results it was begun from; Space and Start do nothing,
    where they stopped it under a PAUSED.
- In the CD player of Screamer 2 and Screamer Rally a held key goes on as in Screamer's, after half a
  second and about eleven times a second, on the keyboard and on a controller.
- Screamer Rally: Back (RetroPad's Select) no longer opens the pause in a race, as in Screamer 2: Start
  does. The keyboard's Esc still does.
- Two players on one screen: the controller's view button (Y, RetroPad's X) changes the view of its own
  player's half, in Screamer 2 and in Screamer Rally's Battle. It did nothing in Screamer 2, and in
  Screamer Rally only the first player's worked.
- The launcher has **OPEN DISC IMAGE** after the games: it asks for a `.cue` or `.chd` file in
  the system's window (macOS) and starts that disc's game. Its **OPTIONS** page has a line for
  each of the three games that says which version is started, by its name, and chooses among
  those found in the game's folder and in the archive of its versions beside it, one list in a
  fixed order with a version found twice counted once; `-` for a game that was not found. The
  page keeps the size of its letters: of its twelve lines seven are shown, the list moves with the
  lit line and an arrowhead says where there is more; a version's whole name is under the title.
- The Libretro core loads an archive and finds a game's versions as the launcher does, by the
  same code and in the same order: where the `.openscreamer` file is, folders of the game's
  files and archives make one list. It has a *Version (Restart)* option for each game: the
  versions found, the first of them the default, and where one was found or a disc image was
  loaded that one alone, which leaves a choice kept for an archive as it was.
- The Core Options are in four groups (System, Video, Audio, Input), each said in one line. The
  names of those that are not of every game begin with their games', and none is hidden any more:
  the Version options of the games that are not loaded are listed too.
- The core's package for macOS has `openscreamer-pack` in it.
- Read from an image, a disc is named by its own name: two discs with the same game files may
  have another cut of the music, and the table of releases now has each disc under its release,
  known by its tracks.
- A game is read straight from an image of its disc, named with `-data`: a `.cue` file with its
  `.bin` files, or a `.chd`. Nothing is unpacked to the disk, and the disc's audio tracks are the
  music. CHD is read with libchdr (`THIRD-PARTY-NOTICES.md`). One track by itself (an `.iso`) and
  a disc packed in a zip are not opened, and what is said of them tells what to open instead.
- A game's releases are told apart. The program knows a copy by its files -- eleven releases of
  the three games, from twenty-two discs: the table is in the README -- and says which it is at
  every start. Files of no known release start with a notice that names the nearest release,
  whose rules the game then goes by, and with the line to add to the table.
- Best times, leagues, ghosts and replays are kept a release, in a folder of the home directory
  named after it (`s1-italy` ...). What was kept before is copied there once, for the first
  release of its game that is started, and the old files stay where they are. The settings
  (`openscreamer.cfg`, the launcher's) are still one for all.
- Screamer Rally keeps its pace on a fast screen. Its race and its menus went faster the more
  pictures a second the screen showed: 1.21 times the clock at 60 Hz and twice at 100 Hz and
  above, where the original on a machine of its day goes at 1.10 in the race and at 1 in the
  menus. They now make fifty frames a second at most, on any screen.
- 3Dfx (Screamer 2, Screamer Rally) has one picture size, 640 x 480, for menus and races, as the
  original 3Dfx programs have. The port's own 3Dfx picture of 320 x 200 is gone: the launcher's
  SCREEN row shows 640X480 and is not a choice while RENDER is 3DFX, and a setting or `-res low`
  that asks for 320 x 200 starts at 640 x 480 with a line in the log. In software the sizes stay
  the originals' two, 320 x 200 and 640 x 400.
- The test switches `OS_TALL` and `OS_WIDE` (320 x 240, 640 x 200, 640 x 240: sizes no original
  has) are gone.
- The launcher's **BACKEND** row has a third value, **CPU**, beside METAL and OPENGL (`-backend cpu`):
  3Dfx is drawn by the processor, and Metal shows the window. It goes by the same sums as the graphics
  card's shaders: in a picture of a race some tens of pixels at most differ, by one step of color.

### Libretro core (in development, not in a release yet; the first will be for macOS on ARM64)

- *Default View*: the view every race starts in, for the three games: the one used last, as the originals, or Road, Cockpit, Near or Far.
- **The network game of the three games**: GIOCO IN RETE works between copies of RetroArch in one netplay session
  on a local network, two to eight in Screamer, two to four in Screamer 2 and two to six in Rally, each with its
  own screen and car: Screamer's race with its table of times, Arcade and Championship of the other two, with
  computer cars or without. The rules are each original's
  ([README](README.md#linked-machines)). Without a session the entry says what it said before.
- **Disc Control**: a music CD of your own can be put in while a game runs, taken out and changed, for the music
  alone ([README](README.md#your-own-music-cd)). States of earlier builds are not read.
- ***Network Game Fixes*** (System; the launcher's NET FIX): faults of the originals' own network game are
  corrected, such as a game that waits forever when players leave, and each player's word is sent as early as
  it is known. On; off plays them as they were
  ([which](docs/MENU_ENTRIES.md#the-network-games-faults)). Everybody follows the one who starts the game.
- **3Dfx** for Screamer 2 and Screamer Rally: *Screamer 2/Rally: Render Mode*, 3Dfx (the
  default) or Software, gives the picture of the games' 3Dfx versions, 640x480 in 65K
  colors, in menus and races, for one player and two; Resolution and Colors do not apply in it.
  *Screamer 2/Rally: 3Dfx Backend* says what draws it: Vulkan (the default) or OpenGL, the
  program's own shaders in the frontend's graphics context, or CPU, which needs none. Where the frontend
  does not give what was chosen the next one draws, from Vulkan to OpenGL to CPU, and a notice says so. Save states, rewind and run-ahead work as in
  Software; a state goes from one back end to the other, and is refused with a notice between
  Software and 3Dfx. For macOS so far, as in the program. With OpenGL and Vulkan
  run-ahead works with one instance: where RetroArch's Second Instance is on, the core refuses the
  second copy and RetroArch goes on with the first alone. With CPU both kinds work.
- Run-ahead on a second instance, RetroArch's default, was refused and turned off by RetroArch
  with the picture at 640x400 (Screamer Rally's default), in the three games: the second copy
  of the core is given a state before its first picture and did not know its picture's size yet.
- Content may be an image of the game's disc -- a `.cue` file with its `.bin` files, or a `.chd`
  -- beside the `.openscreamer` file of an installed game.
- The core runs from macOS 11. Built without a word on it, it asked for the macOS of the Mac
  that built it.
- A package of the core holds `LICENSE`, `THIRD-PARTY-NOTICES.md` -- the list of the parts by
  others with their notices -- and the text of Nuked OPL3's licence, LGPL 2.1, which is now also
  beside its code.
- The core takes nothing from the environment of the frontend's process: the test switches
  (`OS_...`) that the program with a window reads there reach the core only from a check's file,
  `openscreamer/check.txt` of the System directory. `OS_CORE_GAME` and `OS_CORE_KEYS` are gone.
- States made by an earlier build are refused with a notice: the format's version is 4.
- Screamer Rally has save states, rewind and run-ahead, anywhere in the game: its menus and
  garage, a race, two players on one screen, a league, time attack with its ghost, the pause,
  the results, a replay. A state is 9.3 MB. With it the three games have them. With RetroArch's
  own Rewind Buffer Size (20 MB) rewind goes back from a few seconds to half a minute of a race
  of Rally's, by where the buffer stands; with 60 MB it went back two minutes.
- Screamer's state is 8.2 MB, where it was 12.5: a frame of a time attack's recording keeps six
  numbers of how the car stood, not the whole record of it. Recordings are as long as before.
  States made by an earlier build are refused with a notice.
- Run-ahead and rewind with the CD's music as MP3 files: going back in the song took up to a
  tenth of a second some way into it, at every third picture with run-ahead on. The last second
  and a half of music now stays decoded, and a load takes 4 ms.
- Screamer 2 has save states, rewind and run-ahead, anywhere in the game: its menu and rooms,
  a race, two players on one screen, the pause, the results, a replay. A state is 6.9 MB.
  States made by an earlier build are refused with a notice.
- The core plays Screamer, Screamer 2 and Screamer Rally in software. Content is an empty file with
  the extension `.openscreamer`, made in the installed game's folder and named after the game
  (`Screamer 2.openscreamer`); or keep one game in `openscreamer/` of the System directory and
  start the core without content.
- Settings, records, ghosts and replays are kept per game in `openscreamer/` of the Save directory;
  the game's folder is only read.
- Core Options: Resolution (Restart), whose default Auto is each game's own size (320x200, and
  640x400 in Screamer Rally); Screamer 2/Rally: Colors (Restart); Mirrored
  Picture and Upside-Down Picture; Gamepad Rumble. A choice the game's files cannot give
  is said in a notice.
- RetroPad for two players with every button described, analogue steering and triggers, rumble;
  the games' keyboard keys, with RetroArch's Game Focus.
- Reset starts the game again with the options as they are now.
- Screamer: save states, rewind and run-ahead, anywhere in the game. A state from another game,
  other game files, the other picture size or another version of the core is refused with a
  notice. The game's records, championship and settings stay files of the Save directory, outside
  a state: loading a state writes none of them, and rewind does not take a save back. A state
  is 12.5 MB; for rewind, set RetroArch's Rewind Buffer Size to 30 MB or more.
  Screamer 2 and Screamer Rally have no states yet.
- The core runs at 50 pictures a second (it was 59.9988): the most the original programs show,
  and the rate at which the three go as they did. Screamer's race gets one step of its physics a
  picture, where one picture in six had none; Screamer Rally's race no longer goes a tenth too
  fast. On a screen of 60 Hz a frontend shows one picture in five twice.
- `openscreamer_libretro.info` is written beside the built core.
