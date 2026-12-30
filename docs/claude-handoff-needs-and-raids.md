# Claude handoff: needs, raids, combat and part quality

All work is based on c53e52e. Kept outside CURRENT_CHECKPOINT.md to avoid overlapping Codex's edits. No production saves were accessed and Save-format additions are listed under T120 and T122 and are optional.

## Added

- **Colony needs.** Food and drink bars with adjustable minimums. Food counts every free edible item and drink counts every free drink. Defaults remain 12 food and 21 drinks per settler until the player changes them. The existing Auto food and drink switch controls ordering and keeps the chosen minimums.
- Behaviour change to the existing switch: bread is now ordered from total food, not bread alone. Wine uses any fruit, and flour and bread use any grain. Beer is brewed when fruit is short and the food minimum is already met.
- **Item limits.** "Keep at least" any item a built workshop can make. One finite batch at a time at an idle workshop. Orders a missing ingredient first when a workshop can make it. Setting a limit starts it; zero removes it. Player queues are left alone.

Limits do not mine, fell trees or plant. Since T122 they are stored with the colony.

## Tested on Linux (GCC 13, Qt 6.4.2, blank placeholder tilesheets)

| Check | Result |
| --- | --- |
| `colony_needs_test` (no assets, added to Windows CI) | pass |
| Layout and pointer hit test with the eight new buttons | pass |
| `item_limits_test`, ten settlers, `KNOMIRA_RUN_ITEM_LIMITS=1` | pass: planks 128 to 130 then stopped; bread 32 to 36 through milled flour; beer ordered for the drink minimum |
| World shell under Xvfb with software OpenGL | needs buttons and the switch responded to mouse clicks |
| Managed ten-year runs with T118 only, both seeds | still fail to raids, as before; no starvation or thirst deaths, zero unmatched hauls |

T118 passed the Windows Game Shell workflow (run 51762515605). Not run: controller, real GPU, item limit buttons on a live workshop. The placeholder art and local build files are not in this branch.

## Priority 1 raids (T119)

Squads take their target list from species already seen, so the starting squad could never be told to engage goblins. `CreatureManager::types()` now lists every monster species. Older saves gain them with the FLEE attitude, as before for any missing type.

`KNOMIRA_RAID_PLAN` adds opt-in plans to the managed test. Unset keeps the previous behavior.

| Plan | 120531 | 120532 |
| --- | --- | --- |
| none, c53e52e | all lost, tick 1,070,456 | all lost, tick 1,575,472 |
| militia: one squad hunts goblins only | all lost, tick 2,322,176 | all lost, tick 2,468,216 |
| seal: wall the four lanes in granite once everyone is home | ten alive on day 439 of 480 | ten alive on day 435 of 480 |

The seal runs were cut off by an environment restart. They did **not** complete ten years and must not be reported as a pass. Those militia and seal runs predate the T121 combat fixes.

Militia repeated with T121: all lost at tick 2,494,432 (120531) and 2,367,240 (120532). No clear change. Unarmed settlers cannot hold against yearly raid growth.

The seal plan reopens one lane when a settler has been shut out for 600 ticks, then closes it again. Stragglers returned each time. It is a test strategy, not a player control. Raiders never leave, so more than 200 gathered outside and the simulation slowed noticeably.

Still open: doors need a carpenter and chisel that the starting kit cannot supply, and the shell has no door controls.

## Combat damage (T121, first two reported by Codex)

- Armor could heal: damage below the reduction went negative. Now clamped at zero.
- Empty hands used Unarmed skill as damage after a tool was dropped. Now Strength, matching new settlers. Automatons have no Strength and keep using skill.
- A hit on a destroyed part copied its parent over it, so the part recovered and the parent took no damage.
- Loading overwrote weapon damage with the punch value while the settler stayed armed.

`combat_damage_test` (`KNOMIRA_RUN_COMBAT=1`) fails on c53e52e and passes here.

## Part quality (T120)

Workshop orders take a minimum quality for crafted ingredients, default Any. Raw resources have no quality and always pass. Ingredient quality previously had no effect. Now an average of Excellent or better raises the result one step and Legendary raises it two; steps beyond Legendary add 25 percent base value each. Ordinary parts never lower a result.

Save format: `MinQuality` is added to workshop and job required items. Older saves read as Any. Orders with a limit do not auto-generate ingredients. This is a balance change for the owner to confirm.

## Branches

`completion/T118-needs-manager`, `completion/T119-raid-shelter`, `completion/T120-material-quality` (on T118), `completion/T121-combat-damage`. `completion/T122-shelter-control`, `completion/T123-claim-indexes` and `completion/T124-work-priorities` follow in a stack. `completion/claude-integration` contains everything.

## Shelter control (T122)

`colony_shelter.h` adds "Mark gate" and "Call home and close gates". It uses the alarm recall, normal wall orders and deconstruction. It refuses to start without a dorm, gates, materials or a closed wall. Shut-out settlers are let back in through one gate. Closing four gates took about 1,000 ticks from the call, so close them before raiders arrive. `KNOMIRA_RAID_PLAN=shelter` runs the managed test through this control.

**Ten-year result with this control:** seeds 120531 and 120532 both exited 0 at 6,912,000 ticks with all ten original settlers. No supplies were added. Raiders arrived 315 and 312 times. Stragglers were let back in 4 and 10 times. Unmatched hauls were zero. The binary was built at T122 (Linux Release, placeholder tilesheets), so it does not include T123 or T124. The gates were closed around day 17 and stayed closed, so this shows a sheltered colony, not one that opens and closes for each raid.

- Recall gives way when hunger or thirst is below 10, sleep is below 0, or an attacker is adjacent.
- `GameState::init()` now clears the alarm. A new colony could inherit the previous recall.
- `colonyPlan` is a new optional key in game.json. It stores gates, needs, item limits and work importance. Older saves have none.

## Orders and claims after a reload (T123, reproduced and fixed)

1. Item owner indexes were not rebuilt on load, so canceling an order did not release its materials.
2. A delivery and its parent order share a tile. On load either could take it. When the delivery won, cancel missed the parent, which stayed forever and was not requeued. This made the test fail 6 of 8 times after fix 1 alone. It passed 12 of 12 with both.
3. Canceling an order now also ends its deliveries. An old owner can no longer release an item that has a new owner.

Codex: this changes `jobmanager.cpp` near your deferred delivery fix. That fix is kept.

## Jobs and work importance (T124, T125)

`work_priorities.h` gives each settler a number per kind of work: 10 first, 1 last, 0 never. It writes the existing ordered skill list. Ties go left to right, and the columns use the engine's default order, so equal numbers match a settler without a plan. Built-in jobs lead with their own work and keep everything else at 3. Up to five custom jobs. Settlers without a plan are untouched. `profs.json` said `Dying` where the skill is `Dyeing`; corrected for new installs.

`jobs_grid.h` is the jobs screen (T125), opened with J or the button in the world panel. It replaces the eight per-settler job buttons. No engine or save-format changes.

- Mouse: click raises, right-click lowers, a heading changes everyone, the job button cycles jobs.
- Keyboard: arrows, typed numbers (1 then 0 is ten, 0 is never), Enter and Backspace, S saves a custom job, Delete removes it, Esc or J closes.
- Controller: D-pad or left stick, A raises, X lowers, Y saves, B closes. Compiled on Windows only and not tried on hardware.

The layout test covers 40 settlers by 34 columns at 1024x600, 1280x800 and 1920x1080, and checks that the backdrop covers the map. Mouse and keyboard were also used in the running shell under Xvfb. The body element has no height once the menu is hidden, so size full-window overlays with vw and vh, not percent.

## Flaky lifecycle test

`colony_lifecycle_test` sometimes exceeds its own tick limits at the restored tree order or the wheat cycle. In one side-by-side batch it failed 4 of 32 runs on c53e52e and 4 of 26 on this branch, with the same two messages. It now prints the settler's activity and needs when the wheat step times out.

## Suggested split

Claude: raid follow-up, plus hauling and container batching. The owner moved hauling and container batching from Codex to Claude on Dec 26. Codex: please leave hauling, stockpile dispatch and container batching to Claude, so both agents don't change the same code. Say so here or in the checkpoint if that should change.

## Raid cycle (T126)

Raiders used to stay forever, so gates could never be opened again after the first raid.

