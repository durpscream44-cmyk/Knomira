# Roadmap: colony manager, hauling and squads

Taken from the owner's two design documents of 26 December 2026, "Knomira auto-manager design" and "Knomira squad manager design". This file records the decisions that code has to respect and what is done. The documents hold the reasoning.

## Decisions

- **Ladder:** orders first, then gathering, then new fields or workshops. Two levels per target (restart, stop) so orders do not flicker.
- **Player first:** the manager tags its own orders and plots. It never edits, cancels or reorders the player's. It may reuse a player's farm only while that farm is idle or out of seeds, and never a locked one.
- **Fields:** farm zones first. Home ground only when the player allows it. 4x4 blocks, 16 tiles a day at most, after 12 hours of shortage. Crops come from a chart built from the database and must ripen before winter.
- **Stone and ore:** a Quarry workshop first, then mining reserves the player marks, and nowhere else.
- **Workers:** 10 first, 1 last, 0 never. The manager warns about missing workers and does not rewrite anyone's numbers. Never let all settlers haul first: that caused a thirst death.
- **Alerts:** raids, attacks, settlers near death and problems the manager cannot solve pause the game and show the place, unless switched off.
- **Squads:** five positions, off by default, behind a "Squad rules" switch. No battle yak in a position.
- **Hauling, stockpile dispatch and container batching** belong to Claude, no longer to Codex.
- Every phase has its own branch and passes the ten-year managed runs on seeds 120531 and 120532 with ten gnomes, no added supplies and disposable saves only.

## Status

| Step | State |
| --- | --- |
| Food and drink minimums, item limits, orders with ingredients | done (T115 to T120) |
| Path estimate and search count | done (T131) |
| Harvest switching, idle farms, farm zones, crop chart, expansion | done (T132) |
| Critical alerts with pause and Go to | done (T132) |
| Treating wounds: Medic, Tending, bandages | done (T133) |
| Restart and stop levels, reachable counting | done (T134) |
| One target list for food, drink and goods, in pieces or days | done (T152) |
| Tree felling and foraging for targets | done (T134) |
| Shrinking fields after a long surplus, growing extra on request | done (T151) |
| Worker coverage warnings, saving and bringing back all job numbers | done (T139) |
| Urgent orders first | done (T151) |
| Hauling: nearest item, loads for several fields, gear only when it pays | done (T135) |
| Backpack, cart, animals that pull carts | done (T144), mining cart (T153) |
| Hauling on the way to other work, one trip for all ingredients | done (T145) |
| Picking ripe crops in a row and on the way to other work | done (T155) |
| Quarry, mining reserves | done (T146) |
| Archers: second weapon, limb shots. Hammers stagger | done (T147) |
| Hammers go through armor, raiders wear some from year 3 | done (T149) |
| Resource screen and adviser | done (T148), numbers for each workshop and field (T154) |
| Farmstead, tree nursery, lumber camp: use up leftovers | done (T150), a farmstead in place of spare fields (T151) |
| Farm zones shown on the map | done (T136) |
| Squad roles, leader, shared target, rows, rule lists, medics in a fight | done (T137) |
| Practice in free time, how settlers spend their day | done (T156) |
| Trade screen for merchants | done (T157) |
| Goods for the market in free time | done (T158) |
| Gathering for the market in free time | done (T159) |
| The wild forest grows back | done (T160) |
| Any dish from what is there, meals in free time | done (T160) |
| Festivals and moods | done (T165) |
| Generated world with kingdoms and history, choice of a place, world map | done (T161) |
| Modifiers for towns and kingdoms: trade, needs, raiders, loot | done (T162) |
| Trade cities with caravans, merchants from real towns | done (T162) |
| 23 peoples, threat, wildlife, world size, more years, world codes | done (T162) |
| Sprites for the approved races, as raiders, merchants and settlers | open |
| Caravans the player sends to the towns of the world | done (T163) |
| Legendary monsters and relics of the history in raids and loot | done (T164) |
| Raids that fit the kingdom that sends them, wars that reach the colony | done (T166) |
| Squad assignments: defend position, patrol, training, orders for raid alerts | done (T138) |
| Crossbows and equipment | done (T140) |
| Build menu for everything, emergencies first | done (T141) |
| Town bell | done (T142) |
| Squad screen | done (T143) |
| Pack beast | done (T144), or a hand cart (T153) |

