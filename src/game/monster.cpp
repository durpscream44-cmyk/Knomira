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
/** @file monster.cpp
 *  @brief Hostile creature implementation: aggro management, combat AI, target selection, and sprite handling.
 */
#include "diplomacy.h"
#include "siege.h"
#include "grudges.h"
#include "families.h"
#include "stockpilemanager.h"
#include "stockpile.h"
#include "monster.h"
#include "combat.h"

#include "../base/db.h"
#include "../base/gamestate.h"
#include "../base/global.h"
#include "../base/logger.h"
#include "../base/priorityqueue.h"
#include "../base/util.h"
#include "../game/game.h"
#include "../game/creaturemanager.h"
#include "../game/gnomemanager.h"
#include "../game/inventory.h"
#include "../game/trade.h"
#include "../game/legends.h"
#include "../gfx/sprite.h"
#include "../gfx/spritefactory.h"
#include "../game/world.h"

#include <QDebug>

/** @brief Constructs a new monster of the given species at the specified position.
 *  @param species DB identifier for the monster type.
 *  @param level Monster difficulty level.
 *  @param pos Spawn position on the map.
 *  @param gender Gender of the monster.
 *  @param game Pointer to the owning Game instance. */
Monster::Monster( QString species, int level, Position& pos, Gender gender, Game* game ) :
	Creature( pos, species, gender, species, game )
{
	m_type    = CreatureType::MONSTER;

	QVariantMap mvm = DB::selectRow( "Monsters", species );

	m_btName = mvm.value( "BehaviorTree" ).toString();

	updateSprite();
	m_bleeds = !isUndead( species );
	if ( !m_bleeds ) updateMoveSpeed();

	m_anatomy.init( "Humanoid", false );
}

/** @brief Constructs a monster from serialized save data.
 *  @param in Variant map containing saved monster state.
 *  @param game Pointer to the owning Game instance. */
Monster::Monster( QVariantMap in, Game* game ) :
	Creature( in, game ),
	m_level( in.value( "Level" ).toInt() )
{
	m_type = CreatureType::MONSTER;

	// Goblins only ever arrive in raids, so raiders in older saves can leave too.
	m_raider       = in.value( "Raider", m_species == "Goblin" ).toBool();
	m_blockedSince = in.value( "BlockedSince" ).value<quint64>();
	m_leavingSince = in.value( "LeavingSince" ).value<quint64>();
	m_armor        = in.value( "Armor" ).toString();
	m_captain      = in.value( "Captain" ).toBool();
	m_thief        = in.value( "Thief" ).toBool();
	m_patience     = in.value( "Patience", 1 ).toInt();
	m_booty        = in.value( "Booty" ).toList();
	m_loot         = in.value( "Loot" ).toStringList();
	m_legend       = in.value( "Legend", -1 ).toInt();
	m_relic        = in.value( "Relic", -1 ).toInt();
	m_realm        = in.value( "Realm", -1 ).toInt();
	lostHeart      = in.value( "LostHeart" ).toBool();
	m_blow         = in.value( "Blow" ).toInt();
	m_hide         = in.value( "Hide" ).toInt();
	m_heals        = in.value( "Heals" ).toBool();
	m_bleeds       = in.value( "Bleeds", !isUndead( m_species ) ).toBool();
	setArmor( m_armor );

	updateSprite();
}

/** @brief Serializes monster state (including level) into a variant map.
 *  @param out Output variant map to populate. */
void Monster::serialize( QVariantMap& out )
{
	// animal
	out.insert( "Level", m_level );
	out.insert( "Raider", m_raider );
	if ( !m_armor.isEmpty() ) out.insert( "Armor", m_armor );
	if ( !m_loot.isEmpty() ) out.insert( "Loot", m_loot );
	if ( m_legend >= 0 ) out.insert( "Legend", m_legend );
	if ( m_relic >= 0 ) out.insert( "Relic", m_relic );
	if ( m_realm >= 0 ) out.insert( "Realm", m_realm );
	if ( lostHeart ) out.insert( "LostHeart", true );
	if ( m_blow ) out.insert( "Blow", m_blow );
	if ( m_hide ) out.insert( "Hide", m_hide );
	if ( m_heals ) out.insert( "Heals", true );
	if ( m_captain ) out.insert( "Captain", true );
	if ( m_thief ) out.insert( "Thief", true );
	if ( m_patience > 1 ) out.insert( "Patience", m_patience );
	if ( !m_booty.isEmpty() ) out.insert( "Booty", m_booty );
	out.insert( "Bleeds", m_bleeds );
	out.insert( "BlockedSince", m_blockedSince );
	out.insert( "LeavingSince", m_leavingSince );
	Creature::serialize( out );
}

