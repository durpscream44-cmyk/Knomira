#pragma once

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
