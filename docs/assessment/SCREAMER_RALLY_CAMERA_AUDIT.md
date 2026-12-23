# Rally camera audit — 2026-11-17

This is a bounded G4 inventory, not an overall R3/R4 completion claim.
The original software dispatcher `0x12874` selects six kinds; kind 1 dispatches
five trackside calculations. Its pose-output denominator is therefore ten
handlers. Input, projection, composition, asset loading, selection and lifecycle
are separate dependencies and cannot be closed by testing those ten handlers.

| Pose handler | S2 original | Rally original | Native Rally status |
| --- | --- | --- | --- |
| Trackside fixed | 0x13514 | 0x131ec | Integrated in the Rally attract camera |
| Trackside travel | 0x135b6 | 0x13248 | Integrated in the Rally attract camera |
| Trackside between points | 0x13768 | 0x1337c | Integrated in the Rally attract camera |
| Trackside orbit | 0x138e8 | 0x13474 | Integrated in the Rally attract camera |
| Trackside offset | 0x13a8e | 0x135ac | Integrated in the Rally attract camera |
| In-car, kind 2 | 0x13bab | 0x13690 | Rally-owned pose; F1 integrated and tested |
| Far chase, kind 3 | 0x13f38 | 0x139e0 | F4 integrated; earlier recorded-pose oracle |
| Attached, kind 4 | 0x14200 | 0x13bcc | Precision adapter; F2 integrated and tested |
| Rear-view, kind 5 | 0x13e1a | 0x13928 | Rally-owned pose tested; mirror composition open |
| Near chase, kind 6 | 0x13cbd | 0x1373c | Different original view behavior; F3 integrated and tested |

The ten output-handler roles are mapped in all five supplied executable profiles
(50/50 entries, 100% of this bounded inventory). `camera-variants.json` records
40,000 same-state original executions plus 1,250 replays of the earlier
consecutive near/far poses. Pose bytes, phase state and chase distance agree;
the high-resolution viewport is twice the low-resolution height.
All ten native output calculations have differential evidence (10/10, 100%);
four are integrated into selectable Rally player views (4/10, 40%). These are
separate measures, not a weighted completion percentage. The four player views
pass 16/16 selected render cases (256, 65K, Metal, OpenGL); this does not close
all camera behavior or establish original whole-frame equality.

## Attract integration, 23 November 2026

The installed attract route loads the three track camera tables, selects the
nearest eligible row and updates the tracked car on a row change after the
ten-second interval. The STARTL comparisons cover 128 cases for each of the
five trackside pose functions and 321 row selections across the three tables.
The greatest angular difference was 0.0000062 radians. All tested positions
matched. Replay, race-end camera dispatch and mirror composition remain open.
[Attract route evidence](SCREAMER_RALLY_F1.md)

## Numerical and integration evidence

`tools/verify_series_camera_modes.py` supplies 1,000 identical states to each
of eight S2/Rally original helper pairs. All integer positions agree. In-car,
mirror and fixed trackside outputs agree exactly. Four moving trackside modes
and the attached view have small angular precision differences; maximum
recorded pitch difference is 0.000023172935470938683 radians for trackside travel.
The look-at fixtures keep relative distances within the original signed-32-bit
squared-distance domain. Large absolute world coordinates are included.

The native in-car, attached and mirror services match all 3,000 Rally outputs.
The cases include all 16 combinations of signed-zero pitch/roll and lean;
in-car and mirror additionally require byte-identical pose records.
This does not certify NaNs, uninitialized state or arbitrary unsupported flags.
The original attached helper's normal selector clears its `+0x44` field.

The production host supplies original body/model height, suspension mean length,
lean and the camera offsets from CARS. Sixteen real native render runs produced
1,288 F1/F2 tick inputs with exact original output matches. All four player
views produce distinct frames, with identical Metal/OpenGL images for each
view. C cycles F1/F2/F3/F4 without also changing the car model in free drive.
Synthetic SDL key events exercised F1–F4 and C through an ordinary frontend
race on both GPU backends, before and after installation. They are not a
physical keyboard or gamepad certification.

