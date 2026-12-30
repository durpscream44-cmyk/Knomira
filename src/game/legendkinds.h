/** @file legendkinds.h @brief The kinds of monsters history tells of, and how they fight when one comes to the colony. */
#pragma once

#include <QList>
#include <QString>

/**
 * @brief One kind. A new line in the table in legendkinds.cpp adds one to the world.
 *
 * Without a "look" it lives in the world and its history but never comes to the colony, because there is nothing to draw.
 * Give a dragon pictures (rows in Monsters, BaseSprites and Creature_Parts), name them here, and it will come.
 */
struct LegendKind
{
	const char* id  = "";   // as in "a %1"
	int might       = 4;    // 1 to 10, give or take one for each of them
	int weight      = 10;   // how often one roams the world, 0 never
	int sealed      = 0;    // how often one of them is what was sealed before the first kingdoms
	const char* look = "";  // species it is drawn as
	double body     = 1;    // how much it can take, times what its might gives
	double blow     = 1;    // the same for its blows
	int hide        = 0;    // damage its skin stops, hammers go through some of it
	int speed       = 45;   // settlers have about 50
	bool heals      = false; // wounds close while it fights
	bool bleeds     = true;
	const char* armor  = ""; // as for raiders
	const char* escort = ""; // species that comes along
	int escorts        = 0;

	static const QList<LegendKind>& table();
	/** @brief Also knows the kinds of the first worlds. Nullptr for one that is gone from the table. */
	static const LegendKind* find( const QString& id );
	/** @brief "a troll", "an ogre lord". */
	static QString one( const QString& kind ) { return ( QString( "aeiou" ).contains( kind.left( 1 ) ) ? "an " : "a " ) + kind; }
};