void Monster::setArmor( const QString& kind )
{
	static const QMap<QString, QPair<float, QString>> kinds { { "Leather", { 2, "leather" } }, { "Chainmail", { 4, "chainmail" } }, { "Plate", { 6, "plate" } } };
	const bool known    = kinds.contains( kind );
	m_armor             = known ? kind : QString();
	m_equipment.natural = ( known ? kinds.value( kind ).first : 0 ) + m_hide;
	const auto split    = m_name.indexOf( " in " );
	if ( split > 0 ) m_name.truncate( split );
	if ( known ) m_name += " in " + kinds.value( kind ).second;
	updateSprite();
}

const QStringList& Monster::raiders()
{
	static const QStringList all = [] {
		QStringList out { "Goblin", "Skeleton", "Zombie" };
		for ( const auto& kind : LegendKind::table() )
			if ( *kind.look && !out.contains( kind.look ) ) out << kind.look;
		return out;
	}();
	return all;
}

void Monster::setLegend( int beast, const LegendKind& kind, int might, const QString& name )
{
	m_legend = beast;
	m_name   = name;
	m_hide   = kind.hide;
	m_heals  = kind.heals;
	m_bleeds = kind.bleeds;
	m_blow   = qRound( ( 5 + might * .9 ) * kind.blow );
	m_moveSpeed = kind.speed;
	m_anatomy.toughen( ( 4 + might * .8 ) * kind.body );
	setSkillLevel( "Unarmed", 100 * might );
	setSkillLevel( "Dodge", qMax( 0, ( kind.speed - 30 ) * 10 ) );
	updateAttackValues();
	setArmor( kind.armor );
}

void Monster::setChampion( int relic, const QString& name )
{
	m_relic = relic;
	m_blow  = 7;
	m_hide  = 1;
	m_name  = name;
	m_anatomy.toughen( 1.6 );
	setArmor( m_armor.isEmpty() || m_armor == "Leather" ? QString( "Chainmail" ) : QString( "Plate" ) );
}

void Monster::setVeteran( int visits, const QString& name )
{
	setChampion( m_relic, name );
	m_blow = qMin( 9, 5 + visits );
	lostHeart = false;
}

QString Monster::dropLoot()
{
	if ( !m_raider ) return QString();
	// What he took is still in good shape.
	for ( const auto& one : m_booty )
	{
		const auto v  = one.toList();
		const auto id = g->inv()->createItem( m_position, v.value( 0 ).toString(), v.value( 1 ).toString() );
		if ( id && DB::select( "HasQuality", "Items", v.value( 0 ).toString() ).toBool() ) g->inv()->setQuality( id, v.value( 2 ).toInt() );
	}
	m_booty.clear();
	QString item, material;
	int quality = 0;
	if ( !m_armor.isEmpty() && rand() % 100 < ArmorDrop )
	{
		static const QMap<QString, QStringList> pieces { { "Leather", { "LeatherHelm", "LeatherCuirass" } }, { "Chainmail", { "ChainHelm", "ChainShirt" } }, { "Plate", { "PlateHelm", "PlateChest" } } };
		item     = pieces.value( m_armor ).at( rand() % 2 );
		material = m_armor == "Leather" ? "CowLeather" : "Copper";
	}
	else if ( !m_loot.isEmpty() && rand() % 100 < GoodsDrop )
	{
		const auto rows = Trade::shelf( m_loot.at( rand() % m_loot.size() ) );
		if ( rows.isEmpty() ) return QString();
		const auto row = rows.at( rand() % rows.size() );
		if ( row.value( "Type" ).toString() == "Animal" ) return QString();
		item     = row.value( "Item" ).toString();
		material = row.value( "Material" ).toString();
		quality  = 1;
	}
	if ( item.isEmpty() ) return QString();
	// Worn and battered, but real.
	const auto id = g->inv()->createItem( m_position, item, material );
	if ( id && DB::select( "HasQuality", "Items", item ).toBool() ) g->inv()->setQuality( id, quality );
	return item;
}

