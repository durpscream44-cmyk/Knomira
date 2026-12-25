# Knomira — colony history and optional food orders

> [!IMPORTANT]
> **Claude handoff · Priority 1 · Keep PR #118 in draft**
>
> Test safe worker recall and controlled entrances during raids in the Noesis-free build. Both ten-year attempts lost all ten gnomes in year three during combat despite remaining food and drink. Sealing every exit stranded three workers who died of thirst.
>
> Repeat seeds 120531 and 120532 with ten original gnomes, separate resource stockpiles and no extra supplies. Use disposable saves only. Check History, deaths.csv and hauls.csv. Both five-day wall tests and disposable save/load passed. The latest hauling changes still need long runs.

Local diagnostic only: build/trace-120531-20261225012207.log reached day 345 with seven survivors and was still running at handoff. It uses an older sealed-wall test. Rebuild the Release food-year executable in a separate build directory or after it exits.

**CP-2026-12-25-05 · draft PR #118 · completion/ten-gnome-capacity**

Source f16349dcfe22a9b0aaa133ee1bc3298abeabc0ab. Local completion/packed-workshop-parts clean before this note. Prior 7853509 passed all three Windows jobs. At handoff on e0c18d3, both RmlUi checks passed and Game Shell was running. No merge. Only disposable colonies, default ten gnomes, separate resource piles, no added supplies or balance edits. See [strategy, reproduction and mod comparison](docs/managed-caravan.md).

History and Battles are session-only. Auto food and drink starts off, uses finite orders at idle kitchens and distilleries, and leaves placed orders alone when disabled. The test harness also places buildings, expands farms and manages harvests. These actions still belong to the player. No live desktop or hardware confirmation of the new controls.

- Initial trials 120531 and 120532 ended at 1,691,976 and 139,776 ticks. On 120532, 32 ripe plots and unused grain coincided with starvation. Stage beds first and expand only as seeds become available. Corrected a regrowth flag after harvest. The targeted regrowth check failed before and passed afterward.
- Reproduced the wall crash on day 16 and in an accelerated day-one construction case. The stack pointed to JobManager::processJobPhases. Creating haul jobs during traversal could rehash the underlying collection. Deferring insertion fixed the reproducer. The diagnostic closed all exits, trapping three workers who died of thirst. This diagnostic is separate from acceptance. A default squad also attacked the caravan yak in an earlier trial.
- Revised ten-year attempts in build/managed-120531-20261225012359.log and build/managed-120532-20261225012708.log both failed with exit 1. They used the first automatic order logic, before the separate drink restart threshold, extra route check and per-pile counters. Both retained all ten through year one. The last original died during year three at elapsed tick 1,679,696 or 1,588,256. Last free fruit and drink samples were 504 and 136, then 499 and 157 respectively. All twenty deaths had same-gnome combat entries on the same tick, nineteen reporting damage and one a dodge. Both final deaths immediately followed goblin hits. Use deaths.csv for correlation, events.csv for context.
- Latest five-day Release wall regression logs stress-120531-20261225012803 and stress-120532-20261225012816 both exited 0. Ten living each, ten beds each, bread production, 150 and 155 wall positions blocked, four access lanes per map. Stockpile dispatches 476 and 486. Completed and confirmed stored 475 and 483. Canceled 1 and 3. Zero unmatched or active at finish. Every trip assigned one item. No ten-year pass claimed.
- Debug engine, world, food and layout builds passed. Pointer hit tests passed. Disposable save reload initially crashed in Logger::reset after a failed parallel build left global.obj from Dec 21. Recompiling global.cpp against the current logger layout and relinking restored the save/load regression including fresh-process archive import and cleanup, exit 0. Rebuild all dependents after changing headers.

Next test controlled access and safe recall during raids without trapping workers or targeting friendly animals. Keep both seeds, ordinary priorities and supplies. Verify sustained survival on current source. For hauling, first measure existing container batching against single-item trips. Keep urgent dispatch separate from destination preference. Draft remains blocked.

---

# Knomira — player workshop orders

**CP-2026-12-25-04 · draft PR #118 · completion/ten-gnome-capacity**

Source 0e7f75cf244e007d1af7aaa349c778e5ec0fad4a including 301063d. Local completion/packed-workshop-parts clean before this note. Prior 5135c09 passed both RmlUi Windows jobs while Game Shell remained in progress. Check PR #118 for new runs after publication.

Inspect a completed kitchen, distillery or sawmill and scroll to Workshop Recipes. Browse with Previous and Next. The arrow indicates the ingredient selected for Swap material. Auto select clears fixed materials. Free / needed accounts for earlier allocations in the batch. Queue batch orders one recipe yield. Repeat batch queues the current materials until Stop repeat. Existing shortcuts remain. No save format or balance changes. No production saves accessed.

Windows Debug world, food-year and layout builds passed. A pointer test reproduced a scrollbar intercepting every recipe button. A narrow visible scrollbar restored hits. The layout test now exercises all eight controls with simulated pointer clicks and synthetic activation at 1280 by 800 and 1024 by 600. All 50 world buttons matched the focus list. In-game desktop interaction with a live workshop and physical controller remains unverified.

The ten-gnome recipes fixture now uses the same browser and order resolver as the menu. It checks wraparound, missing supplies, invalid material, wrong workshop, duplicate repeat, cancellation and double allocation of potatoes. First run passed, then 20261225T073715124640Z-recipes scored 30/33. Cheese and milk disappeared before two orders completed and hard cheese failed consumption. Possible meal carryover, exact cause unconfirmed. Only the isolated test now leaves 64 ticks between tastings with hunger and thirst above the fullness threshold.

Final command python prototype/rmlui/tests/caravan_runs.py recipes recipes kits with the authorized asset directory and runtime dependencies. Exit 0. Both supplied runs 20261225T073915622737Z-recipes and 20261225T074027175808Z-recipes verified 33 distinct recipes each against the database, 35 items produced and stored each, all downstream use checks passed and no ERR000. One sample combination per recipe. Separate normal start 20261225T074139139212Z-kits completed all three workshops by tick 769, ten claimable beds, eight strawberry plots, granite wall and four production checks by tick 2945 with all ten present. Logs and CSV under build/caravan-results.

Next verify live menu interaction and run managed long-term survival with separate resource piles, replenishable grain and no injected inputs. Keep draft pending survival.

---

# Knomira — managed opening and full starter workshop recipe tests

**CP-2026-12-25-03 · draft PR #118 · completion/ten-gnome-capacity**

Source 2529049bc9320dd1bce10ef75ae79ff72d7c4bc1 includes the prerequisite playable opening 638a0e8. Local completion/packed-workshop-parts clean before this note. Prior cdde064 passed RmlUi and Qt-hosted Windows jobs, Game Shell still running at check-in. See PR #118 for new CI after publication.

## Managed start

New playable caravans bring a pine bed per settler, 64 pine logs, 128 pine planks and 64 granite blocks in addition to the three workshop kits. Added shared dorm, bed and granite wall controls and registered the four missing distillery buttons for clicks and controller navigation. The player still assigns jobs. No production saves touched.

Debug world build, action routing, layout and disposable save/reload including fresh-process import passed locally on the opening change. The final database bootstrap passed. Run python prototype/rmlui/tests/caravan_runs.py kits with the environment below. Final run 20261225T072506086597Z-kits exited 0. The original ten assembled all workshops by tick 833, installed ten individually claimable dorm beds, planted eight strawberry tiles, built a granite wall and produced flour, bread, beer and a plank. No test supplies or need overrides in this scenario. Bed claims tested via room manager, not a full night of sleep.

## Recipe evidence

Run python prototype/rmlui/tests/caravan_runs.py recipes recipes after staging the current content/db/ingnomia.db.sql beside the executable under content/db. Only this isolated recipe scenario replaces overlapping supplies, provides ingredients per batch and sets needs for consumption tests. Uses workshop orders directly. The three types have 27 kitchen, five distillery and one sawmill recipes. One sample material combination per recipe. One filtered pile per output item type, shared by the Wine variants.

Initial run 24/33 exposed insufficient test pile capacity, five storage filter mismatches and missing downstream use checks. Corrected sandwich, three omelettes, honey wine and mushroom materials, matched smoking fuel to actual coal and explicitly set 21 missing skill gains to their existing fallback of one. Second run 32/33 timed out on DropCandy. Both final runs used two sugar spaces and waited for two stored units before ordering. The prior timing issue remains unproven.

Local build/caravan-results/20261225T072304297669Z-recipes and 20261225T072401160941Z-recipes contain recipes.csv, result.json and run.log. Both exited 0 with all 33 unique database recipes and 35 items produced and stored per run. Gnomes consumed the food and drinks with improved needs. Stored flour fed bread, vinegar fed pickled eggs and a plank built a wall. No ERR000 diagnostics. SQLite integrity passed. Test reports match database SHA256 e7d6247d9f1c94ff4717cffd72a2a1abc6cd363b03995d7a8a110eefcf9efc0b.

Keep draft. Desktop clicks and controller behavior remain unverified. Most recipes still need player-facing order controls. Next expose ingredient-aware recipe orders, then test managed long-term farming, milling and brewing with separate piles and no test inputs. Idle loss alone is not a gameplay failure.

---

# Knomira — packed workshop parts

**CP-2026-12-25-02 · draft PR #118 · completion/ten-gnome-capacity**

Source 1f8c835bb4011531444933087d31e7e4fdc82519. Local completion/packed-workshop-parts was clean at source commit. Previous head 16e100b passed RmlUi and Qt-hosted Windows checks with Game Shell still running at check-in. At handoff on e0c18d3, both RmlUi checks passed and Game Shell was running. See PR #118 for current checks.

New playable colonies carry enough pine furniture, barrels, an iron sawblade and an iron knife with pine handle for one kitchen, distillery and sawmill. Place them using the existing construction buttons. The default is ten gnomes. All supported populations get the same parts. No food, grain, drink, seed, skill or recipe adjustments. No production saves accessed.

Debug world shell, controls layout, disposable save/load including fresh-process import, and food-year target built successfully. Layout and roundtrip returned 0. No desktop interaction verified.

Run python prototype/rmlui/tests/caravan_runs.py kits kits with the local runtime and authorized test content as below. Two isolated playable starts on seed 120531 assembled all three through construction jobs at ticks 833 and 769. Both crews retained all ten original gnomes through the final plank at ticks 2593 and 2577. Each observed flour 0 to 2, bread 32 to 34, beer 0 to 1 and planks 0 to 1 using caravan grain and a felled tree. No test injection or priority edits. Both exited 0 with one existing ERR000 empty-expression diagnostic from CanWork::parseGain. FlourKitchen lacks a Crafts_SkillGain row in the SQL, a possible cause. Local evidence under build/caravan-results/20261225T071115925572Z-kits and 20261225T071139868713Z-kits.

Keep draft. Assembly is separate from survival. Next test the kit with ordinary farming, separate resource stockpiles, repeat production and no supplemental supplies. Track grain allocated to milling vs brewing and check that a player can replenish wheat. The historical survival results below predate the kit.

---

# Knomira — default caravan and repeatable survival reports

**CP-2026-12-25-01 · draft PR #118 · completion/ten-gnome-capacity**

