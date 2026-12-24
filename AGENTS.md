# Working on OpenScreamer (Zer0one fork)

Andrea (GitHub `Zer0one`) is the maintainer. Only he edits this file; agents
propose changes. `CLAUDE.md` is the original project's record: read it for the
engine, the file formats and the legal rule. Where the two differ on how to work
in this fork, this file applies.

## Repository

- `origin` = Zer0one/openscreamer (public fork, the only push target).
  `upstream` = ItsDanik/openscreamer, read-only. Upstream corrections are ported
  one at a time, with their source recorded in UPSTREAM.md; no full merges.
- Work on `main`, no feature branches. Release = tag on `main`. Never
  force-push, rebase or amend published commits.
- Before starting each roadmap item, fetch upstream and report new commits.
- Pull requests to the original project only when Andrea asks for them.

## Authorization

- Commit, push, tag, release, pull request, GitHub settings and any CI run need
  Andrea's explicit ok for that action.
- While a decision on direction is open, start nothing that depends on it.
- Never publish game files or anything converted or decompiled from the game's
  programs. The repository is public: check `git status` before every commit.

## Fidelity

- The original game is the reference for behaviour. Prefer the original routine
  over a substitute written to look the same.
- The three engines share the same structure, file names and contract
  (docs/ENGINE_ARCHITECTURE.md). Their simulations stay separate; share code only
  where the originals are proven equal.
- No hacks for single tracks, cars or editions. When one is unavoidable, limit
  it, label it and record the cause in the roadmap.
- Remove workarounds and options that a more faithful model makes superfluous.
  Options that come from upstream are changed only with Andrea's ok.
- No implicit fallback between editions, renderers or modes: say what is missing.
- An option or fix for one edition applies to all of them unless Andrea says
  otherwise; report a difference before coding it.

## Testing

- Per change: a reduced set aimed at what the change touches. At a milestone:
  check that the feature works the same way in all editions and renderers.
- Compare with the original and also with the previous build.
- Look at the pictures; matching numbers are not enough.
- Say what was verified: built, started, in game. Virtual input and measured
  audio do not prove physical controllers or listening.

## Documentation

- English in the repository, Italian with Andrea.
- One active roadmap, `ROADMAP.md`: 🟢 done and verified, 🟡 in progress,
  🔵 pending, ⚪ optional, with the recommended model and effort per item. Check
  the session's level before starting an item.
- When new tasks emerge, do now only what the current goal needs and record the
  rest in the roadmap.
- README, CHANGELOG and roadmap change in the same commit as the code.
- Private notes and evidence go in `.local/` or `build/` (ignored).
