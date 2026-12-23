# Screamer 2: original DOS renderers versus the macOS port

Local comparison, 2026-11-15. This is a sampled visual comparison, not a claim
of original-Voodoo pixel accuracy or extended gameplay certification.

## Reference environment

DOSBox-X 2026.10.01 was built natively for ARM64 from tag
`dosbox-x-v2026.10.01`, commit
`b6abbd5980a885f5f310a4088c59a8688d1b116c`. The checkout is
`/Users/andrea/dev/dosbox-x/source`; the separate source-built application is
`/Users/andrea/dev/dosbox-x/diagnostic/DOSBox-X Diagnostic.app`.
The original official application remains in
`/Users/andrea/Retro/Apps/DOSBox-X/Stable/DOSBox-X.app`.

The source build enables the ordinary debugger and SDL_net control channel,
without heavy per-instruction debugging. Local additions catalogue up to 512
unique Voodoo register states, dump bounded guest memory and request native
screenshots. They do not change emulated triangle order or pixel arithmetic.
The binary identifies itself as `b6abbd5-local-reference`; the upstream tracked
build-stamp header otherwise contains an older commit string. Build commands,
configuration, hashes and the diagnostic patch are retained in the DOSBox-X
workspace README and `verification/` directory.

Profiles use `core=normal`, `cputype=pentium`, `cycles=max`, VBE 1.2
(`machine=vesa_oldvbe`), software Voodoo hardware emulation with 4 MB and
`glide=false`. VBE 1.2 allowed the Italian 65K executable to start; the initial
S3/VBE 2.0 attempt stayed black. The CPU title displayed 100% after removing
the fixed 60000-cycle limit. This does not establish a measured frame rate.

The software renderer uses the Italian CD's `START65H.EXE`. Two original
3Dfx executables were exercised:

| Executable | Reference |
| --- | --- |
| `S23DFX.EXE` | Earlier patch with statically linked Glide; original race, glass, shadow and wheelspin recordings |
| `S2_3DFX.EXE` | Dynamic Glide patch, with the original Voodoo overlay from the supplied Rally CD, named `GLIDE2X.OVL`; observed attract sequence, menus and England races |

`S2_3DFX.EXE` is byte-identical in the prior research copy, the supplied Rally
CD and the GOG Windows installer: SHA-256
`e6c24c84650938f2baee5f4b571baa45bb09a93ba12dd24e3e1d2cefd9b6f3ec`.
The original overlay is 348791 bytes, SHA-256
`6981a7bd77445be7b360ca367af1e527927db396546db15b69803b16a67676a9`.
GOG's configuration instead enables Glide passthrough with its supplied
wrapper. That configuration was inspected, not used as the Voodoo reference.

## Scenes and limits

The main comparison is England, Condor/Horizon, external rear camera F4,
stationary at the starting grid, plus bounded acceleration/steering samples.
Original videos also show wheelspin and subsequent collisions. OpenScreamer
samples use deterministic seed 1, `OS_VIEW=3` (F4) and an explicit condition.
Simulation ticks and cameras have not been synchronized with the original, so
arbitrary image differences are not pixel-error measurements.

Arcade normally selects day weather. For the dynamic 3Dfx fog capture, a
debugger breakpoint stopped the original after the Arcade condition reset and
before loading the track. Only its race condition was changed from 0 to 2;
readback confirmed four cars, England, condition 2. An earlier attempt to change
the condition and choose RICOMINCIA retained the already-loaded day resources;
that attempt is not fog evidence. The valid run fully reloaded the track.

For 65K fog, a private copy named `STARTF.EXE` changes exactly two initializer
bytes from condition 0 to condition 2, for Arcade and attract mode. The renderer
and assets are unchanged, and the original executable is retained. The manifest
records source/fixture hashes and both offsets. Guest readback confirmed
`(cars, track, condition, detail) = (4, 0, 2, 2)`. Its attract scene provides a
qualitative fog reference; it is not a matched grid frame or a normal game build.
Returning from that artificial fog attract scene also exposed corrupted menu
materials, so this fixture is unsuitable for ordinary play.