Source 77821b85651710dcee33b856385d5f14430bacdf. Local completion/workshop-output-hauling source bb8f0d914c4e8a5dc660c4057c3bc8f8fcf07d4f had the same seven changed file hashes and a clean worktree. The previous checkpoint 61797fb passed three Windows workflows. See PR #118 for the latest CI.

The playable menu previously selected three and the bridge rejected more than five despite the bundled setting of ten. Both now default to ten, with options from one to ten. The crop selector now includes Strawberry for the starting seeds. Debug world shell and test builds passed. The disposable launch and save/load regression exited 0 including fresh-process import and rejection of 0 and 11. Desktop menu interaction remains unverified.

## Survival failed in the first year

The interrupted bundled-world forage and farms scenario was restarted with seed 120531. A loss was detected at tick 17281 with 29 free apple wine remaining. Log build/default-restart-20261224235207.log.

The following three separate runs used the playable 64×64 map settings, seed 120531 and one tick per minute. Each started with ten gnomes, 32 bread, 32 strawberries, 128 apple wine, 32 grain and 32 strawberry seeds. No items, workshops or priorities were added. Each ten-year target stopped on the first detected loss with exit 1.

| Commands | First loss sample | Living | Wine | Last hunger | Seconds |
| --- | ---: | ---: | ---: | ---: | ---: |
| None | 11073 | 9 | 68 | −99 | 52.43 |
| 32 strawberry tiles | 14081 | 9 | 48 | −100 | 66.02 |
| Forage once and 32 strawberry tiles | 17537 | 8 | 28 | −100 for both | 77.21 |

At each loss sample there was no free wheat bread or strawberry fruit and 32 free grain remained. This strongly suggests starvation. Needs are previous samples, up to 64 ticks earlier. No direct death event was captured. Counts exclude carried and claimed items and other foods. The commands use engine selection, not desktop input. Other randomness varies. The two earlier ten-year passes were prepared colonies.

## Reproduce or compare

From the repository root use Python 3.9+ and the built isolated food-year test with runtime libraries on PATH and KNOMIRA_TEST_CONTENT_DIR pointing to authorized assets.

    python prototype/rmlui/tests/caravan_runs.py idle farms forage-farms
    python prototype/rmlui/tests/caravan_runs.py --summary

Use --bundled-world to compare the bundled map. Each folder in build/caravan-results contains result.json and run.log, plus daily.csv on normal process return. The comparison.csv summary can be regenerated offline. Incomplete runs remain marked incomplete. Runner exit 0 means all passed, 1 indicates a loss and 2 indicates a setup or execution error. Logs and generated reports stay local. No production saves used.

Next check the early kitchen supply chain. The kitchen requires a chair, table and knife, absent from the starting items. Check the availability of those crafts through the playable menu and test milling the 32 grain before the first food gap. Keep PR #118 draft.

---

# Knomira — ten-year resource-separated repeatability

**CP-2026-12-24-06 · draft PR #118**

- Changed the bundled new-game caravan and fallback setting to 10 gnomes. Existing saved settings and games remain unchanged. The bootstrap test checks the bundled default.
- Added an opt-in ten-year test with exclusive bread, beer, grain and flour stockpiles. Annual reports show each pile's committed contents and whether it has pending jobs. The strict check uses global inventory, including items outside stockpiles.
- Two isolated ten-year runs with 10 gnomes, 160 wheat plots, 10 kitchens and 10 distilleries exited 0. All 10 survived both runs. Post-startup bread/beer changes were +214/+574 and +313/+582 over nine years.
- Final stored counts for run 1 were bread 1,237, beer 563, grain 249 and flour 1. Run 2 had bread 1,246, beer 560, grain 250 and flour 1. Bread and beer storage reached or approached capacity. Pending flags are snapshots, and do not identify canceled jobs by resource.
- The test supplies scaled starting bread and grain, removes starting drinks, constructs workshops and assigns work priorities. It does not establish survival with the untouched default caravan supplies. Engine randomness is not fully controlled by the test seed.
- Windows Debug targets built and the new-game bootstrap test exited 0 using the updated bundled settings. Logs are build/ten-year-resource-repeat-1.log, build/ten-year-resource-repeat-2.log and build/ten-default-bootstrap.log. No production saves were used.
- Keep the PR draft. Next test an unmodified ten-gnome caravan through normal player setup and investigate storage saturation. Windows CI for this checkpoint is pending.

---
# Knomira — drink reserves and completed hauling

**CP-2026-12-24-05 · draft PR #118**

- Branch completion/ten-gnome-capacity. Source head c6182063f426a0e7e1c4c220a4616587018330aa. Added runtime stockpile dispatch/end signals and opt-in test observations for completed and canceled jobs, item origins, and dispatch-to-end time. No save format, gameplay balance or production saves changed.
- Windows Debug engine and three test targets built. Food production and colony lifecycle exited 0. The engine emitted an existing missing-return warning in StockpileManager::getJob(unsigned int).
- The isolated five-year, ten-gnome run used a 50-by-50 storage selection, 160 wheat plots, 10 kitchens and 10 distilleries. No drinks were supplied. All 10 survived. Strict sustainability exited 0, with post-startup bread +1,152 and beer +59. This is one run, and the previous large-storage run had beer −44.
- In years 3–6, beer production was 358, 358, 366 and 359. Inferred removals were 343, 350, 340 and 351. Removals are production minus inventory change, not a direct count of drinking. Sampled thirst stayed at least 20. The database gives beer 50 thirst and a gnome thirst decay of 0.025 per minute, about 346 beers per 48-day year for 10 gnomes before other effects.
- Years 2–6 recorded 5,429 completed and 1,056 canceled stockpile jobs. Completed jobs totaled 716,098 dispatch-to-end ticks, about 132 per job. This includes waiting, movement and work. The test observed 942 beer items stored from workshop positions in years 3–6. These are delivery events, not necessarily distinct items.
- Log: build/drink-haul-five.log. Prior sampling of JobManager::allJobs did not include stockpile-owned jobs, so its absence of haul samples was not evidence of no hauling.
- Keep the PR draft. Next repeat the strict test to assess variability and measure travel separately if needed. Windows CI for the checkpoint head is pending.

---
# Knomira — storage capacity and bread verification

**CP-2026-12-24-04 · draft PR #118 follow-up**

- A work-profile run showed the original 20-by-20 test stockpile had 384 of 385 fields occupied at the first annual sample. Three stockpiles reached 1,054 of 1,054 fields by the second annual sample. The fixture had insufficient storage for this experiment.
- Added opt-in KNOMIRA_FOOD_STORAGE_SIZE (20–50) to size the disposable test stockpile. The default remains 20. The 50-by-50 selection yielded 2,245 valid fields.
- In the five-year 10-gnome run with the larger area, all 10 survived. Post-startup bread reserves rose 438 over four years. Years 3–6 baked 844, 808, 800 and 764 bread. Beer reserves fell 44, so the combined strict sustainability check exited 1. Minimum sampled thirst was 21–22.
- The original-size run had bread down 95 and beer up 28. The three-stockpile run had bread down 19 and beer up 206. Both exited 1. These are separate randomized runs and do not isolate the effect of the hauling code. The large-area run demonstrates bread growth under the tested conditions only.
- The profile counts stockpile jobs at annual snapshots, not completed hauls. Workshop outputs still reached their limit in some samples. Direct measurement of completed hauls and travel time remains open. No gameplay balance or production saves changed.
- Windows Debug builds and the food production and colony lifecycle regressions passed. The three Windows workflows passed on source head fc1fad556228eaed8b065c3e5ce04438002ab399 before this test-fixture update.
- Logs: build/ten-workshop-hauling-storage-three-five.log and build/ten-workshop-hauling-storage-large-five.log. A six-stockpile placement attempt failed during setup and was not a simulation result. Keep PR #118 draft pending the remaining drink-reserve issue.

---
# Knomira — workshop output hauling

**CP-2026-12-24-03 · draft PR #118 follow-up**

- Stockpile hauling now gives congested workshop outputs a turn alongside ordinary items, refreshes stale candidate queues while retaining pending items, and considers nearby connected empty storage fields. Multi-item hauling can collect matching items across intervening candidates. These changes affect hauling behavior only. No recipes, quantities, work times, nutrition or production saves changed.
- Added opt-in diagnostics for the types of items at workshop outputs. Windows Debug builds succeeded. Food production and colony lifecycle regressions exited 0.
- The isolated five-year test used 10 gnomes, 160 wheat plots, 10 kitchens and 10 distilleries, three cooking priorities, two brewing priorities and one hauling priority. No drinks were supplied. All 10 survived. Post-startup bread reserves fell 95 and beer rose 28 over four years. Strict sustainability exited 1.
- Years 3–6 baked 678, 682, 646 and 664 bread. Kitchen outputs still contained roughly 200 bread at annual samples. The change has not established sustained bread reserves. Random simulation runs limit comparisons.
- Logs: build/ten-workshop-hauling-nearest-five.log, build/hauling-food-production.log and build/hauling-colony-lifecycle.log. Existing empty-expression and missing audio warnings appeared in the test logs.
- Next inspect why hauling does not clear workshop outputs and measure completed haul jobs and travel time. Keep this draft until the sustainability check passes. All tests used isolated roots.

---
# Knomira — kitchen throughput and drink access

**CP-2026-12-24-02 · diagnostic follow-up to draft PR #118**

- Added opt-in `KNOMIRA_FOOD_DIAGNOSTICS=1` to the disposable test. It samples output blocking, queued work, reachable drinks, thirst and need replenishments. Replenishment counts are inferred from changes between samples. Stockpiled counts include only free items. No gameplay balance or production saves changed.
- The default setup delayed all orders until every workshop was built. A run ended with 8 of 10 alive at tick 13441, minimum sampled thirst −99 and 40 critical samples without a reachable drink. Both missing gnomes had last sampled thirst −99 and no observed drink. This strongly suggests thirst, but no death event was captured.
- Added opt-in `KNOMIRA_FOOD_EARLY_ORDERS=1` to queue each workshop's orders as it opens. With default priorities, all 10 survived three years. After startup bread changed +1 and beer −7, failing the strict reserve check. The fixture's setup timing contributed to the earlier failure.
- The late-order run with three cooking and two brewing priorities had all 10 alive, minimum sampled thirst 24–25. In years 2 and 3, kitchens were at the output limit in 154/170 and 149/170 samples. Bread fell 42 and beer rose 22 after startup. Samples are not elapsed work time.
- Moving hauling first for all 10 caused a thirst loss in year 1. With three cooking priorities, two brewing priorities and one hauling priority, all 10 survived three years. Bread fell 55 and beer rose 15 after startup. Free stockpiled beer was 83 and 89 at the first two annual boundaries. The strict reserve check still failed.
- Windows Debug build succeeded. All runs used isolated roots, no supplied drinks, 160 wheat plots, 10 kitchens and 10 distilleries. Logs are `build/ten-default-diagnostics.log`, `build/ten-prioritized-diagnostics.log`, `build/ten-early-default.log`, `build/ten-early-haul-first.log` and `build/ten-early-one-hauler.log`. Runs exited 1 for survival or reserve failures. Randomness and setup differences limit comparisons.
- Next investigate how to keep workshop output moving without starving production. Measure hauling and workshop work over time and verify a targeted change against repeated runs. No sustainable configuration is established yet.

---

# Knomira — ten gnome food and drink capacity

**CP-2026-12-24-01 · local diagnostic**