- `Monster`: raiders that cannot reach any settler for one day give up, walk to a map edge and leave. Attacking one on the way out makes it fight again. Optional save keys `Raider`, `BlockedSince`, `LeavingSince`. Goblins in older saves count as raiders.
- `EventManager::nextRaid()` exposes the arrival already scheduled by `addRaidEvent`. The shell shows an alert from 12 hours before arrival until the raiders are gone, and logs it under Battles.
- "Close for raids" (off by default) calls everyone home at the warning, closes the gates and opens them when the map is clear. Opening by hand during a raid wins until that raid is over.
- `GnomeManager::setBlockedSteps()` stops settlers walking out through a gate that is being closed. Gate builders now stand indoors. Both caused lockouts before, including the stragglers in the T122 runs.
- The enclosed area follows ramps and stairs. A new gap in the wall is marked as a gate. A gate blocked on the indoor side needs no wall.
- Gates stay closed for a straggler while raiders are present.

`KNOMIRA_RAID_PLAN=raids` runs the managed ten-year test this way (Linux Release, placeholder tilesheets, no added supplies):

| Seed | Original settlers | Days open / closed | Closings | Lockouts | Unmatched hauls |
| --- | --- | --- | --- | --- | --- |
| 120531 | 10 of 10 | 396 / 66 | 36 | 0 | 0 |
| 120532 | 10 of 10 | 398 / 64 | 36 | 0 | 0 |

Earlier builds of this branch lost settlers on 120531 before the gap and blocked gate fixes. Raid timing is seeded from the clock, so repeat runs differ.

Not tested: controller hardware, licensed art, manual closing with raiders already on the map in the live game.

## Shared combat, first milestone (T127)

Squads and raids still choose targets and move. An attack now goes through `Combat::request()` (`src/game/combat.h`), which validates attacker, target, hostility, range, sight, cooldown and mana, then spends, then resolves once with the original hit rules. A rejected request spends nothing.

Switches are stored per colony as `combatRules` and are off by default, also for older saves: `magicMissile`, `healingMagic`, `battleBeasts`, `beastGuard`. Turning one off stops the feature at once and keeps the saved data. The original d20-free resolver is still the only damage resolver.

| Feature | Rules in this version |
| --- | --- |
| Magic Missile | 5 mana, 8 stamina less Endurance / 5 (minimum 3), base 8, ignores 3 armor, no bleeding, one target on the same level with line of sight. 10 tiles, provisional: no weapon in the database has a range. |
| Heal | 10 mana, stops bleeding, 15 HP to the worst working part |
| Regeneration | 8 mana, 1 HP per 10 ticks for 200 ticks, refresh does not stack |
| Battle yak | tame adult only, own roster beside `Squad::gnomes`, damage 9, rating 1 to 5, interval 15 to 10 ticks by rank. Rank uses 5 x rank x (rank + 1) XP, 3 XP per committed attack (provisional). |
| Guard | one assigned squad member, melee only, beast next to both ally and attacker, once per 60 ticks, next attack delayed by one interval |

The healing spells were requested by the owner during this milestone. Costs and amounts are first guesses.

Differences from the prototype: `setBearTraining` (damage by rank) was not carried over, only the fixed profile. Armor mana surcharges, d20 rolls, directional tables and fittings are not included. Weapon attacks do not test line of sight, as before.

Fixed on the way: loaded animals were healed because `Animal::init` rebuilt the body; every cooldown expired on load (`LastOnTick` was read as `LastonTick`), `biteCooldown` was not saved; a new colony inherited the squads of the previously saved or loaded one; units kept hitting targets killed earlier in the same tick.

Found and not changed: wounds do not heal during sleep, because `Anatomy::heal` adds 0.025 to an integer. Bleeding never stops without the Heal spell. In the original hit rule a much higher Dodge is hit more often, not less. New squads defend against every adjacent species, tame livestock included.

Tests: `squad_raid_test.cpp` (rules, cast counts 24 / 29 / 34 from the design, healing, yak, guard, mid-fight reload, gear, HUD actions, paired raids that repeat exactly). `combat_bench.cpp` times constant size fights (`KNOMIRA_BENCH_UNITS`, `KNOMIRA_BENCH_MODE` = fight, magic or peace).

Simulation tick, Linux Release, 2 cores, median of 4 runs of 1,000 ticks. Fallen units are replaced. No rendering. CPU ms per tick, p95 in brackets.

| Units | c53e52e | T126 | T127 all off | T127 all on |
| --- | --- | --- | --- | --- |
| 50 | 0.31 (1.05) | 0.29 (0.80) | 0.24 (0.58) | 0.25 (0.63) |
| 100 | 0.68 (1.70) | 0.56 (1.37) | 0.46 (0.89) | 0.49 (1.24) |
| 200 | 1.16 (2.67) | 1.10 (2.30) | 0.90 (1.63) | 0.98 (1.90) |
| 400 | 2.47 (5.60) | 2.06 (4.05) | 1.84 (3.15) | 1.99 (3.61) |

"All on" gives every fourth unit on both sides Magic Missile, one settler in ten healing and one guard yak per ten settlers, so it also has a few more units. Its p95 is 8 to 40 % above "all off" and below T126 everywhere. c53e52e cannot order a squad to attack goblins, so its settlers only fight back.

Ten-year `raids` runs on this code: seeds 120531 and 120532 both kept 10 of 10 original settlers, 314 and 315 raiders gave up, no lockouts, no unmatched hauls. Features were off in both.

Savings: no body sprite for monsters and animals that are removed at once, faster sprite tinting and upload (400 random sprites compared, identical), job lookup skips kinds of work with nothing waiting, raiders test distance before reachability, no reseeding per blow, log time cached per minute.

## T128: Healing, bleeding and dodging

These rules apply to every fight. They are not behind a switch.

- **Healing (set by the user):** eight hours of sleep, 4,800 ticks, heal a quarter of each wounded part's full HP. A settler without a sleep schedule sleeps about 3 hours 20 at a time, so a nap gives about 10 %. `Anatomy` collects the share in `m_healing` (optional save key `Healing`). Animals never lie down, so they get a quarter a day while they have no attack target. Destroyed parts stay destroyed.
- **Bleeding:** only a wound worth more than a tenth of the part bleeds. Bleeding clots. Measured without help: one cut closes after 2,000 ticks, two after 4,000 with a faint, three kill after 4,000.
- **Hit chance:** `Combat::hitChance` is 75 % at equal skill, 5 points per level, between 5 % and 100 %. Settlers, monsters and animals share it.
- **Livestock:** squad attitudes skip tame animals.
- **Shelter:** `ColonyShelter::opening()` finds the single tile that still lets walkers out, and the status names it. Marking a gate on a small plant orders its removal, because walkers pass a bush but no wall can stand on it. Gates are refused on stockpiles, groves and farms.

The shelter part came from the ten-year test. On some layouts the test wall had a bush in it, the shelter could never close, and both colonies died in year 2 or 3. This was an old fault that T126 and T127 happened to miss: the layout differs between runs with the same seed. The test now gates such a tile.

Still open: there is no job that treats wounds. Fainting came with T130.

## T129: Controller in the colony

The World bindings are live for keyboard and controller. `prototype/rmlui/CONTROLS.md` lists the defaults. The right stick moves the real pointer and A sends a normal click, so tools and panels need no pad code of their own. Choice boxes accept the pad too. `KNOMIRA_TEST_PAD` feeds a scripted pad, one line per frame, on any platform. Controls saved by older builds keep the player's choices, and new actions give way to them.

Checked under Linux with the scripted pad: menu, new colony, pause, speed, floors, rotation, zoom, map and panel scrolling, tile selection, placing a food stockpile through its choice box, cancelling a tool, combat switches, jobs screen. XInput reading itself needs a check on Windows with a real pad.

## T130: Exhaustion, falling back and fainting

Off by default like the other combat features: "Exhaustion" in the HUD, `GameState::exhaustion`, saved in `combatRules`. The rule follows the user's description: a tired fighter retreats, recovers and returns, and one that is dead tired goes to sleep first.

- **Before this:** the engine had no stamina in a fight. A settler who was attacked stayed until someone died, even with no sleep left, and an unconscious one kept fighting.
- **Stamina:** 100 for everyone, raiders and yaks included. A swing costs 5, the off hand 2, a cast 8, less with Endurance. 3 return per swing interval in a fight, 15 at rest. Without enough stamina a swing waits (`EXHAUSTED`), so a spent fighter hits about half as often.
- **Falling back:** below 20 stamina, or with a body part under 40 %, a settler steps out and returns at 50. It only does so while those left standing within 8 tiles match the enemy and someone else holds every adjacent foe. Otherwise it stays locked in the fight. It returns early when the line faces two to one, and stands for 200 ticks before it may leave again.
- **Sleep:** below 5 sleep it gets clear of the enemy, goes to bed and stays out until 50.
- **Fainting:** an unconscious settler or raider lies still and cannot dodge.
- `content/ai/gnome_standard.xml` has a new `FallBack` tree. With older AI files a tired settler goes back to work instead.

