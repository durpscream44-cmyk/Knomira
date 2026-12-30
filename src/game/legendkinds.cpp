#include "legendkinds.h"

const QList<LegendKind>& LegendKind::table()
{
	static const QList<LegendKind> all {
		{ .id = "troll", .might = 3, .weight = 14, .look = "Troll", .speed = 45, .heals = true },
		{ .id = "ogre lord", .might = 4, .weight = 10, .look = "Troll", .body = 1.1, .blow = 1.1, .hide = 2, .escort = "Goblin", .escorts = 2 },
		{ .id = "stone giant", .might = 4, .weight = 12, .look = "StoneGolem", .body = 1.2, .hide = 3, .speed = 32, .bleeds = false },
		{ .id = "clay giant", .might = 3, .weight = 10, .look = "ClayGolem", .body = 1.3, .hide = 1, .speed = 35, .bleeds = false },
		{ .id = "giant beetle", .might = 4, .weight = 12, .look = "GiantBeetle", .body = .8, .blow = .9, .hide = 4, .speed = 58 },
		{ .id = "living ooze", .might = 5, .weight = 8, .look = "Ooze", .body = 1.6, .blow = .7, .speed = 32, .bleeds = false },
		{ .id = "wraith", .might = 6, .weight = 8, .look = "Wraith", .body = .8, .blow = 1.1, .speed = 60, .bleeds = false, .escort = "Skeleton", .escorts = 2 },
		{ .id = "iron titan", .might = 7, .weight = 5, .sealed = 10, .look = "IronGolem", .body = 1.1, .hide = 6, .speed = 32, .bleeds = false },
		{ .id = "barrow king", .might = 8, .weight = 0, .sealed = 10, .look = "Skeleton", .body = .9, .blow = 1.1, .speed = 48, .bleeds = false, .armor = "Plate", .escort = "Skeleton", .escorts = 4 },
		{ .id = "golden colossus", .might = 8, .weight = 0, .sealed = 10, .look = "GoldGolem", .body = 1.3, .hide = 4, .speed = 32, .bleeds = false },
		{ .id = "lich", .might = 8, .weight = 0, .sealed = 8, .look = "Wraith", .body = .8, .blow = 1.1, .speed = 50, .bleeds = false, .escort = "Zombie", .escorts = 4 },
		// No pictures yet.
		{ .id = "wyvern", .might = 5, .weight = 5 },
		{ .id = "hydra", .might = 6, .weight = 4 },
		{ .id = "great spider", .might = 5, .weight = 4 },
		{ .id = "demon", .might = 8, .weight = 3, .sealed = 4 },
		{ .id = "dragon", .might = 9, .weight = 3, .sealed = 5 },
	};
	return all;
}

const LegendKind* LegendKind::find( const QString& id )
{
	const auto now = id == "giant" ? QString( "stone giant" ) : id == "colossus" ? QString( "golden colossus" ) : id;
	for ( const auto& kind : table() )
		if ( now == kind.id ) return &kind;
	return nullptr;
}
