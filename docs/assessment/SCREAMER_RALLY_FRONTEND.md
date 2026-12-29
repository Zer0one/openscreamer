# Rally R4 standalone frontend and persistence

> **Stato corrente, 2026-11-17:** R3/R4 riaperti per ripristino fedele delle routine originali. Percentuale complessiva **N/D**; le accettazioni sotto riportate sono evidenze storiche limitate ai rispettivi casi. R5 richiede ricertificazione dopo il ripristino. Roadmap e criteri attivi: [revisione della recomp](SCREAMER_RALLY_RECOMP_ROADMAP.md), [registro v2](SCREAMER_RALLY_RECOMP_REVIEW.json).

The [R3/R4 acceptance report](SCREAMER_RALLY_CLOSURE.md) covers the native menu → race → results → menu flow, Arcade,
Championship and finite-lap Time Attack, team/model/track/condition selection,
automatic/manual transmission, six tuning values, damage level, music toggle,
player name, best-time pages, replay playback and championship resume.
The common launcher exposes one SCREAMER RALLY row. Its final Options row opens the shared Resolution, Colors, Render, Backend and Back choices.
The selected backend is pinned across game transitions so Rally's defaults
cannot silently replace the user's launcher choice.

This is a hand-written frontend using Rally's localized strings, fonts and BKK
artwork. Original room, car and map meshes and checked camera arithmetic are used;
the garage uses separate car, five-slot and action stages with original navigation; some timings and utility panels remain adapted. No original x86 code or S2 menu state is used. Runtime menus
use the supplied 65K GRAF2 assets, including when software rendering is selected.

## Championship data and rules

The private Italian STARTL fixed image remains pinned to SHA-256
`87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67`.
The original menu/setup/report routines were inspected at `0x2fcd4`, the setup
reader referencing `0x112dcc`, and `0x38a44`. Original tables establish:

- League lengths: 4, 5, 6, **7** races (the supplied localized text's “6” for
  league four is stale; the executable table takes precedence).
- Circuit order: China, Canada, Italy, Arizona, Sweden, Wales, Stadium.
- Six-entrant Arcade/Championship; points 10, 6, 3, **1**, 0, 0, matching
  the full original table rather than S2's different scoring.
- Initially league one and three circuits are open. Winning opens the next
  league and another circuit. Winning league four opens the team's fifth car;
  completing that with all four teams opens Stadium.

The weather draw uses the original league/weather tables and Watcom-style
LCG, with repeatable previews. Arcade and Championship use six entrants; Time Attack advances the player and an input-driven ghost in isolated caller-owned sessions, with no shared collision solver. The ghost retains its recorded car/setup and alternates starting side when beaten. It is validated before use and replaces the prior ghost only on a win. The full original race-frame and
presentation fidelity limits in the closure checklist still apply.
The damage option selects the original DAMAGES row. It does not claim to port
Rally's full dynamic opponent-handicap subsystem. In Championship, Abandon opens the league report after awarding the round to the ranked entrants and placing the player last. The next circuit follows from the report's preview. See the [DOS and native abandonment comparison](SCREAMER_RALLY_F0.md#championship-entries-and-abandonment-27-november).
Restarting a championship race starts that same round with a clean recording.
Choosing a league always begins it anew, as the original's page does when it is entered (`0x383f3`,
`0x38400`): the round goes on only from the race's report (`0x301bd`, `0x301e7`), and no page takes a
league up again. The port's own question before replacing one is gone (29 December 2026).

## Caller-owned state and file contracts

`rally_frontend.c/.h` owns no files, SDL objects, GPU objects or globals except
immutable tables. Its state and codecs belong to the caller. The standalone
adapter handles I/O and presentation; a future Libretro frontend can supply its
own storage/UI. No core or general save-state implementation is added.

`openscreamer.rally.profile` uses explicit little-endian fields, a magic/version,
fixed 6,144-byte length and CRC32. Version 4 records detail, ghost and damage options alongside music in the former music word. Version 3 loads with the original defaults and stores four custom setup slots for each car/team and the selected slot. Legacy 3,072-byte versions 1/2 migrate in memory with records/progress intact. It stores selection/tuning, name, unlocks,
championship seed/round/points and best lap/total per mode, circuit and lap count.
Times are milliseconds. The displayed record name identifies the total-time
holder. It is a native best-time catalogue, not an import of DOS high-score tables.
Writes flush/fsync a temporary file before replacing the prior profile. A malformed
profile is preserved and automatic overwriting is disabled for that session;
move it aside manually to start a new profile. Other-game files are untouched.

