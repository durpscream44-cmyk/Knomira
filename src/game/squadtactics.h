/*	
	This file is part of Ingnomia https://github.com/rschurade/Ingnomia
    Copyright (C) 2017-2020  Ralph Schurade, Ingnomia Team

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU Affero General Public License as
    published by the Free Software Foundation, either version 3 of the
    License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU Affero General Public License for more details.

    You should have received a copy of the GNU Affero General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/
/** @file squadtactics.h
 *  Roles, rules and the shared target of a squad. Only used while GameState::squadRules is on.
 *  Without it, and outside of fights, squads behave exactly as before.
 */
#pragma once

#include "../base/position.h"

#include <QHash>
#include <QList>
#include <QMap>
#include <QString>
#include <QVariantMap>

class Creature;
class Game;
class Gnome;
struct Squad;

/** @brief What a member is there for. Each role brings a row and a list of rules. */
enum class SquadRole
{
	FIGHTER,
	GUARD,
	RANGED,
	MAGE_SUPPORT,
	MAGE_ATTACK,
	MEDIC,
	COUNT
};

/** @brief One line of a member's list: if this, then that. The first line that fits is done. */
struct SquadRule
{
	enum Condition
	{
		ALWAYS,
		HAS_TARGET,     // the squad has a shared target
		ENEMY_ADJACENT, // to me
		NO_ENEMY_NEAR,  // within number tiles
		ALLY_HIT,       // someone is hitting an ally, see who
		ALLY_BLEEDING,
		ALLY_BELOW,     // an ally's worst body part is below number percent
		BLEEDING,       // myself
		BELOW,          // my worst body part is below number percent
		WORN_OUT,       // tired, sleepy or badly hurt, by the exhaustion rules
		OUTNUMBERED,
		LOW_SUPPLIES,   // fewer than number bolts or bandages, whichever I use
		CART_FREE,      // nobody pulls the squad's hand cart
		CONDITIONS
	};
	enum Action
	{
		ATTACK_TARGET,
		ATTACK_NEAREST,
		ATTACK_HITTER, // whoever ALLY_HIT found
		HEAL,
		REGENERATE,
		BANDAGE,
		TEND,          // bandage myself
		STEP_BACK,
		HOLD,
		FALL_BACK,
		NEAR_LEADER,
		RESTOCK,        // walk to the squad's pack beast or hand cart
		PULL_CART,
		ACTIONS
	};
	enum Who
	{
		ANYONE,
		BACK_ROW,
		LEADER
	};

	Condition condition = ALWAYS;
	Action action       = ATTACK_TARGET;
	int number          = 0;
	Who who             = ANYONE;
	bool enabled        = true;

	QVariantMap serialize() const;
	static SquadRule load( const QVariantMap& in );
	QString text() const;
	bool operator==( const SquadRule& other ) const = default;
};

/** @brief A member's place in the squad. The order of Squad::gnomes gives the position, the first able one leads. */
struct SquadPost
{
	SquadRole role = SquadRole::FIGHTER;
	bool back      = false;
	QList<SquadRule> rules; // empty: the role's own list

	static constexpr int MaxRules = 6;
	static SquadPost of( SquadRole role );
	static QList<SquadRule> preset( SquadRole role );
	static QString roleName( SquadRole role );
	QList<SquadRule> list() const { return rules.isEmpty() ? preset( role ) : rules; }

	QVariantMap serialize() const;
	static SquadPost load( const QVariantMap& in );
};

/** @brief Where a squad spends its time while there is nothing to fight. */
struct SquadDuty
{
	enum Kind
	{
		OFF, // everyone does his own work
		TRAIN,
		DEFEND,
		PATROL,
		KINDS
	};
	Kind kind          = OFF;
	unsigned int place = 0; // for DEFEND and PATROL

	QVariantMap serialize() const { return { { "Kind", (int)kind }, { "Place", place } }; }
	static SquadDuty load( const QVariantMap& in ) { return { (Kind)qBound( 0, in.value( "Kind" ).toInt(), KINDS - 1 ), in.value( "Place" ).toUInt() }; }
	bool operator==( const SquadDuty& other ) const = default;
};

/** @brief A defend position or patrol area the player drew. */
struct SquadPlace
{
	unsigned int id = 0;
	int number      = 0; // lowest free one of its kind
	bool patrol     = false;
	int facing      = 0; // north, east, south, west: where the front row stands
	QList<Position> tiles;

