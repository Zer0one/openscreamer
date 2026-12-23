# Screamer Rally startup and attract mode

## Scope and result, 23 November 2026

The installed standalone enters Rally's attract session, shows the Virgin and Milestone panels, runs the six-car demonstration with localized credits, draws the SR emblem and returns to the name page. Waiting on that page starts the next demonstration. The title over the race and the emblem before the name page are distinct sprites. The indexed display handoff is verified. The local Battle name and cancellation routes are now integrated. The complete single-player quit route now reaches the rendered launcher in every tested profile. Race simulation timing is tracked under F3.

| Evidence | Passed / tested | Boundary |
| --- | ---: | --- |
| Native controller against original x86 routines | 25/25 | One natural completion and four interrupt scenarios for each of the five Italian executables. Compares stage, group, timers, fade state and sprite selection. Display and input calls intercepted. |
| Filtered overlay clock | 45/45 | Native output against STARTL for five previous values and nine elapsed tick counts. |
| Trackside cameras | 640/640 poses, 321/321 row selections | Five STARTL pose routines, 128 cases each. Selections use actual MAP3, MAP4 and MAP5 tables. |
| Installed launcher to demo and name page | 6/6 configurations | Low/high indexed, low/high 65K and 3Dfx on Metal/OpenGL. Isolated profiles with scripted events. |
| Natural repetition through every demo circuit | 1/1 selected configuration | STARTL, China → Canada → Italy → China. No profile or replay created by the demo. |
| Quit prompt and saved-profile restart | 2 runs | Kept the quit question open across the idle timeout, selected No, entered a name and restarted. The saved profile retained its contents. |
| Original publisher panels and title over the race | 5/5 original executable profiles sampled | Foreground artwork compared to DOSBox-X. Software render surfaces and VESA output are normalized to the same coordinates. The underlying moving race was not synchronized. |
| Original end emblem visible in the captured reference | 5/5 | Both indexed variants, both 65K variants and 3Dfx. Breakpoint-triggered capture resolved the two indexed cases. |
| Indexed handoff from publisher panel and race credits | 4/4 | Each route reached the original clear, palette restore, sprite draw and caller display update. Both resolutions showed the emblem, a black screen and the name page in DOSBox-X. |

The camera, demo progression and presentation are owned by the Rally engine. The standalone renderer provides a drawing surface and the host handles input, timing and return to the launcher. The independent game-step comparison does not establish whole-race equivalence, mirror correctness or the accuracy of reflections.

## Indexed display handoff

The original clears and publishes a black surface before it restores the saved 256-entry VGA palette and draws sprite 2. The helper called with count 1 at STARTL 0x2fbbe returns immediately. The race loop subsequently publishes the emblem at 0x2393f (STARTH 0x23937). A black screen follows during the transition to the name scene. The installed port now presents these boundaries. It adds no timed logo hold.

Each of the two original exit paths was exercised in both resolutions, interrupting once on a publisher panel and once during the credits. The saved 768-byte palette matched the live DAC byte for byte. The rendered emblem in guest memory matched between the two paths in each resolution. A screen capture queued at the caller update found the emblem in all four runs. Independent time-based screenshots had previously missed that update.

Compared to the complete guest image using its live palette, no pixel of 64,000 in STARTL and seven of 256,000 in STARTH differed by more than four RGB levels in any channel. This tolerance covers the port's scale-by-four expansion of six-bit DAC colors. The seven high-resolution pixels remain a recorded visual difference. The installed low/high Metal window runs also captured both black surfaces and the emblem before reaching the name page.

## Single-player exit to the launcher

Six Cocoa window runs entered via the game launcher, submitted ABC, pressed Escape on the main menu, pressed Escape again at name entry, chose No, reopened the question and chose Yes. In all six runs the original name page retained ABC after No. After Yes, the app presented the launcher and the standalone profile retained ABC. [verify_rally_quit_launcher.py](../../tools/verify_rally_quit_launcher.py) checks the ordered states and the two launcher presentations before stopping each isolated process.

## Local Battle player names

