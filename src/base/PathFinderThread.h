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
/** @file PathFinderThread.h
 * @brief A* pathfinding worker — runs as a callable on the thread pool.
 */

#pragma once

#include "../base/position.h"
#include "../base/priorityqueue.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <vector>
#include <unordered_set>

/** @brief How a path may lead. Flags, so that searches of the same kind can be shared. */
enum PathMode
{
	PATH_ANY_TILE = 1, // tiles marked TF_NOPASS too
	PATH_WHEELS   = 2  // ramps, but no stairs and scaffolds
};

class World;

/**
 * @brief A* pathfinding worker that runs on a thread pool.
 *
 * Constructed with start position, set of goal positions, and a completion callback.
 * Uses a min-priority queue for frontier expansion with heuristic cost estimation.
 * Evaluates walkable neighbors including stair/ramp transitions.
 */
class PathFinderThread
{
public:
	using Path               = std::vector<Position>;
	using CompletionCallback = std::function<void(Position, Position, int mode, Path )>;
	PathFinderThread()       = delete;
	PathFinderThread( World* world, Position start, const std::unordered_set<Position>& goals, int mode, CompletionCallback callback );

	void operator()();
private:
	void findPath();

	World* m_world = nullptr;
	const Position m_start;
	const std::unordered_set<Position> m_goals;
	const int m_mode = 0;

	CompletionCallback m_callback;

	static inline double heuristic( const Position& a, const Position& b )
	{
		// Must never be higher than the real cost, or paths get longer. A flat step costs 1, or sqrt 2 diagonally.
		// A ramp costs sqrt 3 and covers one flat step, so every level adds at least the difference. Stairs cost more.
		const int dx = abs( a.x - b.x ), dy = abs( a.y - b.y );
		const double flat = std::max( dx, dy ) + 0.41421356 * std::min( dx, dy );
		// The last factor only breaks ties in favour of tiles closer to the goal.
		return ( flat + 0.73205080 * abs( a.z - b.z ) ) * 1.000001;
	}

	static inline double cost( const Position& lhs, const Position& rhs )
	{
		return std::sqrt( abs( lhs.x - rhs.x ) + abs( lhs.y - rhs.y ) + 2 * abs( lhs.z - rhs.z ) );
	}

	struct PathElement
	{
		double cost;
		Position previous;
		bool done = false; ///< Expanded. Its cost is final.
	};
	using PathField = std::unordered_map<Position, PathElement>;
	using Frontier  = PriorityQueue<Position, double>;

	bool passable( const Position& pos ) const;
	/** @brief Reaches next from current if that is possible and cheaper than before. */
	bool relax( const Position& current, double currentCost, const Position& next, PathField& path, Frontier& frontier, const Position& goal ) const;

public:
	static inline std::atomic<quint64> expanded { 0 }; ///< Tiles looked at by all searches, for benchmarks.
};
