#include "traits.h"

#include <QHash>

const QList<Trait>& Trait::table()
{
	static const QList<Trait> all {
		// ------------------------------------------------ kingdoms: how they fight
		{ .id = "warlike", .title = "Warlike", .text = "Every child learns to fight. Smiths make little else than arms.", .group = "arms", .wealth = .9, .army = 1.35, .gear = 1, .temper = 25, .sells = "weapons armor", .needs = "food cloth" },
		{ .id = "steadfast", .title = "Strong and steady", .text = "Well defended and in no hurry. They have little to trade.", .group = "arms", .wealth = .9, .army = 1.35, .trade = .45, .raid = .8, .gear = 1, .temper = -10 },
		{ .id = "peaceful", .title = "Peace-loving", .text = "They would rather pay than fight.", .group = "arms", .who = Friendly, .wealth = 1.15, .army = .65, .temper = -30, .needs = "weapons armor" },
		{ .id = "hired", .title = "Swords for hire", .text = "Half the kingdom fights in somebody else's war.", .group = "arms", .weight = 7, .who = Living, .wealth = 1.1, .army = 1.15, .temper = 10, .sells = "weapons leather", .needs = "drink" },
		{ .id = "rabble", .title = "A great rabble", .text = "Many of them, badly armed.", .group = "arms", .who = Hostile, .army = 1.05, .raid = 1.5, .gear = -2, .needs = "weapons" },
		{ .id = "elite", .title = "A chosen guard", .text = "Few warriors, but the best that iron can buy.", .group = "arms", .weight = 8, .army = 1.15, .raid = .6, .gear = 3, .sells = "armor" },
		{ .id = "ragged", .title = "A ragged army", .text = "Hardly a soldier has a whole shirt.", .group = "arms", .weight = 8, .army = .7, .raid = 1.1, .gear = -2, .needs = "armor weapons" },
		{ .id = "marauders", .title = "Marauders", .text = "They live on what others grow.", .group = "arms", .folk = "goblins", .army = 1.1, .raid = 1.25, .temper = 20, .sells = "food" },
		// ------------------------------------------------ kingdoms: what they live on
		{ .id = "smiths", .title = "Master smiths", .text = "Their steel is known everywhere.", .group = "hearth", .wealth = 1.15, .army = 1.1, .gear = 1, .sells = "weapons armor tools metal", .needs = "ore wood" },
		{ .id = "merchants", .title = "Merchant princes", .text = "Everything has a price here, and they know it.", .group = "hearth", .who = Friendly, .wealth = 1.4, .army = .85, .trade = 1.9, .temper = -10, .sells = "trinkets cloth gems drink", .needs = "trinkets" },
		{ .id = "closed", .title = "Closed borders", .text = "Strangers are watched, and few merchants leave.", .group = "hearth", .weight = 8, .wealth = .8, .army = 1.1, .trade = .35 },
		{ .id = "herders", .title = "Herders", .text = "More cattle than people.", .group = "hearth", .who = Living, .room = .95, .wealth = 1.1, .sells = "animals leather food", .needs = "seeds tools" },
		{ .id = "granary", .title = "Granary of the world", .text = "Wheat to the horizon. Everybody eats their bread.", .group = "hearth", .who = Friendly, .room = 1.25, .wealth = 1.05, .sells = "food seeds drink", .needs = "tools metal" },
		{ .id = "gemcutters", .title = "Gem cutters", .text = "They dig for stones and eat what others bring.", .group = "hearth", .weight = 8, .who = Living, .wealth = 1.3, .sells = "gems trinkets", .needs = "food drink" },
		{ .id = "weavers", .title = "Weavers and dyers", .text = "You know them by their coats.", .group = "hearth", .who = Friendly, .wealth = 1.15, .sells = "cloth trinkets", .needs = "leather food" },
		{ .id = "brewers", .title = "A people of brewers", .text = "A feast for every reason, and for none.", .group = "hearth", .who = Friendly, .wealth = 1.1, .army = .95, .temper = -10, .sells = "drink food", .needs = "seeds wood" },
		{ .id = "woodsmen", .title = "Woodsmen", .text = "They fell a forest and plant the next.", .group = "hearth", .who = Living, .sells = "wood tools", .needs = "metal cloth" },
		{ .id = "masons", .title = "Masons", .text = "They build for a thousand years.", .group = "hearth", .who = Living, .room = 1.1, .army = 1.05, .sells = "stone trinkets tools", .needs = "food" },
		{ .id = "miners", .title = "Deep diggers", .text = "The old shafts still pay, and nobody grows anything.", .group = "hearth", .who = Living, .room = .9, .wealth = 1.25, .sells = "ore metal gems", .needs = "food wood" },
		{ .id = "hunters", .title = "Hunters", .text = "Leather, bones and long silences.", .group = "hearth", .who = Living, .room = .85, .army = 1.1, .sells = "leather bones", .needs = "metal weapons" },
		{ .id = "treesingers", .title = "Tree singers", .text = "Their houses grow, and so do their bows.", .group = "hearth", .weight = 14, .folk = "elfkin", .room = 1.1, .wealth = 1.1, .sells = "wood seeds trinkets", .needs = "metal gems" },
		{ .id = "moonweavers", .title = "Moon weavers", .text = "Cloth so fine that it is sold by weight, against silver.", .group = "hearth", .folk = "elfkin", .wealth = 1.35, .sells = "cloth drink gems", .needs = "stone tools" },
		{ .id = "deephalls", .title = "Lords of the deep halls", .text = "Ten generations of tunnels, and a door that opens for nobody.", .group = "hearth", .weight = 14, .folk = "dwarves", .wealth = 1.25, .army = 1.15, .trade = .8, .gear = 1, .sells = "metal gems armor", .needs = "food drink" },
		// ------------------------------------------------ kingdoms: what they are like
		{ .id = "shadow", .title = "Land of the dark", .text = "The sun is seldom seen, and the old gods still get their share.", .group = "ways", .wealth = .9, .army = 1.25, .trade = .7, .temper = 10, .sells = "bones gems" },
		{ .id = "cursed", .title = "Cursed", .text = "Nothing thrives for long.", .group = "ways", .weight = 6, .room = .75, .wealth = .8, .needs = "food drink" },
		{ .id = "zealots", .title = "Zealots", .text = "They know who is right.", .group = "ways", .weight = 7, .army = 1.2, .raid = 1.2, .temper = 20 },
		{ .id = "scholars", .title = "Scholars", .text = "Half of history is known only because they wrote it down.", .group = "ways", .who = Friendly, .wealth = 1.1, .army = .85, .temper = -10, .sells = "trinkets seeds", .needs = "leather" },
		{ .id = "proud", .title = "Old and proud", .text = "They were great before you were born, and will tell you.", .group = "ways", .wealth = 1.1, .army = 1.05, .temper = 5, .sells = "trinkets", .needs = "gems" },
		{ .id = "poor", .title = "Dirt poor", .text = "They patch what others throw away.", .group = "ways", .room = .95, .wealth = .6, .trade = .7, .raid = 1.15, .gear = -1, .needs = "cloth tools" },
		{ .id = "crowded", .title = "Too many mouths", .text = "Families of twelve, and never enough bread.", .group = "ways", .who = Living, .room = 1.3, .wealth = .85, .raid = 1.25, .gear = -1, .needs = "food" },
		{ .id = "blessed", .title = "Blessed", .text = "Good harvests, good weather, good luck.", .group = "ways", .weight = 6, .who = Friendly, .room = 1.2, .wealth = 1.2, .sells = "food" },
		{ .id = "wanderers", .title = "Restless", .text = "They are always about to move on.", .group = "ways", .who = Living, .room = .9, .trade = 1.4, .sells = "animals trinkets", .needs = "tools" },
		{ .id = "slavers", .title = "Tyrants by custom", .text = "The whip built everything here.", .group = "ways", .folk = "goblins", .wealth = 1.15, .army = 1.1, .raid = 1.15, .temper = 15, .sells = "stone ore" },
		{ .id = "tradecity", .title = "Trade city", .text = "Friend to nobody and enemy to nobody. Whatever is on the road passes through here.", .group = "city", .weight = 0, .room = 1.1, .wealth = 1.4, .army = 1.3, .trade = 1.7 },
		// ------------------------------------------------ the undead
		{ .id = "bonekings", .title = "Bone kings", .text = "Skeletons in the armor they were buried in.", .group = "dead", .folk = "undead", .army = 1.15, .raid = .9, .gear = 1, .sells = "bones armor", .sends = "Skeleton" },
		{ .id = "graves", .title = "Restless graves", .text = "The dead walk slowly, but there are so many of them.", .group = "dead", .folk = "undead", .raid = 1.5, .gear = -3, .sells = "bones", .sends = "Zombie" },
		{ .id = "barrow", .title = "Barrow lords", .text = "Kings under the hill, with their gold and their guards.", .group = "dead", .weight = 7, .folk = "undead", .wealth = 1.5, .raid = .65, .gear = 3, .sells = "gems trinkets weapons bones", .sends = "Skeleton" },
		{ .id = "plaguedead", .title = "Dead of the plague", .text = "What killed them still clings to them.", .group = "dead", .folk = "undead", .army = 1.1, .raid = 1.2, .gear = -1, .sells = "bones cloth", .sends = "Zombie" },
		{ .id = "fallenhost", .title = "The fallen host", .text = "An army that lost its last battle and marched on.", .group = "dead", .folk = "undead", .army = 1.3, .raid = 1.1, .temper = 15, .sells = "weapons armor bones", .sends = "Skeleton Zombie" },
		// ------------------------------------------------ towns: their trade
		{ .id = "mine", .title = "Mining town", .text = "The noise never stops below.", .group = "trade", .scope = Town, .weight = 20, .who = Living, .lands = "h^", .wealth = 1.25, .sells = "ore stone", .needs = "food wood" },
		{ .id = "smelter", .title = "Smelters' town", .text = "You smell it a day before you see it.", .group = "trade", .scope = Town, .who = Living, .lands = "h^f", .wealth = 1.2, .sells = "metal", .needs = "ore" },
		{ .id = "harbor", .title = "Fishing harbor", .text = "Boats, nets and gulls.", .group = "trade", .scope = Town, .weight = 14, .who = Living, .lands = "w", .room = 1.1, .trade = 1.2, .sells = "food", .needs = "cloth wood" },
		{ .id = "mills", .title = "Mill town", .text = "Flour on every hat.", .group = "trade", .scope = Town, .who = Friendly, .lands = ".", .room = 1.1, .sells = "food seeds" },
		{ .id = "forge", .title = "Forge town", .text = "They make blades by the cartload.", .group = "trade", .scope = Town, .army = 1.15, .sells = "weapons", .needs = "metal" },
		{ .id = "armory", .title = "Royal armory", .text = "Mail and plate hang from every beam.", .group = "trade", .scope = Town, .weight = 6, .army = 1.25, .sells = "armor", .needs = "metal leather" },
		{ .id = "market", .title = "Market town", .text = "Whatever it is, somebody here has two of them.", .group = "trade", .scope = Town, .weight = 14, .who = Friendly, .wealth = 1.3, .trade = 1.6, .sells = "trinkets cloth tools food" },
		{ .id = "timber", .title = "Timber camp", .text = "Logs down the river, all year.", .group = "trade", .scope = Town, .weight = 14, .who = Living, .lands = "f", .sells = "wood", .needs = "food" },
		{ .id = "quarry", .title = "Quarry", .text = "Half the hill is gone already.", .group = "trade", .scope = Town, .who = Living, .lands = "h^d", .sells = "stone", .needs = "tools" },
		{ .id = "vineyards", .title = "Vineyards", .text = "The slopes are red in autumn.", .group = "trade", .scope = Town, .who = Friendly, .lands = ".h", .wealth = 1.15, .sells = "drink", .needs = "wood" },
		{ .id = "pastures", .title = "Pastures", .text = "Bells in the morning, bells at night.", .group = "trade", .scope = Town, .who = Living, .lands = ".ht", .sells = "animals leather" },
		{ .id = "looms", .title = "Weaving halls", .text = "A hundred looms under one roof.", .group = "trade", .scope = Town, .who = Friendly, .wealth = 1.1, .sells = "cloth" },
		{ .id = "jewelers", .title = "Jewelers' street", .text = "Tiny hammers and heavy doors.", .group = "trade", .scope = Town, .weight = 6, .who = Friendly, .wealth = 1.3, .sells = "gems trinkets", .needs = "metal" },
		{ .id = "tinkers", .title = "Tinkers' town", .text = "Something is always about to explode.", .group = "trade", .scope = Town, .who = Friendly, .sells = "tools trinkets", .needs = "metal ore" },
		{ .id = "gardens", .title = "Herb gardens", .text = "Monks, bees and rare seeds.", .group = "trade", .scope = Town, .who = Friendly, .sells = "seeds drink" },
		{ .id = "tannery", .title = "Tanneries", .text = "Nobody lives here for the air.", .group = "trade", .scope = Town, .who = Living, .room = .95, .sells = "leather", .needs = "animals" },
		{ .id = "boneyard", .title = "Bone yard", .text = "White hills outside the walls.", .group = "trade", .scope = Town, .weight = 14, .who = Hostile, .sells = "bones" },
		{ .id = "loot", .title = "Loot market", .text = "Nobody asks where it came from.", .group = "trade", .scope = Town, .weight = 14, .folk = "goblins", .wealth = 1.2, .sells = "trinkets weapons cloth" },
		{ .id = "crypts", .title = "Royal crypts", .text = "Rows of kings, all of them awake.", .group = "trade", .scope = Town, .weight = 14, .folk = "undead", .wealth = 1.3, .sells = "gems trinkets" },
		// ------------------------------------------------ towns: the place itself
		{ .id = "walled", .title = "High walls", .text = "Taken once in legend, never since.", .group = "place", .scope = Town, .army = 1.3 },
		{ .id = "fertile", .title = "Rich soil", .text = "Drop a seed and step back.", .group = "place", .scope = Town, .who = Living, .lands = ".fw", .room = 1.3, .sells = "food" },
		{ .id = "barren", .title = "Poor soil", .text = "Stones grow better than cabbage.", .group = "place", .scope = Town, .who = Living, .room = .75, .needs = "food" },
		{ .id = "crossroads", .title = "Crossroads", .text = "Everyone passes through.", .group = "place", .scope = Town, .who = Living, .wealth = 1.2, .trade = 1.4 },
		{ .id = "haunted", .title = "Haunted", .text = "They lock their doors at dusk and do not say why.", .group = "place", .scope = Town, .weight = 6, .who = Living, .room = .85, .trade = .8, .needs = "trinkets" },
		{ .id = "holy", .title = "Holy ground", .text = "Pilgrims come from all over.", .group = "place", .scope = Town, .weight = 6, .who = Friendly, .wealth = 1.2, .needs = "trinkets food" },
		{ .id = "outpost", .title = "Border fort", .text = "More soldiers than families.", .group = "place", .scope = Town, .room = .85, .army = 1.4, .needs = "food weapons" },
		{ .id = "smugglers", .title = "Smugglers' den", .text = "The best goods are under the floor.", .group = "place", .scope = Town, .weight = 6, .who = Living, .wealth = 1.15, .trade = 1.2, .sells = "drink gems" },
		{ .id = "remote", .title = "Far from everything", .text = "They were surprised to see you.", .group = "place", .scope = Town, .room = .9, .trade = .6, .needs = "tools cloth" },
		{ .id = "burned", .title = "Rebuilt from ashes", .text = "The newest houses stand on black ground.", .group = "place", .scope = Town, .weight = 5, .army = 1.1, .needs = "wood stone" },
		// ------------------------------------------------ what comes and goes
		{ .id = "famine", .title = "Famine", .text = "The stores are empty. They pay anything for food.", .group = "food", .weight = 10, .who = Living, .room = .7, .wealth = .7, .army = .8, .raid = 1.2, .gear = -1, .toll = .012, .needs = "food", .years = 4, .begins = "Famine spread through %1.", .ends = "The famine in %1 is over." },
		{ .id = "harvests", .title = "Golden years", .text = "One good harvest after another.", .group = "food", .weight = 10, .who = Friendly, .room = 1.25, .wealth = 1.2, .trade = 1.2, .sells = "food drink", .years = 6, .begins = "Golden years began in %1.", .ends = "The golden years of %1 came to an end." },
		{ .id = "tyranny", .title = "Under a tyrant", .text = "Taxes, spies and soldiers.", .group = "crown", .weight = 0, .wealth = .8, .army = 1.2, .trade = .7, .raid = 1.15, .needs = "weapons", .years = 15 },
		{ .id = "reform", .title = "A new broom", .text = "Good laws, and a ruler who reads them.", .group = "crown", .weight = 5, .who = Friendly, .wealth = 1.25, .army = 1.05, .trade = 1.2, .years = 10, .begins = "New laws brought order to %1.", .ends = "In %1 the good laws were forgotten again." },
		{ .id = "dearth", .title = "Hunger", .text = "Bad harvest. They pay well for food.", .group = "food", .scope = Town, .weight = 12, .who = Living, .room = .75, .wealth = .8, .toll = .015, .needs = "food", .years = 2, .begins = "The harvest failed around %1.", .ends = "%1 has bread again." },
		{ .id = "sickness", .title = "Plague", .text = "Red crosses on the doors.", .group = "health", .scope = Town, .weight = 0, .who = Living, .room = .8, .wealth = .7, .trade = .4, .toll = .02, .needs = "cloth drink", .years = 2, .ends = "%1 is free of the plague." },
		{ .id = "wartorn", .title = "War-torn", .text = "Every second roof is gone.", .group = "luck", .scope = Town, .weight = 0, .room = .85, .wealth = .7, .trade = .6, .needs = "wood stone food", .years = 5 },
		{ .id = "boom", .title = "Boom town", .text = "New houses every week.", .group = "luck", .scope = Town, .weight = 10, .who = Living, .room = 1.35, .wealth = 1.5, .trade = 1.4, .needs = "wood stone food", .years = 6, .begins = "People streamed to %1, where money lay in the street.", .ends = "The boom in %1 is over." },
		{ .id = "strike", .title = "Rich vein", .text = "They found gold, and lost their heads.", .group = "luck", .scope = Town, .weight = 8, .who = Living, .lands = "h^", .wealth = 1.7, .trade = 1.3, .sells = "ore gems", .needs = "food tools", .years = 5, .begins = "Miners struck a rich vein near %1.", .ends = "The rich vein of %1 ran dry." },
		{ .id = "flood", .title = "Flooded", .text = "The lower town is a lake.", .group = "luck", .scope = Town, .weight = 6, .who = Living, .lands = "w", .room = .85, .wealth = .75, .needs = "wood food", .years = 2, .begins = "The water rose over the lower town of %1.", .ends = "%1 is dry again." },
		{ .id = "refugees", .title = "Full of refugees", .text = "Tents up to the walls.", .group = "luck", .scope = Town, .weight = 0, .who = Living, .room = 1.2, .wealth = .85, .needs = "food cloth", .years = 4 },
	};
	return all;
}

int Trait::find( const QString& id )
{
	static const QHash<QString, int> places = [] {
		QHash<QString, int> out;
		for ( int i = 0; i < table().size(); ++i ) out.insert( table().at( i ).id, i );
		return out;
	}();
	return places.value( id, -1 );
}
