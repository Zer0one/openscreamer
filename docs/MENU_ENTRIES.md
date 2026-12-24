# Menu entries: what to keep, build or retire

Analysis of 24 December 2026. On the same day Andrea accepted the recommended option of each of the five [choices](#choices). Only choice D is carried out; the others are in the [roadmap](../ROADMAP.md).

**Sources.** The menu texts on the Italian discs, the DOS programs (STARTL of each game, read as machine code), DOS sessions of Screamer and Screamer 2, the Screamer SETUP program run in DOS, the running port, and the menu configuration inside Screamer 4x4's own archives (`Patch12.cod`, `Language.cod`). Rows marked † were read in files or code and not opened on screen.

**State in the port**

- *works*: does what the original does.
- *failure text*: shows only the original's message for missing hardware.
- *no effect*: visible, but does nothing.
- *missing*: not in the port.
- *not tested*: the original code is there, but nobody has tried it.

**Proposals**

- **KEEP**: leave it as it is.
- **BUILD**: keep it, the work is still to be done. *Small* is about one patch, *medium* several patches in one area, *large* a feature with its own tests.
- **RETIRE**: it only made sense on a DOS or Windows PC. The reason says where its function lives now.
- **DECIDED**: settled by Andrea's choice. See [Choices](#choices).

"Added" in the first column marks an entry the original does not have. Wording is the Italian disc's, with the meaning in English where it helps. An entry applies to every edition of its game unless the row says otherwise. An empty reason means an original entry that works.

## Screamer

| # | Page | Original wording | In the original | In the port | Proposal | Reason |
|---|---|---|---|---|---|---|
| S1-1 | Main | GIOCO NORMALE | Single race | works | KEEP | |
| S1-2 | Main | CAMPIONATO | Championship | works | KEEP | |
| S1-3 | Main | MODI SPECIALI | Opens the three special modes | works | KEEP | |
| S1-4 | Main | GIOCO IN RETE | IPX network game, up to 8 players | failure text (RETE NON TROVATA) | DECIDED | Choice A |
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
| S1-19 | CD player (P) | Eject; NESSUN DISCO, ESTRAI, INSERISCI IL DISCO | Opens the drive to change the disc | no effect | KEEP | Part of the original picture. Without a drive there is nothing to open; the disc messages never appear |
| S1-20 | SETUP | MODALITÀ SCHERMO VGA / SVGA | Chooses STARTL or STARTH | missing | RETIRE | Now SCREEN in the launcher |
| S1-21 | SETUP | CONTROLLI | Assigns the six driving controls; keyboard, joypad, joystick calibration | missing; the port reads CONTROLS.CFG and has a fixed controller layout | DECIDED | Choice C |
| S1-22 | SETUP | SCHEDA SONORA | Card, port, IRQ, DMA, tests | missing | RETIRE | The system's audio device is used |
| S1-23 | SETUP | INFO SISTEMA | Processor, memory, video, sound, network found | missing | RETIRE | Information about the DOS PC only |
| S1-24 **Added** | Options | LOW / HIGH RESOLUTION | Not in the original page | removed; the launcher's SCREEN sets it | DECIDED | Choice D |
| S1-25 **Added** | Options | DETAIL ULTRA (fourth value) | The original stops at ALTO | works, from the original port project | KEEP | An extra, not the default; it takes nothing from the original values |

## Screamer 2

| # | Page | Original wording | In the original | In the port | Proposal | Reason |
|---|---|---|---|---|---|---|
| S2-1 | Main | ARCADE | Single race | works | KEEP | |
| S2-2 | Main | CAMPIONATO | Four leagues | works | KEEP | |
| S2-3 | Main | TIME ATTACK, 3 GIRI / GIRI LIBERI | Against the clock and the ghost, or free laps | works | KEEP | |
| S2-4 | Main | MULTIGIOCATORE | Opens the multiplayer page | works | KEEP | |
| S2-5 | Main | IMPOSTAZIONI | Opens the settings | works | KEEP | |
| S2-6 | Multiplayer | MOD. COMBATTIMENTO | Two players on one PC, split screen | missing: only the team pages are there | BUILD (large) | Already in the roadmap. Second player's controls, split screen, rules and result; Rally's Battle is the model where the games agree |
| S2-7 | Multiplayer | GIOCO IN RETE | IPX network game, up to 4 players | failure text (INITIALIZZAZIONE RETE FALLITA) | DECIDED | Choice A |
| S2-8 | Multiplayer | COLLEG. SERIALE | Two PCs on a serial cable | failure text (IMPOSSIBILE STABILIRE CONNESSIONE) | DECIDED | Choice B |
| S2-9 | Settings | TRASMISSIONE | Automatic or manual | works | KEEP | |
| S2-10 | Settings | LIVELLO DETTAGLIO | Drawing distance | works | KEEP | |
| S2-11 | Settings | NUMERO DI GIRI 1 / 3 / 5 / 10 | Laps | works | KEEP | |
| S2-12 | Settings | ABILITÀ NEMICI ARCADE | Opponents' level | works | KEEP | |
| S2-13 | Settings | NEMICI MULTIGIOCATORE | Computer cars in multiplayer | no effect | BUILD (small) | The value is kept; it takes effect with S2-6 and is part of that work |
| S2-14 | Settings | TIME ATTACK AUTO GHOST | Shows the ghost | works | KEEP | |
| S2-15 | Settings | DANNI | Damage | works | KEEP | |
| S2-16 | Settings | MUSICA | Music on or off | works | KEEP | |
| S2-17 | Settings | VEDI HIGH SCORES | Best times; a row with a saved race can be watched | works | KEEP | |
| S2-18 | Garage | GIOCA / IMPOSTA, Standard, Settaggio 1–4 | Race, or choose a set-up | works | KEEP | |
| S2-19 | Set-up editor | STERZO, FRENI, TIPO GOMME, PRESSIONE GOMME, SOSPENSIONI ANT. / POST., SALVA, ESCI | Edits and saves a set-up | works | KEEP | Still to be compared with DOS |
| S2-20 | Championship | USCENDO DAL LEAGUE, SEI SICURO? SÌ / NO | Confirms leaving | works | KEEP | |
| S2-21 | Pause | RIPRENDI / RICOMINCIA / ESCI | Resume, restart (not in the championship), leave | works | KEEP | |
| S2-22 | Pause | LETTORE CD | CD player with its volumes | works with music files; the line is absent without them | KEEP | The original also hides it without a drive |
| S2-23 | CD player | Eject | Opens the drive | no effect | KEEP | As S1-19 |
| S2-24 | Race end | REPLAY / GIOCA ANCORA / ESCI / CONTINUA | Watch, race again, leave, continue | works | KEEP | |
| S2-25 | SETUP † | Video mode, 3D card | Chooses among the game's programs | missing | RETIRE | Now SCREEN, COLORS and RENDER in the launcher |
| S2-26 | SETUP † | CONTROLLI 1, CONTROLLI 2, CALIBRARE | Assigns both players' controls | missing, as S1-21 | DECIDED | Choice C |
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
| SR-8 | Multiplayer | GIOCO IN RETE | IPX network game, up to 6 players | failure text (INITIALIZZAZIONE RETE FALLITA) | DECIDED | Choice A |
| SR-9 | Multiplayer | COLLEG. SERIALE | Two PCs on a serial cable | failure text (IMPOSSIBILE STABILIRE CONNESSIONE) | DECIDED | Choice B |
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
| SR-23 | Pause | LETTORE CD | CD player with its volumes | works with music files | KEEP | |
| SR-24 | CD player | Eject | Opens the drive | no effect | KEEP | As S1-19 |
| SR-25 | Race end | REPLAY / GIOCA ANCORA / ESCI / CONTINUA | Watch, race again, leave, continue | works | KEEP | |
| SR-26 | SETUP † | MODALITÀ VIDEO, SCHEDE 3D | Chooses among the game's programs | missing | RETIRE | Now SCREEN, COLORS and RENDER in the launcher |
| SR-27 | SETUP † | CONTROLLI 1, CONTROLLI 2, CALIBRARE, SENSIBILITÀ STERZO | Assigns both players' controls | missing; a DOS CONTROLS.CFG with calibration is read when present | DECIDED | Choice C |
| SR-28 | SETUP † | SCHEDA SONORA | Card, port, IRQ, DMA, tests | missing | RETIRE | As S1-22 |
| SR-29 | SETUP † | SERIALE, MODEM, RETE (SOCKET) | COM port, speed, modem type and command, IPX socket | missing | RETIRE | As S2-28 |

## Screamer 4x4

The port runs the original Windows program (OpenGL version, GOG 1.2 and CD 1.0) with its own menus. An entry can only be hidden by changing the game's configuration or code, which would be a modification of the original.

| # | Page | Original wording | In the original | In the port | Proposal | Reason |
|---|---|---|---|---|---|---|
| 4X4-1 | Main | Single Player | Opens the team pages | works | KEEP | |
| 4X4-2 | Main | Multiplayer | Opens Host Game / Join Game | not tested | DECIDED | Choice E |
| 4X4-3 | Main † | Credits | Credits | not tested | KEEP | |
| 4X4-4 | Team | Create New Team, Load Team | Creates or loads driver and co-driver | works | KEEP | |
| 4X4-5 | Team † | Edit Team, Delete Team | Changes or deletes a team | not tested | KEEP | |
| 4X4-6 | Modes | Free Drive | Drive without rules | works | KEEP | |
| 4X4-7 | Modes | Championship | Nine championships | works: one trophy completed and reloaded | KEEP | |
| 4X4-8 | Modes | Tutorial, Trophy, Pathfinder, Replay, Records | Lessons, single trophies, navigation, replays, best scores | not tested | KEEP | Part of the final checks |
| 4X4-9 | Vehicle | Vehicle, engine, colour and the set-up page | Prepares the car | works | KEEP | |
| 4X4-10 | Host / Join † | Create Game, Server Name, Enter Nickname, Select LAN, Enter IP Address | Creates or finds a game on a network or by address | not tested | DECIDED | Choice E |
| 4X4-11 | Host † | King Of The Hill, Off Road Rally, Destruction, First To Point, Catch Up | Five multiplayer modes, also with computer cars | not tested | DECIDED | Choice E |
| 4X4-12 | Options † | Video: resolution, distance, textures, dust, rain, splashes | Picture settings | not tested | KEEP | The launcher's SCREEN does not affect 4x4, so this is the only place for its resolution |
| 4X4-13 | Options † | DIRECT 3D DEVICE | Chooses the Direct3D card | not tested; the port runs only the OpenGL version | KEEP | Belongs to the original page. Whether the OpenGL version shows it is still to be seen |
| 4X4-14 | Options † | Game / Audio: phantom car, replay, units, clutch, navigator, volumes | Game settings | not tested | KEEP | |
| 4X4-15 | Options † | FORCE FEEDBACK, 3D SOUND | Force-feedback wheel, positional sound | not tested; probably no effect | KEEP | As 4X4-13 |
| 4X4-16 | Options † | Controls | Assigns 22 commands | not tested | KEEP | The port's controller acts through these keys: changing them may disturb it |
| 4X4-17 | Options † | Calibrate | Centres joystick or wheel | not tested | KEEP | The port presents a controller as keyboard and mouse, so there is nothing to calibrate |
| 4X4-18 | Every page | back, next, quit, options | Navigation; quit leaves the program | works, quit returns to the launcher | KEEP | |
| 4X4-19 | Pause | continue, restart, quit | Pause | works; restart not tested | KEEP | |
| 4X4-20 | Windows launcher | Play D3D, Play Glide, Play OpenGL | Chooses the program | missing | RETIRE | The SCREAMER 4X4 row starts the OpenGL version, the only one supported |
| 4X4-21 | Windows launcher | Install / Reinstall, Uninstall, View Readme, Exit | Installation | missing | RETIRE | Windows installation only |

## Common launcher

The originals had no common launcher: every row is the port's own.

| # | Page | Wording | What it does | State | Proposal | Reason |
|---|---|---|---|---|---|---|
| L-1 **Added** | Games | SCREAMER, SCREAMER 2, SCREAMER RALLY, SCREAMER 4X4 | Starts a game; a row appears only when its data is found | works | KEEP | |
| L-2 **Added** | Games | OPTIONS | Opens the options below | works | KEEP | |
| L-3 **Added** | Options | SCREEN 320X200 / 640X400 | Resolution for the three DOS games | works; no effect on 4x4 | KEEP | See choice D |
| L-4 **Added** | Options | COLORS 256 / 65K | Screamer 2 and Rally editions | works; no effect on Screamer and 4x4, and nothing says so | KEEP | Screamer had only 256 colours |
| L-5 **Added** | Options | RENDER SOFTWARE / 3DFX | Screamer 2 and Rally editions | works; no effect on Screamer and 4x4, and nothing says so | KEEP | Screamer had no 3Dfx edition |
| L-6 **Added** | Options | BACKEND METAL / OPENGL | How the Mac draws | works; no effect on 4x4 | KEEP | |
| L-7 **Added** | Options | BACK | Returns | works | KEEP | |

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

**Screamer 4x4** is different. One player hosts and the others join, on a local network or by typing an IP address. It uses Windows sockets; the port already opens and closes one, but no message between two copies has been tried. It is not lock-step as far as the program's texts show: the host receives requests such as "reset me". This was not read in depth.

### Modern equivalent

One shared connection layer for the three DOS games, over UDP: automatic search on the local network, or a typed address for the Internet. It keeps the originals' lock-step, and both existing pages and texts.

- **It fits well.** Replays in Screamer and Screamer 2 already run the race again from the recorded controls, which is what lock-step needs.
- **Needs care.** All players need the same edition, data and settings. Macs with different processors may calculate slightly different races: that must be measured first. Lock-step over the Internet also adds a small delay to the controls.
- **Serial.** A cable game is the same exchange with two players. Over a network it would duplicate GIOCO IN RETE.
- **Size.** Large for the shared layer and the first game, then medium for each further game. Rally is the best first candidate: its Battle already runs two human players.

## Choices

All five were decided on 24 December 2026: the first option of each group.

**A. Network games of the three DOS games** (S1-4, S2-7, SR-8)
1. Build them later on the shared layer, and keep the entries with their failure text meanwhile. *Recommended.* Rally first, after Screamer 2's split screen.
2. Leave the entries and the failure text for good.
3. Hide the entries.

**B. Serial connection** (S2-8, SR-9)
1. Hide it when network play exists, since that covers two players. Until then keep the failure text. *Recommended.*
2. Keep it for good with the failure text, as DOS does without an opponent.
3. Hide it now.

**C. Choosing the controls** (S1-21, S2-26, SR-27)
1. Build one CONTROLS page in the launcher for the three DOS games: keys and controller, two players. Medium. *Recommended:* today keys can be changed only through a file made by the DOS SETUP.
2. Leave the fixed controls.

**D. Resolution inside the games** (S1-24, S2-29)
Screamer and Screamer 2 had their own RESOLUTION line, added by the original port project, stored apart from the launcher's SCREEN. Rally never had one. **Done:** the two lines are gone and SCREEN is the size for every start; `-res low|high` changes one run. Without a saved SCREEN, the `resolution=` of an older settings file still counts.
1. Keep only SCREEN and remove the two lines, so that the pages match the originals. *Recommended.*
2. Keep both, but make them one setting. Small.
3. Leave them as they are.

**E. Screamer 4x4 multiplayer** (4X4-2, 4X4-10, 4X4-11)
1. Try it between two copies on the local network and correct what fails. Medium, uncertain until tried. *Recommended,* after the DOS games' menus.
2. Leave it untested and say so in the README.

## Count

| | Keep | Build | Retire | Decided | Total | Added by the port |
|---|---|---|---|---|---|---|
| Screamer | 18 | 0 | 4 | 3 | 25 | 2 |
| Screamer 2 | 20 | 2 | 3 | 4 | 29 | 1 |
| Screamer Rally | 23 | 0 | 3 | 3 | 29 | 0 |
| Screamer 4x4 | 16 | 0 | 2 | 3 | 21 | 0 |
| Common launcher | 7 | 0 | 0 | 0 | 7 | 7 |
| **All** | 84 | 2 | 12 | 13 | 111 | 10 |
