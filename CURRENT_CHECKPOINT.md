# Knomira — Current Development Checkpoint

**Checkpoint CP-2026-11-29-04** · **Status: PARTIAL, draft work only**

## Latest packaged desktop check and exit fix

- This checkpoint's latest source branch is `fix/play02a-world-probe-queued-exit-20261129` on draft [PR #67](https://github.com/durpscream44-cmyk/Knomira/pull/67), based on draft PR #61 head `f2a22de396de7204e7c05ff882b41805d82f1f08`. Source commit `1d2e345387e9f03efa26860cbb076183a9c5bb4f` changes only `prototype/rmlui/qt_host.cpp`: the test probe queues its Exit Test close until the RmlUi click callback returns. The fix is not in PR #61 or PR #63 until integrated. Independent review remains pending.
- All three PR #67 Windows workflows passed at head `00beccd42ec0842c6781611d03b823293ea921e7`: [Noesis-free shell](https://github.com/durpscream44-cmyk/Knomira/actions/runs/46307963360), [Qt-hosted RmlUi](https://github.com/durpscream44-cmyk/Knomira/actions/runs/46307963322), and [RmlUi prototype](https://github.com/durpscream44-cmyk/Knomira/actions/runs/46307963343). The Noesis-free artifact is `15329078238`, digest `sha256:5ee8a9b933e84947cc9c34443434266fccf1885a44fd661fb3df2cf6afb7363d`. Its asset-free preflight passed with copied test content kept outside the executable folder.
- The local Debug build rendered a disposable GPU colony; clicking **Exit Test** exited 0 and cleaned its root. The exact PR #67 packaged artifact rendered four separate disposable colonies: **Exit Test** twice, **Escape** once, and the native window close button once. All four exits returned code 0 and removed their marked temporary roots. No access violation was observed. Each run emitted the known OpenAL warning that 18 buffers were not deleted. This validates these probe shutdown paths in these runs, not full gameplay or long-session reliability.
- The exact PR #61 packaged artifact rendered a disposable colony. Clicking **Exit Test** then crashed with Windows exception `0xc0000005` and exit code 1. A second run of the same artifact rendered the colony and exited with code 0 on **Escape**; its disposable temporary root was removed. The synchronous `window_->close()` inside the click callback is the source-based cause hypothesis, not a confirmed stack trace.
- Draft [PR #63](https://github.com/durpscream44-cmyk/Knomira/pull/63) at source/head `1ab2bc3cb4bc5090a7a18ad936b44581f0152e0f` passed its three Windows CI jobs, but a single packaged colony-start attempt hit a Qt 6.8.3 `qstring.h:1096` assertion before rendering. Its asset-free preflight passed. The cause and repeatability remain unknown; pause/speed desktop acceptance is blocked.
- The exact packaged artifact from draft [PR #66](https://github.com/durpscream44-cmyk/Knomira/pull/66), head `74ccd1b0ad4095ff8910971873ef766591bb619b`, passed preflight and rendered three separate disposable colonies without a QString assertion or visible name-generation warning. Each exited via Escape with code 0 and removed its marked root. This supports its startup repair but does not prove the intermittent assertion's cause or eliminate it; PR #66 does not include PR #67's button fix.
- All packaged probes used copied, authorized test content and separate marked disposable temporary roots. No production saves were accessed or changed. The primary checkout remains untouched. PRs #61, #63, #66, and #67 remain draft and unmerged with independent review pending; #66 and #67 have review requests. The two repairs have not been combined or accepted together. Do not advance threading or claim playable acceptance from these runs. A later docs-only checkpoint commit does not change the tested source.

The earlier PR #61 source/CI and local interaction record below is historical context. The latest source and runtime observations are above; compare the named branch's source commit before using the older next-action list.

## Earlier PR #61 source and publication record

- Earlier playable-first source branch: `feature/play02a-world-probe-interaction-20261129` on draft [PR #61](https://github.com/durpscream44-cmyk/Knomira/pull/61), stacked on draft [PR #60](https://github.com/durpscream44-cmyk/Knomira/pull/60) at `d7952d0077d9c43a980e44a1fef377243afb0dd7`. No gameplay code has been merged to `master`.
- Earlier source commit: `b0d63e50a79e287e20a3ec6bf215b02303459763` (test-only world camera, tile inspection and safer close). Later checkpoint-only commits do not change that source.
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