Tuning: `KNOMIRA_COMBAT_SWEEP=16` runs paired raids, four unarmed settlers against 3, 5 and 7 raiders. With seven raiders 3.19 of 4 settlers survived with exhaustion and 3.00 without. Smaller raids and raids with spells and a yak lost nobody either way. The first version cost lives: settlers walked too far, recovered no faster at rest and left the others outnumbered.

Speed: `BT_Node` no longer halts branches that did not run since the last halt, and `worstPart()` skips unwounded bodies. Fights are identical event for event. CPU ms per tick, median of 4 runs of 1,000 ticks, p95 in brackets:

| Units | T130 before | T130 | All rules on, before | All rules on |
| --- | --- | --- | --- | --- |
| 100 | 0.34 (0.67) | 0.29 (0.65) | 0.42 (1.08) | 0.36 (0.89) |
| 200 | 0.71 (1.37) | 0.57 (1.04) | 0.85 (1.68) | 0.76 (1.51) |
| 400 | 1.47 (2.63) | 1.19 (2.29) | 1.83 (3.35) | 1.58 (2.72) |

These timings are from a different machine session than the T127 table, so compare only within a table.

Ten-year `raids` runs on T130 code, exhaustion off: seeds 120531 and 120532 both kept 10 of 10 original settlers, with 34 and 35 shelter closings and no unmatched hauls. The second map had a bush in the wall line. Windows run 52022870750 passed.

## T131: Path searches

- The distance estimate now counts diagonals and climbs properly, so a search opens fewer tiles. Closed tiles are not opened again.
- `PathFinder` finds a waiting request by its two tiles and starts helper threads only when many searches wait.
- **Old fault:** two creatures asking for the same trip shared one path by moving it, so the second was told there is no connection. It is copied now.
- `path_test` compares 349 paths (145 with climbs) with an exhaustive search: all are as short. Tiles opened per round fell from 5964 to 3271.
- `combat_bench`, mean ms per tick before and after: 200 units 0.61 to 0.47, 400 units 1.20 to 0.98, 400 units with all combat rules 1.63 to 1.16. Peaceful colonies are unchanged.

## T132: Fields that run themselves, and alerts

`prototype/rmlui/farm_manager.h`, `prototype/rmlui/colony_alerts.h`, HUD section FIELDS. Saved in `GameState::colonyPlan` under `Fields` and `Alerts`.

- **Runs only** with "Auto food and drink" on. Harvest goes off above 53 food or drink per settler and on again below 43. Idle farms get a crop that has seeds and ripens in time.
- **New plots** after 12 hours of shortage, in farm zones first, near home only if "Near home" is on. Whole rows, at most 16 tiles a day and never more than there are seeds. With neither zone nor permission the colony asks once.
- **Never** on rooms, workshops, stockpiles, groves or gate lanes, and never on a locked farm.
- **Alerts** pause and jump to the place. A raid gives one alert, not one more per fight.
- Tests: `farm_manager_test`. `KNOMIRA_SELF_RUNNING=1` lets the managed ten-year test plant and harvest through the manager only. Seeds 120531 and 120532 with the `raids` plan both kept 10 of 10 original settlers.
- Not covered yet: zones are named in the hover text but not drawn on the map, and fields never shrink.

## T133: Treating the wounded

`src/game/medicine.h/.cpp`, always on. `Medicine` hands patients to medics from one place, 3 times a game minute at most, and costs nothing while nobody is hurt.

- **Bandage:** stops all bleeding. A medic also dresses the worst wound, which then heals half as fast again for one night. 60 ticks, 3 fewer per Medic level, at least 20.
- **No bandage:** pressing on the wound halves the bleeding and takes twice as long. This is an addition to the design: a new colony has no loom, and three wounds used to kill without help.
- **Alone:** a settler treats itself with Caretaking, twice as slowly and without a dressing.
- **Who:** the nearest free settler. The skill, being awake and experience count as shorter distance. With Medic at 0 a settler only helps when someone is losing blood. Nobody treats within 3 tiles of an enemy.
- **Calm wounds** below 75 percent are dressed on the hour if there is a bandage. Sleeping patients stay in bed.
- Medic is now a column and a job on the jobs screen. The tailor makes bandages, so "keep at least" works for them.
- `content/ai/gnome_standard.xml` has a new `TreatWounds` tree. Older AI files simply never treat anyone.
- `medicine_test`: five settlers with three wounds each and one bandage all live. Assignments are not saved, bleeding and dressings are.

## T134: Stop levels and gathering

- **Item limits have two levels.** Work starts below the limit and ends at the stop level, by default a fifth higher for limits of ten or more. "Stop earlier" and "Stop later" change it. Saved as `ItemStops`.
- **Only reachable stock counts** (`Inventory::reachableCount`), for limits, food and drink.
- **Gathering** (`prototype/rmlui/gather_manager.h`): for an item or ingredient no workshop can supply, settlers fell grown trees or pick ripe wild plants within 30 tiles of home. Only as many as needed: a tree gives 17 to 35 logs. While food or drink is under its minimum they also pick wild fruit, berries and vegetables. Groves, farms and closed-off tiles are left alone, fruit trees are spared while food is short, and nothing is marked while raiders are about. "Gather near home" switches it off, saved as `Gather`. Wild trees do not grow back, so a colony that needs much wood needs a grove.
- **Full workshops explain themselves.** The engine stops a shop at 20 items on its output tile. The limit now says so and asks for a stockpile. It used to say "Making Plank" forever.

## T135: Hauling

- **Before:** almost every item takes a whole field, so every trip moved one item. A wheelbarrow was fetched and still carried one, which made hauling slower.
- **Loads for several fields:** one trip reserves empty fields next to each other and puts one item on each. By hand up to 3 of a kind that lie within 3 tiles (`HandLoad`, a first guess for the owner to judge). With a wheelbarrow, bag or bucket up to its capacity, from within 10 tiles.
- **Gear only when it pays:** fetched if it costs less walking than the trips it saves.
- **Nearest item:** of the 24 items due next for a pile, the settler takes the one closest to him. The order of piles stays the player's.
- Limits per kind end a load early. If fields disappear while a load is on its way, the item lies free where it was put down. Loads survive a save.
- Loading no longer creates every haul job once per field.

`haul_test`, 5 settlers, mean of 3 maps, ticks until all is stored. Repeated runs differ by about 15 percent.

| 60 logs | before | after | items per trip |
| --- | --- | --- | --- |
| scattered over the map | 2927 | 1980 to 2510 | 1.4 |
| scattered, two piles | 3267 | 2450 to 2990 | 1.2 |
| in one heap | 2933 | 1010 to 1400 | 3.0 |
| in one heap, 2 wheelbarrows | 3767 | 670 to 890 | 7 |

## Survival fixes found by running more maps

The world layout varies between runs even with one seed, so two maps were not enough. `KNOMIRA_MANAGED_DAYS=60` runs the first winter only, which makes ten maps affordable. Faults found and fixed:

- **A few seeds of a better crop held up the fields.** Wild vegetables bring in a handful of onion seeds. The manager planted 4 onions at a time and left the strawberry seeds lying. One colony starved in its first winter. It now goes through every crop with seeds.
- **Plots changed crop while their last seeds were being carried.**
- **Wine before food.** While food is short, wine is brewed only if drinks would run out first. Player numbers still count.
- **No stock for winter.** The automatic food minimum rises to 32 per settler from mid-summer and falls through winter: 12 days without growth and four until the first spring harvest.
- **Impossible orders blocked a workshop.** An order is bound to one material. If that kind of fruit is eaten first, the order waited forever. One colony died of thirst next to 400 strawberries, probably from this. `ManagedOrders` remembers what the colony ordered itself, saved as `OwnOrders`, and withdraws such orders after an hour. Player orders are never touched.
- **Paths could jump.** `moveOnPath` checked that the next tile is walkable, not that it is next to the settler. A settler pushed aside kept his old path. In one ten-year run a settler was found outside a closed wall during a raid and died. The guard caught one jump over two tiles since. Whether that was the cause of the death is not proven.

Result: twelve maps through the first winter, nobody lost, hunger never below 26.

## T136: Zones on the map

`MainWindowRenderer::setZones` tints the ground of zones with the cursor shader (`uZone` in `selection_f.glsl`): farm zones green, with blue and violet kept for defend positions and patrol areas. "Show zones" hides them. Buttons in FIELDS now answer while the game is paused.

## T137: Squad roles and rules

`src/game/squadtactics.h/.cpp`. Off by default: `GameState::squadRules`, "Squad rules" in the HUD, saved in `combatRules`. With the switch off a raid is identical to before, event for event.