The shared in-car helper now also serves S2. With shadows explicitly disabled,
12 S2 view/render combinations match the previously installed binary's images
and simulation traces byte for byte. Separately, own-body hiding now also hides
its owned shadow; previously the shadow remained visible in the internal view.
This intentionally changes those pixels and is not folded into the unchanged
camera regression claim. Other vehicles and their shadows remain rendered.

Evidence:

- `build/verification/scope-reconciliation/camera-modes-cross-original.json`
- `build/verification/rally-player-cameras/results.json`
- `build/verification/rally-player-cameras/keys.json`
- `build/verification/rally-player-cameras/installed-keys.json`
- `build/verification/rally-player-cameras/s2-camera-no-shadow/results.json`
- `build/verification/rally-player-cameras/installed.json`

## Selection and remaining dependencies

`tools/verify_rally_camera_input.py` executes original `0x12c40` without dependency
hooks over 49,152 combinations: all 1,024 ten-key masks, both camera owners,
attract/trackside-permission flags, driver input blocking and three display
settings. The selected kind, trackside slot, attached-state reset and both
view-extent fields match the reviewed branch specification in every case.
The lowest held function key wins globally, including keys assigned to the
other player. Player zero uses F1–F4; player one uses F5–F8. F9/F10 select
trackside only with mode flag `0x100`. Attract flag `0x80` or driver flag 2
blocks the selection. These conditions are recorded, not silently declared
implemented by the native F1–F4 adapter. Multiplayer remains excluded.

Trackside row selection `0x140e4`, switching the followed car, CAM asset rows,
rear-view composition and original replay/attract/finish transitions remain
open. Dispatch also owns audio resets, viewport/projection and old/current
camera state; those dependencies need independent integration checks. The
common math service owns no SDL input, renderer, filesystem or game globals,
preserving the future Libretro boundary.

The new long DOSBox-X session reached a repeated `Domain error in sqrt` state.
Its frozen later captures were rejected as reference evidence. The log was
retained compressed; the cause is not attributed to the native port. Earlier
near/far DOSBox-X evidence remains separate and valid for its recorded cases.

## Close-camera culling correction

The new bounded DOSBox-X session successfully captured F1/F2/F3/F4 on Italy,
with original camera, body and car records retained under
`build/verification/rally-player-cameras/original/`. Advancing at the camera
breakpoint avoided the earlier unqualified long-session captures. These new
images confirm the original view selection and show the bonnet in F2. HUD and
other-car positions were not matched to the native countdown captures.

Replaying the original F2 camera and body pose in the native renderer exposed
a distinct omission: the bonnet disappeared. The object observer recorded a
radius of zero for the static car, whose origin was 1.37 units behind the eye.
The whole-object culling check therefore dropped all its faces. The Rally fork
had called `mesh_reach`, explicitly documented upstream for animated parts,
on static vehicle meshes. This was a host integration mistake.

`mesh_reach` now includes the loaded static vertices while retaining the
animated-part envelope. The same car has radius 804.116 and its bonnet is now
visible at the original pose, as in the DOSBox-X frame. This correction applies
to Rally's player, opponents and ghost, which use the same radius helper.
The new regression tests cover a static mesh with no animated parts and a mesh
whose animation extends beyond its static vertices. All twenty supplied Rally
car assets also have positive radii enclosing their loaded primary vertices.
Dynamic articulated bounds and exact whole-frame pixel equivalence are separate
questions; no broader closure is claimed by this fix.

The final build passes 12/12 CTests, all 23 frontend acceptance scenarios,
and repeats all 16 view/render cases and
both GPU frontend key sequences. A further 12 S2 view/render comparisons,
including shadows, match the pre-radius-correction bundle's images and
simulation traces exactly. Evidence is in `ctest-final.log`,
`mesh-reach-models.log`, `s2-radius-regression/results.json` and
`matched-hood/` under the player-camera evidence directory. The signed installed
bundle includes the radius fix; helper executables for 4x4 remain byte-identical.

Raw BMP captures and the paired S2 images/traces were verified and compressed
into `build/verification/rally-player-cameras/native-render-captures.zip`.
JSON hashes, logs, selected PNGs and the original records remain directly
available. Temporary diagnostic object files were removed.
