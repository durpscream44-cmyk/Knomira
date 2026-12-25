# Claude handoff: needs, raids, combat and part quality

All work is based on c53e52e. Kept outside CURRENT_CHECKPOINT.md to avoid overlapping Codex's edits. No production saves were accessed and T118, T119 and T121 make no save-format changes.

## Added

- **Colony needs.** Food and drink bars with adjustable minimums. Food counts every free edible item and drink counts every free drink. Defaults remain 12 food and 21 drinks per settler until the player changes them. The existing Auto food and drink switch controls ordering and keeps the chosen minimums.
- Behaviour change to the existing switch: bread is now ordered from total food, not bread alone. Wine uses any fruit, and flour and bread use any grain. Beer is brewed when fruit is short and the food minimum is already met.
- **Item limits.** "Keep at least" any item a built workshop can make. One finite batch at a time at an idle workshop. Orders a missing ingredient first when a workshop can make it. Setting a limit starts it; zero removes it. Player queues are left alone.

Limits last for the session only. They do not mine, fell trees or plant. Not yet stored with a colony.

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

Still open: `AlarmTree` runs before `CriticalNeeds`, so recalled workers should not eat or drink (not reproduced). Doors need a carpenter and chisel that the starting kit cannot supply, and the shell has no door controls.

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

`completion/T118-needs-manager`, `completion/T119-raid-shelter`, `completion/T120-material-quality` (on T118), `completion/T121-combat-damage`. `completion/claude-integration` merges all four.

## Separate defect found by source review, not reproduced

`Inventory::addObject` does not rebuild `m_byClaimOwner` or `m_byLocationOwner` after load. Example: order a wall, let materials be claimed, save, reload, cancel the wall. `freeAllClaimedBy` then finds nothing and the blocks stay reserved until another reload. Related: `setInJob` and `setIsUsedBy` leave stale index entries when a claim changes type. Relevant tickets: T03 and T04.

`content/JSON/profs.json` lists the skill `Dying`, but the engine skill is `Dyeing`, so the default Gnomad profession appears unable to dye.

## Suggested split

Claude: player controls for recall and entrances, then ownership indexes. Codex: hauling and container batching. Say so here or in the checkpoint if that should change.

Player request to queue next: assign professions and per-settler work priorities on a 1 to 10 scale. The engine has professions and an ordered skill list, neither exposed in the shell.
