/*
	This file is part of Ingnomia https://github.com/rschurade/Ingnomia
    Copyright (C) 2017-2020  Ralph Schurade, Ingnomia Team

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU Affero General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU Affero General Public License for more details.

    You should have received a copy of the GNU Affero General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/
/** @file packs.h
 *  Pack beasts: tame yaks, llamas and cows that pull carts or carry supplies for a squad.
 */
#pragma once

#include "../base/position.h"

#include <QHash>
#include <QList>
#include <QMap>
#include <QString>
#include <QVariantMap>

class Animal;
class Game;
class Gnome;
struct Squad;

/** @brief Keeps the beasts on duty.
 *
 *  A carter waits beside a cart and walks behind whoever takes it, so that settler is not slowed down.
 *  A squad's beast fills its bags from the stores while there is peace, stays with the back row when the
 *  squad is out, and hands bolts, bandages, food and drink to the members beside it. It never fights.
 *  A squad without a beast can have a hand cart. One member pulls it, slower, and lets go when an enemy
 *  comes close. The others restock where it stands.
 */
class Packs
{
public:
	Packs( Game* game ) : g( game ) {}

	enum Supply
	{
		BOLTS,
		BANDAGES,
		FOOD,
		DRINK,
		SUPPLIES
	};
	static constexpr int Keeps[SUPPLIES] = { 30, 6, 5, 5 };
	static constexpr int MedicKit        = 3;  // bandages a medic takes along
	static constexpr int Reach           = 2;  // tiles to hand something over
	static constexpr int FeedBelow       = 45; // before anyone would leave for food by himself
	static constexpr double Drag         = 0.75; // speed of a settler who pulls a cart alone
	static constexpr int LetGoAt         = 2;    // an enemy this close makes him drop the handles

	/** @brief True for a cart or a mining cart. */
	static bool isCart( const QString& itemSID ) { return itemSID == "Cart" || itemSID == "MineCart"; }
	/** @brief Stone, ore, coal and gems. All that goes into a mining cart. */
	static bool isMined( const QString& itemSID ) { return itemSID == "RawStone" || itemSID == "RawOre" || itemSID == "RawCoal" || itemSID == "RawGem"; }

	struct Duty
	{
		bool wheels          = false; // a squad's hand cart, then its key is the item
		unsigned int squadID = 0; // none for a carter
		unsigned int pasture = 0; // where it came from
		unsigned int cart    = 0; // the one it waits at; for a squad's, the item to fetch
		unsigned int puller  = 0; // the settler it walks behind, or who pulls the hand cart
		Position last;            // where he was, for a carter; where the beast was, for a squad's
		Position home;            // where the hand cart stands in quiet times
		QList<unsigned int> load;
		quint64 nextLook = 0, nextFetch = 0; // creatures do not act every tick
		quint64 nextPull = 0; // the hand cart did not get through
	};

	bool automatic = true; // spare beasts pull carts

	bool canTake( unsigned int animalID ) const;
	bool take( unsigned int animalID, unsigned int squadID );
	bool release( unsigned int id );
	/** @brief Gives the squad the free cart nearest to its members. */
	bool takeCart( unsigned int squadID );
	bool has( unsigned int animalID ) const { return m_duty.contains( animalID ); }
	const Duty* duty( unsigned int animalID ) const;
	unsigned int beastOf( unsigned int squadID ) const;
	unsigned int cartOf( unsigned int squadID ) const;
	/** @brief Where the squad's beast or hand cart is. Zero if it has none. */
	Position storeOf( unsigned int squadID ) const;
	int squadCarts() const;
	int carters() const;
	/** @brief How much of one kind the squad's beast or hand cart has with it. */
	int carried( unsigned int squadID, Supply kind ) const;

	/** @brief True if a beast pulls the cart this settler holds. */
	bool pulled( unsigned int gnomeID ) const;
	bool waitsAt( unsigned int cart ) const;
	/** @brief True while this settler pulls his squad's hand cart. */
	bool tows( unsigned int gnomeID ) const;
	/** @brief Where the member who looks after the hand cart has to go now, or zero. */
	Position errand( Gnome& gnome );
	/** @brief True if a member may take the handles during a fight. */
	bool cartFree( const Gnome& gnome, const Squad& squad ) const;
	/** @brief He found no way for the cart and leaves it for a while. */
	void leaveCart( unsigned int gnomeID );

	/** @brief Medics of a squad keep the bandages they were given. */
	bool isMedic( const Gnome& gnome ) const;
	/** @brief Bolts or bandages this member still needs for a full kit. */
	int lacks( const Gnome& gnome, Supply kind ) const;

	/** @brief Carts cannot climb stairs. Remembers piles where that got in the way. */
	void noCartWay( unsigned int stockpileID );
	bool cartWay( unsigned int stockpileID ) const;

	/** @brief What a beast on duty does in one tick, instead of its own behavior. */
	void tick( Animal& animal );
	void onTick( quint64 tick );

	QVariantMap serialize() const;
	void init();

	quint64 handedOut = 0; // for tests

private:
	Game* g;
	QMap<unsigned int, Duty> m_duty;       // by animal
	QHash<unsigned int, quint64> m_noWay; // by stockpile

	void pull( Animal& animal, Duty& duty );
	void supply( Animal& animal, Duty& duty );
	void handOut( const Position& at, Duty& duty, const Squad& squad );
	bool restock( Animal& animal, Duty& duty, const Squad& squad );
	bool findSupply( Position from, Duty& duty, const Squad& squad );
	void load( unsigned int holder, Duty& duty, const Squad& squad );
	void roll( unsigned int cart, Duty& duty, const Squad& squad );
	Gnome* hand( const Duty& duty, const Squad& squad ) const;
	const Duty* storeDuty( unsigned int squadID ) const;
	void drop( Duty& duty, const Position& at );
	void findCarters();
	Supply kindOf( unsigned int item ) const;
	bool walk( Animal& animal, const Position& to, int near );
};