- Branch `completion/ten-gnome-capacity`, based on the source of merged PR #117 (merge commit `46038b1c3429ab4f36055f33b97ffc001acba982`). Changes are limited to the disposable food test and this checkpoint. No production saves were accessed.
- The test now supports 10 settlers, optional cooking priorities and progress output. The fixture supplies construction materials, initial bread and grain, 160 wheat plots, 10 kitchens and 10 distilleries. It supplies no drinks. These are capacity experiments, not default embark conditions.
- Two default-priority runs failed in year 1 at ticks 13121 and 13505 with 9 and 8 survivors respectively. Both had over 360 bread, grain available and no stored beer. Seven and eleven beer had been brewed. The exact causes of death were not captured.
- With two cooking and two brewing priorities, all 10 survived five years. Bread fell 73 and beer rose 49 between the first and final annual samples. The strict reserve check failed.
- With three cooking and two brewing priorities, all 10 survived five years. Bread fell 2 and beer rose 1 after startup. The strict reserve check failed. With four cooking and two brewing priorities, all 10 survived, bread fell 36 and beer rose 19. The strict check also failed.
- Windows Debug builds succeeded. Each run used an isolated temporary data root. Priorities are preferences and do not guarantee exclusive jobs. Results vary between runs, and the test has not established a reliable sustainable configuration. Grain accumulated by roughly 700 per year in the later runs.
- Local logs are in `build/ten-gnome-food-test.log`, `build/ten-gnome-food-diagnostic.log`, `build/ten-gnome-three-cooks.log`, `build/ten-gnome-four-cooks.log` and `build/ten-gnome-roles-progress.log`. They contain repeated preexisting empty-expression warnings. Runs exited 1 for the reported failure.
- Next measure actual kitchen job time, output blocking and bread consumption across annual boundaries. Check whether brewing startup or access causes early thirst losses. Avoid changing balance based on priority counts alone.

---

# Knomira — sustained food cycle and storage presets

**CP-2026-12-23-07 · T117 · source 0222910f025fe74afc09c9975ba45edc8c2d4742**

- Branch completion/food-throughput-fix, PR #117, based on integration commit 78d38099fa6da71a07a6661f6301095d0c9506d2 (PR #116). Initial source commit 5a8754cc88acc08c006989f2761571428dd017b1. The latest source adds a simulation pause around the stockpile dialog. PR #117 is published.
- In the disposable four-settler test an all-category stockpile held 388 items in 389 valid fields by year two. Kitchen output reached its 20-item threshold in 160 of 268 samples. Cooking skill affects crafted quality; source inspection found no cooking-level speed or quantity bonus.
- New Noesis-free stockpiles offer General storage, Food and drinks, or Farm goods presets. General storage accepts all categories. The food test uses Food and drinks to keep harvested crops out of meal storage. The dialog pauses and restores the previous simulation state.
- One grain now produces two flour, and one flour produces two bread. Bread nutrition remains 25. The disposable test supports one, three, or five years and optional work priorities.
- Windows Debug five-year run with four settlers, default priorities, no supplied drinks, and sustainability enforcement passed with exit 0. All four survived. From year 2 to year 6, bread increased by 12 and beer by 71. Annual bread changes for years 3–6 were +34, -2, -13, and -7. The isolated temporary root was removed.
- The three-year default-priority run survived but ended 5 bread below the year-2 reserve, failing the strict reserve check. The five-year result above passed. A separate role-priority five-year run also passed.
- Local Debug builds passed for the food test and world probe, including the dialog pause change. The preset dialog has not been visually exercised. No production saves were accessed. All three Windows workflows passed on PR head 846ba05426a2e46b61eaeb17e2042de87ea23b83: RmlUi run 51515761076 (passed on retry after external FreeType HTTP 429), Qt-hosted run 51515761275, Noesis-free run 51515761041.
- Next: verify the checkpoint-only PR head and merge PR #117 when its required checks pass.
---
# Knomira — food workload sampling

**CP-2026-12-23-06 · T116**

- Based on merged PR #115 at e217cfd2f4136a82a6cac7956d24def05bdeec4f. Its three Windows workflows passed.
- Added opt-in `KNOMIRA_FOOD_PROFILE_WORK=1` sampling to the disposable food test. A Windows Debug four-settler three-year run passed with exit 0. No drinks were supplied.
- In years 3 and 4, workshop assignments had 53 and 61 samples, and unassigned settlers had 144 and 128. Bread stocks changed by -32 and -34. Sample counts include job travel and preparation. Unassigned periods can include needs and rest.
- The food deficit remains unresolved. Next distinguish needs, rest and job acquisition during unassigned periods before changing balance. No production saves accessed.

---

# Knomira — four-settler food capacity

**CP-2026-12-23-05 · T115**

- Based on merged PR #114 at da2594f590f9ba75c097cfb1e7d07a66471d05f1. PR #114 passed all three Windows workflows.
- Expanded the disposable food test to support one or four settlers and scale kitchens, distilleries, wheat plots, initial bread and grain. No drinks are supplied. The Windows Debug four-settler, three-year run passed with exit 0 and all four settlers survived.
- Later annual bread stock changes were -26 and -41 while grain stock increased +153 and +161. Bread production declined from 244 to 231 per year. This is a reproduced food-sustainability failure at four settlers. The single-settler setup's recent three-year run had stable bread stock in years 3 and 4.
- No game balance or production code changed. This is evidence that the small-colony result does not scale. The bottleneck is not yet localized. No production saves were accessed. Verify local target build, then publish and run Windows CI.

---

# Knomira — annual food reserve diagnostics

**CP-2026-12-23-04 · T114**

- Based on merged PR #113 at 736b5b5b55376c4058a07679898e5ff6f1f90e15. PR #113 passed all three Windows workflows.
- The three-year disposable food test now prints annual production and stock changes to stdout. A Windows Debug run passed with exit 0. The prior CTest run passed in 865.74 seconds, but its output was truncated. A subsequent direct run captured the metrics.
- Annual bread changes were -13, 0, 0. Grain changes were +21, +35, +35. Beer changes were +20, 0, 0. One settler used sixteen wheat plots, a kitchen and a distillery. Construction materials and initial seeds were supplied, with starting drinks removed.
- No gameplay balance was changed. Startup bread loss stabilized at the sampled boundaries. Larger colonies and indefinite survival remain unverified. Empty-expression and missing-audio warnings remain in the fixture. No production saves were accessed.
- Next verify Windows CI and integrate the diagnostic. Investigate processing throughput and larger colony workloads next.

---

# Knomira — verified world-probe installation

**CP-2026-12-23-03 · T113**

- Source 54f9390ba63e25cde638acc34dded811f468307e on `completion/world-package`, based on integration df0dc75481b5fa9413372fc3b3d05776de2aba61.
- `Install-Prototype.ps1 -WorldProbe -RunId <id>` installs the world executable into its own test folder. It requires a successful Noesis-free Windows run matching the exact checkout SHA. Existing builds are backed up.
- PowerShell syntax and the missing-run-ID guard passed locally. Download and launch through the new option have not been tested. Authorized tilesheets remain external and saves remain disposable unless exported.
- No production saves accessed. This is a test installer, not a finished release. Publish and verify Windows CI.

---

# Knomira — session folder browser

**CP-2026-12-23-02 · T112**

- Source c2964c97b83cb6d43a41a273074037c762199c7c on `completion/session-library`, based on merged PR #111 at 29f326587bb2fc317b1d3976c25297c8d41d4232.
- The world menu can browse an explicitly chosen folder of exported session archives, select one, and import it into the disposable runtime. Scans are nonrecursive and read-only.
- Windows Debug world target built and the asset-free archive regression passed. The new dialog flow has not been tested interactively. The build remains a disposable probe; persistent native player saves and release packaging remain open.
- No production saves were accessed. Publish and verify Windows CI before integration.

---

# Knomira — session import safety

**CP-2026-12-23-01 · T111**

- Source f0df1c8ab7360856950a262b3bac82e9677083e9 on `completion/session-import-safety`, based on integration 02339d6739dc500e0911a1fa90a910d925fcf8a1.
- PR #111. Follow-up workflow source 18f7fc464412abc8d676300f6bda3d866fdeb373 adds the asset-free test to Windows CI. The first run on the earlier head passed the two RmlUi workflows; the Noesis-free workflow was still running when checked. Verify the new head separately.
- All three Windows workflows passed at acc51444df541d3059b3e0f323254c2cf41f8b44. PR #111 merged at 29f326587bb2fc317b1d3976c25297c8d41d4232.
- Session imports now copy into a temporary sibling directory and publish the complete slot by rename. Existing destinations are rejected. Failed copies are cleaned up by the temporary directory owner. Save format is unchanged.
- Windows Debug world probe and save-roundtrip targets built. The new asset-free archive regression passed. The engine roundtrip was skipped because authorized tilesheets were unavailable. No desktop run or production saves were accessed.
- Local test execution required the Qt Debug runtime first on PATH and the existing probe runtime directory second. Earlier attempts without the matching runtime failed to launch.
- Remaining work includes asset-backed roundtrip and desktop acceptance, release packaging and persistent player-save integration. The world executable remains a disposable probe. Check PR/CI after publication.

---

# Knomira — audio cleanup under review

- PR #106 source 263852cbad68206b7a45ae03dc45ee6841519597 delays OpenAL buffer allocation until WAV validation and releases handles if upload fails. Windows Debug build and isolated brewing regression passed with exit 0. The previous 18-buffer shutdown warning was absent. Missing audio messages remain expected in this fixture. Valid audio playback and upload-failure injection remain unverified.
- Windows Noesis-free CI run 51242109621 was pending at this checkpoint. Do not infer approval or merge from the local test. Next check this run and complete integration if it passes.
- Separate published branch completion/food-drink-sustainability at 2f0b3ff contains the three-year test without supplied drinks and RESUME_FOOD_DRINK_TEST.md. The colony survived and consumed brewed drinks, but annual bread declined slightly, so indefinite sustainability remains open. This branch has not been integrated.
- No production saves accessed. These notes preserve unfinished work across context changes.

---

# Knomira — seasonal test and optimization notes

**CP-2026-12-22-29 · Measured food-year regression**

- Tested integration source c92e61f6d1630e977fd45f677773d3f0d81bf4cf, included in integration 462b106de4ea8ce8ab57b7ecec7f587e125c1db2. Windows Debug food-year target built and passed with exit 0.
- One accelerated year completed in 260.4 seconds including generation and shutdown. Peak sampled working set was about 698 MiB. Production reached 72 flour and 71 bread, with bread inventory 32 to 36 and consumption verified.
- Starting seeds, construction inputs and drinks were supplied. Natural drink replenishment and desktop multi-season acceptance remain open. Missing audio and 18 undeleted OpenAL buffers were logged. No production saves accessed.
- OPTIMIZATION_NOTES.md records measured limits and profiling candidates. The prior claim that PR #105 repaired guaranteed yields was incorrect and is corrected below. It simplified existing behavior and added coverage.

---

# Knomira — crop harvest yields

**CP-2026-12-22-28 · Guaranteed harvest outputs**