Early DOSBox-X 65K screenshots were expanded from 640x400 to 640x480 by aspect
correction. Removing each duplicated sixth row recovers the logical raster.
Later captures disable aspect correction. The original 3Dfx mode is 640x480;
the native port's initial high mode was 640x400 (the Metal follow-up below changes
its high race raster to 640x480). These dimensions must be considered when
comparing edges, camera framing and apparent particle size.

## Initial findings

| Effect | Observation and conclusion |
| --- | --- |
| Glass | Both original variants show reflective windows. The 65K port also retains reflections. The native Metal path can darken the rear window together with the body when shadows are enabled; this must not be diagnosed as missing glass transparency alone. Reflection/edge fidelity remains unmeasured. |
| Smoke | Original 65K and static-Glide videos show white wheelspin plumes. In the 3Dfx recording the smoke can cover part of the rear body as well. A large puff over the car is therefore insufficient evidence of a bug. Particle density, emission timing, ordering and filtered edges need synchronized states before declaring equivalence or a specific failure. |
| Shadows | The 65K port does render a ground shadow; its sampled extent/strength differs from the original. Metal has a reproducible composition defect: enabling shadows darkens parts of the car itself. With identical native state, `OS_NOSHADOWS=1` removes that darkening. The CPU pair changes 10926 pixels; the Metal pair changes 22771, extending into the body/rear window. Object ordering is a hypothesis, not an established cause. |
| Fog | Both original renderers produce grey fog. The dynamic patch's Voodoo trace records fog enabled and `fogColor=00b8b8b8`. Before correction, both high-colour port paths cleared to the green daytime terrain colour. This was a separate, confirmed bug. |

## Correction made from this comparison

The high-colour clear colour now follows the race condition: day uses
TRACK_DATA's RGB triplet, night uses black, and fog uses RGB565 `0xbdf7`.
The original Italian `START65H` explicitly selects black at preferred VA
`0x30476` and `0xbdf7` at `0x30484`. Previously the port's high-colour override
discarded the condition-dependent selection and always used the day triplet.
The correction affects both software and Metal backgrounds; the Metal fog
target also receives the corrected colour.

The 65K original capture contains the same clear RGB `(189,190,189)` as the
corrected port. The original 3Dfx fog-colour register is `(184,184,184)` before
the emulated card's quantization/dithering, so this software-format match does
not establish exact native-Metal colour conversion accuracy.

This first correction fixed the green background/target. It did not implement the original
Voodoo fog table, dithering or conversion precision. The Metal shadow defect
is addressed in the follow-up below. The software path still uses the original depth
tables; the native Metal path still uses its approximate distance blend.
No Libretro core or new frontend dependency was introduced.

All three existing CTests passed after the correction, including real Metal.
The complete 126-case renderer matrix passed: 50 indexed image hashes and all
114 Screamer 2 simulation traces match the preceding reference. Six controlled
day/night/fog captures verify the corrected fog background in both high-colour
paths; both day captures remain byte-identical to their pre-fix images. These
results are retained in `renderers-dosbox-fog-fix/results.json` and
`dosbox-reference/fog-fix-checks.json` under ignored `build/verification/`.
The local application was rebundled and passed strict signature verification.

## Metal shadows and sharpness follow-up

The original patch's shadow placement was checked directly: it displaces the
shadow 30 units away from the camera in the ground plane and puts it two units
under the road. The native software renderer instead uses ground plus 4 and a
depth bias. Reusing that software placement in a painter renderer sorted the
shadow after its car: their object origins both sit at road height, and raising
the shadow made its origin nearer to the camera.

Metal now uses the original placement. The scene object also records which
vehicle owns the decal; sorting treats them as one group, shadow first, followed
by reflection/body/transparent faces in their established order. Position alone
was insufficient: a California road object could otherwise be drawn between
the shifted shadow and car and erase the ground shadow. The explicit owner
relation fixes that case without globally drawing cars in front of all scenery
or introducing a hardware depth test. The software renderer keeps its previous
placement and depth-buffer behaviour.

In the controlled 640x400 England/F4 comparison, shadow-induced changes in the
interior body/window rectangle fell from 7018 pixels to zero. Ground-shadow
differences remained. The final 640x480 check repeats the normal/no-shadow pair
over all seven tracks and England day/night/fog: zero body/window changes in
all nine pairs, and 6944–11280 other pixels changed, so the correction has not
simply disabled the shadow. This is a defined regression region, excluding
filtered silhouette edges; it is not exhaustive coverage of every car pose.