A completed race atomically replaces `openscreamer.rally.replayN.osr` for that
circuit (N=1..7). There is one latest completed recording per circuit. The replay
stores the race choices and 25 Hz pedal/steering/gear input, not C structs,
pointers or original executable memory. Its versioned header and each frame
have checksums, with a content/input/final-state trailer. Current replay
version 6 carries detail, ghost and damage options. Playback also accepts version 5 with the previous defaults. Content identity covers
all opponent model geometry plus car/terrain/rules/path/geometry/placement/material-library inputs. Playback checks
all frames before starting and checks native final state at the end. Watching a
replay never awards points, unlocks or records. Replay files are this native
format; original DOS replay files are not imported. If simulation/content changes
make a replay incompatible, it must be rejected or fail verification explicitly.

## CD music

The original GAME/MISC.DTR mapping is 3, 7, 5, 8, 2, 4, 9 for maps 1..7; the
menu plays track 6. The existing streaming CD decoder plays track_NN.ogg/.mp3/
.wav from the game's music folder (or the game root). Rally's home fallback is
`openscreamer.rally.music`, separate from the other games' `music` fallback.
Music pauses/resumes with the race and closes across part changes.

`tools/import_rally_music.py` streams CD-DA tracks from the user's Redump ZIP to
MP3 using ffmpeg/libmp3lame. ZIP contents remain unchanged. Existing destination
tracks are retained; media stays private and is never put in the app bundle.
The supplied Italian covermount's tracks 2..10 were imported locally. Signal
checks of its BIN PCM show the expected signed little-endian channel continuity;
this is not a subjective listening certification.

## Verification and limits

`tools/verify_rally_frontend.py` covers 24 integration cases: Arcade and Time
Attack, replay/restart, every round of a four-race league with process restart
between races, championship replay without duplicate awards, custom tuning,
options persistence, locked-car selection, cancelled championship replacement,
namespace isolation and corrupt profile/replay handling. Additional cases cover original settings/high scores, ghost and detail options during race and replay, version 3 profile/version 5 replay loading and both final award pages.
The original-data check pins league/order/points against the private image.
Scripted menus call the same handlers as native input; physical races use the
native autopilot. These are not human-played championship or physical gamepad
certification.

The content-free frontend CTest covers all four leagues, wins/losses, fifth-car
and final-track unlocks, repeated preview, invalid placements, codecs, records
and 3,000 re-signed malformed profile mutations. ASAN/UBSAN also runs the full
frontend acceptance sequence. GPU/software builds have eleven/eight CTests.
The 91-case Rally race and 126-case S1/S2 renderer/simulation campaigns pass
after integration. Twenty additional one-lap China races cover all four teams
and five models using pre-unlocked private fixtures; they verify selected car
parameters and race completion, not gameplay-earned unlocks. Native macOS window checks cover the launcher,
Rally selection, manual acceleration/pause/abort and OpenGL inheritance/fullscreen.
Two 309-second offline music-on/off mixer captures have identical physical
end state and different audio, including CD looping. These supplement decoder/open-device evidence;
no subjective audio quality or physical controller claim follows.

Private logs, captures, input recordings and the consolidated report stay under
ignored `build/verification/`. R5 still covers installation/packaging refinement
and physical input validation. Exact original page/report choreography, full original
opponent/race fidelity, DOS save/replay interoperability, multiplayer and a
Libretro core are not implemented by this milestone.


Final integrated checks are recorded in
[the closure checklist](SCREAMER_RALLY_CLOSURE.md). The standalone now separates
Arcade circuit/car/transmission from league/circuit-preview/garage and Time
Attack map/garage. The fourth main choice gives access to standalone replay, resume and configuration. The fifth opens the original settings list and its high-score browser. This routing is integrated but is not a complete original
animated-frontend reconstruction.

Current acceptance status and the fixed completion percentage are maintained in
[SCREAMER_RALLY_PROGRESS.md](SCREAMER_RALLY_PROGRESS.md). Native ghost files use
`openscreamer.rally.ghostN.osr`; the versioned replay header also records the
starting side. Native frame files are not DOS RPL files. Free driving is selected
from the Time Attack garage and does not award timed records.
