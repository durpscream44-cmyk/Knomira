/** @file traits.h @brief Modifiers that make one town or kingdom unlike the next, drawn from a table. */
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

/**
 * @brief One modifier. A new line in the table in traits.cpp is all it takes to add one.
 *
 * Everything but id, title, text and group can be left out. Numbers multiply unless said otherwise.
 * Only one of a group is drawn, so what excludes each other shares a group.
 * Saves keep the id: lines may be moved, added and removed, but an id should not be reused for something else.
 *
 * Goods, for "sells" and "needs": food drink seeds animals wood stone ore metal gems cloth leather weapons armor tools
 * trinkets bones. What is behind each word is in the table Traders_Items of the game's database.
 */
struct Trait
{
	enum Scope { Town, Realm };
	enum Who { All = 0, Living = 1, Friendly = 3, Hostile = 4 }; // toward the colony. The undead have modifiers of their own

	const char* id    = "";
	const char* title = "";
	const char* text  = "";
	const char* group = "";
	Scope scope       = Realm;
	int weight        = 10;  // how often it is drawn
	int who           = All;
	const char* folk  = ""; // only for this people, by its id in peoples.cpp
	const char* lands = "";  // where a town must lie for it, as in Overworld::Land, w for by the water. Empty is anywhere.
	double room       = 1;   // how many people can live there
	double wealth     = 1;
	double army       = 1;
	double trade      = 1;   // how much a merchant from there brings
	double raid       = 1;   // how many raiders come
	int gear          = 0;   // steps better or worse armor on them
	int temper        = 0;   // added, 0 is peaceful and 100 warlike
	double toll       = 0;   // share of the people lost each season
	const char* sells = "";
	const char* needs = "";  // pays more for it
	const char* sends = "";  // species of its raiders
	// For what comes and goes. Weight is how often it strikes, 0 never by chance.
	int years         = 0;   // about how long it lasts, 0 is for ever
	const char* begins = ""; // news, %1 is the place
	const char* ends   = "";

	static const QList<Trait>& table();
	/** @brief Place in the table, or -1. */
	static int find( const QString& id );
	static QStringList words( const char* list ) { return QString( list ).split( ' ', Qt::SkipEmptyParts ); }
};