- PR #105 source c92e61f6d1630e977fd45f677773d3f0d81bf4cf merged as 462b106de4ea8ce8ab57b7ecec7f587e125c1db2 into feature/play02b-probe-simulation-controls-20261129.
- Correction after source review. The original harvest code already created guaranteed outputs in its zero-chance branch. PR #105 simplified that logic and added regression coverage. It did not repair lost yields. No save format changes.
- Windows Debug harvest regression passed with 32 grain, 32 straw and 46 seeds from 32 wheat harvest calls. The existing farm-to-bread test also passed after the fix. Both used isolated roots and local test tilesheets, with missing audio and OpenAL buffer warnings.
- All three Noesis-free Windows checks passed at the source head. The separate legacy build failed. No production saves accessed.
- The direct harvest test exercises the real yield function. A multi-season colony test with replenished seeds and brewed drinks still remains. Desktop acceptance of the crop loop also remains open.

---

# Knomira — full game completion

**CP-2026-12-22-27 · Noesis-free brewing**

- PR #104 source 08992bec52978da77ba0bf0ea553d3f041bc7947 merged as 13fe8b19d18647178abef1ef265fbb5a853fa710 into feature/play02b-probe-simulation-controls-20261129.
- Adds distillery placement, single and repeat beer orders, and cancellation to the Noesis-free world interface using the existing workshop simulation.
- All three Noesis-free Windows checks passed at the source head. The separate legacy build failed. The Windows Debug world target and brewing test compiled locally.
- The isolated brewing regression passed twice with supplied construction inputs and grain. It verified construction, beer output and repeat cancellation. The fixture logged missing audio and an OpenAL buffer warning. Desktop interaction with the new controls remains unverified. No production saves accessed.
- The goal is the complete Noesis-free game. Next verify the natural supply loop, including seed replenishment and drinking from brewed output, then continue the remaining completion gates in AGENTS.md. Existing year tests supply seeds and drinks.

---

# Knomira — workshop placement routing

**CP-2026-12-22-26 · Kitchen and sawmill placement**

- Reconciled with integration 17ea4f5, including PRs #101 and #102. Windows Debug world probe, routing test and the reconciled food production test passed.
- Integration advanced to 5a63f0fd4e75771d7c739f7d9f7b2191c62bedcd. PR #99 merged as 89e1f9d4a2bd9853e1617ddd21e5edc3b4738500 with an accelerated calendar survival test using supplied food and drink. PR #100 added kitchen controls and a farm-to-bread regression.
- Source f6eb70528cbf21294062f7503ead30a7cd2152de routes BuildWorkshop through the world mouse-release handler. Previously the HUD entered placement mode without forwarding clicks. A disposable Windows desktop run showed a kitchen designation with one job added after the fix. The test window closed with Escape.
- Windows Debug world probe and routing test passed. The #100 food production regression passed three local runs. The fixture logged an empty-expression error and missing audio; the production test exited 0. No production saves accessed.
- Desktop completion of kitchen construction and actual flour/bread order clicks remain unverified. Automated tests supply seed and construction materials and accelerate the clock. Extended natural survival remains open.

---

# Knomira — year of recurring food production

**CP-2026-12-22-24 · Seasonal food loop and active-job reloads**

- Integration merge bcac71c0757e8dfcd558fa406b2ea299e7acffa4 includes PRs #99–#102. All three Noesis-free Windows workflows passed for each PR head. The asset-dependent regressions were run locally on Linux Release, and Windows CI compiled their targets.
- #99 verifies a full database-length year of needs and consumption with supplied provisions and an autumn reload. #100 adds kitchen placement and milling/baking orders to the world probe, with a real farm-to-bread regression. #101 checks consecutive save/reloads while milling and baking are assigned, then verifies production resumes.
- #102 adds repeat kitchen orders and cancellation. Three consecutive accelerated year runs passed with eight wheat plots, recurring milling and baking, and one surviving settler. Seeds and beer were supplied. Baking is queued first to prioritize use of flour. The test runs at one tick per in-game minute.
- This is a disposable simulation test, not a complete self-sufficient colony or a desktop acceptance run. Live UI activation, normal-speed long sessions, broader active-job save/load coverage, population growth, trade and the release playthrough remain open. The separate legacy Noesis build still has its license assertion. No production saves were accessed.

---

# Knomira — settler needs regression

**CP-2026-12-22-24 · Hunger and thirst**

- Source b846189142edf09e380fd3826202df6dbac6b2d4 verifies real settler need updates with supplied minute changes, including no decay without a minute change and disabled-decay settings.
- Three isolated Windows Debug colony runs passed. The fixture lacks audio assets and logs the intentional corrupt-save rejection. No production saves accessed.
- PR #97 merged as 47901c71ea08bb31f0e254ffe422c173fd0d36f0. Actual food/drink acquisition and long-session survival remain unverified.

---

# Knomira — seasonal wheat regression

**CP-2026-12-22-23 · Plant growth and winter reset**

- Source 75af45af39556acd06b726110d33922f9a221d09 tests the real wheat plant tick at database growth rates with supplied daylight and season inputs. It verifies no growth in darkness, growth in daylight, winter reset and freeze, and spring harvest readiness.
- Windows Debug colony lifecycle built and passed three disposable runs with exit 0. Test logs include missing audio assets in the test fixture and the deliberately invalid save-load case. No production saves accessed.
- This plant-level test supplies clock inputs. Full multi-season colony survival and extended interactive save/load remain open. The base integration checkpoint is ffab3400300a0ae2fdd306b1f65db906d8e7f816.

---

# Knomira — integrated playability checkpoint

**CP-2026-12-22-22 · Noesis-free colony loop**

- Integration head 5ee78006654c20321e489828fa1a954a62f3d9a3 includes PRs #92–#95. Physical sawmill construction and plank production passed three isolated Windows runs. The wheat till, plant and harvest regression also passed three runs with supplied seed and accelerated growth. PR #94 merged as d110d45ec556ad7d6263d546e3c95b38eb6add67.
- PR #95 adds opt-in session snapshots and merged as 5ee78006654c20321e489828fa1a954a62f3d9a3. Windows archive roundtrip passed. A supervised disposable desktop run selected the folder and created two distinct archives five minutes apart while running. Escape closed the test process. Archives remain in the disposable test folder and are retained until manually removed.
- No production saves were accessed. The Noesis-free, Qt host and RmlUi Windows checks passed on the reviewed heads. The separate legacy Noesis build remains outside the target.
- The world probe is still experimental. Natural seasonal growth, multi-season survival, extended interactive save/load acceptance and a complete release playthrough remain open.

---

# Knomira — automatic session snapshots

**CP-2026-12-22-21 · Opt-in snapshots**

- Source 4fa9bacbe72037ea93801ed51b9bec2ab1a5cf30 adds an opt-in five-minute archive schedule to the Noesis-free world probe. The player chooses a destination each session. Each snapshot creates a new archive, and failures stop the schedule. Archives are retained until the player removes them.
- Windows Debug and isolated save/archive roundtrip passed, including schedule boundaries, unique repeated exports and fresh-process import. The desktop timer and folder dialog remain unverified.
- No production saves accessed. PR #94 contains the wheat-cycle regression and awaits ordered integration after #93.

---

# Knomira — wheat cycle acceptance

**CP-2026-12-22-20 · Planting to grain**

- Regression ac07b38bdb85349f282cca465efdafed97c509b3 uses real simulation ticks to till, plant and harvest wheat and verifies grain inventory increases. The test supplies seed and accelerates plant growth at each heartbeat.
- Three consecutive Windows Debug lifecycle runs passed with exit 0. Natural seasonal growth and multi-season survival remain unverified. No production saves accessed.
- PR #93 contains the stabilized physical sawmill regression and awaits Noesis-free Windows checks. PR #92 merged as 4a741df6dd38eaed0b292c419294088601b5b55c.

---

# Knomira — physical sawmill acceptance

**CP-2026-12-22-19 · Construction to production**

- Regression 0fad0bfcff1578713775cfa3069d50d1e8c41460 supplies construction inputs in the isolated colony, waits for the real sawmill build job, then completes a plank order through simulation ticks.
- Initial construction test timed out on a repeat while other jobs were pending. Regression 7bde1426e70669b57c8b93d71d2865974b1c4a57 isolates the worker from unrelated orders and selects a nearby site. Three consecutive Windows lifecycle runs passed with exit 0. Test inputs are created explicitly. Desktop construction and a long-session run remain unverified.
- Parent PR #92 contains the sawmill HUD. Its Windows checks are pending. No production saves accessed.

---

# Knomira — sawmill and plank orders

**CP-2026-12-22-18 · Woodworking**

- Source d5f0b0d5231aeb499a9512364e008367ea17d9af exposes sawmill construction and a one-plank order for the inspected sawmill. Orders use an available raw-wood material. Regression 54b032ed8d20dab8f0bf768c22c19d29cedf706c verifies finished output.
- Windows Debug and isolated lifecycle passed. The test queues a construction job, then separately creates a test workshop. Real simulation ticks complete its plank order and increase plank inventory. Completed physical construction remains unverified.
- No production saves accessed. Noesis-free Windows checks pending. PR #91 merged the preceding checkpoint into integration head c8aaf150d49ea7134d29c25ca593181b679d300d.

---

# Knomira — integrated colony controls

**CP-2026-12-22-17 · Integration verified**

- Integration head 82837f077904e0277878ddcab792b07cb757ed0f includes merged PRs #86–#90. #86 merge 12b87061f41d14644cd6fe1624adde1996b4f53a, #87 merged, #88 merge 6ed21b2161cc73d280bafdf32c1088ede4d7ae14, #89 merge 07645ce5c869b4fd7873938b91967e45f4b47ce3, #90 merge 82837f077904e0277878ddcab792b07cb757ed0f.
- Noesis-free Windows, Qt host and standalone RmlUi checks passed on the reviewed heads. The separate legacy build still fails its Noesis license assertion. PR #90 Noesis-free run 50971147098.
- Windows Debug and isolated lifecycle passed for pasture selection and harvest control. Desktop test selected a wheat farm and toggled Harvest on → off → on. Escape closed the probe; its exit code was not captured. Desktop pasture assignment remains unverified.
- No production saves were accessed. The world probe remains a disposable test interface. Full release acceptance remains open, including workshop production, long-session survival, persistent automatic saves and multi-season save/load verification.

---

# Knomira — farm harvest control

**CP-2026-12-22-16 · Harvest setting**

- Source e72fae11b880852da472518edefa7bbf1543287e honors the existing farm harvest setting and adds a HUD toggle for the inspected farm.
- Windows Debug and isolated lifecycle passed with exit 0. A mature test wheat queues no harvest while disabled and queues one when enabled. Existing jobs are unaffected. Desktop toggle activation remains unverified.
- PR #86 merged; subsequent Noesis-free checks and ordered merges remain pending. No production saves accessed.

---

# Knomira — pasture animal selection

**CP-2026-12-22-15 · Pasture configuration**

- Source eaafde3be597daab64a5b3a458e17905820a9d77 adds a Noesis-free HUD control to cycle eligible pasture animals on the inspected tile. The existing setter releases assigned animals when changing type, as the HUD warns.
- Windows Debug build and isolated colony lifecycle passed with exit 0. The selected type survives save/reload. Desktop activation and live animal assignment remain unverified. Missing test audio warnings remain.
- PRs #86–#88 are awaiting Noesis-free Windows checks and ordered integration. The legacy Noesis build fails its license assertion and remains outside scope. No production saves accessed.

---

# Knomira — plank wall placement

**CP-2026-12-22-14 · Plank walls**

