# Claude handoff: needs manager, item limits and raid findings

Branch `completion/T118-needs-manager`, based on c53e52e. Kept outside CURRENT_CHECKPOINT.md to avoid overlapping Codex's edits. No production saves were accessed and there are no save-format changes.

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
| Managed ten-year runs, both seeds | still fail to raids, as before; no starvation or thirst deaths, zero unmatched hauls |

Not run: Windows build or CI, controller, real GPU, item limit buttons on a live workshop. The placeholder art and local build files are not in this branch.

## Priority 1 raids: reproduced, not fixed

Unmodified c53e52e lost all ten on both seeds, after 1,070,456 ticks (120531) and 1,575,472 ticks (120532). First losses followed the first raid. Food and drink remained.

Source findings:

1. Raid size is year + 1 per goblin kingdom, and there are five such kingdoms. Raiders path to the nearest reachable gnome and never leave.
2. The engine already has a recall. `GameState::alarm == 2` sends civilians to `alarmRoomID`. The Noesis-free shell does not expose it, and it needs a dining room with an alarm bell.
3. `AlarmTree` runs before `CriticalNeeds` in `gnome_standard.xml`. Workers held by a long alarm therefore should not eat or drink. Not yet reproduced. Fix this before using recall.
4. Doors have a `blockMonsters` flag checked in `Creature::moveOnPath`. The shell has no door controls. Region connectivity ignores the flag, so raiders may keep choosing targets behind a closed door.

## Separate defect found by source review, not reproduced

`Inventory::addObject` does not rebuild `m_byClaimOwner` or `m_byLocationOwner` after load. Example: order a wall, let materials be claimed, save, reload, cancel the wall. `freeAllClaimedBy` then finds nothing and the blocks stay reserved until another reload. Related: `setInJob` and `setIsUsedBy` leave stale index entries when a claim changes type. Relevant tickets: T03 and T04.

`content/JSON/profs.json` lists the skill `Dying`, but the engine skill is `Dyeing`, so the default Gnomad profession appears unable to dye.

## Suggested split

Claude: raid recall and entrances, then ownership indexes. Codex: hauling and container batching. Say so here or in the checkpoint if that should change.

Player request to queue next: assign professions and per-settler work priorities on a 1 to 10 scale. The engine has professions and an ordered skill list, neither exposed in the shell.