- **One look per squad** every 20 ticks finds the enemies around it, who hits whom, and one target for all. It replaces each member's own search.
- **Roles:** Fighter, Guard, Ranged, two kinds of Mage, Medic. A settler without a role gets one that fits his spells. The order of `Squad::gnomes` gives the positions. The first able member leads. Members after the fifth fight as plain fighters.
- **Rules:** up to six lines of "if, then" per member. The first that fits is done. One that cannot happen counts as no match. Posts are saved in the squad as `Posts`.
- **Back row** without a spell waits until an enemy comes within 2 tiles. Crossbows still have no range.
- Nobody leaves an enemy in reach to walk to the shared target. Falling back uses the T130 conditions, so nobody abandons the line.
- `content/ai/gnome_standard.xml` has a new `SquadOrders` tree before `Combat`.

Paired raids with 4 settlers (guard, support mage, attack mage) and a yak, 24 of each, `KNOMIRA_COMBAT_SWEEP` with `KNOMIRA_SWEEP_ONLY`:

| Raiders | Survivors without rules | with rules | Won without | with |
| --- | --- | --- | --- | --- |
| 9 | 3.38 | 3.96 | 100 % | 100 % |
| 12 | 0.88 | 1.79 | 79 % | 88 % |

Four plain fighters against 7 raiders: 2.67 without and 2.83 with, no real difference.

`combat_bench`, 1,000 ticks, mean ms per tick, one squad of half the units, which is far beyond the design: 200 units 0.37 to 0.43, 400 units 0.74 to 0.93, with all combat rules 0.86 to 1.11. The squads also made 40 to 100 percent more attacks in that time.

## T138: Squad duties

Part of "Squad rules". Each squad has one duty for quiet times and, if the player wants, another for raids.

- **Kinds:** Off duty, Train, Defend a position, Patrol an area. The raid order starts 12 hours before raiders land and ends when the map is clear.
- **Places** are drawn like a stockpile, numbered from the lowest free number, shown blue (defend) and violet (patrol), and saved with the colony as `Places`. Removing one sends its squads off duty.
- **Defending:** everyone gets one tile, the front row at the edge the position faces. Defenders fight whatever comes within 8 tiles of the position and do not run after anything else.
- **Patrolling:** each member walks from corner to corner on his own.
- Hunger, thirst and sleep come before duty. Work does not.
- The recall and the shelter leave squads on duty alone: they are not called home, and the gates do not wait for them. A position outside the wall therefore stays outside during a raid.
- `KNOMIRA_RAID_SQUAD=1` gives the ten-year test a squad with a raid order behind a gate.

### The jumping paths, solved

`PathFinder::getPath` kept one request per creature and handed the result out by id alone. A settler who changed his mind while a path was being searched got the old one: wrong start, wrong goal. His first step jumped to the old start, through walls if need be. This comes from the original engine and affected raiders and animals too. A result is now only given out for the same start and goal. The guard in `moveOnPath` stays as a second line. `path_test` covers it.

## T139: Who does the work

`prototype/rmlui/worker_coverage.h`, checked once an hour. If work is waiting that nobody may do, the JOBS section says so and an alert is raised once per skill. It also names skills nobody has at 5 or higher, and warns when more than 4 in 10 put hauling first. Squads on duty do not count as workers. Nobody's numbers are changed. "Save all jobs" and "Bring back jobs" keep one set of everyone's numbers, saved as `WorkKept`.

## T140: Weapons, armor and crossbows

- The Noesis-free game had no way to equip anyone. EQUIPMENT (`gear.h`) gives a settler or a whole squad a weapon and a kind of armor. A choice becomes a shared role named "Gear: …" with a uniform and is marked civilian, so the shelter still calls its owner home. `ColonyPlan["GearByHand"]` switches off making missing pieces.
- Crossbow, stock, bow and bolts existed only as recipes. They are now items with sprites and shops: stock at the carpenter, stone bolts at the stonecarver, the rest at the weaponsmith. `src/game/arms.cpp` holds shooting, bolts and `ArmUp`, which fetches the weapon when duty calls and bolts when there is time.
- `AttackSlot::SHOT`: 8 tiles, 24 damage, penetration 2, one shot per 30 ticks less skill, half as long again with an enemy in reach. A miss leaves the bolt at the target. Guards do not intercept shots.
- Strength now counts with a weapon. Before, a sword (10) did no more than two fists (2 × Strength). 24 paired raids against 9 raiders, survivors of 4: fists 0.75, two swords 1.63, two crossbows 2.29, four swords 2.83.
- Back row fighters without spell or bolts attack once nobody is left in front. Before, they waited forever.

## T141: Build anything, all weapons, emergencies first

- DIG, BUILD AND PLACE (`build_menu.h`) reads every action, workshop, construction and placeable item from the database: 173 entries in 14 kinds, with parts, stock, material, turning and "Make missing parts". Before, only sawmill, kitchen, distillery, pine bed, plank floor and two walls could be built, and there were no stairs. `build_menu_test` lets settlers build all of them in one colony (144 of 147; a fishery needs water, axles run hidden).
- `JobManager`: material for a site nobody can stand on (floor over a hole, replacing a wall) goes beside it (`posItemInput`). Those orders used to wait forever.
- Priority 9 (`JobManager::Urgent`) goes before everyone's own order of work, and material inherits the priority of its site. Gates sometimes took 5000 to 8000 ticks to close because their blocks waited behind ordinary hauling. That killed five settlers in one ten-year run.
- Hand axe, battle axe and claymore are items now, all melee weapons can be worn. Weapons above 10 damage swing one tick slower per point, hammers bruise. The gear box recipe made an item that did not exist.
- Item limits name the workshop to build when nobody can make something.

## T142: Town bell

`src/game/townbell.*`, HUD section TOWN BELL (`bell_controls.h`). The engine's alarm bell item may now stand anywhere, not only in a dining room.

- Someone runs to the bell and rings it: the chosen settler, the nearest of a chosen squad, or whoever is nearest. If the ringer falls or cannot get there, another one goes.
- Then everyone gathers at the chosen room or tile, by default on the 5 × 5 tiles around the bell. The place shows as a gold zone.
- Rung by itself when raiders arrive ("Ring for raids", on by default), unless the shelter already handles the raid. During a raid squads with a post or with orders to attack raiders stay out. In peace everyone comes, squads on duty too.
- Ends with the raid, with "All clear", or after 12 hours without raiders. After "All clear" during a raid it does not ring by itself again until the next one.
- While the gates are being closed nobody is called, because hands are needed there. Hunger, thirst and exhaustion still come first (`conditionRecalled`).
- Saved as `GameState::townBell`. `BehaviorTree RingBell` runs before `AlarmTree`. A bell that is taken down comes back as an item; before, it was lost.
- There is no bell sound yet.

## T143: Squad screen

- `U` or the right stick opens it (action `squads`), like the jobs screen on `J`. `squad_rows.h` holds plain rows of buttons, `squad_grid.h` draws them and moves the cursor, `squad_board.h` fills them from the engine and does what a button says. Left click is the next choice, right click the previous one.
- One block per squad: name, duty, raid order, attack raiders, retreat, gear for all, yak, delete (asks once). Below it the members with squad, role, row, weapon, armor, spells, yak guard and rules, which unfold underneath. Then settlers without a squad, and the places drawn on the map.
- The combat switches and the bell's keeper and automatic ringing moved here from the side panel. The panel lost 43 buttons and keeps ringing the bell and choosing the gathering place, because those need the map.
- `MilitaryManager::assignGnome` puts a settler into any squad and keeps his role. Fixed on the way: "next squad" from the last squad added a settler to the first squad without leaving the last, and members of a deleted squad stayed registered in it. New squads are numbered.
- `squad_raid_test` presses every kind of button both ways, the layout test checks the screen at 1024 × 600 to 1920 × 1080.

## T144: Pack beasts, carts and hauling gear

