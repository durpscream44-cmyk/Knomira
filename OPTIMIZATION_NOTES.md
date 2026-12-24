# Performance investigation notes

## Three-year food reserve measurements

The Windows Debug disposable test with one settler, sixteen wheat plots, a kitchen and a distillery passed. Starting seeds and construction materials were supplied, and starting drinks were removed. At the three annual boundaries, bread stock changed by -13, 0 and 0. Grain changed by +21, +35 and +35. Beer changed by +20, 0 and 0. Baked quantities were 54, 70 and 68, and brewed quantities were 54, 34 and 35.

The observed bread loss occurred during startup. Later annual boundaries were stable in this run. Inventory changes can include items in transit, so they are not exact consumption counts. Grain accumulation suggests investigating processing throughput before increasing farm area. This test does not establish indefinite survival or balance for larger colonies.

## Four-settler capacity check

A second disposable three-year run used four settlers, 64 one-tile wheat plots, and four kitchens and distilleries. Initial bread and grain were scaled to four times the default amounts to allow for the longer production ramp. No drinks were supplied. All four settlers survived the test and the process exited 0.

Yearly bread production was 314, 244 and 231. Bread inventory changes were +46, -26 and -41. Grain changes were -10, +153 and +161. Beer production was 212, 136 and 136, with beer stock changes +80, 0 and 0. The later annual bread deficits show this setup is not sustainable for four settlers. Grain accumulation alongside falling bread points to a production-chain or worker-time bottleneck, but these measurements do not identify which one. No gameplay balance change is justified yet.

## Sampled job assignments

An additional four-settler run sampled assigned jobs every 1,024 ticks. In years 3 and 4, workshop assignments had 53 and 61 samples, harvesting 24 and 19, planting 29 and 35, and tilling 22 and 25. Unassigned samples were 144 and 128. Bread stocks changed by -32 and -34 in this run. All four settlers survived three years.

These samples count job assignments, including travel and preparation. Unassigned settlers may be eating, sleeping, moving or idle. The results cannot establish how much time was spent actually crafting. Next measure behavior and job acquisition during unassigned periods before changing priorities or recipes.

## Baseline and limits

Current source includes PR #105 at c92e61f6d1630e977fd45f677773d3f0d81bf4cf. Windows Debug tests use authorized local tilesheets and disposable save roots. Debug elapsed times include world generation and shutdown and do not establish Release frame rates.

The food-year regression uses one settler, eight wheat plots, recurring kitchen orders, supplied construction materials, starting seeds and 120 drinks. Its calendar runs at one tick per in-game minute. Passing this test does not establish a self-sufficient colony or normal-speed desktop performance.

## Candidates to measure

The December 22 Windows Debug food-year run passed with exit 0 in 260.4 seconds, including world generation and shutdown. Peak sampled working set was 732,049,408 bytes, about 698 MiB, sampled once per second. The colony reached year 2 with 72 flour and 71 bread crafted. Bread inventory changed from 32 to 36, establishing consumption alongside production. The test logged missing audio and 18 undeleted OpenAL buffers. These measurements are a single baseline, with no optimization speedup claimed.

- Audio resource cleanup. `src/gui/openalwrapper.cpp` allocates a buffer at line 446 before loading the WAV file at line 451. Loading can throw, and a failed constructor does not run `Buffer::~Buffer`. Previous isolated tests logged 18 undeleted buffers per startup and 54 after repeated reloads. Verify missing and malformed audio cases, then make allocation exception-safe. This is a resource correctness issue before a performance optimization.
- Crop definition queries. `Plant::setGrowTime`, `updateState` and `harvest` repeatedly read definition tables. `DB::selectRows` takes a shared mutex and constructs query result maps. Measure query counts and CPU time with larger farms before considering cached immutable definitions. Preserve database reload behavior.
- Farm seed searches. `Farm::onTick` scans idle fields and can call `Inventory::getClosestItem` for each empty tilled field. Measure farms with missing seeds and large inventories. Any retry throttling must preserve prompt recovery when seeds arrive and correct item reservations.
- Save/load cost. The earlier active-production test reported a roughly 6.3-second save in a Debug run. Measure save and load separately in Release, including item counts and file sizes, before choosing compression or serialization changes.

## Reporting correction

PR #105 did not restore previously missing guaranteed harvest outputs. The original `chance > 0` branch already had an `else` that created the guaranteed item. The change simplifies equivalent behavior for the shipped finite chance values and adds direct harvest coverage. The earlier checkpoint description overstated the change. The measured harvest result of 32 grain, 32 straw and 46 seeds remains valid.
