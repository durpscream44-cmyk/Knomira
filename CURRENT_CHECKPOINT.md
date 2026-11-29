# Knomira — PLAY-02R1 startup repair candidate

**CP-2026-11-29-07 · PARTIAL / separate draft, not runtime accepted.**

- Manual ChatGPT implementation, issue #65. Base #61 exact f2a22de396de7204e7c05ff882b41805d82f1f08. Branch feature/play02r1-name-generation-guard-20261129; source 44b850a8cb510705e2b1582fb85903301720e95f. No Codex work performed here.
- #61 and #63 all three exact-head Windows CI runs passed, but packaged runtime FAILED. #61 artifact 15305671078 Exit Test caused 0xc0000005 / exit 1 / orphan marked root; second same-artifact Escape exit 0 cleaned root, OpenAL 18-buffer warning. R2 queued-close repair separately owned by Codex per handoff; not visible on GitHub when checked. Do not duplicate it.
- #63 artifact 15306536372 head 1ab2bc3cb4bc5090a7a18ad936b44581f0152e0f: Start caused Qt6Cored.dll 6.8.3 qstring.h:1096 n <= d.size - pos; aborted, no world, exit 1, orphan root, empty save. Neither accepted; root cause of observed startup assertion remains unconfirmed without stack.
- R1 confirmed shared defect: Strings::replaceNamePart2 sampled zero-based values as SQLite rowids, unchecked empty pools and out[0]. Game constructor creates NeighborManager which generates names. Fix: sample actual nonempty word rows, guard empty/malformed tokens/rules, warn and return "Unnamed Kingdom" for invalid rule. Preserve normal reserved words, compound behavior, RNG policy, DB API and save format. Fallback can repeat only on invalid name data; follow-up if diagnostics indicate actual data issues.
- Changed only src/gui/strings.cpp, prototype/rmlui/engine_services_bootstrap_test.cpp, this checkpoint. Existing asset-free service test adds isolated in-memory transaction with deterministic single-outcome fixtures: rowid 1, sparse rowids, blank/NULL, compound, missing column, malformed token, no words/rules; rollback verified. No local compile or GPU test, CI pending. No production saves/assets, C1A, threading, merges or automatic dispatch.
- Next: verify exact candidate CI, independent review; reconcile R2 separately with #61 and then #63 after acceptance. Capture startup stack if assertion repeats; repeat isolated desktop startup and exit, resize, invalid shader, >100 ticks/pause/speed/zero preview jobs. No source/CI pass substitutes for actual runtime. Preserve failed roots for diagnosis. Master pointer remains #61; this is an unaccepted parallel repair.

## Historical base checkpoint
# Knomira — Current Development Checkpoint

**Checkpoint CP-2026-11-29-01** · **Status: PARTIAL, draft work only**

## Exact source and publication state

- Latest playable-first source branch: `feature/play02a-world-probe-interaction-20261129` on draft [PR #61](https://github.com/durpscream44-cmyk/Knomira/pull/61), stacked on draft [PR #60](https://github.com/durpscream44-cmyk/Knomira/pull/60) at `d7952d0077d9c43a980e44a1fef377243afb0dd7`. No gameplay code has been merged to `master`.
- Latest source commit: `b0d63e50a79e287e20a3ec6bf215b02303459763` (test-only world camera, tile inspection and safer close). The checkpoint/instruction edit may add a later docs-only commit; compare source changes against this SHA.
- **PR #61 Windows CI passed at head `313fb7b747b83493ac244638d4c78640a2fa6b8b` (which includes source commit `b0d63e5`):** [Noesis-free game shell 46247654619](https://github.com/durpscream44-cmyk/Knomira/actions/runs/46247654619), [Qt-hosted RmlUi 46247654564](https://github.com/durpscream44-cmyk/Knomira/actions/runs/46247654564), and [RmlUi prototype 46247654622](https://github.com/durpscream44-cmyk/Knomira/actions/runs/46247654622). A later checkpoint-only commit does not change the tested source. CI did not perform a visible GPU colony acceptance test.
- PR #60 is a packaging prerequisite; its exact-head [Noesis-free Windows run 45975786841](https://github.com/durpscream44-cmyk/Knomira/actions/runs/45975786841) passed. The separate legacy Noesis build is blocked by its existing license assertion.
- The primary `C:/Users/durps/Knomira` checkout contains pre-existing user changes. Work is isolated in `C:/Users/durps/Knomira/work/ci-runtime-packaging-20261127`; do not reset or overwrite the primary checkout.

## What has actually been checked

- On the disposable local Windows colony probe, Codex observed the original GPU-rendered world and transparent test HUD. Camera pan, rotation, zoom and floor navigation; tile hover/selection and terrain/creature/item inspection; a mining **preview** that queues no jobs; and clean exit were exercised locally. These are local desktop observations, not CI or release acceptance.
- The source commit adds input routing and status text only to the test-only world probe. It does not connect normal gameplay, save/load controls, real job designation, or a responsive simulation thread to the RmlUi shell.
- The test uses authorized local content and a marked disposable data root. Production saves and original asset files were not modified or published. `build-local/` is a generated local build directory and must not be committed.

## Open verification and next action

1. Obtain independent review and supervised disposable Windows regression for PR #61, including resize, invalid-shader behavior, and clean shutdown. The observed valid-content render and green CI do not prove those other cases.
2. Continue the playable-first path with pause/speed, responsive simulation startup, real world commands and interactive save/load, each with its own acceptance check. Do not label the colony fully playable yet.

## Cross-environment pickup

Read this checkpoint **at the named branch**, then verify the branch's latest source SHA and PR/CI status on GitHub. `master`'s checkpoint can lag unmerged draft work. If local source or test evidence is not published, explicitly mark it local-only and request a checkout report before changing the roadmap. Distinguish work performed in the current chat from project-wide status. At the end of each ticket, update this checkpoint and send the branch, SHA, PR, tests, limits and next action to the destination conversation.

The older November 15 checkpoint and detailed history remain available in Git history and [CODEX_HANDOFF.md](CODEX_HANDOFF.md); they are not the current draft status.