- Source e46e3f69098f49b7addb03c8a51dc7c571e621eb adds pine plank walls to the Noesis-free construction HUD.
- Windows Debug and isolated lifecycle passed. Preview is inert, one wall job queues and survives reload. Desktop placement and completed construction remain unverified.
- PRs #86–#87 await Windows CI. No production saves accessed.

---

# Knomira — first farm jobs

**CP-2026-12-22-13 · Farm initialization**

- Source 2c773a3608f3673fb9c5f46cf43f94694868284c initializes newly designated farms to wheat. Inspect a farm to change its crop.
- Windows Debug build and isolated lifecycle passed. The farm crop survives reload, the first till job is queued, and a second tick does not duplicate it. Full crop growth and harvest remain unverified.
- PRs #83–#85 merged. PR #86 includes the fresh-process archive crash correction and awaits Windows CI. No production saves accessed.

---

# Knomira — fresh-process archive load correction

**CP-2026-12-22-12 · Archive desktop retest**

- PRs #83–#85 merged into the integration branch after Windows checks and source review.
- Desktop export succeeded. Loading the imported archive in a fresh process initially crashed with Windows exception 0xc0000005. The load path had skipped the content preflight and data-path initialization used by new games.
- Both new games and loads now initialize and validate content before entering the engine. A fresh child-process archive load regression passed. Desktop import and world rendering passed on retest, and Escape exited 0.
- No production saves accessed. Windows PR checks are pending for this correction. Full game acceptance remains open.

---

# Knomira — portable session archives

**CP-2026-12-22-11 · Export and import**

- Source 8061759c78d3f38dad146098c7f5fdca6e03fc42 adds explicit session export and import for the Noesis-free world probe. Export creates a new marked folder and never overwrites existing files. Import copies a marked archive into the disposable root.
- Windows Debug build and explicitly awaited isolated export/import/save-load regression passed with exit 0. Missing test audio warnings remain. Native folder-dialog interaction has not been desktop verified.
- Production saves were untouched. This remains a probe with explicit portable archives; automatic persistent saves and full game acceptance remain open. Windows PR checks pending.

---

# Knomira — farm crop controls

**CP-2026-12-22-10 · Select a farm crop**

- Source a31bd73883fedb9595f03e924c4ddf436f2ed96f adds crop cycling for the inspected farm: wheat, carrot, potato and barley.
- Windows Debug build and isolated colony lifecycle passed. Wheat selection survived save/reload. Desktop activation and actual crop production remain unverified.
- PR #81 merged. PRs #82–#84 await Windows CI. No production saves accessed.

---

# Knomira — pasture designation

**CP-2026-12-22-09 · Pastures**

- Source d3ab440d5a257aeb18143a271edcadf944d48921 connects pasture creation to the Noesis-free HUD.
- Windows Debug build and isolated colony lifecycle passed. Preview leaves the world unchanged, two-corner placement creates a pasture, and it survives save/reload.
- PR #81 merged. PRs #82 and #83 await Windows CI. Desktop pasture activation and animal-care behavior remain unverified. No production saves accessed.

---

# Knomira — floor construction placement

**CP-2026-12-22-08 · Plank floors**

- PR #81 merged at 5ac9a9e7c560c79024891f8fc3b28b20a9a02f0c. PR #82 colony setup is awaiting Noesis-free Windows CI.
- Source 729eeca092b50207dc581388034da893d2e8f63b connects pine plank floors to the existing construction placement and job system. PageUp to the empty level above ground before selecting two corners.
- Windows Debug build and isolated lifecycle passed. The test checks preview is inert, exactly one construction job is queued, and the job survives save/reload. The initial ground-level test failed because floors require an empty level; testing at the level above passed.
- Missing test audio warnings are expected. Desktop activation of the floor control remains unverified. No production saves accessed. Windows PR checks pending.

---

# Knomira — colony setup

**CP-2026-12-22-07 · New colony setup**

- Source 2af8e2a4249879e014e9ef8e3496c05c029a89ab adds Noesis-free colony name, seed and starting population controls.
- Windows Debug build and asset-backed save/reload test passed, including invalid settings rejection. Desktop keyboard selected Cedar Hollow, seed 174590 and five settlers, entered the rendered world and exited 0.
- Desktop saves remain disposable. No production saves accessed. Windows PR checks pending. Full game acceptance remains open.

---

# Knomira — session save browser

**CP-2026-12-22-06 · Return to menu and reload**

- PR #80 merged at a183bd5e26d6ade1f2c8c6338cb040465e0d78a1. PRs #77–#79 added stockpiles, farms and rooms.
- Source 96bbd7f0a70d63a613276f596c3e478fe5c7694e adds save-and-return and loading from the disposable session catalog. It also synchronizes the initial camera position with GameState before saving.
- Windows Debug build and asset-backed probe roundtrip passed, including ending the game, rejecting an outside path and loading a catalog entry. Desktop showed save, menu, catalog and paused restored world. After the camera correction the world was centered. Escape exited 0.
- Audio warnings reflect missing test audio. Saves remain in the marked temporary root and are removed on exit. No production saves accessed. Physical controller and mouse activation remain unconfirmed.
- Windows PR checks pending. Persistent player saves and full game acceptance remain open.

---

# Knomira — world HUD navigation

**CP-2026-12-22-05 · Keyboard and controller**

- PR #78 merged at 3bed0e511a3f2778319a9cd39efa017002f45432. Its Noesis-free, Qt host and RmlUi Windows checks passed.
- PR #79 adds personal rooms; Windows checks pending. Source c5d3ca45b3e84174674356a027284340b23899c2 passed local build and isolated lifecycle.
- Source b7d69434762aa694d0e131303e555351077cf0ed adds world HUD Tab/Shift+Tab and configurable controller navigation. B cancels active designation or clears HUD selection.
- Windows Debug build passed. Desktop keyboard verified resume, mining preview, stockpile, farm and room activation; simulation reached tick 439. Escape exited 0. Physical controller and mouse activation remain unconfirmed.
- Local XML/source validation passed for 18 HUD IDs. CI for this candidate pending. No production saves accessed.

---

# Knomira — personal room designation

**CP-2026-12-22-04 · Rooms**

- PR #77 merged at 0b85fcd. PR #78 farm designation is awaiting Windows checks.
- Source c5d3ca45b3e84174674356a027284340b23899c2 adds personal room designation to the Noesis-free HUD using CreateRoom.
- Windows Debug build and isolated asset-backed lifecycle passed, including room, farm and stockpile persistence after reload. Desktop mouse activation of the new controls remains unconfirmed.
- No production saves accessed. Room branch currently includes the farm candidate pending its integration.

---

# Knomira — farm designation

**CP-2026-12-22-03 · Farms**

- PR #77 merged at 0b85fcdff1483fa62515bf08fd7554370c5e0062. The Noesis-free Windows, Qt host and RmlUi workflows passed. The separate legacy build failed on its Noesis license assertion.
- Source aea0287 connects CreateFarm to the Noesis-free HUD. Windows Debug build and isolated asset-backed lifecycle passed, including preview and farm/stockpile persistence after reload.
- Desktop launched and exited 0. Mouse activation of the new controls remains unconfirmed with the test input tool. No production saves accessed. Farm PR checks pending.

---

# Knomira — stockpile designation

**CP-2026-12-22-02 · Stockpiles**

- PR #76 merged at c596eb3. Source d1631ddc3d1907ab6ad00e4c32d728ec6cfc2056 connects stockpile designation to the Noesis-free HUD.
- Windows Debug build and asset-backed lifecycle passed, including non-mutating preview and stockpile persistence after reload.
- Desktop launched and exited cleanly. Activation of the new stockpile button was not confirmed in the desktop session. Windows PR checks pending.
- Yellow tile selection from #75 remains integrated. No production saves accessed.

---

# Knomira — Noesis-free tree designation

**CP-2026-12-22-01 · Tree designation**

- PR #75 merged into `feature/play02b-probe-simulation-controls-20261129` at `c2619347e90f14d49c9c2d5bc19ac71f22cf8045`.
- Source `b70fa4cb2658d8028e15573f0566a164962f9483` on `completion/tree-designation` adds tree felling to the Noesis-free HUD using the original selection and job path.
- Windows Debug build and asset-backed lifecycle passed. The test verifies preview, two-click job creation, restored job completion and save preservation.
- Desktop showed the first corner and one job added. Escape exited 0. No production saves used.
- Windows PR checks pending. Next connect further core colony actions and the safe playable route.

---
# Knomira — selected tile highlight

**CP-2026-12-21-06 · Yellow tile selection**

- Draft PR #75, branch `completion/playable-runtime-followup`. Source `23508300e89bb9d0278f5f1b34720f4593ca03ae`.
- Clicking a world tile now retains a translucent yellow marker. Clicking another tile moves it, and right-click clears it. Valid placement previews use yellow and invalid previews use red.
- Windows Debug Noesis-free probe built. The asset-backed lifecycle test passed.
- Desktop selection and a framebuffer capture showed the yellow marker on the selected tile. Right-click removed the marker. Escape exited with code 0.
- Updated CI is pending. The local visual test used an isolated copy of the authorized content with the updated shader. No production saves were accessed.

---
# Knomira — Noesis-free playable follow-up

**CP-2026-12-21-05 · Mining feedback and desktop squad verification**

- Draft PR #75, branch `completion/playable-runtime-followup`, base `feature/play02b-probe-simulation-controls-20261129`. Source `7e9c19904f73337d1f57c2b918f44184422598fc`. The following commit records this checkpoint.
- Mining now rejects invalid first corners with an explanation, reports the first corner and jobs added, and supports right-click cancellation. The engine selection accessor exposes its existing first-corner state.
- Windows Debug Noesis-free world probe built. The asset-backed lifecycle regression passed, including first-corner cancellation, job creation, cleanup and save preservation.
- Desktop showed the invalid-tile message. Settler selection, squad creation, assignment and unassignment were visible. Escape exited with code 0. Valid-wall designation through the HUD remains unconfirmed.
- The previous PR head passed all three Noesis-free Windows workflows. CI for this source is pending. Legacy Noesis builds are outside the playable target.
- No production saves were accessed. Next verify a visible valid mining wall and advance the Noesis-free player route with safe save boundaries. Local source changes are committed when this checkpoint is published.

---
# Knomira — playable runtime follow-up

**CP-2026-12-21-04 · Disposable mining and lifecycle candidate**

- Base integration `aa58d38`. Source `b78e561efa81b6eb62bda2079ba10f896bd41bc4` adds a mining designation control alongside the non-mutating preview, improves HUD readability and adds opt-in framebuffer capture.
- The asset-backed colony lifecycle test passed. It verifies preview leaves jobs unchanged, two clicks create exactly one mining job on a valid tile, and a dead assigned settler is removed from its squad. Repeated cleanup preserves the original save.
- The asset-backed probe save roundtrip passed, and the Windows Debug world probe built successfully. Desktop testing showed a rendered world on NVIDIA RTX 3070, preview count 0 → 0 and exit code 0. Framebuffer capture recorded 1,308,901 nonblack pixels at 1600 × 1000.
- An isolated invalid world vertex shader produced a compiler error and returned to the menu. The process exited 0. Missing test audio and initial disposable settings warnings remain.
- Desktop designation on a valid tile and visible squad assignment were not confirmed. The engine regression covers designation and cleanup. The test shell remains a prototype. No production saves were used.
- Next: verify the designation and squad controls on a valid visible tile, then connect the playable route with explicit save boundaries. Run Windows CI on the candidate before integration. No merge performed.