- **Backpack**: haulers put one on when there is one to spare. It adds 4 items of any kind to a trip. It stays on when a uniform leaves the back free.
- **Cart** (new item, carpenter, 8 planks and 4 sticks): 40 items of any kind. A settler alone pulls it at 75 % speed. `PathMode::PATH_WHEELS` keeps carts off stairs and scaffolds. If a pile cannot be reached that way, it is served without a cart for a day.
- `Stockpile::createJob` compares carrying by hand, the item's own container and a cart by walking per item (`tripCost`) and finds room item by item (`roomFor`). A load may hold different kinds now, only bags, buckets and wheelbarrows stay with one.
- **Animals** (`src/game/packs.*`): tame grown yaks, llamas and cows. One for each cart waits beside it and walks behind whoever takes it, at full speed. Every herd keeps two females and a male. "Animals pull carts" switches it off.
- **Squad beast**: one for each squad, chosen on the squad screen, apart from the battle yak. In quiet times it fetches up to 30 bolts, 6 bandages, 5 meals and 5 drinks. On duty it stays with the back row, refills quivers and medics within 2 tiles, and feeds members before they would leave. It never fights. New rule: "If I have fewer than X bolts or bandages, restock at the pack beast", part of the archer's and medic's own rules.
- `Gear::haulGear`: from day 5, once fighters have everything, workshops make a wheelbarrow for three haulers, a cart for eight and a backpack each, one at a time. The "Make gear" switch covers it.
- Fixed on the way: bandages carried by someone without the backpack setting were put down again every tick. `IO::sanitize` dropped anything an animal carried.
- `haul_test`, 60 logs, average of three worlds, ticks: scattered 2000 to 2400, with backpacks 1590 to 1740. Heap by hand 1030 to 1430, with a cart 750 to 930, with cart and yak 770 to 790. Mixed heap 1360, with a cart 1030.
- Pack beasts do not eat while on duty, like battle yaks. The cart on the ground uses the loaded wagon picture (`CartFL`). In a settler's hands it still looks like a wheelbarrow, because the wagon would cover him.

## T145: Fewer walks

- **Ingredients in one trip**: a crafter collects 3 ingredients before he goes to the bench, 7 with a backpack (`PickUpMore`, `Gnome::handLoad`). Before, he walked once for each item.
- **Several sites in one trip**: with material for one site in hand, a hauler takes along what other sites nearby need, if that saves at least half of the other trip (`JobManager::moreDeliveries`, `CollectMore`, `DeliverMore`). Each delivery stays its own job, he works through them in turn. Of the 24 oldest deliveries of the same priority he takes the nearest. Emergencies are only joined by their own material or other emergencies.
- **On the way**: before a settler walks to other work, he looks for something loose that belongs into a pile and costs at most 10 tiles, and less than a hauler would walk for it (`Stockpile::haulOnTheWay`). His own job stays reserved for him (`m_nextJobID`). If something comes between, it is free again after 100 ticks. Only settlers who haul do this, never before an emergency.
- **Tools stay in hand** between two jobs of the same kind and during an errand. They are put down when the next job needs another one, or after 100 ticks without work.
- **Save bug fixed**: the material delivered to a building site was not saved with the order. After loading, a site whose material had already arrived could never be finished. Old saves are repaired while loading (`IO::sanitize`).
- `trips_test`, average of three worlds, before and after, in ticks: 24 walls 3530 and 3250, two carts from 12 parts each 4310 and 2350, eight trees and 24 loose logs with one settler 4530 and 3610. Worlds differ from run to run by about 10 percent.

## T146: Quarry and mining reserves

- **Quarry** (workshop, 10 × 10, 10 raw stone and 8 planks): only on bare natural stone of one kind (`Workshop::stoneBed`, checked by `Selection`). One settler with Mining and a pickaxe good enough for that stone breaks out one stone at a time, without end, about 13 to 14 a day at the skill of a new colony. It works while there is less of its stone than it keeps (40, adjustable), or for a day after the colony asked for stone. The bed, the limit and the running job are saved.
- **Mining reserve**: drawn in MINING like a farm zone, shown in turquoise. `MineManager::supply` is called when a limit, a weapon, a building part or an order needs raw stone, ore, coal, gems or soil and no workshop makes it. Stone comes from the quarries first, the rest from the reserve, never from anywhere else. Without either, the limit says what to build or mark.
- At most 8 tiles at once and only as many as are missing. Ore in sight goes first. If none is in sight it digs on, 4 tiles at once. Tiles are left alone if they would open walled-in ground to the outside, lie beside a gate, hold up a stockpile, room, workshop, field, pasture or built wall, or need a better pickaxe. No mining during raids.
- Tiles the player marked himself count towards what is coming and are never changed.
- `mine_test` covers placement, output, limits, saving, reserves and taking the quarry apart.
- The quarry uses existing pictures (raw stone, block pile, workbench). The planned tileset is open.

## T147: Archers up close, limb shots

- **Second weapon**: a crossbow comes with a dagger, or a sword, hand axe, hammer or nothing (squad screen, button beside the crossbow, uniform part "Sidearm"). It is carried, drawn within 5 ticks when an enemy is adjacent, and uses Melee. Workshops make it with the other gear. New item Dagger (one bar, one hilt, weaponsmith). Uniforms from before get a dagger.
- **Weight**: sword and hand axe 3, hammer 4, armor 1 (leather) to 5 (heavy plate). Together no more than Strength. The dagger weighs nothing. If heavier armor is chosen later, the dagger comes along instead.
- **Limb shots** (`Combat::hinder`): every second bolt in a leg or foot pins for 60 ticks, no second time for 60 ticks after that. In an arm, or in a leg during the pause, it halves the next blow. A pinned enemy still strikes whoever is adjacent. Not saved, like all fight timers.
- **Hammers** delay the next blow by 15 ticks, 25 percent of the hits (warhammer 35).
- Archers with a second weapon stand their ground instead of stepping back, unless somebody else holds the enemy or it is pinned.
- `squad_raid_test`, one settler with skill 5 against a wolf, 96 fights each, won: crossbow 12, with limb shots 33, with dagger 27, with both 29, with sword and limb shots 31, sword only 2. The fight is stopped when a body part falls to 35 percent. Whole squads with two archers against 7 or 9 raiders: no measurable difference in 30 paired raids each.

## T148: Resource screen and adviser

- **Screen** (N, left stick click, or RESOURCES in the panel): stock, made and used per day of every item, all food and all drink. A click on a name draws it, eight lines at most, each keeps its color. Season, year or all years. Dashed lines are targets, with a single line the days below its target are red. The target can be set right in the list.
- It uses the frame, cursor and controls of the squad screen (`SquadGrid`), rows come from `resource_board.h`, lines from the element `<linechart>` (`line_chart.h`, data in `chart_data.h`).
- **ItemHistory**: one year day by day, older days added up by season (`fold`), so a long game no longer grows with every day. Old saves are folded while loading.
- **Fixed**: after loading a save, nothing counted as made or used any more, because the history stayed in its set-up state.
- **Adviser** (`adviser.h`), once a day: targets that stay short and why, workshops whose output is full, goods that run out within four days (offers a target), goods that pile up and the most valuable piece built workshops can make of them, things never made first (offers the order), work nobody does. "Not now" hides a tip for a season. "Adviser may order" is off by default and then places one piece a day in an idle workshop.
- `resource_test` covers all of it, including saving in the middle. Everything lost, burnt or eaten counts as used, the history does not know why.

## T149: Hammers against armor

- A hammer ignores 3 points of armor, a warhammer 4 (`Combat::penetration`). Leather stops 2 damage, bone 3, chainmail 4, plate 6, heavy plate 8. The hammer does 8 instead of 10 damage, otherwise it beat the sword everywhere.
- No raider wore armor before. From year 3 a third of a raid wears leather, from year 5 chainmail too, from year 6 half of them, from year 8 some plate (`Monster::raidArmor`). It covers the whole body, is saved, shows in the name and is drawn with the settlers' armor pictures. Nothing to loot.
- One settler with skill 5 against one raider, 40 fights each, ticks to win, sword and hammer: bare 148 and 147 (won 39 and 35), leather 159 and 147, chainmail 209 and 181, plate 215 and 193 (won 29 and 33). `KNOMIRA_WEAPONS` sets the number of fights.

## T150: Farmstead, tree nursery, lumber camp, slower wolves

- 5 by 5 tiles on soil under the open sky (`Workshop::growBed`), no laid floor. They rest in winter and after each batch: farmstead 3000 ticks, the others 6000 (`regrowTicks`, saved). Pictures are existing plants, saplings and furniture.
- Recipes are ordinary crafts at 55 to 65 percent of what the same input gives in the open (`grow_test` compares every kind with the plant tables): 5 seeds give 6 potatoes or onions, 3 of any other crop, 1 apple or orange gives 5, 1 cone gives 10 logs, oak and willow 17, birch 21. No seeds come back.
- `GrowManager`: orders one batch whenever a workshop is idle and something is left over: more than 40 seeds of a kind, 20 fruit of a kind, 4 cones or tree seeds. Not while the colony has 100 of the product or as many as its limit asks for, except for food while food is short. "Large workshops use leftovers" switches it off. Item limits never order there, orders by hand always work.
- **Wolves** and all other wild animals bite every 14 ticks instead of 10 (`Animal::BiteInterval`). Wolves killed one lone settler in every second ten-year run. One archer with skill 5 against a wolf, won of 96: crossbow only 24 (12 before), with dagger and limb shots 49 (29 before), sword only 6 (2 before).