QString Monster::raidArmor( int year, int i, int amount, int gear )
{
	// The first two years come bare, whoever sends them. Later good smiths are years ahead of others.
	if ( year >= 3 ) year = qMax( 0, year + 2 * gear );
	if ( year < 3 || i >= ( year < 6 ? amount / 3 : amount / 2 ) ) return QString();
	return year < 5 ? "Leather" : year < 8 ? ( i % 2 ? "Leather" : "Chainmail" ) : ( i % 3 ? "Chainmail" : "Plate" );
}

/** @brief Destructor. */
Monster::~Monster()
{
}

/** @brief Initializes the monster: inserts into world, sets up behavior tree,
 *         generates initial aggro list, and restores BT state if saved. */
void Monster::init()
{
	g->w()->insertCreatureAtPosition( m_position, m_id );

	initTaskMap();
	loadBehaviorTree( m_btName );
	generateAggroList();

	if ( m_btBlackBoard.contains( "State" ) )
	{
		QVariantMap btm = m_btBlackBoard.value( "State" ).toMap();
		if ( m_behaviorTree )
		{
			m_behaviorTree->deserialize( btm );
			m_btBlackBoard.remove( "State" );
		}
	}
}

/** @brief Rebuilds the monster's sprite from its DB-defined body parts,
 *         handling random sprite variants for front and back views. */
void Monster::updateSprite()
{
	auto parts = DB::selectRows( "Creature_Parts", m_species );

	QVariantMap ordered;
	for ( auto pm : parts )
	{
		ordered.insert( pm.value( "Order" ).toString(), pm );
	}

	QVariantMap randTemp;

	QVariantList def;
	for ( auto vpm : ordered )
	{
		auto pm = vpm.toMap();
		if ( pm.value( "BaseSprite" ).toString().startsWith( "#" ) )
		{
			QString bsa = pm.value( "BaseSprite" ).toString();
			bsa.remove( 0, 1 );
			auto bsl = bsa.split( "|" );

			Global::reseedRandom();
			int rn = rand() % bsl.size();
			randTemp.insert( pm.value( "Part" ).toString() + "Rand", rn );
			pm.insert( "BaseSprite", bsl[rn] );
		}
		def.append( pm );
	}

	// Drawn with the settlers' armor, which has the same size.
	const auto armor = [&]( QVariantList& list, const QString& end ) {
		if ( m_armor.isEmpty() ) return;
		const QString material = m_armor == "Leather" ? "CowLeather" : "Iron";
		for ( const QString part : { "Chest", "Head" } )
			list.append( QVariantMap { { "Part", part == "Chest" ? "ArmorTorso" : "ArmorHead" }, { "BaseSprite", "Gnome" + m_armor + part + "Armor" + end }, { "Tint", "Material" }, { "Material", material } } );
	};
	armor( def, "" );

	auto partsBack = DB::selectRows( "Creature_Parts", m_species + "Back" );

	QVariantMap orderedBack;
	for ( auto pm : partsBack )
	{
		orderedBack.insert( pm.value( "Order" ).toString(), pm );
	}

	QVariantList defBack;
	for ( auto vpm : orderedBack )
	{
		auto pm = vpm.toMap();
		if ( pm.value( "BaseSprite" ).toString().startsWith( "#" ) )
		{
			QString bsa = pm.value( "BaseSprite" ).toString();
			bsa.remove( 0, 1 );
			auto bsl = bsa.split( "|" );

			Global::reseedRandom();
			int rn = randTemp.value( pm.value( "Part" ).toString() + "Rand" ).toInt();
			pm.insert( "BaseSprite", bsl[rn] + "Back" );
		}
		defBack.append( pm );
	}

	armor( defBack, "Back" );

	m_spriteID = g->sf()->setCreatureSprite( m_id, def, defBack, isDead() )->uID;
}