The fourth main-menu icon opens Multiplayer. In Italian STARTL the main menu at `0x30610` selects `0x314f8`. The first row of that page starts Battle with player 1 and calls `0x34d60`. Both names initially contain MIL. Each player edits a separate three-character field. Escape discards the current edit and returns directly to Multiplayer. Confirming player 1 stores the first name and starts player 2. Confirming player 2 stores the second name and opens car selection at `0x35b14` with player 1 active. Single-player Escape still opens the localized exit question.

| Evidence | Passed / tested | Scope |
| --- | ---: | --- |
| Five original x86 images | 25/25 | Battle entry, cancel in each slot and accept in each slot. Checked the callback, destination player and name stores using distinct letters. |
| Italian STARTL in DOSBox-X | 1/1 complete route | Recorded 14 guest checkpoints from the demo through cancellation by both players, re-entry and the first car. The debugger read memory and supplied keyboard events. |
| Installed launcher configurations | 6/6 | Four software modes and both 3Dfx backends. Changed and cancelled names, accepted ONE/TWO, reached car selection, returned to Multiplayer and reloaded both names after a process restart. |
| Installed 3Dfx macOS windows | 2/2 | The same scripted path and restart on Metal and OpenGL. |
| Attract timeout during player 2 entry | 1/1 | Low-resolution indexed native session resumed player 2 after the second demo, preserving both saved names. |
| Previous standalone profile | 1/1 v4 migration fixture | The first name survives. The second begins as MIL. |

The standalone stores the second name in profile version 5. DOS `CHOICE.DAT` interoperability belongs to F4. Split-screen driving, result handling, LAN and serial play remain open. The old standalone utility list is reachable through an explicit regression fixture. Normal entry uses the original fourth icon.

## Reproduction and evidence

- Run [verify_rally_attract.py](../../tools/verify_rally_attract.py) and [verify_rally_trackside.py](../../tools/verify_rally_trackside.py) in the project's x86 analysis environment.
- Run [verify_rally_attract_routes.py](../../tools/verify_rally_attract_routes.py) with the installed executable, an isolated output directory and the cycle flag. The full track cycle is recorded under `build/verification/rally-f1/installed`. The current six-profile regression run is under `build/verification/rally-f1/handoff-installed`.
- Run [capture_rally_attract_reference.py](../../tools/capture_rally_attract_reference.py) for each Italian executable with the reference DOSBox-X debugger. Save PNGs under `build/verification/rally-f1/dosbox/<EXE>`. [compare_rally_attract_frames.py](../../tools/compare_rally_attract_frames.py) records the original filename, native capture, foreground sample size and RGB error for each panel. For the title, the comparison samples colored pixels over the moving race. The nearest available sample is reported even when a match is poor.
- [verify_rally_indexed_handoff.py](../../tools/verify_rally_indexed_handoff.py) runs the reference debugger against either indexed executable. Supply `--stage publisher` or `--stage credits`, `--native` with the captured sprite 2 PPM, and a separate output directory per case. Reports and original screenshots are under `build/verification/rally-f1/indexed`.
- [verify_rally_battle_name.py](../../tools/verify_rally_battle_name.py) checks the original machine-code branches. [verify_rally_battle_routes.py](../../tools/verify_rally_battle_routes.py) exercises the installed app using isolated profiles. Add `--window` for the two Cocoa runs. Reports are under `build/verification/rally-f1/battle-name`.
- [capture_rally_battle_name.py](../../tools/capture_rally_battle_name.py) records Italian STARTL page entries and player slots in DOSBox-X through its reference debugger.
- [verify_rally_quit_launcher.py](../../tools/verify_rally_quit_launcher.py) recorded the original single-player question, cancellation, confirmation and two rendered launcher frames in all six configurations under `build/verification/rally-f1/quit-installed`.
- Installed ARM64 executable used for the exit and menu checks, SHA-256 `f62c1a5289590ae5b07c94055e341a30416431347e8239e7778845ecdc1de7c6`. The bundle passed strict signature verification. All 12 CTest cases passed with the macOS GPU available.
