# Rally software reflections and indexed HUD — 2026-11-17

The reported 65K reflection coverage defect is fixed in the shared software
rasterizer. The RGB565 type-256 material contains transparent texel 0, opaque
texels 1–239 and half-transparent texels 240–255. The fast opaque loop admitted
this material and wrote its glass colour over the reflection. The generic loop
already implements the required RGB565 blend; these materials now use it.
This applies to both resolutions and to either presentation backend.

A pixel trace on the Seat rear window established the overwrite: reflection
colour `0x8d97` was replaced by opaque glass `0x3186` at index 243. This was
not a missing reflection texture or a shader approximation. The earlier
experimental software sorting/ownership changes were discarded. The final
`main.c` change only restricts eligibility for the fast opaque loop; software
threading, depth ordering and GPU shaders remain as before this investigation.

Rally's native race HUD now uses indexed palette bank 3 for POS/LAP labels and
bank 1 for numbers, clocks and units. DOSBox-X STARTH confirms red/orange labels
and light numbers. The native HUD layout is still an adaptation: this change
does not claim reconstruction of the original gauges, radar or typography.

## Verification

- Asset-free test of the real rasterizer, `port/tests/software_materials.c`,
  run with `python3 tools/verify_software_materials.py`: indices 0, 1, 239,
  240 and 255 have the expected colour and alpha depth-write behavior. The
  pre-fix source fails index 240 (opaque red instead of half red/blue); the
  final source passes.
- Original STARTH and START65H races captured in isolated DOSBox-X sessions,
  Italy/Seat. Their HUD colours and visible window reflections were inspected.
  These are scene comparisons, not synchronized pixel-equivalence tests.
- Native race captures in indexed/65K, low/high; menu car captures in 65K,
  low/high. Actual software rasters are 320×200 and 640×400, presented at the
  selected display aspect ratio.
- Eight 65K race states (four cars, two resolutions, six entrants), each rendered
  with one thread and with the worker: 16 captures, identical by thread mode.
- Ninety consecutive Cocoa-presented software frames with each selected backend
  complete normally. Brief single-run times: Metal 2.95 s, OpenGL 2.89 s;
  pre-fix runs 3.13 s and 2.78 s. These are smoke checks, not FPS benchmarks.
- S2 indexed and 65K England sample images remain identical to the baseline.
  The shared material test covers the corrected branch even though these two
  particular S2 views show no changed pixels.
- Four 3Dfx captures (Metal/OpenGL, two camera angles): scene crop excluding
  changed HUD text and simulation state remain byte-identical to the previous
  accepted GPU build.
- Installed bundle: signature verified; 32 files match the staged bundle;
  helper applications and bundled libraries unchanged. All four installed
  software captures match the tested executable exactly.

Evidence is private under `build/verification/software-reflections/`:
`material-test.log`, `test-before.log`, `matrix.json`, `s2-final.json`,
`gpu-regression.json`, `timing.json`, `installed.json`,
`installed-rendering.json`, `original-256/`, `original-65k/`, and `final-*`.
`candidate-*`, `verification.json` and the layer-order experiment record an
abandoned diagnostic, not the installed correction.

The two reported issues have targeted fixes and acceptance evidence. This does
not close the wider original-renderer fidelity audit. No Libretro core or new
frontend dependency was introduced.

## Follow-up: residual bright rectangles

The user subsequently identified untinted rectangular patches on the rear
window. The fast-path fix above did not cover that separate same-object depth
rejection. It is now addressed with a narrowly scoped translucent-layer rule;
S2 menu/race coverage has also been expanded. See
[the follow-up and its explicit limits](SERIES_65K_WINDOW_SEAMS.md).
