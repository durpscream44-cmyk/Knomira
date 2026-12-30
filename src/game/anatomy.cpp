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
/** @file anatomy.cpp
 *  @brief Body part system for creatures: anatomy initialization, wound tracking,
 *         damage application, healing, and armor coverage via Equipment.
 */
#include "anatomy.h"

#include "../base/db.h"
#include "../base/global.h"
#include "../game/creature.h"

#include <QDebug>

/** @brief Default constructor. Creates an uninitialized Anatomy. Call init() to set up body parts. */
Anatomy::Anatomy()
{
}

/** @brief Destructor. */
Anatomy::~Anatomy()
{
}

/**
 * @brief Initializes the anatomy from the database for a given creature type.
 *
 * Loads all body parts from the "Anatomy_Parts" DB table, setting their height,
 * side, vitality, and HP. Also establishes parent-child relationships between parts.
 * Falls back to "Dummy" anatomy if the given type has no root part defined.
 *
 * @param type The anatomy type identifier (e.g., "Humanoid", "Animal", "Fish").
 * @param isAquatic Whether the creature is aquatic (cannot drown).
 */
void Anatomy::init( QString type, bool isAquatic )
{
	m_type = type;
	m_isAquatic = isAquatic || ( type == "Fish" );

	auto def = DB::selectRow( "Anatomy", type );

	QString root = def.value( "Root" ).toString();

	if ( root.isEmpty() )
	{
		type = "Dummy";
		def  = DB::selectRow( "Anatomy", type );
		root = def.value( "Root" ).toString();
	}

	auto rows = DB::selectRows( "Anatomy_Parts", type );

	for ( auto row : rows )
	{
		AnatomyPart ap;
		ap.id     = Global::creaturePartLookUp.value( row.value( "ID2" ).toString() );
		ap.parent = Global::creaturePartLookUp.value( row.value( "Parent" ).toString() );

		QString sh = row.value( "Height" ).toString();
		if ( sh == "High" )
			ap.height = AH_HIGH;
		else if ( sh == "Middle" )
			ap.height = AH_MIDDLE;
		else
			ap.height = AH_LOW;

		QString ss = row.value( "Side" ).toString();
		if ( ss == "Left" )
			ap.side = AS_LEFT;
		else if ( ss == "Right" )
			ap.side = AS_RIGHT;
		else
			ap.side = AS_CENTER;

		ap.isInside = row.value( "IsInside" ).toBool();
		ap.isVital  = row.value( "IsVital" ).toBool();
		ap.hp       = row.value( "HP" ).toInt();
		ap.maxHP    = row.value( "HP" ).toInt();

		m_parts.insert( ap.id, ap );
	}

	for ( auto row : rows )
	{
		auto id     = Global::creaturePartLookUp.value( row.value( "ID2" ).toString() );
		auto parent = Global::creaturePartLookUp.value( row.value( "Parent" ).toString() );

		m_parts[parent].children.append( id );
	}
}

/**
 * @brief Serializes the anatomy state to a QVariantMap for save games.
 *
 * Stores the anatomy type, blood level, bleeding rate, status flags,
 * aquatic flag, and the HP of each body part.
 *
 * @return A QVariantMap containing all anatomy state data.
 */
void Anatomy::toughen( double times )
{
	m_tough *= times;
	for ( auto& part : m_parts )
	{
		part.hp    = qMax( 1, qRound( part.hp * times ) );
		part.maxHP = qMax( 1, qRound( part.maxHP * times ) );
	}
}

QVariantMap Anatomy::serialize() const
{
	QVariantMap out;

	out.insert( "Type", m_type );
	out.insert( "Blood", m_blood );
	out.insert( "Bleeding", m_bleeding );
	out.insert( "Healing", m_healing );
	if ( m_dressing > 0 )
	{
		out.insert( "Dressed", (int)m_dressed );
		out.insert( "Dressing", m_dressing );
	}
	out.insert( "Status", m_status );
	if ( m_tough != 1 ) out.insert( "Tough", m_tough );
	out.insert( "Aquatic", m_isAquatic );

	QVariantList vlParts;

	for ( auto part : m_parts )
	{
		QVariantMap vm;
		vm.insert( "ID", part.id );
		vm.insert( "HP", part.hp );

		vlParts.append( vm );
	}
	out.insert( "Parts", vlParts );

	return out;
}

