// Player-adjustable food and drink minimums and the rule that picks the next
// order. Deliberately free of engine and Qt types so CI can test it directly.
#pragma once
#include <algorithm>
#include <string>

struct ColonyNeeds {
    static constexpr int Step = 10, Max = 990, Automatic = -1;
    // Free stock only. Raw covers any grain; fruit covers any fruit that can be brewed.
    struct Stock { int food = 0, drink = 0, flour = 0, grain = 0, fruit = 0; };
    enum class Food { Enough, Mill, Bake, NoIngredients };
    enum class Drink { Enough, Wine, Beer, NoIngredients };

    // Automatic follows the population until the player sets a number.
    int foodSetting = Automatic, drinkSetting = Automatic;
    // Cooked meals that settlers with nothing else to do keep in store. Three days for everyone, unless the player says otherwise.
    int mealSetting = Automatic;
    int mealTarget(int settlers) const { return mealSetting == Automatic ? std::min(Max, 3 * FoodADay * settlers) : mealSetting; }
    void adjustMeals(int settlers, int direction) { mealSetting = moved(mealTarget(settlers), direction); }
    // Drinks beyond the minimum, made in free time as well.
    int drinkTarget(int settlers) const { return drinkMinimum(settlers) * 3 / 2; }
    // Days the stock should last, instead of a number. A settler eats about two pieces a day and drinks one.
    static constexpr int FoodADay = 2, DrinkADay = 1, MostDays = 60;
    int foodDays = 0, drinkDays = 0;
    enum class Unit { Automatic, Pieces, Days };
    Unit foodUnit() const { return foodDays ? Unit::Days : foodSetting == Automatic ? Unit::Automatic : Unit::Pieces; }
    Unit drinkUnit() const { return drinkDays ? Unit::Days : drinkSetting == Automatic ? Unit::Automatic : Unit::Pieces; }
    // Automatic, a number, days, and around again. The amount stays about the same.
    void turnUnit(bool food, int settlers, int step) {
        const int now = food ? foodMinimum(settlers) : drinkMinimum(settlers);
        const int to = (int(food ? foodUnit() : drinkUnit()) + (step < 0 ? 2 : 1)) % 3;
        int& setting = food ? foodSetting : drinkSetting;
        int& days = food ? foodDays : drinkDays;
        days = to == int(Unit::Days) ? std::clamp(now / std::max(1, settlers * (food ? FoodADay : DrinkADay)), 1, MostDays) : 0;
        setting = to == int(Unit::Pieces) ? now : Automatic;
        if (!food) brewing = false;
    }
    // Single days up to ten, then in steps of five.
    static int movedDays(int days, int direction) {
        return std::clamp(direction > 0 ? (days < 10 ? days + 1 : (days / 5 + 1) * 5) : days <= 10 ? days - 1 : ((days + 4) / 5 - 1) * 5, 1, MostDays);
    }
    bool brewing = false;
    // Days without a harvest the stock still has to last, once winter is near. Nothing grows then, and a settler
    // eats about two pieces of raw food a day.
    double winterDays = 0;

    int foodMinimum(int settlers) const { return foodDays ? std::min(Max, foodDays * FoodADay * settlers) : foodSetting == Automatic ? std::min(Max, std::max(12, int(2 * winterDays + 0.99)) * settlers) : foodSetting; }
    int drinkMinimum(int settlers) const { return drinkDays ? std::min(Max, drinkDays * DrinkADay * settlers) : drinkSetting == Automatic ? std::min(Max, 21 * settlers) : drinkSetting; }

    void adjustFood(int settlers, int direction) { if (foodDays) { foodDays = movedDays(foodDays, direction); return; } foodSetting = moved(foodMinimum(settlers), direction); }
    void adjustDrink(int settlers, int direction) {
        if (drinkDays) drinkDays = movedDays(drinkDays, direction);
        else drinkSetting = moved(drinkMinimum(settlers), direction);
        brewing = false; // Re-evaluate against the new minimum.
    }

    Food nextFood(int settlers, const Stock& s) const {
        if (s.food >= foodMinimum(settlers)) return Food::Enough;
        return s.flour > 0 ? Food::Bake : s.grain > 0 ? Food::Mill : Food::NoIngredients;
    }

    // Once started, brew a small buffer past the minimum so orders do not flicker.
    // Fruit is also food: keep a reserve unless drinks are close to running out.
    Drink nextDrink(int settlers, const Stock& s) {
        const int minimum = drinkMinimum(settlers);
        if (minimum == 0 || s.drink >= minimum + 3 * settlers) brewing = false;
        else if (s.drink < minimum) brewing = true;
        if (!brewing) return Drink::Enough;
        // One wine quenches twice what one fruit feeds. While food is short, brew only if drinks run out first.
        if (s.food < foodMinimum(settlers) && 2 * s.drink > s.food && s.drink >= std::min(minimum, 4 * settlers))
            return s.drink < minimum ? Drink::NoIngredients : Drink::Enough;
        const int reserve = (s.drink < std::min(minimum, 4 * settlers) ? 1 : 6) * settlers;
        if (s.fruit > reserve) return Drink::Wine;
        // Grain is bread first. Brew it only while the food minimum is met.
        if (s.grain > 0 && s.food >= foodMinimum(settlers)) return Drink::Beer;
        return s.drink < minimum ? Drink::NoIngredients : Drink::Enough;
    }

    static int percent(int stock, int minimum) {
        return minimum <= 0 ? 100 : std::clamp(int(100LL * stock / minimum), 0, 100);
    }

private:
    static int moved(int value, int direction) {
        // Land on multiples of ten even when the automatic value is not one.
        const int next = direction > 0 ? (value / Step + 1) * Step : ((value + Step - 1) / Step - 1) * Step;
        return std::clamp(next, 0, Max);
    }
};