/** @brief Updates the monster's movement speed. Currently uses a fixed value (TODO: DB lookup). */
void Monster::updateMoveSpeed()
{
	//TODO add monster values to movespeed table
	//int skill = getSkillLevel( "Hauling" );
	int speed   = m_species == "Zombie" ? 35 : 50; //DB::execQuery( "SELECT Speed FROM MoveSpeed WHERE CREATURE = \"Gnome\" AND SkillLevel = \"" + QString::number( skill ) + "\"" ).toInt();
	m_moveSpeed = qMax( 30, speed );
}

/** @brief Registers monster behavior tree action/condition callbacks (movement, targeting, combat). */
void Monster::initTaskMap()
{
	using namespace std::placeholders;
	//m_behaviors.insert( "", std::bind( &Monster::condition, this, _1 ) );
	//m_behaviors.insert( "", std::bind( &Monster::action, this, _1 ) );
	m_behaviors.insert( "IsMale", std::bind( &Monster::conditionIsMale, this, _1 ) );
	m_behaviors.insert( "IsFemale", std::bind( &Monster::conditionIsFemale, this, _1 ) );
	m_behaviors.insert( "IsDay", std::bind( &Monster::conditionIsDay, this, _1 ) );
	m_behaviors.insert( "IsNight", std::bind( &Monster::conditionIsNight, this, _1 ) );

	m_behaviors.insert( "TargetAdjacent", std::bind( &Monster::conditionTargetAdjacent, this, _1 ) );

	m_behaviors.insert( "RandomMove", std::bind( &Monster::actionRandomMove, this, _1 ) );
	m_behaviors.insert( "Move", std::bind( &Monster::actionMove, this, _1 ) );
	m_behaviors.insert( "GetTarget", std::bind( &Monster::actionGetTarget, this, _1 ) );
	m_behaviors.insert( "AttackTarget", std::bind( &Monster::actionAttackTarget, this, _1 ) );
}

/** @brief Generates a randomized aggro list from all non-mission gnomes, sorted by random priority. */
void Monster::generateAggroList()
{
	m_aggroList.clear();
	Global::reseedRandom();
	for ( auto& gn : g->gm()->gnomes() )
	{
		// Nobody lays a hand on children.
		if ( !gn->isOnMission() && g->families()->adult( gn->id() ) )
		{
			AggroEntry ae { rand() % 100, gn->id() };
			m_aggroList.append( ae );
		}
	}
	std::sort( m_aggroList.begin(), m_aggroList.end() );
}

/** @brief Per-tick update: processes cooldowns, checks death/destroy status, follows leader,
 *         regenerates aggro list if empty, and ticks the behavior tree.
 *  @param tickNumber Current game tick.
 *  @param seasonChanged Whether the season changed this tick.
 *  @param dayChanged Whether the day changed this tick.
 *  @param hourChanged Whether the hour changed this tick.
 *  @param minuteChanged Whether the minute changed this tick.
 *  @return Tick result (OK, DEAD, TODESTROY). */
CreatureTickResult Monster::onTick( quint64 tickNumber, bool seasonChanged, bool dayChanged, bool hourChanged, bool minuteChanged )
{
	processCooldowns( tickNumber );

	m_anatomy.setFluidLevelonTile( g->w()->fluidLevel( m_position ) );

	if ( m_anatomy.statusChanged() )
	{
		auto status = m_anatomy.status();
		if ( status & AS_DEAD )
		{
			Global::logger().log( LogType::COMBAT, "The " + m_name + " died.", m_id );
			die();
			// TODO check for other statuses
		}
	}

	if ( m_toDestroy )
	{
		m_lastOnTick = tickNumber;
		return CreatureTickResult::TODESTROY;
	}
	if ( isDead() )
	{
		m_lastOnTick = tickNumber;
		return CreatureTickResult::DEAD;
	}

	Position oldPos = m_position;

	if ( m_followID && !m_followPosition.isZero() && m_position != m_followPosition )
	{
		m_position = m_followPosition;
		move( oldPos );
		m_lastOnTick = tickNumber;
		return CreatureTickResult::OK;
	}

	setThoughtBubble( "" );

	if ( m_aggroList.isEmpty() )
	{
		generateAggroList();
	}

	if ( m_raider && !m_leavingSince && m_blockedSince && tickNumber - m_blockedSince >= quint64( m_patience ) * Global::util->ticksPerDay )
	{
		giveUp();
		Global::logger().log( LogType::RAID, m_name + " gave up the siege.", m_id );
	}

	if ( m_heals && tickNumber % 20 == 0 ) m_anatomy.heal( .002f );

	if ( Combat::fainted( *this ) )
	{
		m_lastOnTick = tickNumber;
		return CreatureTickResult::OK;
	}

	if ( m_leavingSince )
	{
		if ( leaveMap() )
		{
			g->legends()->left( *this );
			g->grudges()->escaped( *this );
			for ( const auto& one : m_booty )
			{
				const auto v = one.toList();
				g->diplomacy()->stolen( Trade::label( v.value( 0 ).toString(), v.value( 1 ).toString() ), 1, g->inv()->getTradeValue( v.value( 0 ).toString(), v.value( 1 ).toString(), v.value( 2 ).toUInt() ) );
			}
			g->w()->removeCreatureFromPosition( m_position, m_id );
			destroy();
			m_lastOnTick = tickNumber;
			return CreatureTickResult::TODESTROY;
		}
	}
	else if ( m_thief && !cornered() && steal() )
	{
		// on his way
	}
	else if ( besieges( tickNumber ) )
	{
		// at the gate
	}
	else if ( m_behaviorTree )
	{
		m_behaviorTree->tick();
	}

	move( oldPos );

	m_lastOnTick = tickNumber;

	return CreatureTickResult::OK;
}