## Differences from the documents

- "Stop the tick from waiting on searches" was left out on purpose. A search that runs into the next tick would read the world while it changes. The new estimate and the combined lookups already removed most of the wait.
- "Retreat when more than half are down" is a choice per squad and off by default. In the open it cost lives: raiders are as fast as settlers. Against nine raiders the test squad lost nobody standing and everybody retreating.
- Large workshops return 60 percent of the open field, as the document suggests. Confirmed by the owner on 28 December.

## The player version (2027-01)

`Knomira` (CMake target `knomira_game_content`) is the game itself. It is the same window and engine as the
world test build, with these differences, all behind `KNOMIRA_PLAYER`:

- Saves, settings and the log are in `Documents/My Games/Knomira` (Linux: `$XDG_DATA_HOME/Knomira`). Test
  builds keep their own temporary folder, and a build cannot be both.
- A save is written beside the old one and takes its place only when every file was written.
- Pictures come from the folder the player chose, `content/tilesheet`, `My Games/Knomira/tilesheet`, an
  installed Ingnomia, or at last `content/simple-tiles`, in that order. The simple set is drawn by
  `prototype/rmlui/art/make_simple_tiles.py` and is original work of this repository. Run the script again
  after adding sprites to the database.
- `Knomira --check` makes, saves, loads and removes a colony without a window. The Windows workflow
  (`windows-game.yml`) runs it on the finished package.

With the simple set every engine test can run anywhere: point `KNOMIRA_TEST_CONTENT_DIR` at a folder that
holds `db`, `ai`, `JSON`, `shaders` and the simple set as `tilesheet`.

Found on the way: newcomers ask to join at the start of each season through `EventConnector::signalEvent`.
Nothing answered it without Noesis, so no colony could ever grow. `KNOMIRA_NEWCOMERS=1` accepts them in the
managed runs too.

### Families (2027-01)

`src/game/families.h` keeps a record of everybody who ever lived here. All ages follow one clock: 2.5 years
in a calendar year. The numbers of a life (adult at 12, elder at 95, about 125 years) are constants in
`struct Ages`. Babies lie in cribs or are carried, need care about twice a day, and die only after five days
without any. Nursery, preschool and school are rooms with the furniture they need; an apprentice learns when
the master works. The screen is on the People page (`family_board.h`), the test is `families_test.cpp`.

### Sworn enemies and the chronicle (2027-01)

- `src/game/grudges.h`: a raider or beast that kills, maims or steals a masterpiece gets a name from that deed.
  If it gets away it is remembered and may return, tougher each time. The chance depends on distance, war and
  hostility and is never above 40%. Old ones die, and a child may go on. Squads attack a named enemy in reach
  first; settlers with a grudge tire less against it. There is no order of ranks among enemies, on purpose.
- `src/game/chronicle.h`: what happened gets a worth from 1 to 10, less for each repeat of a season, more the
  first time. The best eight of a year stay. Tombs, monument walls, victory statues, weapon altars and trophy
  mounts take their words from it. Three trophies in a trophy hall please everybody.
- The test for both is `stories_test.cpp`; the pages are `chronicle_board.h` (Events and Defense).

### Raids and the size of the colony (2027-01)

Ten-year managed runs showed raids wiping out colonies in year four. Now one raider comes for every three
grown settlers and one more at most, raiders go home once a third of the settlers has fallen, and after a
raid there are 8 days of rest, 24 after a bitter one (`Diplomacy::Each`, `Enough`, `Pause`, `Mourning`).

### Raiders break gates (2027-01)

Two colonies with gates and a squad lost nobody in five years, because raiders never came in. Now raiders who
find no way in wait six hours for each day of their patience and then work on a wall (`src/game/siege.h`):
marked gates first, then the weakest and nearest wall. Wood takes 2500 points of blows, stone 8000, metal 20000;
four ordinary raiders do about one a tick. Thieves and the monsters of legend do not do it. Damage is mended by
itself after two quiet hours. The test is at the end of `shelter_test.cpp`.

Closing a gate in time now decides a raid, so the long runs showed two old faults. Settlers with an errand
outside waited in the opening, where no wall can be built; they step inside. And the builder's nearest block
could lie outside, where nobody may go; a closing gate takes only material from inside the wall.
