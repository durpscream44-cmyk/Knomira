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
    bool brewing = false;
    // Days without a harvest the stock still has to last, once winter is near. Nothing grows then, and a settler
    // eats about two pieces of raw food a day.
    double winterDays = 0;

    int foodMinimum(int settlers) const { return foodSetting == Automatic ? std::min(Max, std::max(12, int(2 * winterDays + 0.99)) * settlers) : foodSetting; }
    int drinkMinimum(int settlers) const { return drinkSetting == Automatic ? std::min(Max, 21 * settlers) : drinkSetting; }

    void adjustFood(int settlers, int direction) { foodSetting = moved(foodMinimum(settlers), direction); }
    void adjustDrink(int settlers, int direction) {
        drinkSetting = moved(drinkMinimum(settlers), direction);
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
