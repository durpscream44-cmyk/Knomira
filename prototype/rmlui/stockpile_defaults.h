#pragma once
#include "../../src/base/db.h"

#include "../../src/game/stockpile.h"
#include "../../src/game/inventory.h"

// New shell stockpiles accept every category unless a preset supplies a list.
// Presets leave unrelated inventory out so storage stays available for their
// intended contents.
inline void configureNewShellStockpile( Stockpile& stockpile, Inventory& inventory,
                                       const QStringList& acceptedCategories = {} )
{
    for ( const auto& category : inventory.categories() )
    {
        const bool accepted = acceptedCategories.isEmpty() || acceptedCategories.contains( category );
        stockpile.setCheckState( accepted, category );
    }
}

// Resource-specific presets keep each production stage in its own pile.
struct ShellResource {
    const char* label;
    const char* item;
    const char* material;
};
inline constexpr ShellResource ShellResources[] = {
    {"Strawberries", "Fruit", "Strawberry"},
    {"Strawberry seeds", "Seed", "Strawberry"},
    {"Strawberry wine", "Wine", "Strawberry"},
    {"Apple wine", "Wine", "Apple"},
    {"Wheat grain", "Grain", "Wheat"},
    {"Wheat flour", "Flour", "Wheat"},
    {"Wheat bread", "Bread", "Wheat"},
    {"Pine logs", "RawWood", "Pine"},
    {"Pine planks", "Plank", "Pine"},
    {"Granite blocks", "Block", "Granite"}
};

inline void configureResourceStockpile(Stockpile& pile, Inventory& inv, const ShellResource& resource) {
    for (const auto& category : inv.categories()) pile.setCheckState(false, category);
    const auto row = DB::selectRow("Items", resource.item);
    pile.setCheckState(true, row.value("Category").toString(), row.value("ItemGroup").toString(),
                       resource.item, resource.material);
}
