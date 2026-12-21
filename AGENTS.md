# Ingnomia Functional-Completion Codex Instructions

## Current development policy

At the owner's direction, independent approval and outside-agent review are temporarily waived. Continue development and merge authorized changes using source inspection and available automated checks. Record tests actually run and outstanding hardware or desktop acceptance honestly. This waiver does not change GitHub branch protections or authorize production-save access. Restore the independent-review gate only when the owner requests it.

## Current handoff / next-ticket checkpoint

**Read [CURRENT_CHECKPOINT.md](CURRENT_CHECKPOINT.md) FIRST.** It is the short, verified current branch/CI map and the next single playable-first task. The longer [CODEX_HANDOFF.md](CODEX_HANDOFF.md) retains prior technical findings and historical troubleshooting; some older headings there describe superseded branches. At each cross-environment pickup, check the named GitHub branch's latest source commit against the checkpoint; re-review prior CI only when the source SHA, PR or result changed. After a ticket, update the current checkpoint with the exact commit, CI result and next blocker.

### Cross-environment handoff gate

- Before giving work to ChatGPT or another agent, record the exact branch, commit, PR, local dirty state, tests actually run, CI status, runtime observations, remaining limits, and next action in `CURRENT_CHECKPOINT.md`. Mark unpublished work as local-only; never imply GitHub contains it.
- Publish a reviewable branch and checkpoint when the work is ready to share, then send the exact PR/branch/SHA and checkpoint link to the destination chat. If it is not published, send a self-contained local-only report and do not ask the destination to infer the work from GitHub.
- At every check-in, compare the named branch's latest source commit with the checkpoint's source SHA; a later docs-only checkpoint commit does not change the source SHA. If source has moved or the checkout is unavailable, report that gap before planning from source. Distinguish work done in the current chat from the project's overall state, and distinguish source/CI evidence from observed desktop behavior.
- A checkpoint on `master` can lag an unmerged draft stack. Read the checkpoint at the explicitly named branch/ref; do not treat `master`'s older checkpoint as the latest draft progress.

Do not present standalone compiler or menu-test success as live gameplay success.

## Mission
Your job is to turn this Ingnomia fork into a dependable, functionally complete single-player colony simulator before adding major new features. Preserve the existing game and architecture wherever practical. Prioritize correctness, save/load integrity, reachable player-facing features, and reproducible builds over refactors or feature expansion.

## Current delivery order
1. **Playable:** Noesis-free RmlUi executable links the real simulation; New Game, world rendering, pause, Save and Load work end-to-end.
2. **Stable:** verify input, inventory/job ownership, autosaves and simulation progression with automated and desktop smoke tests.
3. **Optimized:** profile and then integrate low-risk caching, schedule adjustments, preferred routes and inlet/outlet logistics only after the playable baseline is verified. Standalone experiments can remain separate draft branches.

Do not claim that a working menu prototype or source-compilation gate means the colony is playable.

## Definition of done
A release candidate must reliably support: new-game/world generation; colony setup; mining/chopping/hauling; stockpiles and construction; workshops/production; farming and animal care; food/water survival; pathfinding and job recovery; combat and deaths; trading/events that are exposed in the UI; repeated save/load during active simulation; and multi-season play without game-stopping corruption, deadlock, or crashes.

A visible feature must either work end-to-end or be clearly disabled/removed until implemented. Do not keep dead controls that pretend to work.

## Hard rules
1. Do not add multiplayer, caravans, expedition systems, or new dungeon systems during the completion pass.
2. Do not rewrite the engine or start new framework migrations. **Exception:** the user-approved, ongoing NoesisGUI-to-RmlUi UI replacement is in scope; retain the existing simulation, world renderer and save system while completing it. Avoid unrelated engine rewrites.
3. Do not clear TODOs mechanically. Prove reachability/player impact first.
4. Make the smallest coherent change that fixes the verified problem.
5. Do not remove gameplay merely to make compilation/tests pass unless the ticket explicitly authorizes disabling an unfinished UI feature.
6. Preserve save compatibility when reasonably possible. If a save-format change is unavoidable, version it and document migration behavior.
7. Never silently discard invalid state on load. Log enough context to diagnose it and repair state deterministically when safe.
8. Treat item location, item claim/ownership, job reservation, equipment, container, stockpile, and carried-item state as integrity-critical.
9. Prefer deterministic tests. Any RNG-dependent test must use a fixed seed.
10. Do not perform broad formatting or unrelated refactors in a bug-fix commit.
11. Never commit generated binaries, local dependency folders, credentials, SDK secrets, or proprietary license files.
12. Before changing behavior, identify callers and explain why the code path is active.

