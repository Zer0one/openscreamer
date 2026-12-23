# Rally name re-entry and reflection recheck — 2026-11-17

## Installed changes

The flat Options page did not update `rally_room_page`. After accepting a name,
its departing letter tokens remained associated with page 17 while Options was
visible. The next entry therefore skipped keyboard initialization. Flat pages
now record the scene departure, and keyboard initialization resets its departure
clock. This also handles cancellation and repeated visits through flat pages.

The requested standalone exit route preserves the name screen:
main menu → Escape → name entry → Escape → EXIT? YES / NO.
YES returns to the launcher when started through the launcher. NO or Escape
closes the question and stays in name entry. Name entry reached from Options
retains its cancel-name question and returns to Options. Typed, unconfirmed
name characters are not copied into the saved profile by EXIT. This is a
standalone navigation addition, not a claim about original DOS menu behavior.
No Libretro core or frontend dependency was added to the simulation services.

`tools/verify_rally_name_reentry.py` tests three rendered entries, after accepting
and cancelling, in RGB565 software, Metal and OpenGL. Before the fix, the first
and second captures differed and the keyboard was absent from the second.
After the fix all three captures have the same hash within each mode; the first
65K capture remains unchanged from the prior build.

The timed Cocoa frontend test uses SDL key events, with real transitions and
no scripted Rally-menu timing. It covers three entries, commit/cancel, the
main-menu/name/EXIT route, NO, Escape, YES and return to the launcher. Both
backends passed in the build and the installed name/exit update. After that
route was closed, subsequent checks were limited to the rendering change; the
name/exit test was not repeated for the final GPU update.
This is not physical gamepad validation. Dummy audio was intentional.
The existing 12 CTests and 23 frontend cases passed. Private evidence:
`build/verification/rally-name-reentry/`.

## Reflection composition correction and remaining scope

A new DOSBox-X original Rally 3Dfx session reached the Seat/Kino selection and
an Italy race. A breakpoint after the original reflection loop recorded the
selected car at angle 1647, its transformed positions, normals and packed UVs;
the completed menu frame was captured before the following loop stopped.
The private native probe fixes only the menu car angle to that recorded value.

Of 74 submitted reflective corners in the matched menu pose, 70 UV pairs are
exact and four differ by one packed unit (half a texel). There are 38 unique
vertices: 35 exact and three one-unit differences. Metal and OpenGL produce
identical native menu pixels. Whole screenshots are not pixel-equivalent: the
native menu layout/projection and artwork placement differ from the original.

The significant visible discrepancy is composition. Original textured/masked
body faces cover the reflective underlay. Rally's native scene depth can reject
those covering fragments against depth already written by the reflective
surface. This exposes the underlay through body trim and window edges. It is
common to the two GPU backends and occurs in both menu and race rendering.
The earlier UV arithmetic tests did not exercise this interaction.

A diagnostic-only global depth disable restores the observed vehicle layering
but also changes road/shadow visibility. Reusing the software rasterizer's
constant reflection/keyed depth biases improves the car but leaves residual
patches. Neither candidate is installed. Instead, the scene assigns a frame-local
owner to objects with reflective underlays. The opaque C renderer passes that
owner to the Metal/OpenGL backends. A stencil tag distinguishes an object's own
previous surface from another object's surface. Same-owner fragments follow
painter order; other-owner fragments retain the normal scene-depth test.

Each primitive uses two disjoint stencil passes, same-owner first, so alpha is
applied once. Color-key/discarded fragments retain the underlying tag. Tags are
cleared with depth at frame start. Ordinary scenery has owner zero; owners are
never reused within a frame. This is a native visibility adaptation, not a new
emulated Glide feature or a claim that Voodoo uses stencil for these games.
The arithmetic/filtering/fog shaders and original UV calculations are unchanged.
S2 does not opt into the new ownership behavior.

The matched Seat menu is now byte-identical to the depth-disabled diagnostic
control in both backends, with scene depth still active. In twelve race states
(four cars × three angles), the corrected Metal/OpenGL pairs are identical;
changes versus the prior build are confined to the recorded car regions.
The original 208 body-over-shadow samples and eight road-shadow samples still
pass on both GPUs. The control that hides only the car was updated in the
private probe: the production F1 rule correctly hides its own shadow as well,
which must not be used for that isolation test. Native smoke/shadow fixtures
at ticks 600, 900 and 1500 also pass.

New GPU regression cases verify same-owner layering, rejection of a farther
other owner, nearer scenery occlusion, frame-clear lifetime, single alpha
application, and two overlapping RGB565 alpha layers submitted in one batch.
The layered output matches a depth-disabled painter control exactly. All 12
CTests pass. Tests ran on this Mac's Metal and OpenGL implementations; the
OpenGL snapshot fallback on hardware without texture barriers was not newly
exercised here.

Twelve controlled Italy race states (four cars × three angles) were rendered
on both native backends, plus a diagnostic depth-disabled control per state:
36 renders. All twelve backend pairs are byte-identical and all corresponding
simulation states agree. The original live Italy screenshot is an additional
visual reference, **not** a matched-camera full-frame oracle for these states.

The same scene-depth path is disabled in S2's 3Dfx rendering. Its existing
integration suite passed again on Metal and OpenGL: nine shadow pairs per
backend across seven tracks and day/night/fog, plus other cameras, mirror and
low mode. High race frames are 640×480. This does not certify all S2 reflections;
prior original S2 vertex captures remain limited to the documented models/poses.
All 32 S2 captures per backend are byte-identical before and after the GPU
change (64 comparisons). No new S2 original execution capture was acquired
in this recheck.

Private reference, diagnostics and reports:
`build/verification/reflections-cap90/` (`menu-comparison.json`,
`race-composition.json`, `race-owner.json`, `ordering/ordering.json`,
`effects/results.json`, `s2-owner-regression.json`).

## Scope and consumption

Name re-entry: three of three visits pass in each of the three tested modes.
Exit route: verified with synthetic events in both GPU frontends.
Demonstrated reflective-underlay overlap: corrected in menu and race, with
12/12 paired race states and the matched menu passing. Reflection family: still
open for full routine/branch/scene coverage and whole-original-frame fidelity. These counts do not change the unquantified
whole-game R3/R4 completion status. The authorized account ceiling is 90%;
usage is shared across tasks and is not a completion percentage.

## Final local bundle

Installed at `/Users/andrea/Retro/Apps/OpenScreamer/OpenScreamer.app`.
The final packaged executable has the build UUID recorded in
`reflections-cap90/installed.json`; signing and all 32 bundled file hashes pass.
4x4 helpers and bundled libraries retain their preceding hashes. Four installed
Seat race captures (rear/side, Metal/OpenGL) match the checked build's images
and simulation states. No release, push or Libretro core was made.

A bounded 90-frame Cocoa run with six cars took 2.90/2.69 seconds before/after
on Metal and 2.63/2.67 seconds on OpenGL. This short single-run measurement shows
no conspicuous regression, not a throughput improvement or sustained-FPS claim.

Raw timed-menu BMPs are archived in `rally-name-reentry/timed-captures.zip`;
selected PNGs remain directly available. The original full memory capture is
`reflections-cap90/original/MENU.BIN.gz`. Intermediate repeated menu frames and
rebuildable diagnostic object files were removed; source, reports, selected
images and executable probes remain private. Last observed shared consumption:
88%, below the authorized 90% ceiling.
