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
	/** @brief Leather, Chainmail or Plate, worn all over. Part of the raider, nothing to loot. */
	void setArmor( const QString& kind );
	const QString& armor() const { return m_armor; }
	/** @brief What raider number i of a raid in this year wears. The first two years come bare. */
	static QString raidArmor( int year, int i, int amount );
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

	QString m_armor;
	bool m_raider = false;
	quint64 m_blockedSince = 0; // first tick without a reachable target
	quint64 m_leavingSince = 0;
};
