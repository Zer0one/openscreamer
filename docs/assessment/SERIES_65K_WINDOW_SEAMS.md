# S2/Rally 65K glass discontinuities — 2026-11-17

## Correction and cause

The follow-up screenshot showed two bright rectangles at the top of Rally's
Seat rear window on China. Reproduced at the start of the race: they survived
the previous alpha fast-path correction. That correction fixed opaque glass,
not all of the reflection composition.

Here the depth test rejected some semi-transparent glass fragments against a
surface of the same vehicle. The reflected sky remained untinted in those
areas. A diagnostic bypass removed the rectangles; a fresh DOSBox-X START65H
China/Seat reference confirms that the original does not have those holes.
The original and native race pictures are comparable scenes, not synchronized
pixel-perfect pairs.

The final rule is narrower than the diagnostic: only RGB565 type-256 texels
240–255 belonging to a layered vehicle/menu model may blend over a pixel
already owned by that same object. Opaque texels, ordinary scene objects and
pixels owned by another object retain the existing depth test. Transparent
index zero remains transparent. No triangle reordering, depth bias tuning,
shader change or Libretro frontend dependency was introduced.

This is shared by Screamer 2 and Rally, in menus and races. The previously
installed S2 sample had not demonstrated a visual improvement. This follow-up
finds one: the second S2 car's rear glass changes in 314 pixels, bounded by
x=293..368, y=271..288 in the high-resolution England sample; the other three
sampled S2 cars are unchanged. Before/after images were visually inspected.

## Explicit coverage

| Game/context | New checks |
| --- | --- |
| Rally race | China/Seat starting view matching the report, low/high 65K; four models × two resolutions × one/worker thread (16 orbit captures) |
| Rally menu | Seat car-selection page, low/high 65K at fixed model angle; inspected images |
| S2 race | England, four models, low/high 65K, one/worker thread (16 captures); all paired images identical by thread mode |
| S2 menu | Arcade page with 3D cars, low/high 65K, actual Cocoa presentation with Metal/OpenGL (four captures); each resolution identical between backends |
| Original reference | Fresh Rally START65H in DOSBox-X, China/Seat; no new original S2 menu/race reference in this follow-up |
| Installed application | S2 second car and Rally Seat, low/high 65K: four captures identical to the tested build; signed bundle and 32 file hashes checked |

The real-rasterizer test in `port/tests/software_materials.c` covers five
transparency cases and six ownership/occlusion cases. The previous installed
source fails the same-owner glass case; the final source passes. Negative
cases preserve foreign-object occlusion, opaque own-object depth rejection,
non-layered-object depth rejection and transparent texels.

Evidence: private `build/verification/window-seams/`:
`owner-0/` and `owner-1/` diagnostic, `original/race-settled.png`,
`start-fixed-*/`, `matrix.json`, `s2-races.json`, `s2-menus.json`,
`s2-before-after.json`, `material-test.log`, `test-before.log`,
`installed.json`, `installed-rendering.json`.

The first S2 attempt waited through the introductory race; the final menu
checks use the existing options-page diagnostic route and navigate to Arcade.
They do not count as name/exit regression tests. Save homes are isolated.

These are targeted acceptance checks for the reported seams, not exhaustive
coverage of every model, track, camera, material or original raster edge. The
broader renderer-fidelity audit remains open. The preceding report's S2 scope
was only one race sample, not a completed menu/race cross-check for both games.
