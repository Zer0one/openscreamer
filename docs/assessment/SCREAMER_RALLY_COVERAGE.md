# Rally scope reconciliation

> **F0.1:** nuovi conteggi e stato corrente nel [rapporto F0](SCREAMER_RALLY_F0.md). I conteggi precedenti sotto sono storici; F0 e la chiusura semantica restano aperti.

> **Stato corrente, 2026-11-17:** R3/R4 riaperti per ripristino fedele delle routine originali. Percentuale complessiva **N/D**; le accettazioni sotto riportate sono evidenze storiche limitate ai rispettivi casi. R5 richiede ricertificazione dopo il ripristino. Roadmap e criteri attivi: [revisione della recomp](SCREAMER_RALLY_RECOMP_ROADMAP.md), [registro v2](SCREAMER_RALLY_RECOMP_REVIEW.json).

Overall audit remains open. A complete-function and behavior denominator is still being established.
The historical 32/32 checklist and six passing representative scenes do not establish complete coverage.

## Current inventory

| Original image | Exported functions | Entries with a curated role | Unmapped entries | Indirect sites | Sites without analysis targets |
| --- | --- | --- | --- | --- | --- |
| rally | 867 | 60 | 807 | 204 | 164 |
| rally-3dfx | 880 | 13 | 867 | 202 | 165 |
| STARTH | 880 | 10 | 870 | 215 | 177 |
| START65L | 860 | 10 | 850 | 208 | 170 |
| START65H | 867 | 10 | 857 | 209 | 171 |

These are inventory counts. Unmapped entries include potential game code, shared services, runtime and platform code.
Each needs an ownership and reachability decision before it contributes to implementation progress.
An analysis target records Ghidra knowledge. Its presence alone cannot establish that every runtime target has been recovered.
All five supplied low/high/65K/3Dfx profiles now have exports. The base software project includes manual page seeds; the new variant exports use automatic analysis from their CRT entry. Counts therefore also reflect analysis differences. All inventories require indirect-target and uncovered-region review; variant alignment remains open.

The curated manifest contains 104 roles. Counts per historical group follow.

| Group | Curated roles | Remaining scope work |
| --- | --- | --- |
| G1 | 14 | Reconcile race startup/frame dependencies, mode branches and original-to-host services. |
| G2 | 5 | Bind live AI/path/rank tests to all relevant policy and input branches. |
| G3 | 5 | Bind contact, retry, damage and wall tests to their original callers and side effects. |
| G4 | 58 | Complete camera dispatch, HUD, effects and audio mapping. Verify crest/wall/multiple-car/smoke ordering. |
| G5 | 14 | Resolve the page callback and all original transitions. Map host-only pages and original omissions explicitly. |
| G6 | 5 | Reconcile the recorded award, league, report and ghost owners; complete scoring, weather and mode branches. |
| G7 | 0 | Associate native persistence adapters and migration tests with their owning original state and transitions. |
| G8 | 3 | Align 256/65K/3Dfx entry points and renderer branches, then check host/frontend integration. |

## Confirmed open behavior

- Original camera dispatcher 0x12874 selects kinds 1 through 6. Kind 1 selects five further trackside handlers. Native player kinds 2/4/6/3 are integrated as F1/F2/F3/F4. Eight further helper pairs have original-to-original fixtures; kinds 2/4/5 additionally match native math. Trackside integration, rear-view composition, original input branches and replay-camera behavior remain open. See SCREAMER_RALLY_CAMERA_AUDIT.md for the bounded denominator.
- Original menu 0x2fcd4 calls the page through the pointer at 0x13490c. Its callback target set must be reconciled with native page transitions.
  The decoded reference audit found 84 writes in 24 owning functions. Their decompilation is retained in the private evidence; the apparent extraout_EBX assignment was resolved to zero in menu-callback-assignments.json. Indirect aliases and the full transition graph remain open.
- The Italy grid shadow check covers player-body overlap. The earlier audit also requires a crest, wall, multiple cars and smoke. Those cases remain open within the requested scope.
- HUD layout and original race/replay/report choreography have known native adaptations. Each needs a specific disposition and acceptance check.

The original settings callback 0x37528 has now been seeded and exported. Its nine-row settings/high-scores behavior has a native owner in `rally_menu.h`; the inventory omission is not evidence that the whole page is absent from the port.
The initial callback 0x31e44 loads the original attract sequence before the name page. Its original playback and timing need reconciliation with native startup.

## Completion procedure

For each original behavior, record the pinned executable, entry and callers, S2 correspondence, native owner, relevant branches, intercepted dependencies, differential evidence and integrated result.
Review unknown indirect targets and uncovered code regions. Account for shared runtime and platform services explicitly.
A group closes after its required branches and integration cases have evidence. Count a passing sampled case against its own criterion.
Overall completion remains undetermined until the inventory and required behavior set have been reconciled.

The current private per-function inventory, dependencies, indirect sites and export hashes are in `build/verification/scope-reconciliation/coverage.json`.
The original passing camera and shadow measurements remain in `SR_GLIDE_REAUDIT.md`.

## Stop at the 85% consumption cap

The latest literal-address reconciliation found five further function entries
in previously unowned code: `0x30e88`, `0x31190`, `0x3717c`, `0x37314`,
and `0x37474`. The base export now contains 867 functions. The callback word
has 92 literal occurrences: 84 decoded writes and eight reads, in 24 writing
owners. SSA resolves 82 write sites; `0x30656` has the earlier manual zero
resolution, and `0x3147d` still needs interprocedural register review.
The latter loads ECX with `0x382d8` before several calls; its preservation
has not yet been proved. Synthetic decompiler assignments at returns are not
additional machine stores.

The prior 14-target assignment list is historical: `0x31190` additionally
stores a self-transition. A whole-image scan found no direct E8/E9 references
to the five recovered entries, and no literal pointer except that self-reference.
Their reachability through computed flow remains open. Their presence is not
proof of five missing native features or authorization to count them complete.
The evidence and continuation details are in
`build/verification/scope-reconciliation/cap85-handoff.json` and
`menu-gap-final.log`. No additional production changes followed this discovery.