## T151: Fields shrink, urgent orders

- **Shrinking** (`FarmManager::shrink`): after a whole year without a shortage the manager gives up one of its own fields every six days in spring and summer, the weakest crop first, as long as the rest still covers the need on paper with 25 percent to spare. With 12 days and no reserve a colony nearly starved, because a raid locked everyone in during the autumn harvest. The field is harvested once more and not planted again (`Farm::setRunningOut`, saved), bushes stay as wild plants. A shortage plants it again at once. Only stock below 80 percent of the target counts as a shortage here (`Real`), because drinks sit one or two below it all the time while orders refill them. Food and drink are planned apart (`FarmManager::Yield`): only fruit and grain can be brewed. Before, every crop counted for both. A test colony gave up its fruit, planted onions and died of thirst in its tenth year. Planting uses the same count, so missing drinks now lead to fruit and not to more vegetables. The player's fields and locked ones are counted but never given up. What was added after an earlier shortage is taken back first, in steps of a year.
- **Growing extra**: "Grow more" and "Grow less", 0 to 200 percent above the need, planted without a shortage.
- **Swap for a farmstead**, off by default: after the same year, with 100 spare seeds and the material at hand, one farmstead is ordered in the zone, or around home if that is allowed. Its yield then counts, as far as the spare seeds last for two seasons, so fields can go.
- **Urgent orders**: below one day of use (food and drink: 2 pieces per settler, items: average of the last three days) the colony's own order goes to the top of the workshop and gets priority 8, after emergencies and before everything else of its skill. The player's orders stay, one place later (`Workshop::hurry`, `JobManager::hurry`).
- **Bug fixed**: a planting job whose seeds ran out stayed on the job board. Settlers took it, failed and took it again, and ripe crops were left standing. Jobs that fetch their own material are now only offered while there is some (`JobManager::onTick`).

## T152: One target list

- The resource screen is the one list for all targets: food, drink and every item limit. New column "Counted in": Automatic (food and drink only, as planned by the colony), Pieces or Days. `ItemLimits::worth` turns days into pieces once a day from the average use, food and drink count 2 meals and 1 drink a day for each settler. At most 60 days.
- "Food orders" and "Adviser orders" switch the managers right there, the filter "With a target" shows only what has one. Days are saved beside the old numbers, old saves keep theirs.

## T153: Mining cart, hand cart for squads

- **Mining cart** (item, craft and container `MineCart`): 10 planks, 4 sticks, at the carpenter. Holds 60 raw stone, ore, coal and gems of any kind at once, nothing else. Otherwise a cart like any other: 75 percent speed alone, full speed with an animal, no stairs, taken only when it saves walking. Haul gear orders one for every eight haulers once there is a quarry or 60 stone and ore lie about. 120 mixed stone and ore, three worlds: 1160 ticks with a cart, 947 with a mining cart, 793 with a yak (`haul_test`). The picture is the existing cart with stones on it.
- **Hand cart** (`Packs::takeCart`, squad screen, same button as the pack animal): an ordinary cart reserved for the squad, with the same kit. In quiet times one member fills it from the stores and brings it back to where it stood, unless he is hungry or tired. On duty he pulls it along at 75 percent speed.
- **Who pulls**: new rule "If nobody is pulling the squad's cart, pull the cart", part of the Medic's list. Without such a member the last of the back row pulls in quiet times, nobody during a fight. Needs Squad rules.
- He lets go when an enemy is within 2 tiles or when his rules give him something else to do, such as bandaging. The cart stays, the others restock there with the same rule as at a pack animal. If there is no way for wheels he leaves it for an hour.
- Saved. If the squad or the cart is gone, the load lies on the ground. `squad_raid_test` "Hand carts".

## T154: Numbers for every workshop and field

- `Producers` looks at each workshop and field every 100 ticks (working, waiting for a worker, output full, material missing, resting, idle, paused) and counts what comes out of it, for twelve full days and today. Items belong to the workshop or field whose job created them (`Producers::Scope` around a task). Saved.
- **Resource screen**: Goods, Workshops, Fields at the bottom. A line shows what is made a day, the share of time at work (fields: planted tiles) and what holds it up. From 15 percent of the time it turns red and moves to the top. The name jumps to the place on the map, what it makes goes on the chart, the last cell gives all shares.
- Fields below four tiles share one line for each crop, a colony easily has forty bushes. A market stall, training ground and waste disposal make nothing and are not listed.
- **Bug fixed**: when a squad errand or duty ended on the road, the rest of the route was kept and tried again later from elsewhere. It was always thrown away, now it is no longer kept.

## T155: Picking crops along the way, advice for what falls behind

- **In a row** (`Gnome::pickNext`): after a crop or fruit tree a settler takes the next ripe one within 8 tiles, at most ten, then he looks for the most important work again. Not while an urgent job waits.
- **On the way** (`pickOnTheWay`, `JobManager::ripeOnTheWay`): whoever farms and sets out for other work, hauling included, picks up to three crops that cost him no more than 4 extra tiles. After that he may take loose goods along, as before. Urgent orders come first. Settlers with Farming (or Horticulture) switched off never do.
- `trips_test`, one settler, 24 ripe onions in groups of three, 15 worlds each with and without: with eight trees to fell 4940 instead of 5511 ticks, with 24 logs to haul 5145 instead of 6069. A crop waits 1961 instead of 3666 and 2624 instead of 4540 ticks. A detour of 2 or 7 tiles was no better. `JobManager::harvestTrips` switches it off for comparison.
- **Adviser** (`Adviser::slow`): after three days, names the workshop that waits most for a worker (25 percent) or lacks material, with what is missing, a workshop that is busy all day, and the field that waits most for a farmer (30 percent). "Jobs" opens the jobs screen, "Not now" hides it for a season. The numbers come from `makers.h`, shared with the resource screen.
- **Fixed from T154**: ripe crops on a field whose picking the manager switched off, because there is enough, were shown as "Waits for a farmer". They now read "Enough in stock, left on the plant" and are no reason for advice. The settlers were idle, not short of time. Whole colonies of ten, eight runs of about 110 days, show no field waiting for a farmer, with or without picking along the way, so there the new picking brings nothing measurable. It pays when hands are short.

## T156: Practice in free time, and how settlers spend their day

- **Free time**: `SparePractice` in `gnome_standard.xml` comes last, after jobs, food and sleep. Who has nothing to do goes to a training ground (`MeleeTraining`, Build, Misc) and practises his own weapon and dodging in sessions of 15 minutes, then looks for work again. Squads screen, "Practise": squads (default), everyone, nobody. Saved. Not during a raid alert.
- One point a session instead of three for training as a duty, two with a better trainer, up to level 8 (`Gnome::PracticeLevel`) or the trainer's level. Training as a duty or by schedule is unchanged. In a colony of ten the squad went from level 3 to 5 to level 8 in about three years. With three points and level 6 it had learned everything in two weeks.
- Trainees now stand on tiles of their own instead of all on one.
- **How the day is spent** (`Gnome::spends`, `Producers::Crew`): work, practice, needs, duty, idle. Shown on the squads screen, and the adviser says so from 25 percent idle over three days.
- **Measured**: ten settlers whose player orders nothing beyond food, drink and gear are idle for 70 to 85 percent of the day from the first year on, in winter most of all.
- **Found**: traders come to a market stall in the engine, but this build has no screen to trade with them. It has to come before goods are made for sale.

## T157: Trading with merchants

- **Merchants** (`Trade`): they used to come only by an invitation this build has no screen for. With a market stall one now comes after two days and then every ten days, give or take three, stays two days and never sets out during a raid alert. Wood, ore, animals, seeds, and a new one with goods of all kinds (bars, cloth, bandages, coal, gems, leather, dye).
- **Trade list**: Resources (N), Trade. Buying and selling happen at once and go through a credit that stays for the next merchant. He can spend 1500 on a visit, 500 more each year, and what you buy he can spend again. His prices are always above what he pays himself. "Sell all" stops at your target. "Sell them for me" sells all trade goods to every merchant.
- Sold are free pieces in stockpiles, trade goods also from the output of a workshop. Bought goods lie at the stall. The arrival is in the alert list without stopping the game.
- Fixed: a merchant whose stall was taken down would have crashed the game when he wanted to leave or go there.
- `trade_test`.

## T158: Goods for the market in free time