/** @brief Nobody came out and the time for waiting is over: he works on the walls until there is somebody to fight. */
bool Monster::besieges( quint64 tick )
{
	if ( !m_raider || m_thief || m_legend >= 0 || !m_blockedSince || tick < m_blockedSince + quint64( m_patience ) * Siege::Parley * Global::util->ticksPerDay / 24 ) return false;
	if ( ( tick + m_id ) % 50 == 0 && findTarget() == BT_RESULT::SUCCESS )
	{
		m_blockedSince = 0;
		m_currentPath.clear();
		return false;
	}
	return g->siege()->batter( *this );
}

bool Monster::goBatter( const Position& spot, const Position& wall )
{
	m_currentAttackTarget = 0;
	if ( m_position != spot )
	{
		if ( currentTarget() != spot )
		{
			m_currentPath.clear();
			setCurrentTarget( spot );
		}
		actionMove( false );
		return false;
	}
	m_facing = getFacing( m_position, wall );
	if ( m_rightHandCooldown > 0 || m_globalCooldown > 0 ) return false;
	m_rightHandCooldown = Siege::Swing;
	return true;
}

void Monster::giveUp()
{
	m_leavingSince        = GameState::tick;
	m_currentAttackTarget = 0;
	m_prize               = 0;
	m_currentPath.clear();
	setCurrentTarget( Position() );
}

bool Monster::cornered() const
{
	for ( auto* gnome : g->gm()->gnomes() )
		if ( g->families()->adult( gnome->id() ) && !gnome->isDead() && !gnome->isUnconscious() && !gnome->goneOffMap() && gnome->getPos().z == m_position.z &&
			 qMax( qAbs( gnome->getPos().x - m_position.x ), qAbs( gnome->getPos().y - m_position.y ) ) <= ( gnome->equipment().rightHandHeld.item.isEmpty() ? 1 : TooClose ) &&
			 g->w()->regionMap().checkConnectedRegions( m_position, gnome->getPos() ) ) return true;
	return false;
}