/**
 * @brief Restores anatomy state from a previously serialized QVariantMap.
 *
 * Re-initializes the anatomy from the database, then overwrites HP values
 * and status/blood/bleeding from the saved data.
 *
 * @param in The QVariantMap produced by serialize().
 */
void Anatomy::deserialize( QVariantMap in )
{
	m_type = in.value( "Type" ).toString();
	init( m_type, in.value( "Aquatic" ).toBool() );
	m_tough = 1;
	toughen( in.value( "Tough", 1. ).toDouble() );

	m_statusChanged = true;
	m_status        = (AnatomyStatus)in.value( "Status" ).toUInt();
	m_blood         = in.value( "Blood" ).toFloat();
	m_bleeding      = in.value( "Bleeding" ).toFloat();
	m_healing       = in.value( "Healing" ).toFloat();
	m_dressed       = (CreaturePart)in.value( "Dressed", (int)KCP_NONE ).toInt();
	m_dressing      = in.value( "Dressing" ).toFloat();

	auto vl = in.value( "Parts" ).toList();
	for ( auto vpart : vl )
	{
		auto vm         = vpart.toMap();
		CreaturePart id = (CreaturePart)vm.value( "ID" ).toUInt();
		if ( m_parts.contains( id ) )
		{
			m_parts[id].hp = vm.value( "HP" ).toFloat();
		}
	}
}

/**
 * @brief Applies damage to the anatomy from an incoming attack.
 *
 * Determines which body part is hit based on attack height and side, then
 * applies damage reduced by the creature's equipment armor. If the hit part
 * is already destroyed, traverses up to parent parts. Slash/piercing attacks
 * that deal significant damage cause bleeding. Destroying a vital part kills
 * the creature.
 *
 * @param eq Pointer to the creature's Equipment for damage reduction lookup.
 * @param dt The type of damage (slash, piercing, blunt).
 * @param da The height of the attack (low, middle, high).
 * @param ds The side of the attack (left, right, center/front/back).
 * @param strength The raw damage value of the attack.
 * @param penetration Points of armor the attack ignores.
 * @return The part that was hit and what happened to it.
 */
