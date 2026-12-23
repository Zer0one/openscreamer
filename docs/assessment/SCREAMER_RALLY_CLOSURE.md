# Screamer Rally: historical R3/R4 acceptance results

> **Stato corrente, 2026-11-17:** R3/R4 riaperti per ripristino fedele delle routine originali. Percentuale complessiva **N/D**; le accettazioni sotto riportate sono evidenze storiche limitate ai rispettivi casi. R5 richiede ricertificazione dopo il ripristino. Roadmap e criteri attivi: [revisione della recomp](SCREAMER_RALLY_RECOMP_ROADMAP.md), [registro v2](SCREAMER_RALLY_RECOMP_REVIEW.json).

Coverage correction, 2026-11-17: the historical checklist reached 32/32 from an initial 18/32. Its criteria did not exhaust the requested original behavior. Overall R3/R4 closure is withdrawn pending the [function and behavior reconciliation](SCREAMER_RALLY_COVERAGE.md). The [historical checklist](SCREAMER_RALLY_PROGRESS.md) preserves each measured result; its percentages describe those criteria only. Overall completion is currently undetermined.

The [reuse audit](SCREAMER_RALLY_REUSE.md) and
[method](SCREAMER_RALLY_METHOD.md) distinguish common algorithms, state/data/
precision adapters, established Rally deltas and unresolved correspondences.
The original S2/Rally race frames have the same stage structure; adding a typed
Rally host does not make that structure a newly discovered Rally algorithm.

## Integrated work and evidence

| Area | Integrated behavior | Evidence and scope |
| --- | --- | --- |
| Coupled frame | Stage-major tyres/world/body, sweep, one remaining-step retry, pair separation, per-car clock/engine/route/AI; neutral engines and settling before GO | 600 original-dispatcher fixtures, 143 contact/retry frames, exact final positions in prescribed flat worlds; no whole original-race equality claim |
| Initialization | First OPP road heading; original numeric suspension settle before applying selected tuning | 2,000 fixtures across five geometries and twenty standard tunings; asset allocation and full original loader are outside this numeric-tail oracle |
| Body load transfer | Shared caller-owned service in S2 and Rally | 5,000 original-vs-original fixtures and 10,000 former S2 native-C comparisons, zero compared-field differences |
| Traffic/rank | Original steering/overtake controls, path advancement, SKILLS/DISTANCER; original temporary rank ties preserved | Historical G2 acceptance: 12,000 local/world-coordinate traffic fixtures; 11,432 actual calls from thirteen complete menu races match original policy, traffic flags and physical steering; path/road answers prescribed |
| Contacts | Original moving gate, swept impulse/damage, one retry, overlap response and wall emissions | Gate/sweep/separation/wall side-effect oracles; complete races exercise contacts |
| Effects | Original sixteen smoke slots per car, phase/position updates, both spark groups; body load transfer used by rendered poses | 2,000 smoke fixtures; original spark emission/update and 5,000 body-load cases; twelve integrated effect/shadow captures |
| Ambience | Sixty positional @folla anchors over seven PTH/DTR catalogues; source activation tied to detail/lap/range | 7,000 original activation fixtures; supplied OSTACLES sections empty and no moving-mesh animation rows |
| Garage/name | Original room/model assets and MCM layouts; car → five slots → actions; component editor; 7-by-4 name keyboard, letter replacement and release | 3,540 garage, 396 editor-navigation, 5,000 token and 1,000 release fixtures; native name, garage, editor, settings, high scores and results observed in the bundle |
| Progression | Six-entrant Arcade/championship, original league/weather/points/unlock tables, resume; independent Time Attack ghost; free driving | Twenty-four native frontend/persistence flows, including four league-one rounds across process restarts, ghost reload and replay without duplicate awards |
| Files | Native profile v4 (6,144 bytes), v1–3 migration; replay v6 with race options and start side, v5 read support; per-track ghost; atomic replacement and corruption preservation | Content-free codecs and integrated restart/corruption/namespace cases; no DOS RPL interchange |
| Launcher/backend | Indexed/65K/original-3Dfx-profile Rally entries; Backend last, retained through transitions | Eight isolated launcher/restart cases; Metal/OpenGL state/effect comparisons |

New live AI and integration evidence is under `build/verification/rally-g2-*`. Earlier private evidence is under `build/verification/rally-systematic-*`,
`rally-coupled-frame`, `rally-initializer`, `rally-smoke`, `rally-ambient`,
`rally-menu-tokens`, `rally-garage`, `rally-setup-editor`, `rally-lean`,
`vehicle-lean`, `rally-s2-body-audit` and `rally-s2-path-audit`.

The expanded race matrix passes 91 six-entrant cases: seven three-lap races
with restart/input replay, all other car models, both GPU backends, night and
fog. S1/S2 pass 126 renderer cases per backend after the shared body-load
extraction. Three thirty-second captures from the actual offline race mixer
contain changing, non-silent PCM with bounded clipping. These are automated
execution/capture checks, not physical-gamepad or subjective-audio certification.
Results identify their tested build; a later affected-group change requires
appropriate revalidation.

## Final bundle acceptance

The signed arm64 bundle passed the 24-case frontend suite. Native window checks covered the name keyboard, fullscreen toggle, garage, component editor and return, six-car standings, original settings and high-score route. A last-round profile with seeded points exercised the final race, 3D trophy and return to the league selector with the second league unlocked. Automated cases exercise both victory and defeat. The fourth room choice exposes standalone utilities. The fifth opens the original settings page.

The gameplay matrix and renderer regression results each record their tested executable. The final Rally menu changes were checked on the packaged executable. Build identities, isolated UI observations and their limits are in `build/verification/rally-g8-native-final/observations.md`.

Camera/HUD adaptations require reconciliation with the original behavior; they cannot be treated as accepted exclusions. Mixer gain/pan, explicit memory bounds, the zeroed easing-table
tail on undefined original indexing, and native file formats remain documented
host adaptations. PTH names MV_10..12 use their full numeric IDs instead of the
original first-character overwrite bug. Full Voodoo filter/dither/raster parity,
network multiplayer, 4x4, a Libretro core and R5 physical-input/user-installation
acceptance are excluded from this fixed R3/R4 denominator.
