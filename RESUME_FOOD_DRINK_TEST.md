# Resume checkpoint — food and drink testing

Local work in progress, December 22, 2026. Base integration d11589b. Modified file is prototype/rmlui/food_year_test.cpp. No production saves accessed.

The test removes all starting items with positive DrinkValue, builds a distillery through the real construction system, supplies construction inputs and starting wheat seeds, and queues repeat brewing alongside milling and baking. The calendar is accelerated to one tick per minute. Starting food remains present.

One year with eight plots passed. Bread fell from 32 to 19 despite 54 loaves produced. Two years with eight plots reached year 3 with the settler alive, 90 loaves produced, 78 beers brewed and 9 beers remaining. Thirst was 76 and hunger 78. The final food assertion failed. This does not establish sustainable food production.

Current experiment increases wheat plots to 16 and prints final bread, grain and seed counts. Windows Debug compilation passed. The two-year experiment is running. Its logs and exit status are under build/brewing-runtime-9f0850a737884c9598f0f077be271e88/two-years-16-plots.log and two-years-16-exit.txt. Inspect these and existing processes before launching another test.

Next determine whether farm capacity resolves the food deficit. If not, inspect worker allocation, workshop order priority and winter reserves before changing game balance. Record the result and publish the finished regression with its actual limitations. No gameplay balance change has been made.

Completed result — sixteen plots
The two-year experiment passed with exit 0. It produced 88 beers, consumed 69, and retained 19. It produced 124 bread and retained 19, down from 32 at embark. Final grain was 79 and seeds 86. Hunger was 66 and thirst 79. The settler survived to year 3. Missing audio and 18 undeleted OpenAL buffers remained.
This proves two-year survival with self-produced drinks and starting food. It does not prove indefinite sustainability. Next add per-year food, flour, grain and drink totals to distinguish startup cost from continuing deficit. Investigate processing allocation if grain accumulates while bread declines. Keep the eight-plot failure as evidence and avoid claiming a game balance repair.

Three-year follow-up completed
Annual inventories entering years 2, 3 and 4 were bread 19/18/16, beer 19/20/20 and grain 55/82/111. Final assertions passed with 193 bread crafted, 123 beers brewed, 20 beers remaining and 18 final bread. Final seeds were 118. The end-of-run sample occurs a few ticks after the year boundary. A small bread decline remains and indefinite sustainability is unproven. Next investigate productive worker time and stock targets. No game balance change is justified yet.
