# Screamer Rally: reverse-engineering evidence and integration gates

> **F0.1:** nuovi conteggi e stato corrente nel [rapporto F0](SCREAMER_RALLY_F0.md). I conteggi precedenti sotto sono storici; F0 e la chiusura semantica restano aperti.

The R3/R4 audit combines Ghidra flow analysis, original-instruction fixtures, live-input capture and standalone integration checks. The current [coverage reconciliation](SCREAMER_RALLY_COVERAGE.md) records inventory gaps and prevents the historical 32/32 checklist from being reported as overall completion. The curated manifest currently contains 152 roles; it is still incomplete.

The active acceptance method is now defined by the [faithful recomp roadmap](SCREAMER_RALLY_RECOMP_ROADMAP.md). Numerical evidence below remains bounded by its fixtures and dependencies.

## Pin the reference before aligning code

The S2 native source uses address-based routine names for the STARTL build
described in `docs/NOTES2.md`: MD5 `15da1f4e6dd271919536e7009f0ae243`,
LE entry `0xb3d10`. The private Italian S2 executable has MD5
`4f5c9e664c8af30d9d20444f68935fd7`, entry `0xb3c20`. The Windows GOG
STARTL extracted for this investigation has MD5
`3d944cc1722801a55abde7cc05cd53c1`, entry `0xb3ee0`. Neither is the
documented native-source build. Equal file sizes do not identify a build.

In particular, native source clock label `0x4af7d` is not a valid entry
alignment in the Italian reference; its structural candidate is `0x4aed1`.
An address copied from the native source is a research lead, not proof of a
routine boundary in a different binary.

The Rally oracle image remains pinned to SHA-256
`87c839f768e98945943e732d58fc5f135a7df172bca9088da368ec3461fbdf67`.
These S2 alignment issues do not change tests executing that Rally image.

## Keep four evidence levels separate

1. **Inventory:** function boundaries, normalized instruction candidates,
   direct callers/callees and relocated operands. The earlier exports contained
   847 S2 and 862 Rally software functions, with 512 unique structural candidates; F0.1 supersedes those counts.
   The current exporter also records body ranges and indirect flow sites.
   Analysis boundaries and indirect target sets can still be incomplete.
2. **Behavioral reconstruction:** verify the candidate's control flow,
   constants, data layout and dependencies against the actual Rally routine.
   Classify a correspondence as equal, parameter/data change, logic change or
   unresolved. Structural equality alone cannot assign one of these labels.
3. **Differential test:** execute original Rally instructions and native typed
   C with the same inputs, record output fields, flags, side effects and error
   bounds. State intercepted dependencies and untested branches explicitly.
4. **Live integration:** prove that the session or menu actually calls that
   tested service with the intended data and ordering. Then verify complete
   races, menu flows, restart/replay and S1/S2 regressions. Passing a helper
   oracle does not close an integration gate.

`rally_routine_manifest.json` now lists 152 roles across the original profiles and records classification, evidence level and reuse decisions. Unverified S2 addresses are
stored as candidates, not aligned references. `tools/compare_screamer_engines.py`
generates the private inventory, direct call relationships and unresolved calls:

```sh
python3 tools/compare_screamer_engines.py \
  --s2 build/verification/scope-reconciliation/s2-functions.json \
  --rally build/verification/scope-reconciliation/rally-functions.json \
  --s2-image build/assessment/rally-re/s2-fixed.bin \
  --rally-image build/assessment/rally-re/rally-fixed.bin \
  --manifest docs/assessment/rally_routine_manifest.json \
  --output build/verification/scope-reconciliation/comparison
```

## Established coupled-frame dependency

Rally race routine `0x23d34` calls the clock and rank/handicap stages, then
advances the cars through tyres, wall/ground queries and body integration.
The continuous contact stage `0x1f484` can shorten the remaining step and
retry flagged cars once, with refreshed easing coefficients. Pair separation
`0x1e5d8` follows that retry. Per-car presentation/control stages follow it.
The live session now calls the coupled `rally_frame_step` sequence. A 600-case
original-dispatcher oracle includes 143 contact/retry frames; positions match
exactly in its prescribed flat-world fixtures. Route, clock/rank, audio and
graphical dependencies are supplied or intercepted, so this is not whole-race
equivalence.

## Newly verified services, not closure claims

- `rally_competition.c`: 5,000 original rank/SKILLS/DISTANCER fixtures,
  1–6 entrants, varying mode/time gates and tables. Places match exactly;
  maximum handicap error `0.000003337861`. Now integrated before vehicle
  advancement. Actual inputs from 21 complete race/restart/replay cases
  (all seven tracks, three laps) also pass against original `0x25764` for
  186,309 frames, with exact ranks and maximum handicap error
  `0.00000000499939`, including decimal trace round-trip. The live policy comparison subsequently covered 11,432 calls in 13 complete races and their replays.
- `rally_path_measure` and `rally_path_distance`: original 100-unit traversal
  over all seven OPP routes. All 406 cumulative node distances match the
  original traversal exactly, over 83,538 advance calls. Then 1,400 tracked
  distance fixtures pass, including negative laps and wrapping; maximum error
  `0.00048828125` game units. Lap/split callbacks are intercepted. The new
  metadata now feeds live race handicap. The live policy and its prescribed road inputs are documented in the reuse audit.

The acceptance results are maintained in `SCREAMER_RALLY_CLOSURE.md`. Typed
simulation/path/menu services must remain independent of SDL, GPU contexts and
filesystem ownership, preserving a future Libretro host boundary.

## Reuse-first audit and fixed completion accounting

[SCREAMER_RALLY_REUSE.md](SCREAMER_RALLY_REUSE.md) distinguishes shared services,
common algorithms requiring state/precision adapters, established Rally logic
changes and unresolved correspondences. Different native C types are not a
Rally engine difference. Both original body-load routines now agree in 5,000
cases and feed one shared production service. Body orientation, in contrast,
contains an established Rally-only roll limiter.

[SCREAMER_RALLY_PROGRESS.md](SCREAMER_RALLY_PROGRESS.md) preserves eight groups and
32 historical acceptance gates. Their denominator remains available for traceability.
The complete function and behavior denominator is being established in
[SCREAMER_RALLY_COVERAGE.md](SCREAMER_RALLY_COVERAGE.md). Update the owning group
after each activity, with the specific evidence and remaining criteria. Do not
report an overall percentage until that denominator is established. No implementation
of a new routine should be justified merely by an unresolved correspondence.