bool Monster::steal()
{
	// He has turned to fight on the way out, now he goes on.
	if ( !m_booty.isEmpty() ) { giveUp(); return true; }
	auto* inv        = g->inv();
	const auto there = [&]( unsigned int id ) {
		return id && inv->itemExists( id ) && inv->isInStockpile( id ) && !inv->isHeldBy( id ) && !inv->isInJob( id ) && !inv->isInContainer( id ) && !g->legends()->isRelic( id );
	};
	const auto worth = [&]( unsigned int id ) { return inv->getTradeValue( inv->itemSID( id ), inv->materialSID( id ), DB::select( "HasQuality", "Items", inv->itemSID( id ) ).toBool() ? inv->quality( id ) : 2 ); };
	if ( !there( m_prize ) )
	{
		m_prize = 0;
		if ( GameState::tick < m_nextLook ) return false;
		m_nextLook = GameState::tick + 100;
		// One look at each heap is enough to know what it is.
		QList<QPair<int, unsigned int>> seen;
		for ( const auto pileID : g->spm()->allStockpiles() )
			if ( auto* pile = g->spm()->getStockpile( pileID ) )
				for ( const auto* field : pile->getFields() )
				{
					if ( field->items.empty() || !g->w()->regionMap().checkConnectedRegions( m_position, field->pos ) ) continue;
					for ( const auto id : field->items )
						if ( there( id ) ) { seen.append( { int( worth( id ) * qMin( Pieces, int( field->items.size() ) ) ), id } ); break; }
				}
		if ( seen.isEmpty() ) return false;
		std::sort( seen.begin(), seen.end(), []( const auto& a, const auto& b ) { return a.first > b.first; } );
		// Not all of them run to the same heap.
		m_prize               = seen.at( rand() % qMin( 6, int( seen.size() ) ) ).second;
		m_currentAttackTarget = 0;
		m_currentPath.clear();
		setCurrentTarget( inv->getItemPos( m_prize ) );
	}
	if ( m_currentAttackTarget || currentTarget() != inv->getItemPos( m_prize ) )
	{
		m_currentAttackTarget = 0;
		m_currentPath.clear();
		setCurrentTarget( inv->getItemPos( m_prize ) );
	}
	m_blockedSince = 0;
	switch ( actionMove( false ) )
	{
		case BT_RESULT::FAILURE:
			m_prize = 0;
			return false;
		case BT_RESULT::SUCCESS:
			break;
		default:
			return true;
	}
	PositionEntry here;
	if ( inv->getObjectsAtPosition( m_position, here ) )
	{
		QList<unsigned int> take { m_prize };
		for ( const auto id : here )
			if ( take.size() < Pieces && id != m_prize && there( id ) && inv->isSameTypeAndMaterial( id, m_prize ) ) take << id;
		for ( const auto id : take )
		{
			m_booty << QVariant( QVariantList { inv->itemSID( id ), inv->materialSID( id ), DB::select( "HasQuality", "Items", inv->itemSID( id ) ).toBool() ? int( inv->quality( id ) ) : 2 } );
			if ( inv->quality( id ) >= 6 ) g->grudges()->robbed( *this, inv->madeBy( id ), inv->itemSID( id ), inv->materialSID( id ), inv->quality( id ) );
			inv->pickUpItem( id, 1 );
			inv->destroyObject( id );
		}
	}
	if ( !m_booty.isEmpty() )
	{
		const auto v = m_booty.first().toList();
		Global::logger().log( LogType::RAID, QString( "%1 took %2 %3 and runs." ).arg( m_name ).arg( m_booty.size() ).arg( Trade::label( v.value( 0 ).toString(), v.value( 1 ).toString() ) ), m_id );
	}
	giveUp();
	return true;
}

/** @brief Walks a raider that gave up to a reachable map edge.
 *  @return True once it is gone, or after a day if it could not find a way out. */
bool Monster::leaveMap()
{
	if ( GameState::tick - m_leavingSince >= (quint64)Global::util->ticksPerDay )
	{
		return true;
	}
	if ( currentTarget().isZero() )
	{
		bool found    = false;
		const auto to = Global::util->reachableBorderPos( m_position, found );
		if ( found )
		{
			setCurrentTarget( to );
		}
		return false;
	}
	switch ( actionMove( false ) )
	{
		case BT_RESULT::SUCCESS:
			return true;
		case BT_RESULT::FAILURE:
			setCurrentTarget( Position() ); // the way is blocked, pick another edge
			break;
		default:
			break;
	}
	return false;
}

/** @brief Behavior tree action: moves the monster along its current path toward the target.
 *         Clears path on halt. Checks target adjacency and validity during movement.
 *  @param halt Whether to halt and clear the current path.
 *  @return RUNNING while moving, SUCCESS on arrival, FAILURE if path is blocked, IDLE if halted. */
