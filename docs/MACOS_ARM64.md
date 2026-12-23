# macOS ARM64 standalone port

Upstream baseline: `ItsDanik/openscreamer`, revision
`96109a8d1b1d80f8423ac3ca114caeb4a1b23366`, version `0.6.6b`.
Implementation and verification date: 2026-11-15.

Personal standalone fork: `Zer0one/openscreamer` (`origin`); original source:
`ItsDanik/openscreamer` (`upstream`). One local customisation branch, `main`; pushes
explicitly target `origin`. This implementation remains uncommitted and unpushed.

## Implemented platform boundary

`port.c` uses Darwin `funopen` for in-memory DAT contents, with Darwin-specific read and
seek callbacks. Seek rejects negative positions, invalid origins and overflowing offsets.
The packed files are not unpacked to temporary files. Linux's GNU stream and the Windows
file-backed implementation retain their existing interfaces.

Between program parts, the Mach-O image identified by `__dso_handle` restores only its
`__DATA,__data`, `__bss` and `__common` sections. SDL remains dynamically linked. This does
not reset dyld import bindings or library globals. These process-local snapshots preserve
upstream's session model; they are not save states and must not be reused for Libretro
serialisation. Allocation failure is reported before starting the game.

Executable discovery uses `_NSGetExecutablePath` and `realpath`. In addition to upstream's
locations, macOS searches `Contents/Resources/screamer[2]` and `screamer[2]` beside the app.
Data and save directories can still be supplied explicitly. Fresh installations use
Application Support, while an existing `~/.config/openscreamer` remains in place. Explicit
home, existing cwd saves and XDG overrides retain precedence.

Screamer 2 game routines retain `-fno-strict-aliasing` and disable floating-point contraction
on Apple ARM64. This avoids introducing a fused multiply-add where the source expresses
two rounded operations. It does not establish x87 transcendental or cross-platform replay
identity. The original game's arithmetic was not rewritten.

The original 3D menu could lose a tap when SDL delivered KEYDOWN and KEYUP during one poll.
The menu now retains presses for one frame independently from held keys, using the small
frontend-neutral `key_state.h`. Releasing a held key and losing focus clear held input;
scripted menu input still overrides the sampled snapshot. This change is in the SDL adapter,
not in the reconstructed game routines.

## Build and local bundle

Follow the macOS commands in the root README. `OS_PLATFORM_TESTS` is optional and off by
default. Its checks keep assertions enabled in Release, exercise short taps/held keys,
Darwin streams and 20 memory restore cycles, and need no original data or SDL devices.

`tools/bundle_macos.py` takes an existing ARM64 executable and builds a local `.app`, copying
the linked SDL runtime and, for SDL2-compat, its dynamically loaded SDL3 runtime. Dylib
references are rewritten relative to the bundle and local ad-hoc signatures verified.
Game data and user paths are never embedded by the bundler. Other non-system dylib
references are followed recursively; unavailable runtime licences stop bundling.

Tested environment: macOS 26.5.1, AppleClang 21, CMake 4.4.0, pkg-config 3.0.5, Homebrew
SDL2-compat reporting 2.32.74 and SDL3 3.4.20. The installed SDL dylibs declare macOS 26.0
minimum. This is a local ARM64 build, without notarisation, an Intel slice or older-macOS
compatibility testing. No remote publication is implied.

## Content preparation

The user's Italian Redump ZIPs remain unchanged in iCloud Downloads. Their complete
BIN/CUE sets were extracted directly into these directories on the external volume:

- `Retro/_Media/PC (Microsoft - MS-DOS)/Games.ISO/Screamer (Italy)` — 8 CD tracks.
- `Retro/_Media/PC (Microsoft - MS-DOS)/Games.ISO/Screamer 2 (Italy)` — 9 CD tracks.
- `Retro/_Media/PC (Microsoft - MS-DOS)/Games.CHD/Screamer (Italy).chd`.
- `Retro/_Media/PC (Microsoft - MS-DOS)/Games.CHD/Screamer 2 (Italy).chd`.

`Games.ISO` contains the original BIN/CUE representation, preserving audio tracks; no
flattened data-only ISO replaces the disc. Both CHDs pass chdman's raw and overall SHA-1
verification. The archive CRC checks passed during extraction. Authenticity against an
independent Redump DAT was not checked.

