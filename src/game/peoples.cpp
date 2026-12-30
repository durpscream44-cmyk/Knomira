#include "peoples.h"

#include <QHash>

const QList<People>& People::table()
{
	using enum Side;
	// speech: 0 green, 1 rough, 2 deep, 3 dead, 4 leaf, 5 wild, 6 burrow, 7 silk, 8 sun, 9 night
	static const QList<People> all {
		{ "gnomes", "gnomes", "gnome", Friendly, 30, ".h", 0 },
		{ "goblins", "goblins", "goblin", Hostile, 45, "hstd", 1 },
		{ "dwarves", "dwarves", "dwarf", Friendly, 18, "h^", 2 },
		{ "undead", "undead", "undead", Hostile, 22, "sht", 3 },
		{ "elfkin", "Elfkin", "Elfkin", Friendly, 15, "f", 4 },
		{ "humans", "humans", "human", Either, 15, ".", 0 },
		{ "darkelfkin", "Dark Elfkin", "Dark Elfkin", Either, 12, "fs", 9 },
		{ "rabbitkin", "Rabbitkin", "Rabbitkin", Friendly, 12, ".", 6 },
		{ "tanukikin", "Tanukikin", "Tanukikin", Friendly, 10, "fh", 7 },
		{ "mousekin", "Mousekin", "Mousekin", Friendly, 12, ".f", 6 },
		{ "moosekin", "Moosekin", "Moosekin", Either, 9, "ft", 5 },
		{ "arachnikin", "Arachnikin", "Arachnikin", Either, 9, "fs", 9 },
		{ "wolfkin", "Wolfkin", "Wolfkin", Either, 12, "ft", 5 },
		{ "foxkin", "Foxkin", "Foxkin", Either, 12, "f.", 7 },
		{ "harpykin", "Harpykin", "Harpykin", Either, 9, "h^", 8 },
		{ "dragonkin", "Dragonkin", "Dragonkin", Either, 9, "h^d", 2 },
		{ "tigerdemikin", "Tiger Demi-Human Kin", "Tiger Demi-Human", Either, 8, "f.", 5 },
		{ "feraltigerkin", "Feral Tigerkin", "Feral Tigerkin", Either, 9, "fs", 5 },
		{ "hyenakin", "Feral Hyenakin", "Feral Hyenakin", Either, 9, "d.", 5 },
		{ "demihyenakin", "Demi-Hyenakin", "Demi-Hyenakin", Either, 8, "d.", 5 },
		{ "vampirekin", "Vampirekin", "Vampirekin", Either, 9, "hts", 9 },
		{ "lizardkin", "Lizardkin", "Lizardkin", Either, 10, "sd", 8 },
		{ "mothkin", "Mothkin", "Mothkin", Friendly, 9, "fs", 4 },
	};
	return all;
}

int People::find( const QString& id )
{
	static const QHash<QString, int> places = [] {
		QHash<QString, int> out;
		for ( int i = 0; i < table().size(); ++i ) out.insert( table().at( i ).id, i );
		return out;
	}();
	return places.value( id, -1 );
}

int People::undead()
{
	static const int place = find( "undead" );
	return place;
}