BT_RESULT Monster::actionMove( bool halt )
{
	if ( halt )
	{
		m_currentPath.clear();
		return BT_RESULT::IDLE;
	}

	// monster has a path, move on path and return
	if ( !m_currentPath.empty() )
	{
		if ( m_currentAttackTarget )
		{
			if ( conditionTargetAdjacent( false ) == BT_RESULT::SUCCESS )
			{
				m_currentPath.clear();
				return BT_RESULT::SUCCESS;
			}

			if ( conditionTargetPositionValid( false ) == BT_RESULT::FAILURE )
			{
				m_currentPath.clear();
				return BT_RESULT::FAILURE;
			}
		}

		if ( !moveOnPath() )
		{
			m_currentPath.clear();
			return BT_RESULT::FAILURE;
		}
		return BT_RESULT::RUNNING;
	}

	Position targetPos = currentTarget();

	// a caster that already has its target in range needs no path
	if ( m_combat && m_currentAttackTarget && conditionTargetAdjacent( false ) == BT_RESULT::SUCCESS )
	{
		return BT_RESULT::SUCCESS;
	}

	// check if we are already on the tile
	if ( m_position == targetPos )
	{
		return BT_RESULT::SUCCESS;
	}

	PathFinderResult pfr = g->pf()->getPath( m_id, m_position, targetPos, m_ignoreNoPass, m_currentPath );
	switch ( pfr )
	{
		case PathFinderResult::NoConnection:
			return BT_RESULT::FAILURE;
		case PathFinderResult::Running:
		case PathFinderResult::FoundPath:
			return BT_RESULT::RUNNING;
	}
	return BT_RESULT::RUNNING;
}

/** @brief Behavior tree action: attacks the current target creature if alive and in range.
 *         Uses unarmed combat with strength-based damage and cooldown.
 *  @param halt Whether to halt (unused).
 *  @return RUNNING while target is alive, FAILURE if target is dead or missing. */
BT_RESULT Monster::actionAttackTarget( bool halt )
{
	Creature* creature = enemy( m_currentAttackTarget );
	if ( creature && creature->isAlive() )
	{
		m_facing = getFacing( m_position, creature->getPos() );

		if ( !g->combat()->tryCast( *this, *creature ) && Combat::adjacent( m_position, creature->getPos() ) &&
			 m_rightHandCooldown <= 0 && m_globalCooldown <= 0 )
		{
			AttackRequest swing;
			swing.attackerID = m_id;
			swing.targetID   = m_currentAttackTarget;
			swing.type       = DT_BLUNT;
			swing.skill      = getSkillLevel( "Unarmed" );
			swing.damage     = m_blow ? m_blow : qMin( 5, attribute( "Str" ) );
			swing.interval   = qMax( 5, 20 - m_rightHandAttackSkill );
			const auto status = g->combat()->request( swing ).status;
			if ( status == AttackStatus::NO_TARGET || status == AttackStatus::NOT_HOSTILE )
			{
				m_currentAttackTarget = 0;
				return BT_RESULT::FAILURE;
			}
		}
		return BT_RESULT::RUNNING;
	}
	m_currentAttackTarget = 0;

	return BT_RESULT::FAILURE;
}

/** @brief Behavior tree action: selects the closest reachable gnome from the aggro list as the attack target.
 *         Removes dead gnomes from the list during iteration.
 *  @param halt Whether to halt (unused).
 *  @return SUCCESS if a target was selected, FAILURE if no valid target exists. */
BT_RESULT Monster::actionGetTarget( bool halt )
{
	const auto result = findTarget();
	if ( result == BT_RESULT::SUCCESS )
	{
		m_blockedSince = 0;
	}
	else if ( !m_blockedSince )
	{
		m_blockedSince = GameState::tick;
	}
	return result;
}

/** @brief A gnome, or a battle beast that has fought this monster. */
Creature* Monster::enemy( unsigned int id )
{
	if ( Creature* gnome = g->gm()->gnome( id ) ) return gnome->goneOffMap() ? nullptr : gnome;
	Creature* animal = GameState::battleBeasts ? g->cm()->creature( id ) : nullptr;
	return animal && animal->isBattleBeast() ? animal : nullptr;
}

