/** @file forest.h @brief Lets the wild forest grow back where trees were felled. */
#pragma once
#include "../base/position.h"

#include <QHash>
#include <QString>
#include <QVariantMap>

class Game;

/**
 * @brief Remembers how many wild trees of which kind each part of the map had, and sprouts saplings where some are missing.
 *
 * The more is missing, the more sprouts, and no standing tree is needed for it. So a forest can be felled, but not for good.
 * Saplings keep away from everything the colony built, marked or works on.
 */
class Forest
{
public:
	Forest( Game* game ) : g( game ) {}

	static constexpr int Part  = 16; // tiles along each side of a part of the map
	static constexpr int Days  = 60; // on average until a missing tree sprouts, winter not counted
	static constexpr int Clear = 6;  // tiles between a sapling and the works of the colony
	static constexpr int Apart = 2;  // tiles between two trees

	/** @brief Restores what was saved, or takes the forest as it stands. */
	void init();
	void onTick( bool dayChanged );
	QVariantMap serialize() const;

	/** @brief One day of sprouting. Saplings with no room left for their crown die. Returns the number of new ones. */
	int sprout();
	/** @brief Whether a wild tree could take root here. */
	bool canRoot( const Position& pos ) const;
	/** @brief Trees the parts of the map had, all together. */
	int full() const;

private:
	using Kinds = QHash<QString, int>;

	static int part( const Position& pos ) { return pos.x / Part + ( pos.y / Part ) * 1000; }
	QHash<int, Kinds> standing() const;
	static int count( const Kinds& kinds );
	static QString pick( const Kinds& kinds );

	Game* g = nullptr;
	QHash<int, Kinds> m_full;
	Kinds m_all; // over the whole map
};
