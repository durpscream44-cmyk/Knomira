/** @file peoples.h @brief The peoples of the world: who they are, where they feel at home and how they name things. */
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

/**
 * @brief One people. A new line at the end of the table in peoples.cpp is all it takes to add one.
 *
 * Most are the approved races of docs/art-direction (branch art/rabbitkin-style-lock-v1). Those documents describe looks only
 * and ask for no invented abilities, so there are none here: what a kingdom is like comes from the modifiers in traits.cpp.
 * World codes count on the order of the table. Add at the end, and never take one out: give it a weight of 0 instead.
 */
struct People
{
	enum Side { Friendly, Hostile, Either }; // toward the colony. Either is decided for each kingdom
	const char* id    = "";
	const char* many  = ""; // "gnomes", "Wolfkin"
	const char* one   = ""; // "gnome", "Wolfkin"
	Side side         = Either;
	int weight        = 10; // how often they found a kingdom
	const char* lands = ""; // where they feel at home, as in Overworld::Land
	int speech        = 0;  // how they name things, see below

	static const QList<People>& table();
	static int find( const QString& id );
	static int undead();
};

/** @brief Syllables and words for names. Several peoples share one. */
struct Speech
{
	QStringList townFirst, townLast;
	QStringList first, last;
	QStringList realmFirst, realmLast;
	QStringList titles[4]; // from a free town to an empire
	bool houses = true;    // children keep the name of the family

	static const QList<Speech>& table();
};