/** @brief Picks the closest reachable gnome from the aggro list. */
BT_RESULT Monster::findTarget()
{
	++g->combat()->stats.targetSearches;
	if ( m_aggroList.size() )
	{
		unsigned int minDistance = std::numeric_limits<unsigned int>::max();
		const auto myPos         = getPos();
		const Creature* selectedTarget = nullptr;
		for ( auto it = m_aggroList.begin(); it != m_aggroList.end(); )
		{
			const Creature* creature = enemy( it->id );
			if ( creature && !creature->isDead() )
			{
				// Distance is cheap, reachability is not. Only ask for units that would be closer.
				const auto otherPos     = creature->getPos();
				const unsigned int dist = myPos.distSquare( otherPos );
				if ( dist < minDistance && creature->isAlive() && g->w()->regionMap().checkConnectedRegions( myPos, otherPos ) )
				{
					selectedTarget = creature;
					minDistance    = dist;
				}
				++it;
			}
			else
			{
				it = m_aggroList.erase( it );
			}
		}
		if ( selectedTarget )
		{
			m_currentAttackTarget = selectedTarget->id();
			setCurrentTarget( selectedTarget->getPos() );
			return BT_RESULT::SUCCESS;
		}
		else
		{
			return BT_RESULT::FAILURE;
		}
	}
	else
	{
		//TODO even though aggro list is empty, check for other threats around
	}
	return BT_RESULT::FAILURE;
}

/** @brief Handles an incoming attack on this monster. Determines attack side based on facing,
 *         rolls dodge vs. attacker skill, applies damage on hit, and updates aggro for the attacker.
 *  @param dt Type of damage (e.g., DT_BLUNT).
 *  @param da Height of the attack on the body.
 *  @param skill Attacker's combat skill level.
 *  @param strength Attacker's damage strength.
 *  @param sourcePos Position the attack originates from.
 *  @param attackerID ID of the attacking creature.
 *  @return Always returns true. */
bool Monster::attack( DamageType dt, AnatomyHeight da, int skill, int strength, Position sourcePos, unsigned int attackerID, AttackResult* result, int penetration )
{
	// from which side is the attack coming
	AnatomySide ds = AS_CENTER;
	switch ( m_facing )
	{
		case 0:
			if ( m_position.x < sourcePos.x )
				ds = AS_FRONT;
			else if ( m_position.x > sourcePos.x )
				ds = AS_BACK;
			if ( m_position.y < sourcePos.y )
				ds = AnatomySide( ds | AS_RIGHT );
			else if ( m_position.y > sourcePos.y )
				ds = AnatomySide( ds | AS_LEFT );
			break;
		case 1:
			if ( m_position.x < sourcePos.x )
				ds = AS_LEFT;
			else if ( m_position.x > sourcePos.x )
				ds = AS_RIGHT;
			if ( m_position.y < sourcePos.y )
				ds = AnatomySide( ds | AS_FRONT );
			else if ( m_position.y > sourcePos.y )
				ds = AnatomySide( ds | AS_BACK );
			break;
		case 2:
			if ( m_position.x > sourcePos.x )
				ds = AS_FRONT;
			else if ( m_position.x < sourcePos.x )
				ds = AS_BACK;
			if ( m_position.y > sourcePos.y )
				ds = AnatomySide( ds | AS_RIGHT );
			else if ( m_position.y < sourcePos.y )
				ds = AnatomySide( ds | AS_LEFT );
			break;
		case 3:
			if ( m_position.x > sourcePos.x )
				ds = AS_LEFT;
			else if ( m_position.x < sourcePos.x )
				ds = AS_RIGHT;
			if ( m_position.y > sourcePos.y )
				ds = AnatomySide( ds | AS_FRONT );
			else if ( m_position.y < sourcePos.y )
				ds = AnatomySide( ds | AS_BACK );
			break;
	}
	// attacker skill vs our dodge or block chance

	int dodge = Combat::dodge( *this );
	if ( ds & AS_BACK )
	{
		skill *= 1.5;
	}

	const bool hit = rand() % 100 < Combat::hitChance( skill, dodge );

	if ( hit )
	{
		applyBlow( dt, da, ds, strength, penetration, result );
	}
	else
	{
		Global::logger().log( LogType::COMBAT, m_name + " dodged the attack. Skill:" + QString::number( skill ) + " Dodge: " + QString::number( dodge ), m_id );
	}

	if ( m_leavingSince && attackerID )
	{
		// Turn and fight anyone who attacks on the way out.
		m_leavingSince = 0;
		m_blockedSince = 0;
		m_currentPath.clear();
	}

	noteAttacker( attackerID, strength );

	return true;
}