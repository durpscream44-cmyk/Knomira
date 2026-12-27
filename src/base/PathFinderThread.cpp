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
/** @file PathFinderThread.cpp
 *  @brief A* pathfinding worker thread implementation.
 *
 *  Runs the A* search algorithm on a separate thread, supporting 8-directional
 *  movement, stairs, scaffolds, and ramps. Multiple goals can be searched in a
 *  single invocation by reusing the explored path field.
 */
#include "PathFinderThread.h"

#include "../base/global.h"
#include "../game/world.h"

#include <QDebug>

#include <map>

#define DEADLYFLUIDLEVEL 4

/** @brief Constructs a PathFinderThread worker.
 *  @param world        Pointer to the game World for tile lookups.
 *  @param start        The search origin (typically the shared goal of multiple creatures).
 *  @param goals        Set of target positions to find paths to.
 *  @param ignoreNoPass If true, tiles marked TF_NOPASS are treated as passable.
 *  @param callback     Callback invoked for each goal once its path is found (or not).
 */
PathFinderThread::PathFinderThread( World* world, Position start, const std::unordered_set<Position>& goals, bool ignoreNoPass, PathFinderThread::CompletionCallback callback ) :
	m_world( world ),
	m_start( start ),
	m_goals( goals ),
	m_ignoreNoPass( ignoreNoPass ),
	m_callback( callback )
{
}

/** @brief Entry point for the worker thread. Invokes findPath(). */
void PathFinderThread::operator()()
{
	findPath();
}

bool PathFinderThread::passable( const Position& pos ) const
{
	const Tile& tile = m_world->getTile( pos );
	return tile.flags & TileFlag::TF_WALKABLE && tile.fluidLevel < DEADLYFLUIDLEVEL && ( m_ignoreNoPass || !( tile.flags & TileFlag::TF_NOPASS ) );
}

bool PathFinderThread::relax( const Position& current, double currentCost, const Position& next, PathField& path, Frontier& frontier, const Position& goal ) const
{
	if ( !passable( next ) ) return false;
	const double newCost = currentCost + cost( current, next );
	const auto [it, isNew] = path.try_emplace( next, PathElement { newCost, current } );
	if ( isNew || ( !it->second.done && newCost < it->second.cost ) )
	{
		it->second.cost     = newCost;
		it->second.previous = current;
		frontier.put( next, newCost + heuristic( next, goal ) );
	}
	return true;
}

/** @brief Runs the A* pathfinding algorithm for all goals.
 *
 *  Initializes the path field and priority queue from m_start, then iterates
 *  over each goal. For each goal, re-weights the frontier heuristic and continues
 *  expanding nodes. Explores 4 cardinal directions (plus ramp variants), 4 diagonal
 *  directions (only if both adjacent cardinal neighbors are walkable), and vertical
 *  movement via stairs, scaffolds, and ramps. The explored path field is reused
 *  across goals for efficiency. Invokes the completion callback for each goal
 *  with the reconstructed path (or empty if unreachable).
 */
void PathFinderThread::findPath()
{
	PathField pathField;
	Frontier frontier;
	quint64 count = 0;

	frontier.put( m_start, 0 );
	pathField.insert( { m_start, PathElement { 0.0, m_start } } );

	for ( const auto& goal : m_goals )
	{
		// An earlier goal may have settled this one already.
		const auto known = pathField.find( goal );
		bool found       = known != pathField.end() && known->second.done;
		if ( !found )
		{
			// Point the frontier at the current goal. Drop entries that were settled in the meantime.
			const auto oldFrontier = std::move( frontier );
			frontier               = {};
			for ( const auto& entry : oldFrontier.raw() )
			{
				const auto& field = pathField.at( entry.second );
				if ( !field.done ) frontier.put( entry.second, field.cost + heuristic( entry.second, goal ) );
			}
		}

		while ( !frontier.empty() && !found )
		{
			const auto current = frontier.top().second;
			auto& element      = pathField.at( current );
			if ( element.done )
			{
				// A cheaper way here was found and used after this entry was queued.
				frontier.pop();
				continue;
			}
			if ( current == goal )
			{
				// Stays in the frontier, other goals may lie behind it.
				found = true;
				break;
			}
			frontier.pop();
			element.done     = true;
			const double now = element.cost;
			++count;

			const auto step = [&]( const Position& next ) { return relax( current, now, next, pathField, frontier, goal ); };
			const auto side = [&]( const Position& next ) {
				const bool open = step( next );
				if ( m_world->getTile( next ).floorType & FT_RAMPTOP ) step( next.belowOf() );
				return open;
			};
			const bool north = side( current.northOf() );
			const bool east  = side( current.eastOf() );
			const bool south = side( current.southOf() );
			const bool west  = side( current.westOf() );
			// No cutting corners.
			if ( north && east ) step( current.neOf() );
			if ( east && south ) step( current.seOf() );
			if ( south && west ) step( current.swOf() );
			if ( west && north ) step( current.nwOf() );

			const Tile& tile = m_world->getTile( current );
			if ( (bool)( tile.wallType & ( WT_STAIR | WT_SCAFFOLD ) ) ) step( current.aboveOf() );
			if ( (bool)( tile.floorType & ( FT_STAIRTOP | FT_SCAFFOLD ) ) ) step( current.belowOf() );
			if ( (bool)( tile.wallType & WT_RAMP ) )
			{
				const auto above = current.aboveOf();
				step( above.northOf() );
				step( above.eastOf() );
				step( above.southOf() );
				step( above.westOf() );
			}
		}

		Path path;
		for ( Position next = goal; found && next != m_start; next = pathField.at( next ).previous )
		{
			path.push_back( next );
		}
		m_callback( m_start, goal, m_ignoreNoPass, std::move( path ) );
	}
	expanded += count;
}