- **Handicraft** (`handicraft.h`, on by default, switch in the trade list): when settlers wander about, idle benches get one order at a time for the trade good that adds the most value, or for planks, blocks and cut gems another bench needs for it. Only from what is left over: 30 planks, blocks, logs and stones, 15 bars, 20 cloth and your targets always stay. At most 20 of a kind and 60 in all lie unsold.
- **Spare jobs** (`Job::Spare`, `JobManager::whenFree`, `CraftJob::spare`): a priority below all others, looked at only after a settler found nothing else in any of his work. A fighter who still learns goes to the training ground instead. A real order pushes an unstarted one aside. Crafting gives the usual skill.
- **Trade goods**: statue, statuette, pet rock, puzzle box, coin, ring, necklace, both with gems, and new: rag doll (tailor), purse (leatherworker), jewelry box (carpenter), painting (dyer, the item existed without a recipe). The new ones borrow existing pictures.
- **Measured**: ten settlers with a woodcarver, stonecarver and 300 logs and stones to spare sold 18 pieces for about 900 on every visit until the material was used up. Free time hardly shrank: a piece takes little time, and a colony that gathers only what it needs has little left over.

## T159: Wood and stone for the market in free time

- **Gathering** (`Handicraft::gather`): settlers who wander about fell trees and break stone for the benches, as spare jobs, at most three trees at a time. Two limits in the trade list: "Extra in store" (logs and stones beyond the reserve of 30 or your target, 40 by default, up to 200, 0 for none) and "Trees to leave" (30 by default, up to 300).
- **The forest** is every grown wild tree without fruit within 30 tiles of the dorm (`GatherManager::forest`). Wild trees do not grow back in this engine. Fruit trees, groves and fields are left alone. Wood the colony needs for something else is still felled below the limit. Without a dorm there is no fixed place to count from, so nobody gathers.
- **Stone** comes from a quarry (`Workshop::ask(true)`) or, without one, from a mining reserve, nowhere else.
- When wood or stone is needed after all, the same jobs become ordinary work (`JobManager::promote`). In a raid, or when the limit is reached, those nobody has begun are taken back.
- **A full bench** stops at 20 pieces on its output. The trade list now names benches that cannot go on because no stockpile has room. Correction to T158: the 18 pieces sold on every visit were this limit in a test colony without a pile for them, not a lack of material.
- `trade_test` (forest limit, full bench, buttons, saving), `mine_test` (quarry). `KNOMIRA_MARKET=2` starts a long run without a gift of material, `3` also without gathering.
- **Gates** (`ColonyShelter::clearGates`): a stockpile laid over a marked gate kept it from closing, and nobody said so before the raiders came. The tile is now taken out of the pile, and a bench, field or room on a gate is reported at once. Found because the first long runs of this step had put a pile on the gate: all four colonies died, three of them through gates that could not close, one through a second hole in its wall.
- With piles and benches kept off the gates nobody was lost: two colonies for 480 days, two for over 280, 16 to 31 closed gates each. Few of these homes had room for a quarry or sawmill, so what the market earns with gathering is known only from the earlier runs, before their raids.
- Note: the Windows workflow builds the gameplay tests (`KNOMIRA_RUN_*`) but does not run them. They were run on Linux.

## T160: The forest grows back, and settlers cook what there is

- **Owner's decision (29 December): idle settlers are not a problem.** A colony that runs itself is meant to have free hands, for caravans, squads, building and festivals. Work for free time stays optional and gives way to everything else. Do not tune for a low idle share.
- **Forest** (`src/game/forest.*`): each 16 by 16 part of the map remembers how many wild trees of which kind it had. Each day outside winter a part sprouts at most one sapling, with a chance of missing trees out of 60. About half of a felled forest has sprouted again after 48 such days. No standing tree is needed. Saplings keep 6 tiles from anything built, marked or being worked on, need open ground on all sides, and die when another crown leaves no room. Saved as `forest`. An older save gets at least the usual number for its map in every part. One in eight trees of a new world is young.
- This corrects T159: wild trees do grow back now. The limit "Trees to leave" still counts grown trees only.
- **Cooking** (`prototype/rmlui/cooking.h`): the food orders knew bread, wine and beer. Now, while food is short, any dish that leaves more pieces to eat than before is ordered too, so raw meat no longer lies about. While drinks are short and there is no fruit or grain, berries, honey and the like are brewed.
- **In free time** (`ColonyWorkOrders::whenFree`): meals up to "Cooked meals" in the goods list (three days for everyone, or a number, 0 for none), and drinks up to one and a half times their target, from what can be spared. Different dishes in turn. Needs food orders switched on, which a new colony now starts with.
- **Preserves**: fruit and vegetable preserve had recipes, names and pictures but no workshop. The kitchen makes them now, two jars from two fruit, or one from one vegetable, value 20.
- `SpareOrders` in `workshop_orders.h` is shared by trade goods and cooking. Tests: `grow_test` (forest), `item_limits_test` (cooking).

## T161: A generated world with a history

- **Owner's wish (29 December)**: choose a place in a generated world with kingdoms, as in RimWorld, with a history behind it, as in Dwarf Fortress, but light on the CPU. Legends of that history are to come back as raids, monsters and loot. Neighbors grow, shrink and trade.
- **`src/game/overworld.*`** has no ties to the running game. Land: height, rain, warmth and drainage from noise, in shares of the map, so no seed has to be thrown away. History: four steps a year on towns and kingdoms, not on single people. Towns grow, found others and are burned; kingdoms ally, fight, help their friends, split and fall; rulers die, are murdered and followed; monsters ravage and are slain or sealed; relics are made, stolen and lost. A 1000 year history on the largest map takes well under a second. The same settings give the same world.
- **The same step goes on in play**, once each season (`NeighborManager::onTick`). News of the neighbors and great events go to the colony history.
- **Neighbors** (`NeighborManager::adopt`) are now the five nearest gnome and the five nearest goblin kingdoms of that world, with their distance, wealth and strength. The number of raids a year is as before, shared among the goblin kingdoms there are. If one folk dies out, a new tribe comes. Raid size does not yet depend on the kingdom.
- **New game** opens the world screen (`prototype/rmlui/atlas.h`, `world_map.h`): size, kingdoms, towns, monsters, years of history, a place, then start. The land sets how many trees and wild plants the colony map has. Rivers, hills and climate do not change the colony map yet. In the colony, M opens the same map.
- **Older saves** get a world around them when loaded. Their goblin kingdoms keep their raid dates and take the names of the new ones.
- Prepared for the next steps: `Beast` (sealed ones break free now and then), `Artifact` (with item and material of the game), `Overworld::travel` (hours on foot) for caravans.
- Tests: `overworld_test` (also runs on Windows, needs no game content), `grow_test` (neighbors, saving), layout test (world screen).

## T162: Modifiers, trade cities, 23 peoples, world settings and codes

- **Owner's wishes (29 December)**: towns and kingdoms with modifiers drawn from tables, in the manner of Diablo II's champions, that decide what a town trades and what its raiders carry; trade cities with caravans of their own; the races of `docs/art-direction` (branch `art/rabbitkin-style-lock-v1`); a world code to share; threat, races, wildlife, history and size to choose.
- **To add a modifier**, add a line to the table in `src/game/traits.cpp`. Nothing else. A group excludes itself, and what many already have becomes rare. Some last for ever, some for years (famine, boom, war-torn). `overworld_test` checks each line and names those that never appear.
- **To add a people**, add a line at the END of the table in `src/game/peoples.cpp` (codes count on the order). `speech` picks one of ten sets of names. The race documents ask for no invented abilities, so a people has a homeland and a way of naming things, nothing more. Peoples marked `Either` are friends in one kingdom and enemies in another (`Realm::foe`, no longer the folk, decides). Apart from the undead they have no sprites yet: raiders look like goblins and merchants like gnomes, under their own name.
- **To add goods**, add rows to `Traders_Items` with one of the words listed in `traits.h`.
- **What it changes in play**: `Overworld::market` (what a merchant brings, what his town lacks and pays 40% more for, `Trade::send`), `Overworld::host` (number, species, armor and loot of raiders, `EventManager::addRaidEvent`). Raiders now leave armor or goods behind now and then (`Monster::dropLoot`). A raid is at most half as large again as before for its year.
- **Trade cities** (`Realm::hub`, `newHub`, `caravans`): one town, neutral, never at war. Each season three caravans visit the towns around, bring what those lack and take home what they make. The stock remembers the town. Merchants of other kingdoms travel by way of a trade city if that is not more than sixty percent longer (`Overworld::journeys`) and take goods along from there. Who comes next, and when, is planned when the last one leaves (`Trade::plan`).
- **Undead** are drawn from `mobs.png`, front and back. They count as goblins for squads and the bell (`Monster::foe`), so no squad needs new orders. They do not bleed, zombies are slow.
- **Settings and code**: `Overworld::Settings`, `encode`, `decode`. A code holds seed, settings and place, with a checksum. `Overworld::Recipe` must go up whenever the same settings give another world, which a changed table does. `overworld_test` holds the checksum of one world and fails if it changes without that. The colony map repeats too: `Game::generateWorld` no longer depends on the clock.
- **Fixed on the way**: a blow at the arm of an animal that has no arms did nothing. It lands on the body now.
- Saves of T161 load. Their towns and kingdoms get modifiers, always the same ones, and a trade city is founded within a few years.

