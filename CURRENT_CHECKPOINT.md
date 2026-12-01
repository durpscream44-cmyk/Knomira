# Knomira — PLAY-02R3 combined runtime candidate

**CP-2026-12-01-01 · PARTIAL / draft integration, CI and combined desktop regression pending.**

- Manual ChatGPT development after owner independent review handoff. Branch `feature/play02r3-combined-runtime-repairs-20261201`, source `0bfc5ff59d23c819c1b2364eaa40143500bc3aa1`, exact base draft #63 `1ab2bc3cb4bc5090a7a18ad936b44581f0152e0f` (source 7cc0618c4af552acd49a5d60619b6d6cb9dd1f0c). No change to #61/#63/#66/#67 or master. No merge, automatic dispatch, local Codex execution, production saves, proprietary assets or C1A.
- Verified independent APPROVED reviews submitted Dec 1 by hadtomakeacc643-a11y: [#66 review 6131049239](https://github.com/durpscream44-cmyk/Knomira/pull/66#pullrequestreview-6131049239) exact approved head `9143aa30ab82e9531d28e8bf3b4e38cf08e1ab8f`, [#67 review 6131057213](https://github.com/durpscream44-cmyk/Knomira/pull/67#pullrequestreview-6131057213) exact approved head `bb9260707debb9b88c232bbc6f571f21e20d43fe`. Both share #61 `f2a22de396de7204e7c05ff882b41805d82f1f08`. Each approved head differs from desktop-tested head only in CURRENT_CHECKPOINT.md. These reviews approve individual repairs, not integrated candidate or inherited #61/#63.
- #66 source 44b850a8cb510705e2b1582fb85903301720e95f, tested head 74ccd1b0ad4095ff8910971873ef766591bb619b, artifact 15326108083: three named Windows CI PASS, asset-free preflight PASS, 3/3 disposable starts rendered with no QString assertion/name warning, Escape 3/3 exit 0/root removed. #67 source 1d2e345387e9f03efa26860cbb076183a9c5bb4f, tested head 00beccd42ec0842c6781611d03b823293ea921e7, artifact 15329078238: three named Windows CI PASS, preflight PASS, 4/4 packaged rendered and exit 0/root removed (button twice, Escape and OS close once each), local Debug button also passed. Known OpenAL 18-buffer warning in all packaged runs, separate debt. See #66 CP-2026-11-29-11 and #67 CP-2026-11-29-04. #63 original assertion remains unconfirmed in cause; successful repaired startup does not prove permanent elimination.
- Source allowlist only src/gui/strings.cpp, prototype/rmlui/engine_services_bootstrap_test.cpp and qt_host.cpp plus checkpoint. Copied R1 files byte-for-byte from approved blobs (unchanged relative to #61 in #63 base). Verified R2 host delta is exactly one replacement in common base; applied same replacement to #63's Exit Test callback. Verified #63 closeEvent unchanged: stop UI timer, set failed, game-guarded pause, ReleaseWorldRenderer, ReleaseRml, QWindow::closeEvent. No new timer, no save-format/persistent schema changes, no selection/renderer/worker changes. Scope/source checked, not compiled or executed here.
- Next exact action: verify three Windows CI workflows against new candidate PR head (this documentation commit is after source); inspect any failures, no unrelated fixes. Independent review of integrated candidate and inherited #61/#63 still required; no self-approval.
- Supervised combined disposable runtime after green CI: verify artifact/head/binary hash and authorized copied content outside executable directory; asset-free preflight before content is supplied; fresh marked root per launch. Repeated valid colony startup (at least 3), real original world + HUD, initial paused state, resume until >100 actual ticks advance, pause stable across multiple timer periods, resume advances, Normal/Fast actual acknowledged states and progression (no speedup promise), camera/resize/hit tests, preview causes zero jobs (verify engine job count, not just label). Close via Exit Test while paused and running, Escape and OS close across separate runs; exit 0 and root removal each, no save writes; invalid nonempty shader in a separate copied fixture must leave engine paused and allow clean exit/restart. Stop on first failure; capture first assertion/AV stack and stage logs if available; preserve failed marked roots. Record warning separately. No local production data/primary checkout reset. Combined runtime acceptance, independent reviews and inherited gates must clear before C1A; active simulation stays on current thread.
- Master pointer intentionally remains #61, candidate is a separate draft. Follow #65/#62/#64 and exact branch checkpoint. No gameplay or release acceptance claimed.

## Historical #63 checkpoint (retained)
# Knomira — PLAY-02B candidate checkpoint

**CP-2026-11-29-02 · PARTIAL / dependent draft, not accepted.**

- Manual provider: ChatGPT GPT-6.2. Owner asked to recheck and continue development; task [#62](https://github.com/durpscream44-cmyk/Knomira/issues/62). No Codex or automatic dispatch.
- Candidate branch: `feature/play02b-probe-simulation-controls-20261129`. Source SHA `7cc0618c4af552acd49a5d60619b6d6cb9dd1f0c`. This checkpoint commit is documentation only.
- Base: draft [#61](https://github.com/durpscream44-cmyk/Knomira/pull/61) exact head `f2a22de396de7204e7c05ff882b41805d82f1f08`, gameplay source `b0d63e50a79e287e20a3ec6bf215b02303459763`; all three base workflows passed ([Noesis-free](https://github.com/durpscream44-cmyk/Knomira/actions/runs/46248755373), [Qt-hosted](https://github.com/durpscream44-cmyk/Knomira/actions/runs/46248755392), [prototype](https://github.com/durpscream44-cmyk/Knomira/actions/runs/46248755431)). Neither #61 nor #60 merged. #61 independent review and supervised resize/invalid-shader/shutdown regressions remain pending.
- Base local observations only: Codex observed original rendered world, camera navigation, tile inspection, non-submitting mining preview and clean exit. No local desktop execution in this session; new controls not runtime-proven.
- New source: five allowed files in `prototype/rmlui/` (qt_host.cpp, game_shell.rml, shell_engine_probe.h/.cpp, shell_engine_preflight_test.cpp). Queued UI heartbeat reply, explicit engine-backed Pause/Resume/Normal/Fast, tick/status text, same-thread/no-game guards, pause before renderer release, negative preflight assertions. Existing mining preview and test-root isolation unchanged. No calendar HUD, real jobs, threading migration, save/load, production code, workflow, or save schema edits.
- Source checks: exact replacement anchors and fetched base blobs; checked existing EventConnector, GameManager and GameSpeed/tick types, CMake test linkage. No compile/test executed in ChatGPT. Candidate CI not yet verified at publication; do not transfer #61 status. No real GPU acceptance or independent approval.
- Next: inspect exact candidate PR head Windows CI; fix only a proven in-scope failure. Obtain independent review of #61 and candidate, then supervised disposable Windows regression: valid render, resize/hit test, invalid nonempty shader failure, >100 actual ticks, pause freezes tick, resume advances, normal/fast confirmed, mining preview submits nothing, close running/paused, temp-root cleanup. Stop on failure. No merges, no production saves/assets publication, no unattended agents. Next design after acceptance: responsive startup/thread ownership before real commands.
- Master checkpoint pointer remains #61 intentionally; candidate is a dependent unaccepted draft. Follow #62/its linked PR for latest candidate; don't overwrite user local checkout.

## Base checkpoint (historical, unchanged)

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