	QString name() const { return ( patrol ? "Patrol area " : "Defend position " ) + QString::number( number ); }
	QVariantMap serialize() const;
	static SquadPlace load( const QVariantMap& in );
};

/** @brief Leads squads through a fight.
 *
 *  A few times a second one look per squad finds the enemies around it, who hits whom and the target
 *  everyone shares. Members then read their own rules against that summary, so nobody searches alone.
 */
class SquadTactics
{
public:
	SquadTactics( Game* game ) : g( game ) {}

	static constexpr int Positions = 5;  // members beyond the fifth fight as plain fighters
	static constexpr int LookEvery = 20;
	static constexpr int ThinkEvery = 5;
	static constexpr int Range     = 8;  // tiles around the squad that count as its fight
	static constexpr int StepPause = 60; // ticks between two steps back
	static constexpr int RetreatTime = 600; // an hour to get away
	static constexpr int Close     = 3;  // tiles, too close to treat anyone
	static constexpr int AlertTime = 7200; // orders for raids begin this long before one arrives

	struct Order
	{
		SquadRule::Action action = SquadRule::ACTIONS; // ACTIONS means none
		unsigned int target      = 0;
		Position to;
	};

	void onTick( quint64 tick );

	/** @brief What this settler should do now, or nullptr to act as without rules. */
	const Order* order( Gnome& gnome );
	/** @brief True for orders that are a walk or a wait and not an attack. */
	static bool isMove( const Order* order );

	/** @brief What the squad is there for right now, its raid order while raiders are near. */
	SquadDuty duty( const Squad& squad ) const;
	/** @brief True for members who stand guard or patrol, so nobody calls them home. */
	bool onDuty( unsigned int gnomeID ) const;
	bool trains( unsigned int gnomeID ) const;
	/** @brief Where this settler should be for his duty. Zero without one, or if there is no way. */
	Position station( Gnome& gnome );
	/** @brief True if a defender should let an enemy go instead of running after it. */
	bool leashed( const Gnome& gnome ) const;
	bool raidAlert() const { return m_alert; }

	unsigned int leader( const Squad& squad ) const;
	/** @brief The post the player gave, or one that suits what the settler can do. */
	SquadPost post( const Squad& squad, unsigned int gnomeID ) const;
	unsigned int target( unsigned int squadID ) const { return m_fights.value( squadID ).target; }
	bool retreating( unsigned int squadID ) const { return m_fights.value( squadID ).retreat; }
	bool fighting( unsigned int squadID ) const { return m_fights.value( squadID ).active; }
	void forget( unsigned int gnomeID ) { m_minds.remove( gnomeID ); }

	quint64 looks    = 0; // for tests and benchmarks
	quint64 retreats = 0;
	quint64 steps    = 0;
	quint64 rescues  = 0; // attacks on whoever hits an ally

private:
	struct Fight
	{
		bool active         = false;
		bool retreat        = false;
		quint64 retreatEnd  = 0; // stands and fights again after this, once per fight
		int strength        = 0; // members when it began
		int allies          = 0;
		int front           = 0; // of those the ones who fight up front
		unsigned int target = 0;
		unsigned int leader = 0;
		QList<unsigned int> enemies;                        // nearest to the leader first
		QList<QPair<unsigned int, unsigned int>> hits;      // enemy and the member it attacks
	};
	struct Mind
	{
		Order order;
		quint64 nextThink = 0, nextStep = 0;
		int waypoint = -1; // of a patrol
	};

	Game* g;
	QHash<unsigned int, Fight> m_fights; // by squad
	QHash<unsigned int, Mind> m_minds;   // by settler
	QHash<unsigned int, Position> m_stations; // of defenders
	QList<unsigned int> m_plan;          // what the stations were made for
	bool m_alert = false;

	void place();
	const SquadPlace* placeOf( const Squad& squad ) const;

	void look( const Squad& squad );
	bool wanted( const Squad& squad, const Creature& enemy, const Gnome& from ) const;
	Order think( Gnome& gnome, const Squad& squad, const Fight& fight, Mind& mind );
	bool attack( Gnome& gnome, const SquadPost& post, unsigned int enemy, Order& order, Mind& mind, const Fight& fight );
	Position away( const Gnome& gnome, const Fight& fight ) const;
	bool adjacentEnemy( const Gnome& gnome, const Fight& fight, unsigned int& enemy ) const;
};