DamageResult Anatomy::damage( Equipment* eq, DamageType dt, AnatomyHeight da, AnatomySide ds, int strength, int penetration )
{
	DamageResult result;
	const bool wasDead = m_status & AS_DEAD;
	// get part that is hit
	CreaturePart hitPart = KCP_NONE;

	bool left   = (bool)( ds & AS_LEFT );
	bool right  = (bool)( ds & AS_RIGHT );
	bool center = (bool)( ds & AS_FRONT ) || (bool)( ds & AS_BACK );

	int ra;
	switch ( da )
	{
		case AH_LOW:
		{ // hit foot or leg
			if ( !left && !right )
			{
				ra    = rand() % 100;
				left  = ( ra > 50 );
				right = !left;
			}
			ra = rand() % 100;
			if ( left )
			{
				if ( ra > 75 )
				{
					hitPart = CP_LEFT_FOOT;
				}
				else
				{
					hitPart = CP_LEFT_LEG;
				}
			}
			else
			{
				ra = rand() % 100;
				if ( ra > 75 )
				{
					hitPart = CP_RIGHT_FOOT;
				}
				else
				{
					hitPart = CP_RIGHT_LEG;
				}
			}
		}
		break;
		case AH_MIDDLE:
		{
			if ( !left && !right )
			{
				hitPart = CP_TORSO;
			}
			else
			{
				ra = rand() % 100;
				if ( left )
				{
					if ( ra > 50 )
					{
						hitPart = CP_TORSO;
					}
					else
					{
						ra = rand() % 100;
						if ( ra > 75 )
						{
							hitPart = CP_LEFT_HAND;
						}
						else
						{
							hitPart = CP_LEFT_ARM;
						}
					}
				}
				else
				{
					{
						if ( ra > 50 )
						{
							hitPart = CP_TORSO;
						}
						else
						{
							ra = rand() % 100;
							if ( ra > 75 )
							{
								hitPart = CP_RIGHT_HAND;
							}
							else
							{
								hitPart = CP_RIGHT_ARM;
							}
						}
					}
				}
			}

			// hit torso, arm or hand
		}
		break;
		case AH_HIGH:
		{
			// hit head
			hitPart = CP_HEAD;
		}
		break;
	}

	// A blow at the arm of somebody who has none, such as a yak, lands on the body.
	if ( !m_parts.contains( hitPart ) ) hitPart = CP_TORSO;

	if ( m_parts.contains( hitPart ) )
	{
		// A hit on a destroyed part passes to the part it hangs from, up to three
		// levels. Follow it by pointer: assigning through a reference would copy the
		// parent over the destroyed part and leave the parent unhurt.
		AnatomyPart* target = &m_parts[hitPart];
		for ( int level = 0; level < 3 && target->hp <= 0; ++level )
		{
			auto parent = m_parts.find( target->parent );
			if ( parent == m_parts.end() )
			{
				m_status        = AnatomyStatus( m_status | AS_DEAD );
				m_statusChanged = true;
				result.killed   = !wasDead;
				return result;
			}
			target = &parent.value();
		}
		AnatomyPart& part = *target;

		float dr          = qMax( 0.0f, eq->getDamageReduction( part.id ) - penetration );
		// Armor can stop a hit completely but must never heal.
		float finalDamage = qMax( 0.0f, strength - dr );
		part.hp           = part.hp - finalDamage;
		result.part       = part.id;
		result.damage     = finalDamage;
		if ( finalDamage > 0 )
		{
			m_status = AnatomyStatus( m_status | AS_WOUNDED );
		}
		if ( dt == DT_SLASH || dt == DT_PIERCING )
		{
			// Only a wound worth more than a tenth of the part bleeds.
			if ( finalDamage * 10 > part.maxHP )
			{
				m_bleeding += 0.5;
				result.bleeding = true;
			}
		}

		if ( part.hp <= 0 )
		{
			if ( part.isVital )
			{
				m_status        = AnatomyStatus( m_status | AS_DEAD );
				m_statusChanged = true;
			}
		}
	}
	result.killed = !wasDead && m_status & AS_DEAD;
	return result;
}

/**
 * @brief Processes per-tick bleeding and blood regeneration, and checks for status changes.
 *
 * If bleeding, reduces blood level; death occurs below 1000, unconsciousness below 3000.
 * Wounds clot by themselves: from full blood one costs about 500 blood, two about 2000 and
 * three about 4500, which is fatal without help.
 * If not bleeding, slowly regenerates blood and recovers from unconsciousness above 4000.
 * Returns true once when any status flag has changed since the last call.
 *
 * @return True if the anatomy status changed since the previous call.
 */
bool Anatomy::statusChanged()
{
	//m_hp = qMin( 100., m_hp + 0.025 );

	if ( m_bleeding > 0 )
	{
		m_blood -= m_bleeding;
		m_bleeding = qMax( 0.0f, m_bleeding - Clotting );

		if ( m_blood < 1000 )
		{
			m_status        = AnatomyStatus( m_status | AS_DEAD );
			m_statusChanged = true;
		}
		else if ( m_blood < 3000 && !(bool)( m_status & AS_UNCONSCIOUS ) )
		{
			m_status        = AnatomyStatus( m_status | AS_UNCONSCIOUS );
			m_statusChanged = true;
		}
	}
	else
	{
		if ( m_blood < 5000 )
		{
			m_blood += 0.25;
			if ( m_blood > 4000 && (bool)( m_status & AS_UNCONSCIOUS ) )
			{
				unsigned char mask = 0xFF ^ AS_UNCONSCIOUS;
				m_status           = ( AnatomyStatus )( m_status & mask );
				m_statusChanged    = true;
			}
		}
	}

	bool out        = m_statusChanged;
	m_statusChanged = false;
	return out;
}

/**
 * @brief Returns the current anatomy status flags (alive, wounded, unconscious, dead).
 * @return The combined AnatomyStatus bitmask.
 */
AnatomyStatus Anatomy::status() const
{
	return m_status;
}