## Required workflow for every ticket
### A. Investigate
- Read the ticket and relevant code.
- Search all callers/references before modifying a stub/TODO.
- Reproduce the problem where possible.
- Record whether the issue is CONFIRMED, NOT REPRODUCED, or DORMANT/UNREACHABLE.

### B. Plan
Before editing, state:
- root cause or current hypothesis;
- files expected to change;
- tests/reproduction that will prove the fix;
- save-compatibility implications.

### C. Implement
- Keep changes scoped to the ticket.
- Add assertions/invariants where they catch corruption near its source.
- Add automated tests when logic can be isolated; otherwise add a precise manual regression test.
- Update docs only when behavior/build instructions changed.

### D. Verify
At minimum:
- configure/build the affected target;
- run available automated tests;
- run the ticket's reproduction/regression steps;
- inspect logs for new warnings/errors;
- if save/load is involved, test both pre-save and post-load behavior.

### E. Report
Return:
1. status: PASS / PARTIAL / BLOCKED / NOT A BUG / DORMANT;
2. root cause;
3. exact files changed;
4. concise diff summary;
5. commands/tests run and results;
6. remaining risks;
7. recommended next ticket.

Do not claim a runtime fix based only on successful compilation.

## Branch/commit policy
Use one branch per ticket when practical: `completion/TXX-short-name`. Keep commits reviewable. Suggested commit prefix: `TXX:`. Do not combine multiple tickets unless one is a prerequisite and the report explicitly says so.

## Source-specific warnings from the audit
These are leads to verify, not permission to blindly edit them:

- Current CMake appears to require Qt6/C++23 while README/build instructions contain older Qt5-era guidance.
- `src/game/inventory.cpp` load/index reconstruction and cleanup paths deserve priority. Audit ranges around 313-439 and 1728-1768, plus job/death cleanup callers in `src/game/jobmanager.cpp` around 1184-1220 and `src/game/gnome.cpp` around 837-850.
- `src/base/io.cpp` around 605-615 contains a `loadConfig()` path that appears not to apply loaded values; determine intended semantics first.
- `src/game/farmingmanager.cpp` around 642-687 contains unfinished farm/grove/pasture priority accessors/setters used by `src/gui/aggregatoragri.cpp` around 266, 298, and 385.
- `src/gui/xaml/neighborsmodel.cpp` around 398-411 exposes Spy/Raid/Sabotage handlers that appear to be debug-only stubs; `src/game/neighbormanager.cpp` around 336 also marks an ambassador path as stub-like.
- `src/game/militarymanager.cpp` contains several incomplete squad/target/uniform hooks. Determine what is actually reachable before deciding to implement or hide controls.
- `src/base/pathfinder.cpp` has an empty `cancelRequest()` but no active caller was found in the static audit. Do not prioritize without evidence.
- `src/game/creaturefactory.cpp` has a random-monster factory returning null but no active caller was found. Treat as dormant unless runtime/code search proves otherwise.
- `src/game/canwork.cpp` contains no-op spell animation/cast functions while effect completion exists. Determine whether magic is player-visible/reachable before spending time on it.
- `DESIGN_ITEM_SYSTEM.md` is not a reliable implementation-status tracker. Validate the live code instead.

## Scope decisions
For the first completion release:
- Core colony simulation: REQUIRED.
- Save/load correctness: REQUIRED.
- Farming/workshops/stockpiles/construction: REQUIRED.
- Basic combat and death cleanup: REQUIRED.
- Existing market/trader loop if visible: REQUIRED.
- Advanced diplomacy actions: OPTIONAL; disable honestly if unfinished.
- Advanced squad targeting/uniform automation: OPTIONAL unless required by existing normal gameplay.
- Magic: OPTIONAL unless clearly exposed as a normal progression path.
- Multiplayer/caravans/new dungeon expedition gameplay: OUT OF SCOPE.

## Completion gate
Do not label the project functionally complete until a fresh checkout can be built using written instructions and a clean-install smoke test plus a long-session test have passed. Save/load must be tested during active jobs, carried items, agriculture, combat/death, and trader/event activity.