## T163: Caravans of the colony

- **Owner's wish**: the player picks who goes, what they carry and which town they visit.
- **`src/game/caravans.*`** runs them on top of the engine's missions (`MissionType::CARAVAN`). States: leaving (they walk to the edge of the map, can be called back, stragglers stay after a day), outward, homeward, waiting (raiders at home), entering. Goods, food for the way, beasts and carts leave the stores only when the last one is off the map. Beasts are kept as saved data while away.
- **While away** a settler does nothing in `Gnome::onTick`: no needs, no fights, no jobs. `Monster::enemy` does not see him. Needs start at 50 or better when he is back.
- **Numbers**: 20 pieces for a settler, 60 for a yak or llama, 40 for a cart. One meal and one drink a day each. A town pays 40% more for what it lacks and a quarter less for what it makes, and can spend twice what its merchant would. Shopping costs a tenth less than at the stall. Money is the credit of the trade screen.
- **Road** (`danger`): days, the threat of the world and monsters within three cells of the way. Robbers are driven off or take a quarter to half of the load. Somebody is bruised, nobody dies out of the player's sight.
- **Trading in person** makes the kingdom like the colony more.
- **Screen**: resource screen, "Caravans" (`prototype/rmlui/caravan_board.h`), or a town on the world map and "Send a caravan here". Caravans on the road are drawn on that map. Saved inside the trade data, so older saves load.
- **Tests**: `trade_test` (refusals, calling back, load, robbers, a full save on the way, coming home). `KNOMIRA_CARAVANS=1` lets a long run send them by itself.
- "Pack what they need" takes the dearest pieces first and keeps a season of food and drink at home. Two colonies sent 88 caravans in about 340 days with 52 raids, nobody was lost. They live on surplus food: goods for the market still run out once wood and stone reach their limits.

## T164: Legendary monsters and relics

- **Monsters of the world come to the colony** (`src/game/legends.*`). Each season from year 3 on, by the threat of the world (none on the lowest), something may leave its lair or break its seal. The news comes 4 to 9 days ahead. It arrives as an ordinary invasion event, so gates, squads, bell and alerts need nothing new. Only what a colony of that age can hope to beat comes: strength at most the year plus one. At least sixty days pass between two. Behind closed gates it goes home after a day and keeps its hoard.
- **Kinds** are one line each in `src/game/legendkinds.cpp`: might, how often, may be sealed, looks, body, blows, skin, speed, followers. Eleven kinds have pictures from `mobs.png` that were never used: troll, five golems, wraith, ooze, giant beetle. Dragon, demon, hydra, wyvern and great spider live in the histories only until they have pictures (rows in `Monsters`, `BaseSprites`, `Creature_Parts`, `Translation`, and the name in `look`).
- **Squads** see all of them as raiders (`Monster::raiders`, `Monster::foe`).
- **Relics** (`Overworld::Artifact::held`) are real items of the best quality. Won from the hoard of a monster, from the leader of a raid (a quarter of the raids of a kingdom that has one, from year 3), or found by a caravan that passes where one was lost. A relic weapon does a quarter more damage. They are not for sale. If one is destroyed, the world hears of it. Killing a monster makes every friendly kingdom like the colony more.
- **Recipe 2**: the new kinds change the worlds, so codes of T162 and T163 say that they come from another version. Saved games are not affected.
- **Numbers** (`KNOMIRA_LEGENDS=<fights>` prints a table): eight with swords beat every kind at its usual strength in chainmail, with one or two lost against the greatest. Without armor the barrow king wins.
- **Tests**: `squad_raid_test` (`KNOMIRA_ONLY_LEGENDS=1` for these alone), `trade_test`, `overworld_test`.

## T165: Festivals and moods

- **Moods** (`src/game/mood.*`). The need "Happiness" was in the database but never changed and changed nothing. It is now 50 plus the feelings of a settler, moving at most 4 an hour. Feelings are one line each in `mood.cpp`: meals, nights, feasts, victories, deaths, wounds, sieges. From 65 on jobs take 5% less time, from 80 on 10% less, below 20 they take 10% more. Nobody breaks down or leaves. Settlers remember what they feel in the save (`Feelings`); older saves start without.
- **Festivals** (`src/game/festivals.*`). Reasons are one line each: a good harvest (30 crops for each settler in a year, counted late in autumn), a won battle (three raiders killed, nobody lost), a slain legend, and the wish of the player. It begins at 17:00 and lasts four hours. Settlers finish the job in hand for up to an hour, take food and a drink from the stores, and meet in the place the player chose, else in the largest dining room, at the bell, or in the open. An hour there counts. Two thirds of the colony at a full table makes a feast to remember, less a small one.
- **Not** with raiders here or less than a day away, during an alarm, with less than six pieces of food and three drinks for each settler, or within six days of the last (unless the player asks). Then it is put off, and called off after some evenings.
- **Tree**: `Festival` in `gnome_standard.xml` comes after needs, wounds, squad orders and bell, before jobs. Squads on duty stay at their posts.
- **Screen**: Resources, Mood (`prototype/rmlui/life_board.h`). News go into the alert list without stopping the game.
- **State** is nested in the trade part of the save, like caravans and legends.
- **Tests**: `squad_raid_test` (`KNOMIRA_ONLY_FEASTS=1` for these alone).
- **Found on the way**: an item put down on a tile of a stockpile by a hauler who was called away was never entered as stored. Haulers were sent every hundred ticks to bring it to where it already lay. `Stockpile::storeWhereItLies` enters it. It made `haul_test` fail about once in a hundred colonies; the "yak never pulled the cart" failure was the test itself, which did not look during the first trip.
- **Caravans**: before they leave the map they wait up to an hour for a cart or goods somebody at home is just moving. Before, they could go without the cart. Robbers no longer hit a traveller who is hurt badly already.

## T166: Wars of the world reach the colony

- **Raid plans** (`RaidPlan` in `src/game/diplomacy.cpp`, one line each). A kingdom chooses by temper, year and how much it hates the colony: a plain raid, thieves, a siege (three days before closed gates), or an army with a captain. Species, number, armor and loot still come from `Overworld::host`. The plan is part of the raid event and is told on arrival.
- **Thieves** (`Monster::steal`) go for the most valuable heaps in reachable stockpiles, take up to three pieces, and run to the edge. They fight only armed settlers within three tiles. What they carry is in the save (`Booty`) and falls when they die. Relics are never taken. With gates closed they give up like others.
- **Captains**: when one dies, seven of ten of the others run.
- **Diplomacy** (`src/game/diplomacy.*`). `Realm::toPlayer` is now the only number for how a kingdom feels; `NeighborKingdom::attitude` follows it. From year 2 a kingdom may ask for tribute before it raids (paid: half a year of truce). Friends at war, or troubled by raiders who also come to the colony, ask for goods or two to four fighters. Payment is credit, then goods made for sale, then food beyond ten pieces for each settler. An enemy who was beaten twice may offer a truce. The player can offer money for a year of truce; after two truces, or one and two beaten raids, peace is for good and opens caravans and merchants. The dead do not talk. Trade cities fight nobody.
- **No answer costs nothing.** An unattended colony gets the same raids as before.
- **Fighters** are a caravan with `against` set (`Caravans::fight`): one battle, wounds but no deaths, money, spoils and practice. Helping goes into the war of the world (`Overworld::support`) and its history. Helping against somebody we have a truce with ends the truce.
- **Help against raiders**: friends (40) within 120 hours come when asked, for 10 liking; allies (60) now and then by themselves. They meet the raiders on the road, before the map, and at least one raider gets through. There are no allied soldiers on the map: they have no pictures and squads could not tell them from raiders.
- **Food**: a friend sends bread when the colony has less than four pieces for each settler at the turn of a season.
- **Pause**: kingdoms at war elsewhere raid less often.
- **Screen**: Resources, Kingdoms (`prototype/rmlui/kingdom_board.h`). Demands stop the game, other messengers go into the alert list.
- **Tests**: `squad_raid_test` (`KNOMIRA_ONLY_KINGDOMS=1` for these alone). `KNOMIRA_DIPLOMACY=1` lets the long run answer messengers.
