# Resume checkpoint — stockpile and lifecycle

PR #108 merged as a7027bb. PR #109 on completion/stockpile-reload includes stockpile ownership after reload and lifecycle harvest observation changes. Verify its latest head and Windows checks before merging.

The original lifecycle test passed once on retry and failed once at the wheat timeout. An earlier run timed out waiting for a restored job. The harvest test previously required observing a transient ripe plant at a heartbeat. The revised test requires observing planting and a real grain inventory increase. Three consecutive Windows Debug runs passed. The focused stockpile and brewing reload test passed separately.

Remaining risk: the restored-job timeout has not been reproduced with enough diagnostics to establish its cause. Review recurrence and add job state logging if it returns. Stockpile test directly inserts grain, so normal hauling across reload still needs coverage. No production saves accessed.
