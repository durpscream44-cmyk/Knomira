/** @file chronicle.h @brief The story of the colony: what is worth telling, and what is carved in stone. */
#pragma once

#include "../base/position.h"

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class Game;

/** @brief Something that happened, with how much it is worth telling. */
struct Tale
{
	int year = 0;
	QString when, text;
	int worth = 0; // 1 to 10
};

/** @brief Something won in a fight that can be shown to others. */
struct Trophy
{
	QString what;   // "the axe of Grol the Butcher"
	QString deed;   // what is carved beneath it
	unsigned int victor = 0;
	bool beast = false;
	unsigned int at = 0; // tile, 0 while nobody shows it
	unsigned int statue = 0;
};

class Chronicle
{
public:
	Chronicle( Game* game ) : g( game ) {}

	static constexpr int PerYear   = 8; // tales the chronicle keeps of a year
	static constexpr int Repeated  = 2; // worth less for each time the same happened lately
	static constexpr int Worthy    = 3; // for the chronicle
	static constexpr int First     = 2; // more for the first time ever
	static constexpr int HallNeeds = 3; // trophies that make a hall

	/** @brief Tells it, if it is worth telling. The kind is what it is compared with. Returns what it was worth. */
	int tell( const QString& kind, int worth, const QString& text, const QList<unsigned int>& people = {}, const QString& theirs = QString() );
	void won( const Trophy& trophy ) { m_trophies << trophy; }

	const QList<Tale>& tales() const { return m_tales; }
	QList<int> years() const;
	const QList<Trophy>& trophies() const { return m_trophies; }

	static bool carved( const QString& item );
	/** @brief One of the carved things was set up: what will it say? */
	void built( const QString& item, const Position& at );
	void removed( const Position& at );
	QString inscription( const Position& at ) const { return m_carved.value( at.toInt() ).toMap().value( "Text" ).toString(); }
	QString epitaph( unsigned int dead ) const;
	/** @brief How many trophies stand in the best hall. */
	int hall() const { return m_hall; }

	void onTick( bool dayChanged, bool seasonChanged );
	QVariantMap serialize() const;
	void load( const QVariantMap& in );

private:
	Game* g;
	QList<Tale> m_tales;
	QMap<QString, int> m_lately;
	QMap<QString, int> m_ever;
	QList<Trophy> m_trophies;
	QMap<unsigned int, QVariant> m_carved; // tile: Item, Text, Dead
	int m_hall = 0;
};