---
# Knomira — current playable-first status

**CP-2026-12-21-03 · PR #74 merged.**

- Integration branch `feature/play02b-probe-simulation-controls-20261129` at merge commit `dc8ff53b682cb166e5dc4690edb4581d5e3bc60d`.
- #74 source `24f14dc920299cfeffca1aee025954b30338e49a` connects disposable world HUD squad controls to the original military manager. Select settlers, create squads, move between squads and unassign. Test colonies now use non-peaceful settings.
- Linux world-probe build and asset-backed probe roundtrip and colony lifecycle tests passed. The roundtrip exercises squad boundaries and persistence after reload.
- Windows PR checks passed — Noesis-free 50861969164, Qt-hosted 50861969161, prototype 50861969141.
- Desktop interaction, physical GPU recovery and actual combat/death outcomes remain unverified. No production saves used. Independent approval remains waived by the owner.
- Next: test a deterministic combat/death cleanup scenario using the non-peaceful engine, and verify the squad HUD on a desktop when available.

---

# Knomira — current playable-first status

**CP-2026-12-21-02 · PR #73 merged into the integration branch.**

- Integration branch `feature/play02b-probe-simulation-controls-20261129` at merge commit `1ffc0553a3edd0e96390fae7955e95afb446719e`.
- #73 source `2428c6ae8154cf08734aef5666f8bfa88c117e74` adds non-peaceful squad assignment, movement and persistence assertions to the asset-backed lifecycle test. The local test passed.
- Windows PR checks passed on #73 — Noesis-free 50782120741, Qt-hosted 50782120711 and prototype 50782120608.
- #68–72 are merged into this integration branch. Independent approval and outside-agent review are temporarily waived by the owner.
- Legacy CMake push workflow 50781171223 failed at the existing Noesis license assertion in `src/gui/license.h:15`. No license was supplied or modified.
- Physical GPU recovery, live desktop acceptance, visible squad controls and actual combat remain unverified. No production saves were touched.
- Next: connect disposable squad controls to the real military manager and test a non-peaceful combat scenario. Continue playable-first work using available automated checks.

---

# Knomira — current integration status

**CP-2026-12-21-01 · PRs #68–72 merged into `feature/play02b-probe-simulation-controls-20261129`.**

- Merge commit `ecc12382268fb34e952a2cca49078cf763d71445` integrates the stacked work. The integration branch is not necessarily the default branch.
- Owner temporarily waived independent approval and outside-agent review. Continue with source inspection and available automated checks. GitHub protection settings remain unchanged.
- Asset-backed disposable save/load, colony lifecycle and world-file validation passed on Linux. The lifecycle test verified restored job completion, produced wood, preserved two slots and rejected a truncated world.
- The optional EGL smoke test compiled and linked all five programs, rejected an invalid vertex shader and compiled replacements on Mesa llvmpipe OpenGL 4.5. This is not physical GPU or Qt compositing acceptance.
- Windows checks passed on the original PR heads. The merged integration commit requires its own CI verification.
- Physical GPU recovery, live desktop acceptance, direct mining UI job-count evidence and squad/combat interaction remain open. No production saves were used.
- Next: verify integration CI, then connect and test the next playable-first interaction in a disposable runtime. Preserve save compatibility and keep the remaining hardware acceptance visible.

---

## Historical checkpoints

# Knomira — PLAY-02R4 current status

**CP-2026-12-20-02 · PARTIAL / disposable save and reload candidate.**

- Draft PR #69 stacks on #68. Source `562307c0273ef8ed0748b76c24d814a482d5e3ee` on `feature/play02r4-disposable-save-roundtrip`.
- Windows checks passed at this source. Noesis-free 50746814702, Qt-hosted 50746814520 and RmlUi prototype 50746814578.
- Artifact 17414558284, SHA-256 `43523c630984f1b0cdbb5cc140f72f2e4b40b8488037c984f4065391be5655b0`.
- The isolated HUD saves and reloads only a recorded slot in its marked temporary root. Renderer resources are released before loading and reattached afterward.
- CI compiled the regression executable and verified its asset-free skip. A real roundtrip and visual reload require authorized tilesheets. No live save/load or GPU test was run for this source.
- Source review comments were recorded on #63, #66, #67, #68 and #69. These are inspection notes. Independent approval remains outstanding.
- Next, run the asset-backed roundtrip and inspect the reloaded world, pause state, camera and exit cleanup. Shader recovery and resize exit from #68 also remain unverified. No production saves, C1A or merges.

---

# Knomira — PLAY-02R3 current status

## PLAY-02R5 · CP-2026-12-20-03

**PARTIAL / world file validation candidate.**

- Draft PR #70 stacks on #69. Source `2f9e3f5b8c3cf30f7742d145fa6659a246034485` on `feature/play02r5-world-file-validation`.
- Windows Noesis-free 50747540322, Qt-hosted 50747540098 and RmlUi prototype 50747540329 passed. Artifact 17415589887, SHA-256 `6f97545c64969bf8151d1ebe3395dd8622b0f563fbd60a844ab9a3308518c15f`.
- The loader checks dimensions and exact world file length before allocation, checks stream status per tile, and releases an incomplete game after a failed load.
- Standalone layout checks passed locally with g++ and in Windows CI. The asset-backed lifecycle regression truncates only a second disposable slot and checks the original remains unchanged. It was not run in CI because authorized tilesheets were unavailable.
- #69 Windows checks passed at source `562307c0273ef8ed0748b76c24d814a482d5e3ee`. Its live roundtrip and #68 shader recovery and resize checks remain pending.
- Source inspection comments are recorded on the PRs. Independent approval remains outstanding. No production saves, C1A or merges.

## Historical PLAY-02R3 checkpoint

**CP-2026-12-20-01 · PARTIAL / focused probe recovery candidate built; live verification pending.**

## Candidate

- PR #68 is draft, open and unmerged. Source commit `1a644eb1ef6135242f387802db06775b7711a149` on `feature/play02r3-combined-runtime-repairs-20261201` follows documentation head `f917d18eb8a46d180b790e9908ef8fb4117d7035`.
- Windows Noesis-free run 50684022148, Qt-hosted run 50684022156 and RmlUi prototype run 50684022137 passed. Noesis-free artifact 17390226287 has SHA-256 `d807dddf1316207697abebdf5553fa0e34f898a765242c0b4ab2521f6a3be302`.
- The separate general CMake push workflow 50684017811 failed at the existing Noesis-license static assertion in src/gui/license.h:15.

## Changes and limits

- The world probe queues colony startup until RmlUi click dispatch returns. Failed renderer initialization restores the previous GL debug callback and resets framebuffer, program, vertex array, scissor and color-mask state before returning to the menu.
- Mining-preview clicks now log and display the original job manager's count immediately before and after the click handler. A snapshot of the count does not prove that no deferred work was submitted.
- Source inspection found the 0adfd texture count increases monotonically in SpriteFactory and the renderer allocates newly needed arrays. This inspection is not a formal independent approval.
- Local checkout was clean before editing. The three source files were published together in the source commit above. Local checks passed `git diff --check`. Windows CI passed the existing build, link and smoke checks. No live GPU test was run for this candidate in this environment.
- The black frame's root cause remains unconfirmed. The changes address plausible shared-context and dispatch hazards. Shader failure visibility, valid restart, measured mining count and exit after resize still require a focused disposable Windows run.
- Drafting/combat remain unavailable in this probe. Independent review is still required. No production saves or C1A were used. No merge was performed.

## Next actions

1. Test the exact new artifact with a disposable invalid shader, capture the visible status, log and process exit code, then restore the shader and verify a fresh valid launch.
2. Record the actual job count before and after mining-preview clicks while paused. Capture the process exit code during a resize and close run.
3. Obtain independent review of the source changes. Use a separate disposable runtime with actual squad controls for drafting/combat when available.

---

# Knomira — PLAY-02R3 current status

**CP-2026-12-08-04 · PARTIAL / clean shutdown paths verified; shader recovery fails; drafting and combat unavailable in these test surfaces.**

## Exact candidate and artifact

- Draft PR #68 remains open and unmerged. Tested gameplay source: `0adfd095064eff16efe18ea70148a40740fcc3db`, branch `feature/play02r3-combined-runtime-repairs-20261201`. The latest PR head before this docs-only update was `34ea40e8e2171fcdefd50cf96b7ebe9c95da8b63`.
- Exact Noesis-free Windows artifact: `16225254142`, `knomira-game-shell-windows-debug`, 64,515,680 bytes, SHA-256 `2aa91168bb9acca7950e8335702a9c6ac181eb763e3407893b3b88c27f584086`. Local archive `C:/Users/durps/Knomira/work/pr68-0adfd-artifact.zip` matches.
- The three PR workflows passed at tested source: Noesis-free `48178224147`, Qt-hosted `48178224275`, RmlUi Prototype `48178224248`. General CMake `48178207687` failed at the existing Noesis-license static assertion.

## Supervised disposable runtime results

- Asset-free preflight passed: the test-content directory was temporarily hidden, and the shell refused to start a colony with “No test tilesheets supplied.” Content was restored.
- Four separate valid-content colonies rendered. The simulation advanced from Tick 1 past Tick 100 to Tick 762; Pause/Resume and Fast/Normal visibly changed state or speed.
- Camera D pan, Q rotation, Equal zoom (1.2), PageUp floor change (105 to 106), tile hover/selection and tile details worked. Maximize resized the viewport while the world remained visible. One process later disappeared after resize before Exit Test was clicked; no exit code or crash evidence was captured. This remains an unexplained exit, not a confirmed crash.
- Mining preview displayed “map clicks never queue jobs,” and a map click produced only a preview highlight. The probe exposes no job counter, so zero actual jobs were not directly measured. The exact source route bypasses the queued click call while the Mine action is active.
- Clean exit results, each from a separate disposable run: Exit Test while Paused returned code 0; Exit Test while Running returned code 0; Escape while Running returned code 0; native title-bar close returned code 0.
- Invalid copied shader recovery failed visibly. The disposable `world_v.glsl` produced a vertex-shader syntax error in the runtime log; the client became fully black rather than showing the expected paused-failure message. It remained closable; no process crash was observed and no exit code was captured for that shader run. The original copied shader was restored and hash-checked as `7421FABD410D472F82F2A09742476428643B7E33C42F3DFF19C08A6B3363C53D`. A later valid run rendered normally and exited 0.
- Final cleanup check: no Knomira test processes, no `Knomira-*` roots under the accessible temp directory, no temporary shader backup, and the original staged shader hash is intact. Runtime log: `C:/Users/durps/Knomira/work/pr68-0adfd-artifact/knomira-world-probe.log`.

## Drafting, combat and controller state

- No controller input was used; testing used mouse and keyboard. The runtime nevertheless displayed “Xbox controller detected” while the user reported controllers off. This is a detection-label mismatch, not evidence that controller input was used.
- Drafting/combat could not be exercised in PR #68’s artifact: its menu labels New Game “not connected,” and the isolated colony HUD exposes simulation, camera, tile inspection and non-submitting mining preview only.
- I checked the separate older disposable playable shell as a possible route. Its startup hard-codes `setPeaceful(true)`; its HUD exposes Mine, Chop and Forage, but no squad/draft controls. It is not the PR #68 artifact and cannot provide a meaningful combat test. No source was changed to force a combat scenario.

