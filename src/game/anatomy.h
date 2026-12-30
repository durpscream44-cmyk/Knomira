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
/** @file anatomy.h
 *  Body part system for creatures. Tracks individual body parts with HP,
 *  applies damage with armor reduction, handles bleeding and healing,
 *  and determines death/unconsciousness from blood loss or vital part destruction.
 */
#pragma once

#include "../base/enums.h"

#include <QSet>
#include <QString>
#include <QVariantMap>

struct Equipment;

/** @brief Outcome of one blow after armor. */
struct DamageResult
{
	CreaturePart part = KCP_NONE;
	int damage        = 0;
	bool bleeding     = false;
	bool killed       = false;
};

/** @brief A single body part with HP, parent/child hierarchy, and location metadata. */
struct AnatomyPart
{
	CreaturePart id;

	CreaturePart parent = (CreaturePart)KCP_NONE;
	QList<CreaturePart> children;

	bool isInside = false;
	bool isVital  = false;

	AnatomyHeight height;
	AnatomySide side;

	int hp;
	int maxHP;
};

/** @brief Manages a creature's body parts, damage, bleeding, healing, and death state.
 *
 *  Initialized from a database anatomy type (e.g. "Humanoid", "Animal").
 *  Tracks per-part HP, applies incoming damage with armor reduction,
 *  manages blood level and bleeding rate, and reports status changes
 *  (wounded, unconscious, dead).
 */
class Anatomy
{
	friend class GnomeWidget;
	friend class MonsterWidget;
	friend class AnimalWidget;

public:
	Anatomy();
	~Anatomy();

	void init( QString type, bool isAquatic );
	QVariantMap serialize() const;
	void deserialize( QVariantMap state );

	DamageResult damage( Equipment* eq, DamageType dt, AnatomyHeight da, AnatomySide ds, int strength, int penetration = 0 );

	bool empty() const { return m_parts.isEmpty(); }
	bool isBleeding() const { return m_bleeding > 0; }
	void stopBleeding() { m_bleeding = 0; }
	/** @brief Blood lost per tick. */
	float bleeding() const { return m_bleeding; }
	/** @brief First aid without a bandage. */
	void pressWound() { m_bleeding /= 2; }
	/** @brief A larger body takes this many times as much. */
	void toughen( double times );
	/** @brief Dresses the worst wound. It heals half as fast again until a full night's healing is used up. */
	void dress();
	bool dressed() const { return m_dressing > 0; }
	/** @brief Health of the worst wounded part that still works, from 0 to 1. A body without wounds is 1. */
	float worstPart() const;
	/** @brief Restores HP to that part. Destroyed parts stay destroyed.
	 *  @return HP restored. */
	int restore( int amount );

	/** @brief True if the body has this part and it still works. */
	bool usable( CreaturePart part ) const { return m_parts.contains( part ) && m_parts.value( part ).hp > 0; }

	// Share of a part's full HP healed per tick. 4800 ticks are eight hours, 14400 a day.
	static constexpr float SleepHealing = 0.25f / 4800; // a quarter in a full night of eight hours
	static constexpr float RestHealing  = 0.25f / 14400; // a quarter a day for animals, which never lie down to sleep
	static constexpr float Clotting     = 0.00025f;
	/** @brief Heals every wounded part that still works. Small amounts add up between calls. */
	void heal( float amount = SleepHealing );

	bool statusChanged();
	AnatomyStatus status() const;

	void setFluidLevelonTile( unsigned char fluidLevel );

	AnatomyHeight randomAttackHeight() const;

private:
	QString m_type;

	bool m_isAquatic = false;

	double m_tough = 1;
	float m_blood    = 5000;
	float m_bleeding = 0.0;
	float m_healing  = 0.0; // share healed since the last full round, so small parts gain whole HP in step

	CreaturePart m_dressed = KCP_NONE;
	float m_dressing       = 0.0; // share of healing the dressing still speeds up

	bool m_statusChanged   = false;
	AnatomyStatus m_status = AS_HEALTHY;

	QHash<CreaturePart, AnatomyPart> m_parts;
};
