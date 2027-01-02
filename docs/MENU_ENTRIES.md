# Menu entries: what to keep, build or retire

Analysis of 24 December 2026. On the same day Andrea accepted the recommended option of each of the [choices](#choices). Screamer 4x4 was archived later that day: its entries and its choice E are in the tag `archive/screamer4x4`. Choices C and D are carried out; the others are in the [roadmap](../ROADMAP.md).

**Sources.** The menu texts on the Italian discs, the DOS programs (STARTL of each game, read as machine code), DOS sessions of Screamer and Screamer 2, the Screamer SETUP program run in DOS, and the running port. Rows marked † were read in files or code and not opened on screen.

**State in the port**

- *works*: does what the original does.
- *failure text*: shows only the original's message for missing hardware.
- *no effect*: visible, but does nothing.
- *missing*: not in the port.

**Proposals**

- **KEEP**: leave it as it is.
- **BUILD**: keep it, the work is still to be done. *Small* is about one patch, *medium* several patches in one area, *large* a feature with its own tests.
- **RETIRE**: it only made sense on a DOS PC. The reason says where its function lives now.
- **DECIDED**: settled by Andrea's choice. See [Choices](#choices).

"Added" in the first column marks an entry the original does not have. Wording is the Italian disc's, with the meaning in English where it helps. An entry applies to every edition of its game unless the row says otherwise. An empty reason means an original entry that works.

## Screamer

| # | Page | Original wording | In the original | In the port | Proposal | Reason |
|---|---|---|---|---|---|---|
| S1-1 | Main | GIOCO NORMALE | Single race | works | KEEP | |
| S1-2 | Main | CAMPIONATO | Championship | works | KEEP | |
| S1-3 | Main | MODI SPECIALI | Opens the three special modes | works | KEEP | |
| S1-4 | Main | GIOCO IN RETE | IPX network game, up to 8 players | core: works in a session of the frontend's netplay, else the failure text (RETE NON TROVATA); standalone: failure text | DECIDED | Choice A |
| S1-5 | Main | OPZIONI | Opens the options | works | KEEP | |
| S1-6 | Special modes | TIME ATTACK | Race against the clock and a ghost | works | KEEP | |
| S1-7 | Special modes | CONE CARNAGE | Knock down the cones | works | KEEP | |
| S1-8 | Special modes | SLALOM | Pass the gates | works | KEEP | |
| S1-9 | Championship, Time Attack | NUOVO / RIPRENDI | Start again or continue | works | KEEP | |
| S1-10 | Network | GIOCO SERIALE † | The text is on the disc. GIOCO IN RETE goes straight to the IPX check, and no route to a serial game was found | missing | RETIRE | Not reachable in the original either. Its function would be a two-player network game |
| S1-11 | Options | DETTAGLIO BASSO / MEDIO / ALTO | Drawing distance | works | KEEP | |
| S1-12 | Options | DIFFICOLTÀ ROOKIE / NORMALE / PRO | Opponents' level; AFTERBURNER appears with a cheat | works | KEEP | |
| S1-13 | Options | NUMERO DI GIRI 3 / 5 / 10 / 25 | Laps | works | KEEP | |
| S1-14 | Options | VOCE | Commentary on or off | works | KEEP | |
| S1-15 | Options | MUSICA | Music on or off | works | KEEP | |
| S1-16 | Options | VEDI RECORDS | Records of the six tracks | works | KEEP | |
| S1-17 | Race, Esc | GIOCHI ANCORA? SÌ / NO | Race again or leave | works | KEEP | |
| S1-18 | CD player (P) | Play, previous, next, volumes CD / FX / MU | Plays the disc's tracks | works, with the game's seven songs in place of disc tracks | KEEP | CD and MU act on the same music |
| S1-19 | CD player (P) | Eject; NESSUN DISCO, ESTRAI, INSERISCI IL DISCO | Lets the drive's door go, to change the disc by hand | works: the program asks for a disc image, the core opens and closes the tray | KEEP | NESSUN DISCO without tracks, ESTRAI IL DISCO while the drive opens (here by itself, there by hand), INSERISCI IL DISCO until a disc can be read |
| S1-20 | SETUP | MODALITÀ SCHERMO VGA / SVGA | Chooses STARTL or STARTH | missing | RETIRE | Now RESOLUTION in the launcher |
| S1-21 | SETUP | CONTROLLI | Assigns the six driving controls; keyboard, joypad, joystick calibration | in the launcher (L-10); CONTROLS.CFG is read as before | DECIDED | Choice C |
| S1-22 | SETUP | SCHEDA SONORA | Card, port, IRQ, DMA, tests | the music's card as MUSIC in the launcher and *Screamer: Music* in the core; the rest missing | RETIRE | The system's audio device is used |
| S1-23 | SETUP | INFO SISTEMA | Processor, memory, video, sound, network found | missing | RETIRE | Information about the DOS PC only |
| S1-24 **Added** | Options | LOW / HIGH RESOLUTION | Not in the original page | removed; the launcher's SCREEN sets it | DECIDED | Choice D |
| S1-25 **Added** | Options | DETAIL ULTRA (fourth value) | The original stops at ALTO | works, from the original port project | KEEP | The default since 1 January 2027; the original values are as they were. ULTRA, and ULTRA+ beside it, are in the options of Screamer 2 and Rally too, in every language; one value for the three games (`common/detail.c`). The line is left out in a frontend that a core cannot tell of a choice |

## Screamer 2

| # | Page | Original wording | In the original | In the port | Proposal | Reason |
|---|---|---|---|---|---|---|
| S2-1 | Main | ARCADE | Single race | works | KEEP | |
| S2-2 | Main | CAMPIONATO | Four leagues | works | KEEP | |
| S2-3 | Main | TIME ATTACK, 3 GIRI / GIRI LIBERI | Against the clock and the ghost, or free laps | works | KEEP | |
| S2-4 | Main | MULTIGIOCATORE | Opens the multiplayer page | works | KEEP | |
| S2-5 | Main | IMPOSTAZIONI | Opens the settings | works | KEEP | |
| S2-6 | Multiplayer | MOD. COMBATTIMENTO | Two players on one PC, split screen | works | KEEP | Built on 24 December 2026 as read in the original (NOTES2 S2-12): two cars and no computer cars, team, name, car and gearbox chosen in two halves with each player's race controls, two views one above the other, no mirror, cockpit view, lap times, replay or records. Still open: a whole race beside DOS update by update, listening, real controllers |
| S2-7 | Multiplayer | GIOCO IN RETE | IPX network game, up to 4 players | core: works in a session of the frontend's netplay, else the failure text (INITIALIZZAZIONE RETE FALLITA); standalone: failure text | DECIDED | Choice A |
| S2-8 | Multiplayer | COLLEG. SERIALE | Two PCs on a serial cable | taken out, on purpose | DECIDED | Choice B. The page has two rows, MOD. COMBATTIMENTO and GIOCO IN RETE |
| S2-9 | Settings | TRASMISSIONE | Automatic or manual | works | KEEP | |
| S2-10 | Settings | LIVELLO DETTAGLIO | Drawing distance | works | KEEP | |
| S2-11 | Settings | NUMERO DI GIRI 1 / 3 / 5 / 10 | Laps | works | KEEP | |
| S2-12 | Settings | ABILITÀ NEMICI ARCADE | Opponents' level | works | KEEP | |
| S2-13 | Settings | NEMICI MULTIGIOCATORE | Computer cars in a network or serial game | core: works in the network game; standalone: no effect, there is no network game yet | KEEP | The value is kept. As in the original only the network game uses it, where it fills the grid to four; two players on one PC race alone |
| S2-14 | Settings | TIME ATTACK AUTO GHOST | Shows the ghost | works | KEEP | |
| S2-15 | Settings | DANNI | Damage | works | KEEP | |
| S2-16 | Settings | MUSICA | Music on or off | works | KEEP | |
| S2-17 | Settings | VEDI HIGH SCORES | Best times; a row with a saved race can be watched | works | KEEP | |
| S2-18 | Garage | GIOCA / IMPOSTA, Standard, Settaggio 1–4 | Race, or choose a set-up | works | KEEP | |
| S2-19 | Set-up editor | STERZO, FRENI, TIPO GOMME, PRESSIONE GOMME, SOSPENSIONI ANT. / POST., SALVA, ESCI | Edits and saves a set-up | works | KEEP | Still to be compared with DOS |
| S2-20 | Championship | USCENDO DAL LEAGUE, SEI SICURO? SÌ / NO | Confirms leaving | works | KEEP | |
| S2-21 | Pause | RIPRENDI / RICOMINCIA / ESCI | Resume, restart (not in the championship), leave | works | KEEP | |
| S2-22 | Pause | LETTORE CD | CD player with its volumes | works; without audio tracks it has none to show | KEEP | The original hides it without a drive |
| S2-23 | CD player | Eject | Opens the drive, and closes it on the first track | works, as S1-19 | KEEP | After a change PLAY starts the first track, as in the original |
| S2-24 | Race end | REPLAY / GIOCA ANCORA / ESCI / CONTINUA | Watch, race again, leave, continue | works | KEEP | |
| S2-25 | SETUP † | Video mode, 3D card | Chooses among the game's programs | missing | RETIRE | Now RESOLUTION, COLORS and RENDER in the launcher |
| S2-26 | SETUP † | CONTROLLI 1, CONTROLLI 2, CALIBRARE | Assigns both players' controls | in the launcher, as S1-21 | DECIDED | Choice C |
| S2-27 | SETUP † | Sound card | Card, port, IRQ, DMA, tests | missing | RETIRE | As S1-22 |
| S2-28 | SETUP † | Serial port, modem, network socket | COM port, speed, modem type and command, IPX socket | missing | RETIRE | No such hardware. If network play is built, an address field replaces them |
| S2-29 **Added** | Settings | RESOLUTION, in English among translated lines | Not in the original page | removed; the launcher's SCREEN sets it | DECIDED | Choice D |

## Screamer Rally

| # | Page | Original wording | In the original | In the port | Proposal | Reason |
|---|---|---|---|---|---|---|
| SR-1 | Main | ARCADE | Single race | works | KEEP | |
| SR-2 | Main | CAMPIONATO | Four leagues | works | KEEP | |
| SR-3 | Main | TIME ATTACK, 3 GIRI / GIRI LIBERI | Against the clock and the ghost, or free laps | works | KEEP | |
| SR-4 | Main | MULTIGIOCATORE | Opens the multiplayer page | works | KEEP | |
| SR-5 | Main | IMPOSTAZIONI | Opens the settings | works | KEEP | |
| SR-6 | Main, Esc | Quit question, SÌ / NO | Back to DOS | works, back to the launcher | KEEP | |
| SR-7 | Multiplayer | MOD. COMBATTIMENTO | Two players on one PC, split screen | works | KEEP | |
| SR-8 | Multiplayer | GIOCO IN RETE | IPX network game, up to 6 players | core: works in a session of the frontend's netplay, else the failure text (INITIALIZZAZIONE RETE FALLITA); standalone: failure text | DECIDED | Choice A |
| SR-9 | Multiplayer | COLLEG. SERIALE | Two PCs on a serial cable | taken out, on purpose | DECIDED | Choice B. The page has two rows, as in S2-8 |
| SR-10 | Settings | TRASMISSIONE | Automatic or manual | works | KEEP | |
| SR-11 | Settings | LIVELLO DETTAGLIO | Drawing distance | works | KEEP | |
| SR-12 | Settings | NUMERO DI GIRI 1 / 3 / 5 / 10 | Laps | works | KEEP | |
| SR-13 | Settings | ABILITÀ NEMICI ARCADE | Opponents' level | works | KEEP | |
| SR-14 | Settings | NEMICI MULTIGIOCATORE | Computer cars in multiplayer | works in Battle | KEEP | |
| SR-15 | Settings | TIME ATTACK AUTO GHOST | Shows the ghost | works | KEEP | |
| SR-16 | Settings | DANNI | Damage | works | KEEP | |
| SR-17 | Settings | MUSICA | Music on or off | works | KEEP | |
| SR-18 | Settings | VEDI HIGH SCORES | Best times | works | KEEP | |
| SR-19 | Garage | GIOCA / IMPOSTA, Standard, Settaggio 1–4 | Race, or choose a set-up | works | KEEP | |
| SR-20 | Set-up editor | Six car settings, SALVA, ESCI | Edits and saves a set-up | works | KEEP | |
| SR-21 | Championship | USCENDO DAL LEAGUE, SEI SICURO? SÌ / NO | Confirms leaving | works | KEEP | |
| SR-22 | Pause | RIPRENDI / RICOMINCIA / ESCI | Resume, restart, leave | works | KEEP | |
| SR-23 | Pause | LETTORE CD | CD player with its volumes | works; without audio tracks it has none to show | KEEP | |
| SR-24 | CD player | Eject | Opens the drive, and closes it on the first track | works, as S1-19 | KEEP | As S2-23 |
| SR-25 | Race end | REPLAY / GIOCA ANCORA / ESCI / CONTINUA | Watch, race again, leave, continue | works | KEEP | |
| SR-26 | SETUP † | MODALITÀ VIDEO, SCHEDE 3D | Chooses among the game's programs | missing | RETIRE | Now RESOLUTION, COLORS and RENDER in the launcher |
| SR-27 | SETUP † | CONTROLLI 1, CONTROLLI 2, CALIBRARE, SENSIBILITÀ STERZO | Assigns both players' controls | in the launcher (L-10); a DOS CONTROLS.CFG with calibration is read when present. SENSIBILITÀ STERZO is a core option for each player (*Steering Sensitivity*); in the program only such a file has it | DECIDED | Choice C |
| SR-28 | SETUP † | SCHEDA SONORA | Card, port, IRQ, DMA, tests | missing | RETIRE | As S1-22 |
| SR-29 | SETUP † | SERIALE, MODEM, RETE (SOCKET) | COM port, speed, modem type and command, IPX socket | missing | RETIRE | As S2-28 |
| SR-30 | Main | Code words typed on the keyboard: TRAMO, CARBO, LEALL | Every circuit, the fifth car, every league | works | KEEP | |

## Common launcher

The originals had no common launcher: every row is the port's own.

| # | Page | Wording | What it does | State | Proposal | Reason |
|---|---|---|---|---|---|---|
| L-1 **Added** | Games | SCREAMER, SCREAMER 2, SCREAMER RALLY | Starts a game; a row appears only when its data is found | works | KEEP | |
| L-2 **Added** | Games | OPTIONS | Opens the four pages below: SYSTEM, VIDEO, AUDIO and INPUT OPTIONS, the core's categories | works | KEEP | |
| L-3 **Added** | Video options | RESOLUTION 320X200 / 640X400 | Resolution for the three games | works | KEEP | See choice D |
| L-4 **Added** | Video options | COLORS 256 / 65K | Screamer 2 and Rally editions | works; no effect on Screamer, as the foot of the page says | KEEP | Screamer had only 256 colours |
| L-5 **Added** | Video options | RENDER SOFTWARE / 3DFX | Screamer 2 and Rally editions | works; no effect on Screamer, as the foot of the page says | KEEP | Screamer had no 3Dfx edition |
| L-6 **Added** | Video options | MIRROR OFF / ON | The race's picture swapped left to right and the wheel reversed: Screamer's own MIRRO, which is typed in its menu; in Screamer 2 and Rally the port's own on that model, with "1ST" over the leader and the bends' arrows turned too | works in the three games (Rally since 30 December 2026) | KEEP, off unless chosen | Andrea, 24 December 2026: the two turned pictures stay as options, off by default |
| L-7 **Added** | Video options | UPDOWN OFF / ON | The race's picture swapped top to bottom: Screamer's own UPDOW (no cockpit view there); in Screamer 2 and Rally the port's own | works in the three games (Rally since 30 December 2026) | KEEP, off unless chosen | the same |
| L-8 **Added** | Video options | BACKEND METAL / OPENGL / CPU | What draws 3Dfx and shows the window (CPU: shown by Metal) | works | KEEP | |
| L-14 **Added** | Video options | 3DFX LOGO AUTO / OFF | The 3dfx logo before Screamer 2 and Rally in 3Dfx, where the player's `VOODOO.OVL` is in the home directory; the core's *3Dfx Logo* | works; no effect without the file, nor in software | KEEP | On a PC the card's library shows it |
| L-15 **Added** | Video options | VIEW LAST / ROAD / COCKPIT / NEAR / FAR | The view every race starts in; the core's *Default View* | works in the three games | KEEP, LAST unless chosen | The originals start in the view used last |
| L-16 **Added** | Input options | RUMBLE ON / OFF | The controllers' vibration; the core's *Gamepad Rumble* | works in the three games, for two players too | KEEP | |
| L-9 **Added** | Options | BACK | Returns | works | KEEP | |
| L-10 **Added** | Input options | CONTROLS | Opens the page of the driving controls | works | KEEP | Choice C |
| L-11 **Added** | Controls | PLAYER 1 / 2; ACCELERATE, BRAKE, LEFT, RIGHT, GEAR UP, GEAR DOWN, each with KEY and PAD | A new key or controller input for the three games; one in use changes places | works | KEEP | A control not touched shows and keeps the original's. The second player is Screamer 2's and Rally's: Screamer has one |
| L-12 **Added** | Controls | CONTROLLER: AUTOMATIC, a controller's name, NONE | Which game controller the player has | works | KEEP | |
| L-13 **Added** | Controls | ORIGINAL CONTROLS, BACK | Everything as in the original games; returns | works | KEEP | |

Esc on the games page closes the program. There is no written entry for it.

## How the originals play together

What the DOS programs do, from their machine code. No two-PC session was run. Player counts come from the size of the player tables and agree with each game's position texts, not from a race with that many players.

| | Screamer | Screamer 2 | Screamer Rally |
|---|---|---|---|
| Local network | IPX | IPX | IPX |
| Players, network | up to 8 | up to 4 | up to 6 |
| Serial cable | no route found | 2 players, COM port with chosen speed | 2 players, same |
| Modem | SETUP has the texts, but its page shows no serial, modem or network line | SETUP has a modem page (texts read); no dialling code was found in the game | same |
| NetBIOS | none found | none found | none found |
| Sent in a race | the car's controls, its place and speed | the car's six controls, two time values, a check number and the frame number | same as Screamer 2 |
| Pace | waits for the others | lock-step | lock-step |

**Lock-step.** On every frame each PC sends its own controls, then waits until it has those of every other player for the same frame. After a pause without news it sends again; after a number of attempts it drops the silent player from the race. In Screamer 2 and Rally the time values of the first active PC are used by all, so that every PC calculates the same race. Screamer also sends place and speed, which can correct small differences.

**Before the race.** The players' list exchanges each player's name and car, the race settings and the computer opponents' setting. Not every field was identified.

**Modem.** The modem page is in the SETUP texts of Screamer 2 and Rally. How the call was started was not established.

### Modern equivalent

One shared connection layer for the three DOS games, which carries a packet to one player or to all: the frontend's netpacket interface in the core, sockets in the standalone. It keeps the originals' lock-step, and both existing pages and texts.

- **It fits well.** Replays in Screamer and Screamer 2 already run the race again from the recorded controls, which is what lock-step needs.
- **Needs care.** All players need the same edition, data and settings. Macs with different processors may calculate slightly different races: that must be measured first. Lock-step over the Internet also adds a small delay to the controls.
- **Serial.** A cable game is the same exchange with two players. Over a network it would duplicate GIOCO IN RETE, so it is not made (choice B).
- **Size.** Large for the shared layer and the first game, then medium for each further game. Rally is the best first candidate: its Battle already runs two human players.

### The network game's faults

The originals' network games have faults of their own, read in the programs. **Network Game Fixes** (core) or **NET FIXES** (launcher) corrects them; it is on by default. Off, the original's rule is played. The choice of whoever starts the game goes with its start and all the players follow it. It is read when a network game starts and touches nothing else. *Screamer 2: Physics* and *Screamer Rally: Physics* go to all the players in the same way.

| Fault of the original | Screamer | Screamer 2 | Rally | Corrected |
| --- | --- | --- | --- | --- |
| A game started again after the leader went back to the list goes on counting its exchanges, so that a player who came in meanwhile can never meet the others | no | yes | yes | all count from nought |
| Everybody starts with the players his own list shows: one may wait for a player the others have not seen | yes | yes | yes | whoever starts names the players |
| When several have left a race of a championship one too few is looked at, and the rest wait forever | no | yes | yes | all who left are taken out |
| The places of a championship's race are taken on each PC when its own player leaves the board, while computer cars still change theirs: the standings may differ | no | yes | yes | taken once, as the first one leaves |
| Whoever fills the place of a player who is gone may get a grid place that is taken: two cars start inside each other | no | yes | yes | a place of his own |
| Who has won a championship is told by the team: two players of one team both win or both lose | no | yes | no | told by the player |
| Whoever leaves a race with Esc, or because his time is over, tells nobody: all the others stand still until he counts as silent, more than three seconds | yes | no | no | he says so, and the others go on at once |
| When the one who chooses the track is gone without a word, the others wait for him forever, and Esc is not taken | yes | no | no | back to the menu after three seconds, and Esc is taken |
| While one has the CD player open over the race he tells the others where he stands only twice a second, and all of them have no more pictures than that | yes | no such page in a linked race | no such page in a linked race | he tells it at every picture, and the race's clock goes on without him |

**Early sending** goes with the option too. The originals send a player's word in the middle of the picture that needs it and wait for the others'. With the option on it goes out as soon as it is known, a picture before it is needed. At 0 and 2 ms each way two players see no difference; at 5 ms, as a wireless network may have, or with four players, some runs lost a third of the pictures and more without it. In Screamer 2 and Rally a linked player's controls act one picture later for it, 20 ms; in Screamer the player's own car does not wait, the others are shown as they were a picture ago. Off, all three send as the original does.

What is the original's own and stays with the option on: in Screamer 2 and Rally, where a line is slow, a frame stands for all the time that has gone by; in Screamer the leader of a network race is held back a little and the others' engines are not heard.

**Corrected in either case**, whatever the option says:

- *The session of the frontend is over* (the three games): the others are gone at once. IPX has no such end; here no packet can come any more, and the game would wait for nothing.
- *The first two of four leave the same race of a championship* (Screamer 2): the original's program goes round forever in one loop, without a picture or a key. In the core the whole frontend would stop with it.
- *The waits inside a loop* (Screamer): at the draw of who chooses, the start and each picture of a race the original waits in a loop of its own. The core goes back to the frontend at every picture.
- *The first player* (Screamer) is the host of the session, where IPX took the lowest address.

With the option off a game that waits forever can still be left with Esc (in Screamer not while another chooses the track, as in the original), and by closing the content.

## Choices

All four were decided on 24 December 2026: the first option of each group. B was changed on 28 December 2026.

**A. Network games of the three DOS games** (S1-4, S2-7, SR-8)
Under way since 28 December 2026, before the first release: the three games work in the core, the standalone is next ([roadmap](../ROADMAP.md)).
1. Build them later on the shared layer, and keep the entries with their failure text meanwhile. *Recommended.* Rally first, after Screamer 2's split screen.
2. Leave the entries and the failure text for good.
3. Hide the entries.

**B. Serial connection** (S2-8, SR-9)
Decided on 28 December 2026: not made, and the entry taken out of the two games' pages, in every edition and language, core and standalone. It is a wanted difference from the originals, whose page has a third row: the network game links two players too, and there is no cable here. The options of 24 December were:
1. Hide it when network play exists, since that covers two players. Until then keep the failure text.
2. Keep it for good with the failure text, as DOS does without an opponent.
3. Hide it now.

**C. Choosing the controls** (S1-21, S2-26, SR-27)
1. Build one CONTROLS page in the launcher for the three DOS games: keys and controller, two players. Medium. *Recommended:* until then keys could be changed only through a file made by the DOS SETUP. **Done** (L-10 to L-13).
2. Leave the fixed controls.

**D. Resolution inside the games** (S1-24, S2-29)
Screamer and Screamer 2 had their own RESOLUTION line, added by the original port project, stored apart from the launcher's SCREEN. Rally never had one. **Done:** the two lines are gone and SCREEN is the size for every start; `-res low|high` changes one run. Without a saved SCREEN, the `resolution=` of an older settings file still counts.
1. Keep only SCREEN and remove the two lines, so that the pages match the originals. *Recommended.*
2. Keep both, but make them one setting. Small.
3. Leave them as they are.

## Count

| | Keep | Build | Retire | Decided | Total | Added by the port |
|---|---|---|---|---|---|---|
| Screamer | 18 | 0 | 4 | 3 | 25 | 2 |
| Screamer 2 | 20 | 2 | 3 | 4 | 29 | 1 |
| Screamer Rally | 23 | 0 | 3 | 3 | 29 | 0 |
| Common launcher | 16 | 0 | 0 | 0 | 16 | 16 |
| **All** | 77 | 2 | 10 | 10 | 99 | 19 |