For the reported softness, the original DOSBox-X capture is 640x480, while the
port had rendered only 640x400 before presentation. High 3Dfx races now render
all 480 rows directly, with the corresponding vertical projection and backdrop
sampling. Native-sized HUD/cockpit assets are anchored to the screen edges;
the cockpit's scene cutoff moves with the dashboard, avoiding a new black gap.
Menus retain their 640x400 artwork, and low mode remains 320x200. The normal app
logged a Metal display with a 640x480 framebuffer and nearest presentation.

Voodoo's recorded minification/magnification bits confirm bilinear filtering
for the original textured race modes. That filtering remains active, with a
real-Metal regression checking a half-red/half-blue sample at a texel boundary.
Nearest scaling of the completed framebuffer avoids an additional presentation
filter. A local SDL2-compat probe already reported nearest by default; the
concrete original resolution deficit was the confirmed avoidable loss. Native
Voodoo dithering and fixed-point texture/fog precision remain unimplemented,
so exact equality of sharpness or colours is not claimed.

The visual comparison uses the saved original dynamic-Glide DOSBox-X England
grid capture `s2_3dfx_001.png`, the pre-fix Metal raster and the updated raster.
They use the same car and camera choice, but different simulation clocks and
unsynchronized camera states. The old 400-row image is expanded with nearest
sampling only for side-by-side display. The new image is a genuine 640x480
render, not that expansion. The comparison image is private:
`build/verification/metal-shadow-fix/dosbox-before-after.png` (left DOSBox-X,
middle old Metal, right corrected Metal).

Validation includes the 126-case renderer matrix, all three CTests, and
`tools/verify_metal_scene.py` (24 real-data captures including the nine shadow
pairs, other cameras, mirror, low mode and dashboard-gap check). All 50 indexed
and 38 software RGB565 image hashes match the preceding build; all 114 Screamer
2 simulation traces also match. A 600-step high-resolution Metal run with
acceleration, steering and mirror completed with AddressSanitizer and
UndefinedBehaviorSanitizer without reported errors, with leak detection off.
The normal bundled application was also observed in external and cockpit/
mirror views. This is bounded validation, not a full race or controller/audio
quality certification.

The renderer API remains an opaque C context with explicit dimensions and
frame/texture ownership. The new decal-owner relation lives in the C scene
model; window scaling stays in the standalone host. No SDL or Objective-C types
were added to the renderer boundary, and no Libretro core was implemented.

## Evidence and repeatability

Private original captures are in `/Users/andrea/dev/dosbox-x/captures/`:

- `start65h_001.png`, `start65h_002.png`: original 65K car/reflection views.
- `start65h_003.png`, `start65h_000.avi`: original day grid and wheelspin.
- `s23dfx_000.png`, `s23dfx_000.avi`: static-Glide day grid and driving/smoke.
- `s2_3dfx_001.png`: dynamic-Glide day grid, external view.
- `s2_3dfx_002.png`: dynamic-Glide fog grid after full reload.
- `s2_3dfx_003.png`: dynamic-Glide fog driving sample.
- `startf_000.png`: original 65K fog renderer, controlled attract preset.

Black startup/fade frames and menu captures also exist; they are not race
evidence. Original videos and memory images remain private, outside Git.
The DOSBox-X `verification/` directory contains manifests, weather readbacks,
source-build evidence and the bounded unique-state Voodoo trace.

Native captures, shadow-isolation pairs, video contact sheets and post-fix
checks are under ignored `build/verification/dosbox-reference/`. A representative
capture can be reproduced from the repository root:

```sh
env SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy OS_ONETHREAD=1 \
  OS_S2RUN=120 OS_S2KEYS= OS_S2SEED=1 OS_VIEW=3 OS_COND=2 \
  build/macos-arm64/openscreamer \
  -home build/verification/dosbox-reference/home \
  -data build/macos-arm64/screamer2 -game 2 -res high -colors 65k \
  build/dec/MAP1 1 --shot build/verification/dosbox-reference/fog.ppm 1
```

Use `-renderer 3dfx` instead of `-colors 65k` for real Metal. Dummy audio is
intentional in automated captures; this comparison does not certify speaker
output, controller behaviour or long races.
