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
/** @file monster.h
 *  Hostile creature with aggro-based targeting and combat AI.
 */
#pragma once

#include "../game/creature.h"
#include "legendkinds.h"

/** @brief Hostile creature that attacks gnomes based on an aggro list.
 *
 *  Monsters generate an aggro list of nearby gnomes, select the closest
 *  reachable target, pathfind toward it, and attack in melee.
 */
class Monster : public Creature
{
	friend class MonsterWidget;

public:
	Monster( QString species, int level, Position& pos, Gender gender, Game* game );
	Monster( QVariantMap in, Game* game );
	~Monster();

	virtual void init();

	virtual void updateSprite();

	virtual void serialize( QVariantMap& out );

	CreatureTickResult onTick( quint64 tick, bool seasonChanged, bool dayChanged, bool hourChanged, bool minuteChanged );

	virtual void updateMoveSpeed();

	/** @brief Marks this monster as part of a raid, so it leaves once the siege is hopeless. */
	void setRaider() { m_raider = true; }
	/** @brief Leather, Chainmail or Plate, worn all over. */
	void setArmor( const QString& kind );
	const QString& armor() const { return m_armor; }
	/** @brief What raider number i of a raid in this year wears. The first two years come bare. */
	static QString raidArmor( int year, int i, int amount, int gear = 0 );
	/** @brief The goods its kingdom deals in, as in traits.h. One of them may be on it when it dies. */
	void setLoot( const QStringList& goods ) { m_loot = goods; }
	/** @brief Leaves behind what it wore or carried, now and then. Returns what it was. */
	QString dropLoot();
	static constexpr int ArmorDrop = 30, GoodsDrop = 25; // percent
	/** @brief What squads know it as. Everything that comes in raids counts as a goblin, so one order covers all of them. */
	static QString foe( const QString& species ) { return raiders().contains( species ) ? QString( "Goblin" ) : species; }
	/** @brief Every species that comes from outside to fight. */
	static const QStringList& raiders();
	static bool isUndead( const QString& species ) { return species == "Skeleton" || species == "Zombie" || species == "Wraith"; }
	/** @brief Turns it into one of the monsters of the world. */
	void setLegend( int beast, const LegendKind& kind, int might, const QString& name );
	int legend() const { return m_legend; }
	/** @brief Leads a raid with a relic: tougher than the others, and with a name. */
	void setChampion( int relic, const QString& name );
	int relic() const { return m_relic; }
	/** @brief An old enemy who is back, tougher each time. */
	void setVeteran( int visits, const QString& name );
	void setRealm( int realm ) { m_realm = realm; }
	int realm() const { return m_realm; }
	bool lostHeart = false; // thought about running once, that is enough
	bool bleeds() const { return m_bleeds; }
	/** @brief Leads an army. */
	void setCaptain( const QString& name ) { setChampion( -1, name ); m_captain = true; }
	/** @brief What one blow of his does to a wall. */
	int blow() const { return m_blow ? m_blow : qBound( 1, attribute( "Str" ), 5 ); }
	/** @brief Walks to the spot and strikes at the wall. True when a blow lands. */
	bool goBatter( const Position& spot, const Position& wall );
	bool isCaptain() const { return m_captain; }
	/** @brief Came for goods: takes some from a stockpile and runs, and fights only who is in the way. */
	void setThief() { m_thief = true; }
	bool isThief() const { return m_thief; }
	const QVariantList& booty() const { return m_booty; }
	/** @brief Days it waits before closed gates. */
	void setPatience( int days ) { m_patience = qMax( 1, days ); }
	/** @brief Goes home. */
	void giveUp();
	static constexpr int Pieces = 3, TooClose = 3; // a thief carries, and tiles to a settler he has to deal with
	bool isRaider() const { return m_raider; }
	/** @brief True once this raider has given up and is walking off the map. */
	bool isLeaving() const { return m_leavingSince != 0; }

	bool attack( DamageType dt, AnatomyHeight da, int skill, int strength, Position sourcePos, unsigned int attackerID, AttackResult* result = nullptr, int penetration = 0 );

private:
	void initTaskMap();

	void generateAggroList();

	BT_RESULT actionMove( bool halt );
	BT_RESULT actionAttackTarget( bool halt );
	BT_RESULT actionGetTarget( bool halt );
	BT_RESULT findTarget();
	Creature* enemy( unsigned int id );

	
	int m_level;

	bool leaveMap();
	bool besieges( quint64 tick );
	bool cornered() const;
	/** @brief A step towards other people's goods. False if there are none to be had. */
	bool steal();

	QString m_armor;
	QStringList m_loot;
	int m_legend = -1, m_relic = -1, m_realm = -1; // in the overworld
	int m_blow   = 0;  // damage of its fists, 0 for an ordinary raider
	int m_hide   = 0;
	bool m_heals = false, m_bleeds = true;
	bool m_raider = false;
	quint64 m_blockedSince = 0; // first tick without a reachable target
	quint64 m_leavingSince = 0;
	bool m_captain = false, m_thief = false;
	int m_patience = 1;
	QVariantList m_booty;       // item, material, quality
	unsigned int m_prize = 0;   // what he is after
	quint64 m_nextLook = 0;
};
