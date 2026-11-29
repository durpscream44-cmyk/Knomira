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
