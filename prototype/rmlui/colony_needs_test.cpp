// Asset-free checks for the adjustable food and drink minimums.
#include "colony_needs.h"
#include <cstdio>

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "Failed line %d: %s\n", __LINE__, #x); ++failures; } } while (0)

int main() {
    using F = ColonyNeeds::Food;
    using D = ColonyNeeds::Drink;
    ColonyNeeds n;
    // Defaults scale with the colony until the player chooses a value.
    CHECK(n.foodMinimum(10) == 120 && n.drinkMinimum(10) == 210 && n.foodMinimum(5) == 60);
    n.adjustFood(10, 1);
    CHECK(n.foodMinimum(10) == 130 && n.foodMinimum(3) == 130 && n.drinkMinimum(10) == 210);
    n = {};
    n.adjustFood(3, 1); CHECK(n.foodMinimum(3) == 40);   // 36 up to 40
    n = {};
    n.adjustFood(3, -1); CHECK(n.foodMinimum(3) == 30);  // 36 down to 30
    for (int i = 0; i < 200; ++i) { n.adjustFood(3, -1); n.adjustDrink(3, 1); }
    CHECK(n.foodMinimum(3) == 0 && n.drinkMinimum(3) == ColonyNeeds::Max);

    // Food: stop exactly at the minimum, use flour before milling more.
    n = {}; n.foodSetting = 50;
    CHECK(n.nextFood(10, {50, 0, 5, 5, 0}) == F::Enough);
    CHECK(n.nextFood(10, {49, 0, 1, 5, 0}) == F::Bake);
    CHECK(n.nextFood(10, {49, 0, 0, 5, 0}) == F::Mill);
    CHECK(n.nextFood(10, {49, 0, 0, 0, 0}) == F::NoIngredients);
    n.foodSetting = 0;
    CHECK(n.nextFood(10, {0, 0, 5, 5, 0}) == F::Enough);

    // Drink: start below the minimum, keep going to the buffer, then stop.
    n = {}; n.drinkSetting = 100;
    CHECK(n.nextDrink(10, {200, 100, 0, 0, 200}) == D::Enough);
    CHECK(n.nextDrink(10, {200, 99, 0, 0, 200}) == D::Wine);
    CHECK(n.nextDrink(10, {200, 110, 0, 0, 200}) == D::Wine);
    CHECK(n.nextDrink(10, {200, 130, 0, 0, 200}) == D::Enough);
    CHECK(n.nextDrink(10, {200, 110, 0, 0, 200}) == D::Enough);
    // Protect the fruit reserve, then relax it when drinks are nearly gone.
    CHECK(n.nextDrink(10, {200, 90, 0, 0, 60}) == D::NoIngredients);
    CHECK(n.nextDrink(10, {200, 39, 0, 0, 60}) == D::Wine);
    CHECK(n.nextDrink(10, {200, 39, 0, 0, 10}) == D::NoIngredients);
    // Beer is a fallback, never at the expense of the food minimum.
    CHECK(n.nextDrink(10, {200, 90, 0, 9, 0}) == D::Beer);
    CHECK(n.nextDrink(10, {119, 90, 0, 9, 0}) == D::NoIngredients);
    // Lowering the minimum stops an active run; zero turns drinks off.
    n.adjustDrink(10, -1);
    CHECK(n.nextDrink(10, {200, 95, 0, 0, 200}) == D::Enough);
    n.drinkSetting = 0;
    CHECK(n.nextDrink(10, {200, 0, 0, 9, 200}) == D::Enough);

    // Food comes before a full cellar, unless drinks would run out first.
    n = {};
    CHECK(n.nextDrink(10, {100, 150, 0, 0, 100}) == D::NoIngredients);
    CHECK(n.nextDrink(10, {100, 45, 0, 0, 100}) == D::Wine);
    CHECK(n.nextDrink(10, {10, 30, 0, 0, 20}) == D::Wine);
    // Winter: the automatic minimum covers the days without a harvest. A number the player chose stays.
    n = {}; n.winterDays = 12;
    CHECK(n.foodMinimum(10) == 240 && n.drinkMinimum(10) == 210);
    n.winterDays = 3; CHECK(n.foodMinimum(10) == 120);
    n.winterDays = 12; n.foodSetting = 50; CHECK(n.foodMinimum(10) == 50);

    // Days instead of a number: they follow the settlers, and switching keeps about the same amount.
    n = {}; CHECK(n.foodUnit() == ColonyNeeds::Unit::Automatic);
    n.turnUnit(true, 10, 1); CHECK(n.foodUnit() == ColonyNeeds::Unit::Pieces && n.foodMinimum(10) == 120);
    n.turnUnit(true, 10, 1); CHECK(n.foodUnit() == ColonyNeeds::Unit::Days && n.foodDays == 6 && n.foodMinimum(10) == 120 && n.foodMinimum(5) == 60);
    for (int i = 0; i < 4; ++i) n.adjustFood(10, 1);
    CHECK(n.foodDays == 10 && n.foodMinimum(10) == 200);
    n.adjustFood(10, 1); CHECK(n.foodDays == 15);
    n.adjustFood(10, -1); CHECK(n.foodDays == 10);
    for (int i = 0; i < 30; ++i) n.adjustFood(10, -1);
    CHECK(n.foodDays == 1);
    n.winterDays = 12; CHECK(n.foodMinimum(10) == 20);
    n.turnUnit(true, 10, 1); CHECK(n.foodUnit() == ColonyNeeds::Unit::Automatic && !n.foodDays);
    n.turnUnit(false, 10, -1); CHECK(n.drinkUnit() == ColonyNeeds::Unit::Days && n.drinkDays == 21 && n.drinkMinimum(10) == 210);
    for (int i = 0; i < 30; ++i) n.adjustDrink(10, 1);
    CHECK(n.drinkDays == ColonyNeeds::MostDays);

    CHECK(ColonyNeeds::percent(5, 10) == 50 && ColonyNeeds::percent(20, 10) == 100);
    CHECK(ColonyNeeds::percent(0, 0) == 100 && ColonyNeeds::percent(0, 10) == 0);
    if (!failures) std::puts("PASS: adjustable food and drink minimums.");
    return failures ? 1 : 0;
}