/**
 * @brief Checks if the creature drowns based on the fluid level on its tile.
 *
 * Non-aquatic creatures die when the fluid level exceeds 5.
 *
 * @param fluidLevel The fluid level (0-8) on the creature's current tile.
 */
void Anatomy::setFluidLevelonTile( unsigned char fluidLevel )
{
	if ( fluidLevel > 5 && !m_isAquatic )
	{
		m_status        = AnatomyStatus( m_status | AS_DEAD );
		m_statusChanged = true;
		qDebug() << "Anatomy: Dead! Drowned";
	}
}

/**
 * @brief Returns a random attack height for use in combat.
 *
 * 50% chance of middle, 25% low, 25% high.
 *
 * @return A randomly chosen AnatomyHeight value.
 */
AnatomyHeight Anatomy::randomAttackHeight() const
{
	auto ra = rand() % 100;

	if ( ra < 50 )
		return AH_MIDDLE;
	else if ( ra < 75 )
		return AH_LOW;
	return AH_HIGH;
}

/**
 * @brief Slowly heals all wounded body parts that still have positive HP.
 *
 * Parts have whole HP, so the share is collected and each part gains a point when it
 * is due: a part with 50 HP sooner than one with 10. Once all
 * parts are fully healed, clears the AS_WOUNDED status flag. Destroyed parts stay
 * destroyed and do not count as wounds.
 *
 * @param amount Share of a part's full HP per call.
 */
void Anatomy::heal( float amount )
{
	if ( !( m_status & AS_WOUNDED ) || m_status & AS_DEAD )
	{
		return;
	}
	if ( m_dressing > 0 )
	{
		// Rounding must not leave a tiny rest that keeps the wound "dressed".
		const float next = m_dressing < 1.5f * amount ? 0.0f : m_dressing - amount;
		auto part        = m_parts.find( m_dressed );
		if ( part != m_parts.end() && part->hp > 0 )
		{
			part->hp = qMin( part->maxHP, part->hp + int( part->maxHP * m_dressing / 2 ) - int( part->maxHP * next / 2 ) );
		}
		m_dressing = next;
	}
	const float before = m_healing;
	m_healing += amount;
	bool stillWounded = false;
	for ( auto& part : m_parts )
	{
		if ( part.hp > 0 && part.hp < part.maxHP )
		{
			part.hp = qMin( part.maxHP, part.hp + int( part.maxHP * m_healing ) - int( part.maxHP * before ) );
			stillWounded |= part.hp < part.maxHP;
		}
	}
	m_healing -= int( m_healing );
	if ( !stillWounded )
	{
		unsigned char mask = 0xFF ^ AS_WOUNDED;
		m_status           = ( AnatomyStatus )( m_status & mask );
		m_statusChanged    = true;
		m_healing          = 0;
	}
}

float Anatomy::worstPart() const
{
	if ( !( m_status & AS_WOUNDED ) ) return 1;
	float worst = 1;
	for ( const auto& part : m_parts )
	{
		if ( part.hp > 0 && part.maxHP > 0 ) worst = qMin( worst, float( part.hp ) / part.maxHP );
	}
	return worst;
}

void Anatomy::dress()
{
	float worst = 1;
	for ( const auto& part : m_parts )
	{
		if ( part.hp <= 0 || part.maxHP <= 0 || float( part.hp ) / part.maxHP >= worst ) continue;
		worst      = float( part.hp ) / part.maxHP;
		m_dressed  = part.id;
		m_dressing = 0.25f;
	}
}

int Anatomy::restore( int amount )
{
	AnatomyPart* worst = nullptr;
	for ( auto& part : m_parts )
	{
		if ( part.hp <= 0 || part.hp >= part.maxHP ) continue;
		// Compare by share of health, then by ID so the choice never depends on hash order.
		if ( !worst || part.hp * worst->maxHP < worst->hp * part.maxHP ||
			 ( part.hp * worst->maxHP == worst->hp * part.maxHP && part.id < worst->id ) ) worst = &part;
	}
	if ( !worst || m_status & AS_DEAD ) return 0;
	const int gained = qMin( amount, worst->maxHP - worst->hp );
	worst->hp += gained;
	return gained;
}
