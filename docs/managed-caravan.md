# Ten-gnome colony management notes

These are player order experiments for a future optional colony manager. No manager runs in a normal game. The test checks stocks hourly and issues the same designations, workshop orders and farm switches that a player can use. Gnomes choose workers under their existing priorities. It never resets needs, grants ingredients, adds workers or changes time per job.

## Opening

1. Check the starting crew and count available items. Build one kitchen and one distillery near spawn. Keep the sawmill parts for later. Designate a shared dorm and place ten beds.
2. Designate 144 nearby single-tile strawberry plots. Plant the 32 starting seeds and fill waiting plots from harvests. Wheat grain can be milled but cannot seed the wheat crop. Reserve grain for bread because strawberries can supply drinks.
3. Set ten separate material-specific stockpile filters. Separate starting apple wine from strawberry wine so a survivor using up the starting drinks cannot look like a productive winery.
4. Observe job completion before expanding. On map 120531 all ten beds and the first flour were delayed until around day eight. All 32 starting seeds were in the ground by day one. A future comparison should stage new plots as seeds arrive and measure time to first bread and occupied bed. Cause of the earlier delays is unconfirmed.

## Hourly decisions

| Observation | Player action | Reason |
| --- | --- | --- |
| Grain available and fewer than 3 free flour | Repeat milling | Convert a finite stock into food |
| At least 8 flour, or grain depleted with some flour left | Stop milling | Give the kitchen time to bake |
| Flour available | Repeat bread | Use flour as it becomes available |
| Wine below 225 and at least 95 fruit, or below 40 and over 12 fruit | Repeat strawberry wine | Restore the winter reserve or cover imminent thirst |
| Wine at least 260, or fruit at most 56 with at least 40 wine, or fruit at most 5 | Stop brewing | Protect edible fruit |
| Fruit above 530 | Pause harvesting | Leave ripe fruit on the plants and limit hauling |
| Fruit below 430 | Resume harvesting | Replenish stores before the next consumption cycle |

Wine means free apple plus strawberry wine. These thresholds were chosen for this crew and crop. A future manager should estimate days of supply from actual consumption and remaining growing days. Starting with 32 plots alone cannot meet the planned reserve. Avoid extrapolating to other colony sizes. When storage fills, check capacity before treating a lack of haul jobs as a fault. Strawberry harvesting produces excess seeds even when food production is balanced. Track those separately.

## Reproduction and evidence

Build the Release food-year target with its engine dependencies and stage the current database beside the executable under content/db. Use the authorized test asset path and runtime libraries. Set KNOMIRA_RUN_FOOD_YEAR, KNOMIRA_DEFAULT_CARAVAN, KNOMIRA_PLAYABLE_WORLD and KNOMIRA_MANAGED_CARAVAN to 1. Set KNOMIRA_DEFAULT_NEWGAME_FILE to the absolute repository content/JSON/newgame.json path, KNOMIRA_FOOD_YEARS to 10 and KNOMIRA_MANAGED_SEED to 120531 or 120532. Leave other test modes unset. Each execution starts in a fresh marked temporary directory. Capture each run's output to its own file and append a line containing Exit and the numeric process exit code separated by one space.

Run python prototype/rmlui/tests/managed_reports.py with the log paths. Each sibling folder contains daily crew and farm observations, stockpiles.csv, decisions.csv, yearly.csv for complete years, and summary.json. Compare the next daily snapshot after each decision. A row records a sample, not every transfer. Free inventory can include items already stored. Never add free and stored counts. The pending flag is a snapshot of whether the pile has jobs, not a job count. Minima are daily samples. The last daily sample precedes the exact finish check. One day is 14,400 simulation ticks. The target includes setup and requires 6,912,000 ticks, ten elapsed years and all ten original IDs. The two seeds select different maps. Worker behavior can vary between runs.
