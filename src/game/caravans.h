/** @file caravans.h @brief Caravans the colony sends to the towns of the world: who goes, what they carry, and what they bring back. */
#pragma once
#include "../base/position.h"
#include "overworld.h"

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class Game;
class Gnome;

/**
 * @brief Sends settlers off the map to a town and home again.
 *
 * They walk to the edge of the map. Once the last of them has left, the goods and the food for the way are taken from the
 * stockpiles. They travel as merchants do, by way of a trade city if there is one near, sell, buy what was asked for and
 * come back. While they are away they need nothing from the colony, and the colony cannot reach them.
 */
class Caravans
{
public:
	Caravans( Game* game ) : g( game ) {}

	static constexpr int PerSettler = 20, PerBeast = 60, PerCart = 40; // pieces. One cart for each settler or beast
	static constexpr int Leaves     = 24; // hours to get off the map, then the rest goes without the stragglers
	static constexpr double Plenty  = .75; // what a town pays for goods it makes itself
	static constexpr double Source  = .9;  // what it asks for them, of a merchant's price
	static constexpr int TownPurse  = 2;   // a town spends this many times what its merchant would

	struct Load
	{
		QString item, material;
		int quality = 0, count = 0;
		int each    = 0; // what was paid or would be paid for one, for texts
	};
	/** @brief What the player asked for. */
	struct Plan
	{
		int town = -1;
		QList<unsigned int> people;
		int beasts = 0, carts = 0;
		QList<Load> cargo;
		QList<Load> wishes; // to buy. For animals the material is Male or Female
		int against = -1;   // goes to fight this kingdom at the side of the town, not to trade
	};
	enum State
	{
		LEAVING,
		OUTWARD,
		HOMEWARD,
		WAITING, // at the edge of the map, for raiders to go
		ENTERING
	};
	struct Caravan
	{
		unsigned int id = 0; // of the mission
		State state     = LEAVING;
		int town = -1, via = -1, hours = 0;
		QString name; // of the town, which may be gone by then
		QList<unsigned int> people;
		int wantBeasts = 0, wantCarts = 0;
		QVariantList beasts; // as saved, while they are away
		QList<unsigned int> pastures;
		QVariantList carts; // materials
		QList<Load> cargo, wishes, bought;
		quint64 began = 0, left = 0, next = 0; // ticks: called together, gone, the next thing that happens
		quint64 trouble = 0; // when something happens on the way, or 0
		int earned = 0, spent = 0;
		QStringList diary;
		int relic = -1; // found on the way
		int against = -1;
	};

	/** @brief Empty if this caravan can go, else what is missing. */
	QString refusal( const Plan& plan ) const;
	/** @brief Its people drop what they do and leave. False if it cannot go. */
	bool send( const Plan& plan );
	/** @brief Only while they are still on the map. */
	bool callBack( unsigned int id );

	const QList<Caravan>& all() const { return m_all; }
	/** @brief The last ones that came home, the newest first. */
	const QStringList& reports() const { return m_reports; }
	/** @brief True for a settler who can be asked. */
	bool free( const Gnome& gnome ) const;
	int freeBeasts() const;
	int freeCarts() const;

	static int capacity( int people, int beasts, int carts ) { return people * PerSettler + beasts * PerBeast + qMin( carts, people + beasts ) * PerCart; }
	static int pieces( const QList<Load>& load );
	/** @brief Meals, and as many drinks, for the way there and back. */
	int provisions( int town, int people ) const;
	int stored( bool food ) const;
	/** @brief How merchants travel from there. Not for every tick. */
	Overworld::Journey journey( int town ) const;
	/** @brief Friendly towns with the shortest way first. */
	QList<int> towns() const;
	/** @brief Why nobody goes there, or empty. */
	QString closed( int town ) const;

	/** @brief What the town pays for one piece, and asks for one of its own. */
	int offer( int town, const QString& item, const QString& material, int quality ) const;
	int asks( const QVariantMap& ware ) const;
	int purse( int town ) const;
	/** @brief Chance of trouble on one way, 0 to .3. */
	double danger( int town ) const;

	/** @brief True once the engine may let this settler back in. */
	bool released( unsigned int mission ) const;
	/** @brief Where they are now on the world map, in cells, for each one on the road. */
	QList<QPair<double, double>> places() const;
	/** @brief 0 at home, 1 at the town, and back to 0. */
	double progress( const Caravan& caravan ) const;

	void onTick( quint64 tick );
	/** @brief Lets the clock of the road run faster. For tests. */
	void hurry( quint64 ticks );

	QVariantMap serialize() const;
	void load( const QVariantMap& in );

	/** @brief They may find a relic that was lost near the way. */
	void search( Caravan& caravan );

private:
	/** @brief All that should go along is there, and in nobody's hands. */
	bool ready( const Caravan& caravan ) const;
	void depart( Caravan& caravan );
	void trade( Caravan& caravan );
	void fight( Caravan& caravan );
	void meetTrouble( Caravan& caravan );
	bool comeHome( Caravan& caravan );
	void dissolve( Caravan& caravan, unsigned int gnomeID );
	int take( const Load& load, int most );
	int eat( bool food, int count );
	void unload( const QList<Load>& load, Position at );
	Gnome* member( unsigned int id ) const;
	QString names( const Caravan& caravan ) const;
	QList<unsigned int> beasts() const;
	QList<unsigned int> carts() const;

	Game* g;
	QList<Caravan> m_all;
	QStringList m_reports;
};