const QList<Speech>& Speech::table()
{
	static const QList<Speech> all {
		{ { "Elm", "Oak", "Copper", "Barrow", "Thistle", "Moss", "Fern", "Amber", "Stone", "Mill", "Honey", "Hollow", "Bramble", "Clover", "Lantern", "Cinder", "Apple", "Silver", "Winter", "Kettle", "Badger", "Heather", "Willow", "Tinker", "Marrow", "Raven", "Salt", "Dusk", "Bright", "Alder" },
		  { "brook", "ford", "wick", "ham", "dale", "hollow", "stead", "bridge", "gate", "burrow", "haven", "field", "moor", "well", "fell", "watch", "rest", "march", "cross", "ton" },
		  { "Bartle", "Dimble", "Fizz", "Wilda", "Tansy", "Orrin", "Hob", "Nettie", "Quill", "Marta", "Jory", "Pim", "Rosalin", "Tobin", "Edda", "Corwin", "Ysolde", "Bram", "Odette", "Alaric", "Merry", "Gideon", "Hazel", "Lucan", "Wren", "Ambrose", "Isolde", "Percy", "Brunhild", "Osric" },
		  { "Copperkettle", "Underhill", "Thornwood", "Brightwater", "Ironbottom", "Fairweather", "Goldleaf", "Pennywhistle", "Stonemantle", "Blackbarrow", "Lampwick", "Deepwell", "Hartsong", "Mossbeard", "Greycloak", "Oakenshaw", "Larkspur", "Nightingale", "Tallow", "Ashford" },
		  { "El", "Bran", "Cor", "Thal", "Wen", "Ald", "Mar", "Os", "Dun", "Fal", "Hel", "Ist", "Kar", "Lor", "Nor", "Per", "Rav", "Sel", "Tar", "Val" }, { "mar", "oria", "wick", "dor", "land", "eth", "mere", "ovia", "ion", "gard", "wen", "ia" },
		  { { "Free Town of %1", "League of %1", "Barony of %1" }, { "Duchy of %1", "Principality of %1", "March of %1" }, { "Kingdom of %1", "Crown of %1", "Realm of %1" }, { "Empire of %1", "High Kingdom of %1" } }, true },
		{ { "Gra", "Zog", "Mur", "Skar", "Ruk", "Vash", "Nag", "Ghol", "Drub", "Krath", "Ush", "Bol", "Thrag", "Snik", "Urz", "Gash", "Hruk", "Yag", "Dur", "Mog" },
		  { "gash", "nar", "duk", "mok", "rend", "ashar", "zug", "gol", "thak", "burz", "nak", "lug", "gar", "ruk", "mauth", "dush" },
		  { "Grukk", "Zarna", "Mogg", "Skarn", "Uzga", "Vrak", "Snagga", "Drogh", "Hurza", "Krell", "Nazg", "Bolga", "Thrug", "Yazra", "Gorm", "Rhuk" },
		  { "Bonegnaw", "Red-Hand", "Skullsplit", "Ash-Eater", "Ironfang", "Blacktooth", "Wolfkin", "Rotmaw", "Half-Ear", "Stormcaller", "Man-Bane", "Nine-Fingers" },
		  { "Zar", "Grim", "Mok", "Ur", "Drak", "Gnash", "Khaz", "Shug", "Vor", "Brak" }, { "gul", "ruk", "dash", "mog", "nak", "goth", "zul", "bur" },
		  { { "%1 Clan", "Tribe of %1", "%1 Band" }, { "Clans of %1", "%1 Horde" }, { "%1 Warhost", "Dominion of %1" }, { "Black Empire of %1", "Endless Horde of %1" } }, false },
		{ { "Khaz", "Bel", "Dur", "Grim", "Thor", "Kag", "Nor", "Bar", "Zir", "Ham", "Gun", "Brok", "Tor", "Kar", "Dol", "Mor" },
		  { "adun", "gard", "heim", "barak", "delve", "forge", "hold", "stone", "deep", "din", "grund", "anvil", "kaz", "mund" },
		  { "Thrain", "Borin", "Helga", "Durgan", "Sigrun", "Balin", "Dagna", "Orsik", "Gudrun", "Rurik", "Vistra", "Harbek", "Torunn", "Kildrak", "Hilda", "Brottor" },
		  { "Ironbrow", "Deepdelver", "Hammerfall", "Goldvein", "Stoutheart", "Coalbeard", "Granitefist", "Runehand", "Steelshod", "Undermount", "Axebiter", "Silverbraid" },
		  { "Khar", "Bald", "Thrond", "Azan", "Grun", "Morn", "Zag", "Kald", "Durn", "Var" }, { "ak", "um", "grim", "zad", "nor", "dum", "ril", "guld" },
		  { { "Hold of %1", "Clan of %1" }, { "Halls of %1", "Seven Holds of %1" }, { "Mountain Kingdom of %1", "Iron Throne of %1" }, { "Deep Empire of %1" } }, true },
		{ { "Mourn", "Grave", "Ash", "Bone", "Pale", "Wither", "Gloom", "Tomb", "Wail", "Rot", "Hush", "Dread", "Shroud", "Worm" },
		  { "field", "barrow", "mere", "gate", "hollow", "watch", "moor", "keep", "rest", "spire", "fen", "crypt" },
		  { "Malgrath", "Sorrow", "Vhara", "Ozrun", "Nerith", "Karvoth", "Ilmora", "Azgrim", "Thessaly", "Umbrel", "Morvane", "Xerath" },
		  { "the Pale", "the Unforgiven", "Gravewarden", "the Hollow", "Coldhand", "the Late", "Bonecrown", "the Sleepless", "Dustmouth", "the Forgotten" },
		  { "Mor", "Nec", "Ves", "Omb", "Sep", "Lam", "Cin", "Dol", "Mal", "Thren" }, { "aveth", "ulcra", "eria", "ythra", "oth", "enta", "imor", "ouria" },
		  { { "Barrows of %1", "Graves of %1" }, { "Pale Court of %1", "Silent Host of %1" }, { "Dead Kingdom of %1", "Bone Throne of %1" }, { "Endless Night of %1" } }, false },
		{ { "Silva", "Lorin", "Caela", "Ithil", "Ael", "Thala", "Nimue", "Faer", "Syl", "Elora", "Mira", "Vael", "Lith", "Yavan" },
		  { "lien", "dor", "rion", "thir", "leaf", "nost", "vale", "wood", "glade", "mir", "bough", "shade" },
		  { "Aelar", "Sylvara", "Theren", "Liriel", "Caelum", "Naivara", "Erevan", "Ilyana", "Soveliss", "Meriele", "Quarion", "Shava", "Laucian", "Keyleth" },
		  { "Moonwhisper", "Starbough", "Silverfrond", "Dawnpetal", "Nightbreeze", "Leafsong", "Amberleaf", "Windrider", "Dewspring", "Oakenheart" },
		  { "Ael", "Lor", "Cala", "Isil", "Eld", "Syl", "Fen", "Thal", "Quel", "Ny" }, { "ariel", "andor", "enor", "dril", "thas", "orien", "unara", "ithiel", "anwe" },
		  { { "Glades of %1", "House of %1" }, { "Woods of %1", "Silver Court of %1" }, { "Forest Kingdom of %1", "High Court of %1" }, { "Evergreen Empire of %1" } }, true },
		{ { "Fang", "Moon", "Howl", "Claw", "Bramble", "Amber", "Thorn", "Red", "Grey", "Black", "Long", "Swift", "Storm", "Bone", "Tall", "Snow" },
		  { "den", "run", "ridge", "hollow", "tooth", "pelt", "trail", "watch", "rock", "creek", "grove", "lair" },
		  { "Ragna", "Sable", "Torva", "Ulfa", "Kessa", "Brannoch", "Vexa", "Hroda", "Makra", "Tala", "Rusk", "Fenna", "Garra", "Skadi", "Oru", "Zuri" },
		  { "Longstride", "Stormpelt", "Redclaw", "Moonhowl", "Greymane", "Swiftpaw", "Ironjaw", "Laughing-Tooth", "Stripeback", "Nightprowl", "Snowtrack", "Two-Rivers" },
		  { "Var", "Ska", "Ulf", "Gar", "Rho", "Tor", "Kesh", "Mak", "Hra", "Zan" }, { "gara", "fen", "rask", "mane", "ulven", "dra", "thar", "kesh" },
		  { { "%1 Pack", "Dens of %1", "%1 Clan" }, { "Clans of %1", "Great Pack of %1" }, { "High Den of %1", "Kingdom of %1" }, { "Endless Hunt of %1", "Empire of %1" } }, true },
		{ { "Butter", "Clover", "Acorn", "Barley", "Crumb", "Pepper", "Dandel", "Puddle", "Nut", "Berry", "Tansy", "Button", "Thimble", "Radish", "Hazel", "Cobble" },
		  { "burrow", "nook", "patch", "warren", "hatch", "bottom", "hill", "hole", "meadow", "garden", "stile", "pantry" },
		  { "Poppy", "Bibi", "Nella", "Hopper", "Clementine", "Pip", "Marigold", "Tuck", "Biscuit", "Juni", "Moppet", "Fennel", "Bramwell", "Dot", "Olive", "Truffle" },
		  { "Softfoot", "Longear", "Quickwhisker", "Barleycorn", "Roundbelly", "Thistledown", "Ringtail", "Crumbkeeper", "Underbrush", "Cottontail", "Nutbrown", "Springheel" },
		  { "Hop", "Bur", "Whis", "Tan", "Mel", "Pip", "Clo", "Bel", "Nib", "Fer" }, { "ington", "awick", "erley", "owshire", "ibury", "ella", "andale", "umbra" },
		  { { "Warren of %1", "Free Burrows of %1", "Village League of %1" }, { "Duchy of %1", "Hundred Burrows of %1" }, { "Kingdom of %1", "Meadow Throne of %1" }, { "Great Meadow of %1" } }, true },
		{ { "Aki", "Hana", "Kiri", "Mizu", "Yuki", "Tsuki", "Kaze", "Sora", "Hoshi", "Matsu", "Kawa", "Taki", "Suzu", "Momi" },
		  { "mura", "hara", "zaki", "yama", "shima", "gawa", "mori", "saka", "hashi", "tani", "nami", "no" },
		  { "Akari", "Ren", "Hotaru", "Kaede", "Shiori", "Isamu", "Yuzu", "Tomoe", "Haruka", "Kuro", "Sayuri", "Jin", "Mitsu", "Aoi" },
		  { "of the Nine Lanterns", "Silverbrush", "Plumblossom", "Quicksmile", "of the Red Gate", "Goldfan", "Winterbell", "Moonsash", "Tallgrass", "of the Quiet Stream" },
		  { "Tsuki", "Hana", "Kitsu", "Aka", "Shiro", "Yama", "Kumo", "Rin", "Ama", "Sei" }, { "nari", "mori", "kage", "zuka", "hime", "noe", "saki", "toku" },
		  { { "House of %1", "Lantern Town of %1" }, { "Court of %1", "Province of %1" }, { "Jade Throne of %1", "Kingdom of %1" }, { "Celestial Empire of %1" } }, true },
		{ { "Tla", "Xoc", "Itza", "Quet", "Yax", "Teo", "Coa", "Chal", "Maz", "Zac", "Cui", "Tez" },
		  { "cotl", "tlan", "pan", "huac", "calli", "teca", "tepec", "nal", "chil", "mol" },
		  { "Xochi", "Itzel", "Cual", "Nenet", "Tizoc", "Yaretzi", "Zolin", "Citla", "Ixchel", "Metztli", "Tepin", "Necalli" },
		  { "Sunscale", "Jadefeather", "of the Four Winds", "Goldcrest", "Obsidian-Eye", "Rainspeaker", "Stonecoil", "Skydancer", "Emberwing", "of the High Nest" },
		  { "Xal", "Tez", "Chi", "Ama", "Itz", "Qua", "Tol", "Ner", "Aza", "Vel" }, { "teca", "tlan", "catl", "huan", "quil", "tzin", "pali", "toria" },
		  { { "City of %1", "Nests of %1" }, { "Sun Court of %1", "Terraces of %1" }, { "Kingdom of %1", "Feathered Throne of %1" }, { "Empire of the Sun of %1" } }, true },
		{ { "Raven", "Velvet", "Crimson", "Night", "Black", "Rose", "Silver", "Vesper", "Widow", "Umber", "Violet", "Dusk", "Mourn", "Sable" },
		  { "spire", "hall", "moor", "gate", "court", "veil", "manor", "thorn", "crest", "mere", "web", "abbey" },
		  { "Seraphine", "Lucien", "Morwen", "Valeria", "Dorian", "Carmilla", "Isaura", "Vesna", "Severin", "Lilith", "Oriel", "Nyssa", "Corvina", "Ambrosius" },
		  { "Nightbloom", "von Karst", "Bloodrose", "Ashveil", "Silverweb", "Darkmantle", "Duskwarden", "Blackthorn", "Moonshade", "Velvetine", "Gravesend", "Starless" },
		  { "Noc", "Vel", "Mor", "Sang", "Umb", "Lun", "Strig", "Ves", "Drav", "Cor" }, { "tara", "uvia", "garde", "orna", "enza", "mora", "elle", "avia" },
		  { { "House of %1", "Barony of %1" }, { "Dark Court of %1", "Duchy of %1" }, { "Kingdom of %1", "Black Crown of %1" }, { "Midnight Empire of %1" } }, true },
	};
	return all;
}
