# macOS ARM64 port assessment

Historical feasibility assessment. The implementation and subsequent real-data checks are
recorded in [macOS ARM64](../MACOS_ARM64.md); the production sources now include the port.
The diagnostic patch below is retained as the original experiment, not a patch to apply
on top of the implemented port.

Date: 2026-11-15. Upstream: [ItsDanik/openscreamer](https://github.com/ItsDanik/openscreamer),
revision `96109a8d1b1d80f8423ac3ca114caeb4a1b23366`, reported version `0.6.6b`.

## Recommendation

Proceed with a small standalone Darwin port, then validate both games before extracting
frontend-neutral interfaces for Libretro. A native ARM64 executable has been built locally
with a diagnostic patch. This establishes compilation and selected platform operations;
it does not establish that either game is playable on macOS.

The standalone port has a limited platform surface. Libretro is a larger architectural
change: the existing menus and races own their loops, SDL owns input and audio, and the
program resets global memory between parts. A thin wrapper around `main()` is insufficient.

## Scope and fork structure

- Local repository: `/Users/andrea/dev/open-screamer`, single local branch `main`, with
  `upstream` pointing at `ItsDanik/openscreamer`. Keep personal changes on this one branch;
  no separately maintained mirror/master branch is needed.
- Preserve upstream layout, source names, version calculation, licences and game-data rules.
- No commit, push, GitHub fork creation, release or installed application/core change was
  performed. A read of `Zer0one/openscreamer` returned 404 through the connected GitHub API;
  no unverified `origin` was configured. When publishing the personal fork, `origin` should
  identify that fork and `upstream` should retain its present meaning.
- The sibling `/Users/andrea/dev/open-screamer-libretro` was inspected only as an empty
  directory. It remains untouched. Future Libretro work should have separate ownership and
  explicit source provenance/pins to the standalone engine, without maintaining two
  divergent copies of the game logic.
- Tracked deliverables are this assessment, a diagnostic patch and its synthetic probe.
  Upstream production sources are unchanged. Experimental sources, binaries and logs live
  under ignored `build/assessment/`.

## Evidence collected

Host: macOS 26.5.1 (25F80), ARM64; AppleClang 21.0.0; CMake 4.4.0; pkg-config 3.0.5.
The installed `sdl2` package reports 2.32.74 and resolves to Homebrew's
`/opt/homebrew/opt/sdl2-compat/lib/libSDL2-2.0.0.dylib`. This test therefore uses that
compatibility implementation, not an independently validated classic SDL2 distribution.

| Check | Result | Meaning |
| --- | --- | --- |
| Unmodified upstream CMake configure | Passed | Compiler and SDL discovery work locally |
| Unmodified upstream native build | Failed | `off64_t`, `cookie_io_functions_t`, `fopencookie` are unavailable |
| Isolated Darwin-patched native build | Passed | All normal game sources compile and link for ARM64 |
| `file` and `otool -L` | Mach-O ARM64, dynamic SDL and libSystem | Native executable; runtime packaging still required |
| `--version`, `--help` | Passed | CLI startup only; version `0.6.6b` supplied through upstream's `OS_VERSION_IS` facility |
| Explicit missing data and isolated home | Expected exit 1, useful diagnostic | Controlled failure only |
| Synthetic `funopen` stream | Passed | Read, seek SET/CUR/END, tell, EOF, negative seek rejection and close |
| Synthetic Mach-O reset | Passed, 20 cycles | Initialised, zero and common globals restored; tracked heap released; persistent slot retained |
| Floating-point ABI probe | `sizeof(long double)=8`, 53 mantissa bits | Does not certify x87-compatible game results |
| Original game assets, menu/race transitions, gameplay | Not tested | No original assets were acquired, copied or unpacked |
| Actual audio, controller/rumble, save/replay fidelity, performance | Not tested | Requires functional game sessions |
| RetroArch / Libretro ABI | Not implemented or tested | Future work |

Build warnings remain: an upstream unused variable, an upstream `NAN` macro redefinition,
and linker reduction of `__common` alignment from 32 KiB to the segment's 16 KiB maximum.
They did not stop the build; the alignment reduction needs inspection before a release.

Local evidence: `build/assessment/openscreamer-configure.log`, `openscreamer-build.log`,
`prototype-configure.log`, `prototype-build.log`, `prototype-rebuild.log`, `probe.log`,
`help.txt`, `missing-data.log`; executable `prototype-build/openscreamer`.
The first isolated build printed `unknown` as its version because the copied tree lacked
`tools/version.sh`; the subsequent build used the real checkout's version via
`OS_VERSION_IS`, with no version-source modification.

## Standalone Darwin changes

1. **Container streams (`port/src/port.c`).** Use Darwin's `funopen` with its own callback
   signatures and return conventions. GNU `fopencookie` uses an offset pointer and a status
   result; Darwin seek takes and returns an offset. Keep compressed-container reading in
   memory, retain ownership until close, and preserve existing parsing/seek semantics.
   The synthetic probe checks the stream, not complete real container decoding.
2. **Session reset (`port/src/port.c`).** ELF linker symbols cannot be used on Mach-O.
   The diagnostic patch snapshots the image's `__DATA,__data`, `__bss` and `__common`
   separately through `getsectiondata(&__dso_handle, ...)`. Empty sections are allowed;
   `__DATA_CONST`, import bindings and other images are excluded. The compiled game's
   section sizes are 764, 15,942,833 and 8,421,384 bytes respectively, approximately
   23.24 MiB in total. Copying a whole writable segment would also risk restoring linkage
   metadata. This is a feasibility bridge, not a portable serialisation design. Check
   section coverage after compiler/linker changes, allocation cost and real transitions.
3. **Executable location.** Replace `/proc/self/exe` with `_NSGetExecutablePath` and path
   resolution so data lookup is independent of the launch directory. The patch compiles;
   actual sibling-data discovery and Finder launch remain untested.
4. **User files and packaging.** Decide a documented macOS Application Support location,
   retain explicit `-home`/`OPENSCREAMER_HOME` overrides and preserve existing user data.
   The probe deliberately retains upstream's default path policy. Bundle layout, runtime
   dylib paths, supported minimum macOS, signing, notarisation and redistribution licences
   need a separate packaging pass. The local Homebrew-linked executable is not a portable
   application bundle.
5. **Numerical behaviour.** `s2_mem.h` programs x87 precision on x86 and uses no equivalent
   control on ARM. On this Mac `long double` has double precision, which fits part of the
   documented 53-bit arithmetic but does not reproduce x87 transcendental functions,
   exception/rounding behaviour or every compiler transformation. Review floating-point
   contraction and preserve operation order, `-fno-strict-aliasing` and the absence of
   fast-math in game routines. Compare deterministic traces and replays before claiming
   equivalence. No arithmetic changes were made in this assessment.

## Preparation for Libretro

Use the existing shared Framework as a convention reference, not a runtime dependency:
`/Users/andrea/dev/libretro-core-framework/FRAMEWORK.md`, edition 0.1.46, especially F01/F02.
OpenScreamer is a game reimplementation; arcade service/NVRAM and linked-cabinet options
must not be invented to imitate unrelated emulator cores.

| Boundary | Present implementation | Recommended preparation |
| --- | --- | --- |
| Execution | `main()` loops over blocking `session()`; nested menu loops and `setjmp`/`longjmp` transitions | Explicit init/step/transition/shutdown lifecycle; every frontend call returns |
| Video | Palette-index framebuffer, 320x200 or 640x400, SDL presentation | Expose framebuffer, palette, pitch and geometry; adapter converts to a supported Libretro pixel format; preserve 4:3 display aspect |
| Timing | SDL wall clock and delays; S1 fixed physics step, S2 race cadence of 25 Hz | One controlled emulated clock; distinguish physics, presentation, menus and audio rates; do not force 60 physics updates |
| Audio | Mixer, FM and CD decoding driven by SDL callback; output 44100 Hz | Pull PCM for a requested sample count; adapter submits batches; keep fractional sample accounting and resampler history |
| Input | SDL polling, keyboard/controller state and rumble | Neutral per-step input snapshot; adapter owns polling, descriptors and rumble translation |
| Files/settings | `os_path`, game/home roots, stdio and environment switches | Explicit content and save roots; preserve direct DAT reads; adapter translates frontend options without mutating process-wide environment |
| Reset/unload | Global-section restore, persistent slots, process-lifetime resources | Owned engine state, explicit reset and complete shutdown; no `exit()` or process-wide cleanup registrations in the core path |
| Workers | Persistent raster thread and semaphores; no normal termination path in worker loop | Stop, wake and join before freeing state or unloading a core library; synchronise snapshots and transitions |
| Saves | Native records, setups, replays and championship files | Keep native persistence separate from frontend save states |
| Serialisation | Raw globals contain pointers, SDL handles and dynamic allocations | Explicit versioned format only after ownership is defined; do not expose section snapshots as `retro_serialize` |

A backend interface can remain small C functions/structures. Preserve standalone and
headless execution; do not restructure the large game/renderer routines solely for style.
The MiSTer hooks demonstrate an alternative backend, but its special linker sections and
static SDL rules are not a ready-made Libretro backend.

The existing raster worker is a concrete unload hazard: `tri_helper_run()` waits forever,
with state retained in slot 3. The audio callback must also stop before restoring/freeing
its state. These lifetimes must be solved even if initial Libretro rendering is single-threaded.

## Suggested delivery sequence

1. Land a reviewed Darwin compatibility change on the personal standalone branch after
   validating DAT reads and repeated intro/menu/race transitions for both games.
2. Validate deterministic traces/replays, low/high-resolution images, saves, actual audio,
   input/rumble and bounded performance. Use an isolated home for automated runs.
3. Package and test the standalone on a machine without the development Homebrew paths.
4. Extract frame stepping and backend boundaries in small changes with standalone checks;
   start Libretro separately once the lifecycle and shutdown work. Define the content
   contract explicitly (game directory/manifest and multi-game selection).
5. Add the Libretro ABI adapter, then verify load/run/reset/unload/reload in a real frontend.
   Defer save-state support until a complete state inventory and round-trip tests exist.

No calendar estimate is justified by compilation alone. Relative effort: the Darwin
compatibility surface is small, functional/numerical validation is material, and Libretro
lifecycle extraction is the largest item.

## Reproducing the diagnostic build

The patch is for assessment against the revision above; it is not applied to production
sources. From the repository root, with the local dependencies available:

```sh
mkdir -p build/assessment/prototype
cp -R port build/assessment/prototype/
cp VERSION build/assessment/prototype/
(cd build/assessment/prototype && patch -p1 < ../../../docs/assessment/macos-arm64-probe.patch)
cmake -S build/assessment/prototype/port -B build/assessment/prototype-build \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_BUILD_TYPE=Release
OS_VERSION_IS="$(sh tools/version.sh)" cmake --build build/assessment/prototype-build -j 6
cc -std=c11 -O2 -fcommon \
  -I build/assessment/prototype/port/src -I build/assessment/prototype-build \
  docs/assessment/macos-platform-probe.c -o build/assessment/probe
build/assessment/probe
build/assessment/prototype-build/openscreamer --version
```

The probe deliberately uses `-fcommon` to exercise a separate common section. It includes
`port.c` to test internal platform callbacks without bypassing real-game validation claims.
Its reset test covers its own image, not a complete game session. Run reproductions in a
fresh prototype directory; the original evidence tree already contains the applied patch.

Source evidence: upstream `port/CMakeLists.txt`, `port/src/port.c`, `port/src/port.h`,
`main.c`, `sound.c`, `controls.c`, `s2_mem.h`, `s2_hooks.c`, `s2r_car.h`,
`docs/NOTES.md` section 29 and `docs/NOTES2.md` section S2-8, plus local Darwin SDK headers
`mach-o/getsect.h` and stdio declarations. Synthetic results supplement those sources;
upstream's historical gameplay verification does not certify this ARM64 build.