## Warnings and limits

- Runtime emitted the known OpenAL “No capture backend available” warning, empty disposable `userpresets.json`/`military.json` parse warnings and missing packaged audio-file warnings.
- The CUA window inventory did not expose the menu-only shell window launched for the draft/combat route check, so UI automation could not interact with it; source and the shell’s native window title confirmed the disconnected New Game route. No production saves, source assets or source code were modified.
- Combined runtime acceptance remains PARTIAL. Shader recovery, direct zero-job-count evidence, and investigation of the unexplained post-resize exit remain open. Drafting/combat require a runtime that connects actual squad controls and allows a non-peaceful disposable scenario.

## Next actions

1. Diagnose the invalid-shader black frame and verify recovery on a fresh valid run.
2. Add or expose test-only job-count evidence if the zero-job condition remains an acceptance gate.
3. Investigate the unexplained post-resize exit using a wrapped run that captures its exit code.
4. Run drafting/combat only when a disposable test runtime offers squad controls and a non-peaceful scenario.
5. Keep PR #68 draft and unmerged; no C1A, production saves, or unrelated features.

---

# Knomira — PLAY-02R3 current status

**CP-2026-12-08-03 · PARTIAL / valid world and simulation controls passed; invalid-shader recovery failed visibly.**

## Exact candidate and CI

- Draft PR #68 remains open and unmerged. Tested source head: 0adfd095064eff16efe18ea70148a40740fcc3db on feature/play02r3-combined-runtime-repairs-20261201.
- Exact Noesis-free artifact: 16225254142, knomira-game-shell-windows-debug, 64,515,680 bytes, SHA-256 2aa91168bb9acca7950e8335702a9c6ac181eb763e3407893b3b88c27f584086. Local archive at C:/Users/durps/Knomira/work/pr68-0adfd-artifact.zip matches this digest.
- The three PR Windows workflows passed at this source head: Noesis-free 48178224147, Qt-hosted RmlUi 48178224275, and RmlUi Prototype 48178224248. General CMake run 48178207687 failed at the existing Noesis-license assertion.

## Supervised disposable runtime results

- Asset-free preflight passed: with adjacent test-content temporarily hidden, Start displayed “No test tilesheets supplied” and did not create a colony. The content directory was restored after the check.
- Four separate valid-content colony launches rendered the original world. In the primary interaction run, the counter advanced from Tick 1 to Tick 762; Pause/Resume and Fast/Normal controls changed the displayed simulation state and speed. More than 100 simulation ticks were observed.
- Camera D pan, Q rotation, Equal zoom (1.2), PageUp floor change (105 to 106), tile hover/selection and tile details worked. Maximize visibly resized the viewport and the world remained rendered. That process then disappeared before Exit Test could be clicked; its disposable root was absent, but no exit code, crash dialog or crash record was obtained. Record this as an unexplained post-resize exit, not a confirmed crash.
- Mining preview mode appeared with the explicit label “map clicks never queue jobs”; clicking a map tile only showed the preview highlight. The UI has no actual job-count readout, so zero jobs were not independently counted. Source review confirms the active Mine action bypasses the queued onLeftClick call; this supports non-submission but is not runtime job-count evidence.
- Exit Test while paused closed its run and removed the window; its return code was not captured. A separate run showed Running at Tick 824, then Exit Test closed it with process exit code 0. The temporary root was removed.
- Escape while Running and native title-bar close each removed their separate probe windows. No crash was visible; their process exit codes were not captured.
- Invalid-shader recovery failed: only the copied test-content shaders/world_v.glsl was replaced with invalid text. The log recorded a world vertex-shader syntax error (unexpected end of file). After one activation the client became fully black instead of showing the source-expected “World shaders failed. Test colony remains paused” message. The app stayed open and closed through the native title-bar button. No process crash was observed.
- The original copied shader was restored and verified by SHA-256 7421FABD410D472F82F2A09742476428643B7E33C42F3DFF19C08A6B3363C53D. A later valid-content restart rendered normally and its running Exit Test returned 0.

## Environment, warnings and scope

- The user reported controllers off; the probe still displayed “Xbox controller detected.” No controller input was used. The app also emitted the known OpenAL “No capture backend available” warning, empty disposable userpresets.json/military.json parse warnings, and missing packaged audio-file warnings.
- After cleanup, no Knomira process, no C:/Users/durps/AppData/Local/Temp/Knomira-* root, and no temporary shader backup remained. No production saves or source assets were accessed or changed. Runtime log: C:/Users/durps/Knomira/work/pr68-0adfd-artifact/knomira-world-probe.log.
- Drafting and combat remain untested: this artifact footer states gameplay controls are not connected; a runtime with squad controls is required.

## Next actions

1. Diagnose and fix the invalid-shader black-screen recovery before treating combined runtime acceptance as passed. Source returns to the menu and sets a failure status when renderer initialization fails; observed rendering did not match that path.
2. Add directly inspectable test-only job-count evidence if zero-job runtime confirmation remains a release gate.
3. Investigate the unexplained process disappearance after maximize; do not call it a crash without crash evidence.
4. Use a separate runtime exposing draft/squad controls for drafting and combat.
5. Keep PR #68 draft and unmerged; no C1A, production saves, or unrelated features.

---
# Knomira — PLAY-02R3 current status

**CP-2026-12-08-02 · PARTIAL / shader probe diagnostic mismatch reproduced.**

## Controllers-off focused run
- Exact source/artifact unchanged: `e757bea82021e757935525a796b74967c042b297`, artifact 15568784965, SHA-256 `79ecceb20b21a3b4d4cde7b346f07bb14dfd6483ef7eefdbbce8c4da68417439`.
- Desktop inventory showed no Knomira process/window before launch. One artifact window appeared. The menu still displayed “Xbox controller detected” even though the user reported controllers off; the label may be stale or reflect a virtual XInput device, so controller state is not proven.
- Staged the authorized invalid shader fixture adjacent to the artifact. A single mouse click on Start led from the menu to a fully black client area. The test window remained open and responsive enough for the native close action; it disappeared on the following inventory refresh. No visible crash, shader error text, log, or process exit code was captured. Fixture copies were removed after shutdown.
- This is a reproduced **black-screen outcome**, not a reproduced process crash. The source path in `qt_host.cpp` is expected to return to the menu with “World shaders failed” if `MainWindowRenderer::initializeGL()` fails. The renderer's `initializeGL()` calls `initShaders()`; the invalid vertex shader should cause `initShader()` to log a compile error and return failure. The black screen therefore does not match the expected failure path. Whether the fixture reached the renderer is unknown without the log.
- The prior “already started” observation and current black screen both occurred with only one visible probe instance. Duplicate game windows are not supported as the explanation so far.

## Next
1. Add test-only persistent Qt/renderer diagnostics for the isolated probe, with output confined to a disposable test location, and verify the logger path in CI.
2. Rerun only the invalid-shader scenario, confirm which content directory/shader was loaded, capture the compiler error, visible UI state, and clean exit result. Do not repeat the broad simulation matrix.
3. If logs confirm shader initialization succeeded despite the invalid fixture, trace the resolved `dataPath` and test-content selection; if it failed, fix the mismatch between renderer failure and the visible black window.
4. After shader recovery is resolved, collect mining zero-job evidence and use a separate runtime with squad controls for drafting/combat. Independent review of e757bea remains pending. Keep #68 draft/unmerged; no C1A or production saves.

---

# Knomira — PLAY-02R3 current status

**CP-2026-12-08-01 · PARTIAL.**

## Single-instance focused rerun
- Tested exact source `e757bea82021e757935525a796b74967c042b297`, artifact 15568784965 (SHA-256 `79ecceb20b21a3b4d4cde7b346f07bb14dfd6483ef7eefdbbce8c4da68417439`). The desktop inventory had no Knomira process/window before launch; launching the artifact produced exactly one probe window.
- Staged the authorized disposable invalid-shader fixture at adjacent `test-content/` with `tilesheet/default.png`. One mouse click on “Start isolated test colony” left the menu visible and displayed “Test colony already started. Exit and restart; see log.” No world image or shader failure message was visible.
- Exit → “Yes, Exit Knomira” closed the only probe window on the next inventory refresh with no visible crash. The app was launched through the interactive desktop, which did not expose process exit code or stdout/stderr. The fixture copies were removed afterward. No tracked source or production saves changed.
- The app itself displayed “Xbox controller detected.” The shell code polls XInput and can activate the selected menu button when a controller button transitions to pressed. A held/recent controller input may have started the test before the mouse click; this is a plausible explanation for the “already started” message, not proven by this run. The desktop inventory rules out a second visible Knomira instance, not duplicate input inside the one process.

## Next focused attempt
1. Before relaunch, disconnect the Xbox controller or otherwise ensure no controller button is pressed; verify the app inventory is clear.
2. Launch only artifact 15568784965, click Start once, and immediately capture the status. If the same “already started” message appears, investigate duplicate event delivery / game-manager state in the probe source before more shader testing.
3. Only after the renderer failure message is visible, capture its log and valid-restart result. Also capture the process exit code if a permitted test runner can do so.
4. Drafting/combat still need a runtime with squad controls; this artifact explicitly says gameplay controls are not connected.
5. Keep PR #68 draft/unmerged. No C1A or production saves. The prior independent approval predates e757bea; independent review remains outstanding.

---

# Knomira — PLAY-02R3 current status

**CP-2026-12-01-05 · PARTIAL.**

## Focused artifact run
- Exact source: `e757bea82021e757935525a796b74967c042b297`; artifact 15568784965, SHA-256 `79ecceb20b21a3b4d4cde7b346f07bb14dfd6483ef7eefdbbce8c4da68417439`. No source changes.
- Repeated the invalid-shader attempt with the fixture placed at the artifact's documented adjacent `test-content/` location, including `tilesheet/default.png`; the fixture's copied `world_v.glsl` was intentionally invalid. The application opened. After Start, the menu remained and later displayed “Test colony already started. Exit and restart; see log.” No colony image or explicit shader-failure diagnostic appeared in the captured screen.
- Opened the Exit confirmation and selected “Yes, Exit Knomira.” The test window disappeared on the next inventory refresh, with no visible crash. The interactive CUA launch did not expose a process exit code or shader log. Treat the queued confirmation-close path as **visibly exercised, clean window shutdown observed**, while shader recovery and exact exit code remain unverified.
- Temporary test-content copies were removed after the run. No production saves/assets or tracked local source were changed. The earlier broader runtime outcomes and CI evidence remain unchanged.

## Drafting / combat and next step
- The artifact footer explicitly says gameplay controls are not connected. The separate colony viewer has no draft/squad order, so no drafting or combat behavior was exercised.
- Next: obtain the shader log/diagnostic and a visible valid-restart result, and capture mining preview's actual job count if an isolated runner can expose those signals. Draft/combat needs a runtime with squad controls or a separately scoped test-only integration. The prior independent review predates e757bea; a fresh independent review is still needed.
- PR #68 remains draft and unmerged. No C1A or production saves.

---

# Knomira — PLAY-02R3 current status

**CP-2026-12-01-04 · PARTIAL.**

