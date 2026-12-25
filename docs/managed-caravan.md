# Ten-gnome colony management notes

The world HUD offers Auto food and drink. It starts off and resets on reload. It checks free supplies every 120 simulation ticks or on the next HUD heartbeat. It queues one finite batch at an idle workshop, keeps existing orders and skips a recipe already queued elsewhere. Turning it off leaves jobs intact. It controls wheat flour, wheat bread and strawberry wine only. Buildings, planting, harvesting and defense remain player decisions. Gnomes choose workers under their existing priorities. It never resets needs, grants ingredients, adds workers or changes time per job.

## Current test strategy

Wait for ten beds before placing farms. Start with 32 plots and expand toward 144 when the existing ones are planted and more seeds are available. Set separate stockpiles for strawberry fruit, seed and wine, apple wine, wheat grain, flour and bread, pine logs and planks, and granite blocks. Pause harvesting above 530 berries and resume below 430. The test orders perimeter walls on day 16 with four planned openings. Terrain can introduce additional gaps. Do not assign the default squad indiscriminately. It attacked the caravan yak during testing.

With ten living gnomes the kitchen converts wheat into bread below 120 loaves. The distillery starts below 210 drinks and stops at 240. Normal brewing needs over 70 berries to start and pauses at 60. Below 40 drinks, protect the last ten berries. These are experimental quantities scaled by living population. The drink count includes apple and strawberry wine and wheat beer. The manager sees global inventory. Access to a specific pile is a separate question.

History shows the latest 256 major events in the session. Battles filters the latest 4096 messages to at most 256 combat, death and raid entries. Managers report changes of action and warn about scarce supplies or ripe crops. A warning is a prompt to inspect access. It cannot prove a missing job or identify a killer. Reload clears history. Managed runs also export events.csv and cumulative hauls.csv. Match pile IDs to stockpiles.csv. The terminal haul row includes jobs dispatched, completed, canceled, still active, items assigned, items confirmed in that pile upon completion, and elapsed ticks summed over completed jobs. Do not sum cumulative rows over time.

## Original experiment before the manager

### Opening

1. Check the starting crew and count available items. Build one kitchen and one distillery near spawn. Keep the sawmill parts for later. Designate a shared dorm and place ten beds.
2. Designate 144 nearby single-tile strawberry plots. Plant the 32 starting seeds and fill waiting plots from harvests. Wheat grain can be milled but cannot seed the wheat crop. Reserve grain for bread because strawberries can supply drinks.
3. Set ten separate material-specific stockpile filters. Separate starting apple wine from strawberry wine so a survivor using up the starting drinks cannot look like a productive winery.
4. Observe job completion before expanding. On map 120531 all ten beds and the first flour were delayed until around day eight. All 32 starting seeds were in the ground by day one. A future comparison should stage new plots as seeds arrive and measure time to first bread and occupied bed. Cause of the earlier delays is unconfirmed.

### Hourly decisions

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


For a five-day regression only, also set KNOMIRA_WALL_STRESS=1. This moves construction to day one and checks at least 100 blocked wall positions, ten beds, survival and bread. The report labels this separately from long-term acceptance.

## Design references and next experiments

RimWorld's [production orders](https://rimworldwiki.com/wiki/Bill) separate restart and stop quantities and let players choose output destinations. Its [hauling notes](https://rimworldwiki.com/wiki/Hauling) distinguish storage preference from work urgency. Preserve that distinction here. The [History screen](https://www.rimworldwiki.com/wiki/Menus#History) inspired dated, browsable reports.

Steam Workshop examples below are design references. Rating counts vary and do not measure approval percentage.

- [Allow Tool](https://steamcommunity.com/sharedfiles/filedetails/?id=761421485) and [Work Tab](https://steamcommunity.com/sharedfiles/filedetails/?id=725219116) suggest a player-marked urgent delivery and separate controls for harvest, workshop output and construction. Test that routine hauling still progresses.
- [Pick Up And Haul](https://steamcommunity.com/sharedfiles/filedetails/?id=1279012058) and [Common Sense](https://steamcommunity.com/sharedfiles/filedetails/?id=1561769193) suggest grouping nearby loads. Measure the existing container path in Stockpile::createJob first. Require free capacity, a reachable destination, exclusive item reservations and release on cancellation. Compare items per trip, ticks per stored item and stranded reservations across both maps.
- [Better Workbench Management](https://steamcommunity.com/sharedfiles/filedetails/?id=935982361) and [Colony Manager Redux](https://steamcommunity.com/sharedfiles/filedetails/?id=3310027356) suggest editable colony-wide targets shared across workshops. Count pending output before scaling beyond one workshop.
- [Better Pawn Control](https://steamcommunity.com/sharedfiles/filedetails/?id=1541460369) suggests an emergency work profile. Test safe recall through a controlled entrance before closing defenses. Preserve and restore player assignments.