The playable containers are under `Games (_Custom)/OpenScreamer/screamer[2]` on the same
volume. DATA/GFX/CONFIG and Screamer 2 ANIMS were read directly from raw Mode 1 CD sectors,
without a temporary ISO. 35 and 148 extracted files respectively were verified by readback
SHA-256. Screamer 2's tracks 02–09 are lossless 44.1 kHz stereo PCM WAV files; track 02's
INDEX 00 pregap was skipped according to the CUE. All eight WAV PCM payloads match the
corresponding BIN bytes after that offset, verified by SHA-256. CHD hashes and PCM hashes
are retained in `build/verification/media-integrity.json`. Screamer 1 uses upstream's FM soundtrack;
its original CD audio is preserved in the BIN/CUE and CHD copies.

The development build uses symlinks beside the app to these external playable directories.
The signed app contains no game links or assets. The external volume must be available
when launching this local setup.

## Verification and evidence

Evidence is retained under ignored `build/verification/` and `build/assessment/`, never
mixed into game saves. Tests used isolated `OPENSCREAMER_HOME` directories.

- Native build, `--version`, `--help`, platform checks and bundled signature verification.
  A dyld trace from a real-data headless bundle run confirms both SDL2-compat and SDL3
  load from `Contents/Frameworks`, rather than the development Homebrew paths.
- Screamer data check: 31 containers / 712 embedded files.
- Screamer 2 data check: 71 containers / 641 embedded files.
- 29 bounded headless race checks: all six Screamer tracks and seven Screamer 2 tracks,
  each at 320x200 and 640x400; night and fog for Screamer 2 track 1; one repeated run.
  Every check exited 0 and wrote a frame. Screamer 2 advanced 400 race steps per check.
- The repeated Screamer 2 track-1 high-resolution run produced byte-identical framebuffer
  output and binary car-state traces. This proves repeatability on this build, not
  equivalence to DOS/x87 or another host.
- Both games produced nonzero stereo PCM during 600 controlled display iterations:
  Screamer 265,041 frames and Screamer 2 264,152 frames at the diagnostic mixer's 22,050 Hz.
  The normal SDL device callback uses 44,100 Hz. PCM evidence is not a listening test.

The matrix, images and car traces are recorded in `matrix/results.json` and its per-case
folders; audio metrics in `audio.json`, WAVs and logs in `audio-s1/` and `audio-s2/`.
Interactive observations used the local bundled application and the Italian game data.
Screamer: GIOCO NORMALE → player name → Palm Town → race, keyboard acceleration,
GIOCHI ANCORA? → NO → main menu. Screamer 2: attract race → team/name → SALA OPZIONI
→ ARCADE → England → Horizon → automatic transmission → race, keyboard acceleration,
pause → ESCI → Arcade menu. Both owned processes closed normally with exit 0. The latter
route was completed after correcting short taps; the sampled UI showed successful menu
navigation using brief Enter presses. App sibling-data discovery was exercised with the
bundle's own directory independent of the external game roots.

These were short interactive checks, not completed races or championships. Physical
controllers/rumble, listening quality, original-DOS fidelity, multiplayer and exhaustive
save/replay restoration remain unverified. No performance certification is inferred from
headless snapshots. The initial GUI launch inside the sandbox aborted before a window;
the observed UI runs used permitted native execution outside that sandbox.

Build warnings retained from upstream: unused `oh`, `NAN` redefinition and ld reducing the
common-section alignment from 32 KiB to the ARM64 segment maximum of 16 KiB. The code does
not declare an alignment requirement for those arrays. No alignment-dependent failure was
observed in the exercised workloads; this is not an assertion about every possible path.

## Libretro preparation, without a core

The fork provides separate indexed, RGB565 and 3Dfx launcher entries for both
Screamer 2 and Rally. Rally uses its own original texture/state/fog profile; see
[implementation and limits](assessment/SCREAMER_RALLY_3DFX.md). See [renderer implementation and
verification](SCREAMER2_RENDERERS.md) for asset formats, transparency rules and
the distinction from executing the original DOS 3Dfx patch. The launcher retains
the original letter height and fits only the longer labels horizontally. Its final
BACKEND row switches Metal/OpenGL for both SDL presentation and native 3Dfx
rasterization. The selected backend is passed explicitly to an opaque renderer
context; CGL ownership remains inside the macOS adapter.

The platform adaptations are confined to standalone glue, compilation policy and input
sampling. There is no `retro_*` entry point, frontend dependency or sibling-repository change.

The next porting boundary remains explicit init/step/transition/shutdown, a clock controlled
by the frontend, pulled PCM, neutral input and output framebuffer/palette/geometry. Preserve
the existing physics cadences and native save formats. Before a loadable core, stop/join
raster workers, close the audio callback, free persistent slots and replace process-wide
`exit`/`atexit` assumptions. The state snapshots are a standalone compatibility bridge.
The [assessment](assessment/macos-arm64.md) retains the detailed architectural inventory.