## Current candidate
- Draft PR #68: https://github.com/durpscream44-cmyk/Knomira/pull/68, branch `feature/play02r3-combined-runtime-repairs-20261201`. Gameplay source under test: `e757bea82021e757935525a796b74967c042b297`; current PR head before this checkpoint update: `08f5d9ca3817707f88661a54185aa92944f40fbc`.
- Windows artifact 15568784965; SHA-256 `79ecceb20b21a3b4d4cde7b346f07bb14dfd6483ef7eefdbbce8c4da68417439`. The three PR Windows workflows passed at source e757bea: Qt-hosted 46807796529, Noesis-free 46807796434, RmlUi prototype 46807796522. Separate legacy CMake run 46807789533 remains blocked by the known Noesis license assertion.

## Focused invalid-shader confirmation run
- Used the exact e757bea artifact. Staged the authorized disposable fixture beside it at `test-content/`; `tilesheet/default.png` was present, and the copied `shaders/world_v.glsl` was the intentionally invalid file. The staged folder was removed after the run.
- The probe opened visibly. Clicking Start left the menu active; a second click displayed “Test colony already started. Exit and restart; see log.” This confirms the engine probe had started its isolated game, but no world image or explicit shader-failure message was captured. Shader diagnostics and renderer recovery state remain unknown.
- Opened the Exit confirmation and clicked “Yes, Exit Knomira” on the e757bea build. The probe window disappeared with no visible crash. The interactive launch did not expose its process exit code or a shader log. The engine probe uses a QTemporaryDir that is released on shutdown; no Knomira temporary root was visible in the accessible Temp listing after exit. Do not report this as a full shader acceptance pass or claim a captured exit code.
- The previous attempt with no adjacent test-content correctly displayed the missing-tilesheet preflight message; it did not create a test colony.

## Drafting and combat
- No draft/squad or combat controls exist in the test probe. Its visible footer says “World rendering and gameplay controls not connected.” The separate local colony viewer's order selector also has no squad/draft action. Drafting and combat remain **untested**; this is a test-surface limitation, not a pass or a reproduced crash.

## Next steps
1. Capture the invalid-shader diagnostic and visible failure/restart state with the exact artifact; obtain process exit code if the desktop runner can expose it. Do not repeat the full acceptance matrix.
2. Add direct evidence for mining preview's zero-job condition.
3. For drafting/combat, use a runtime that actually exposes existing squad controls, or scope a dedicated test-only integration; do not infer behavior from the current probe.
4. Obtain an independent review of e757bea. The prior approval predates that change.
5. Keep #68 draft and unmerged; no C1A, production saves, or unrelated features.

---

# Knomira — PLAY-02R3 current status

**CP-2026-12-02-01 · PARTIAL.**

## Candidate and checks
- Draft PR #68: `https://github.com/durpscream44-cmyk/Knomira/pull/68`, branch `feature/play02r3-combined-runtime-repairs-20261201`. Current gameplay source `e757bea82021e757935525a796b74967c042b297`; source candidate `d74e62acd8628cbeac9fa071b7ab7c7f0b6454d6` and checkpoint-only updates precede it.
- New Noesis-free Windows artifact `15568784965`, SHA-256 `79ecceb20b21a3b4d4cde7b346f07bb14dfd6483ef7eefdbbce8c4da68417439`.
- All 3 PR workflows passed on e757bea: Qt-hosted 46807796529, Noesis-free 46807796434, RmlUi prototype 46807796522. The separate legacy CMake workflow 46807789533 failed at the known `src/gui/license.h:15` Noesis-license static assertion; it does not build the changed RmlUi handler.
- Narrow repair: both `exit_world_probe` and the `exit_yes` confirmation handler now queue `window_->close()` on the window QObject, so RmlUi event dispatch returns before closeEvent tears down RmlUi/renderer state. Diff contains only that added queued call/comment for `exit_yes`.
- The prior independent approval was submitted at `88bd5b6584cd0fa5e9b63c39319ac9699f900291`, before e757bea; it is not an independent review of the new change. The e757bea change was authored through the same Personal account that supplied the prior approval, so a fresh independent review is still required.

## Runtime status and remaining evidence
- CP-2026-12-01-02 observations for the original source remain as recorded below. They do not cover the new `exit_yes` queued-close change.
- I downloaded the e757bea CI artifact through GitHub (ID and digest above), but the local test environment could not resolve the artifact download host, so the invalid-shader → confirmation → exit path was **not rerun** on this build.
- A separate attempt to check drafting/combat in the dirty local Noesis-free colony viewer used disposable roots only. Its order selector has no squad/draft controls. The window transitioned after selecting a non-peaceful setup but the OpenGL window was not available to the desktop capture tool; exact exit code and combat result are unknown. Drafting/combat remain **untested**.
- Local checkout `C:\\Users\\durps\\Knomira` remains on `feature/controls-menu-redesign`, 11 commits behind origin, with pre-existing user edits. No tracked local source was changed. Test-only `work/draft-combat-check-20261201*` roots contain app settings/logs only; no production saves were read or changed.

## Next actions
1. Obtain independent review of e757bea, including the queued `exit_yes` close.
2. Run artifact 15568784965 with the invalid-shader fixture and specifically click confirmation; record exit code, logs and cleanup. Avoid repeating the broader passing matrix.
3. Add/verify direct job-count evidence for mining preview and retrieve invalid-shader diagnostics/restart-state evidence.
4. Find a separate runtime surface that exposes squad/draft controls for a controlled combat attempt.
5. Keep #68 draft and unmerged; no C1A, production saves, or unrelated work.

---

# Knomira — PLAY-02R3 integrated candidate

**CP-2026-12-01-03 · PARTIAL.**

## Current published candidate and review
- Draft PR #68: `https://github.com/durpscream44-cmyk/Knomira/pull/68`, branch `feature/play02r3-combined-runtime-repairs-20261201`. Runtime-tested source head: `d74e62acd8628cbeac9fa071b7ab7c7f0b6454d6`; current PR head before this checkpoint-only update: `88bd5b6584cd0fa5e9b63c39319ac9699f900291`. Gameplay source is unchanged since the tested artifact. Three Windows workflows passed at source head: 46644679675, 46644679649, 46644679814. Artifact 15487253674, SHA-256 `f304241132e59a01195d98f3bf9fd57012f4a1eac64bfd73de85b9ab70fea859`.
- Independent source review submitted APPROVED at PR head `88bd5b6584cd0fa5e9b63c39319ac9699f900291`, review ID `6144578791`. Approval covers integration and inherited pause/teardown behavior; it does not claim full runtime acceptance.
- CP-2026-12-01-02 desktop observations remain as recorded below. Mining-preview zero-job count and invalid-shader diagnostics/restart-state remain unverified.

## Drafting and combat follow-up
- The local Noesis-free colony viewer was checked as a possible test surface. Its order selector exposes mining, chopping, harvesting, stairs, stockpiles and farms, but no military/draft controls. A non-peaceful setup was selected in a new disposable test root; after the UI transitioned from setup, the OpenGL window could not be captured by the desktop tool. Exact process exit code and combat outcome were not captured. Treat drafting/combat as **untested**, and do not infer a reproduced crash or successful combat.
- The local checkout `C:\\Users\\durps\\Knomira` remains on `feature/controls-menu-redesign`, 11 commits behind origin, with pre-existing user edits. No tracked source was changed. This run created disposable roots under `work/draft-combat-check-20261201*` containing only app settings/logs; no production save was read or changed.

## Next action
1. Add a test-only, directly inspectable job counter to the isolated probe or equivalent instrumentation, then verify mining preview leaves actual jobs at zero.
2. Capture the invalid-shader diagnostic and verify a fresh valid restart clears failure state.
3. Select a separate test surface that actually exposes existing squad/draft controls and can stage a controlled non-peaceful combat encounter; do not claim this from the RmlUi probe.
4. Keep #68 draft and unmerged. No C1A, production saves, or unrelated feature work.

---

# Knomira — PLAY-02R3 combined runtime candidate

**CP-2026-12-01-02 · PARTIAL / combined desktop checks observed; job-count, shader log, and some recovery details remain limited.**

## Exact candidate and artifact
- Draft PR #68 exact head `d74e62acd8628cbeac9fa071b7ab7c7f0b6454d6`, branch `feature/play02r3-combined-runtime-repairs-20261201`; all three Windows workflows passed: prototype 46644679675, Qt-hosted 46644679649, Noesis-free 46644679814.
- Exact Noesis-free artifact `15487253674`, SHA-256 `f304241132e59a01195d98f3bf9fd57012f4a1eac64bfd73de85b9ab70fea859`. Asset-free preflight passed with copied test content kept outside the artifact directory.
- Copied authorized test assets and used a separate marked temporary root for every launch. No production saves or source assets were modified.

## Combined disposable desktop results
- Three required separate valid-asset colony launches all rendered. Additional valid launches were used for interaction and recovery checks.
- First run: began paused at Tick 1. Resume reached Tick 2,520 in roughly five seconds (screen showed Running/Normal); Pause changed the displayed state to Paused. Fast and Normal buttons changed the displayed mode. Resume after Fast continued to Tick 501 from the earlier Tick 480 observation; later the running tick display reached 1,637 and 2,520 during active interaction. Exact comparative tick-rate benchmark not measured.
- Mining-preview button changed status to `Mode: mining preview (map clicks never queue jobs)`. No job-count instrumentation or inspectable counter was available in the UI, so the required zero-actual-jobs condition is **not independently verified**.
- Camera D pan visibly moved the world; click inspection selected a tile and displayed floor, tile coordinates, terrain, creature/item counts and animal name. Window maximize changed the display size and HUD/world remained visible.
- Exit Test while paused: process exit 0, marked root empty. Exit Test while running: process exit 0, marked root cleanup observed. Escape: process exit 0. Native title-bar close: process exit 0.
- Invalid-shader fixture was a copy of authorized test content with only copied `shaders/world_v.glsl` replaced by invalid text. Start displayed `World shaders failed. Test colony remains paused. Exit and restart; see log.` No colony rendered. Probe remained responsive and required confirmation to exit; process exited 1 after confirmation. The failed marked root is retained as evidence. No crash dialog/AV observed. A separate fresh run with original valid copied shaders rendered a colony and Escape exited 0, showing recovery by restart. Shader log contents were not retrieved, so compiler diagnostic details remain unavailable.
- Known warning on successful packaged runs: `[ALSOFT] (WW) 18 Buffers not deleted`; probe startup also printed `No capture backend available!`. No other stderr text observed in the successful runs. The invalid-shader run did not expose a captured shader log in this session.
- The shell explicitly states `no job submission or saving`; there are no draft or combat controls in the probe. Drafting/combat behavior is therefore out of scope and untested here. No claim of playable colony acceptance.

## Remaining acceptance limits and next action
- Job-count instrumentation is needed to prove mining preview queues zero jobs; UI text alone is insufficient. Retrieve the isolated shader log and verify whether restart after invalid shader clears all stale renderer/error state. If the named checklist requires all gates, do not mark combined runtime acceptance complete until those are observed.
- Camera pan, tile inspection, maximize/resize and all four requested close paths completed without crash in observed runs. Individual and combined checks do not test long-session reliability.
- No merge, C1A, branch integration, production save access, or unrelated feature work. Do not treat this probe as supporting draft/combat acceptance.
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
