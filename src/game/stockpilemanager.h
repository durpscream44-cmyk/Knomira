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
/** @file stockpilemanager.h
 *  Manages all stockpiles: creation, merging into existing stockpiles, tile tracking, priority ordering, and job delegation.
 */
#pragma once

#include "../base/position.h"
#include "../game/stockpile.h"

#include <QSet>

class Job;
class Stockpile;
class Inventory;
class Game;

/** @brief Manages all Stockpile instances: creation, removal, priority ordering, item insertion/removal, and hauling job dispatch. */
class StockpileManager : public QObject
{
	Q_OBJECT
	Q_DISABLE_COPY_MOVE( StockpileManager )
public:
	StockpileManager( Game* parent );
	~StockpileManager();

	void onTick( quint64 tick );

	void addStockpile( Position& firstClick, QList<QPair<Position, bool>> fields );
	void load( QVariantMap vals );

	void addContainer( const SourceMaterial& source, unsigned char capacity, bool requireSame, const QStringList& allowedItems, Position& pos );
	void removeContainer( Position& pos );

	void removeStockpile( unsigned int id );
	void removeTile( Position& pos );

	bool isStockPile( Position& pos )
	{
		return m_allStockpileTiles.contains( pos.toInt() );
	}

	Stockpile* getStockpileAtPos( Position& pos );
	Stockpile* getStockpileAtTileID( unsigned int id );
	Stockpile* getStockpile( unsigned int id );
	Stockpile* getLastAddedStockpile();

	void insertItem( unsigned int stockpileID, Position pos, unsigned int item );
	void removeItem( unsigned int stockpileID, Position pos, unsigned int item );

	void setInfiNotFull( Position pos );

	unsigned int getJob( const Position& hauler = Position() );
	/** @brief A haul that costs someone on his way from one place to another only a small detour. */
	unsigned int haulOnTheWay( const Position& from, const Position& to, int extraLoad );
	/** @brief Items the settler who asks next can take on top of the usual load. */
	void setExtraLoad( int items ) { m_extraLoad = items; }
	/** @brief Where an item on its way to that pile belongs. Zero if nowhere. */
	Position fieldFor( unsigned int stockpileID, unsigned int item ) const;
	bool finishJob( unsigned int jobID );
	bool giveBackJob( unsigned int jobID );
	QSharedPointer<Job> getJob( unsigned int jobID );
	bool hasJobID( unsigned int jobID ) const;

	QList<unsigned int> allStockpiles()
	{
		return m_stockpiles.keys();
	}
	QList<unsigned int>& allStockpilesOrdered()
	{
		return m_stockpilesOrdered;
	}

	unsigned int maxPriority();
	void setPriority( unsigned int stockpileID, int priority );
	void movePriorityUp( unsigned int stockpileID );
	void movePriorityDown( unsigned int stockpileID );
	void movePriorityTop( unsigned int stockpileID );
	void movePriorityBottom( unsigned int stockpileID );

	bool allowsPull( unsigned int stockpileID );

	bool hasPriority( unsigned int stockpileID, unsigned int stockpileID2 );

	QString name( unsigned int id );

private:
	QPointer<Game> g;

	QMap<unsigned int, Stockpile*> m_stockpiles;
	QList<unsigned int> m_stockpilesOrdered;
	QHash<unsigned int, unsigned int> m_allStockpileTiles;

	unsigned int m_lastAdded = 0;
	int m_extraLoad          = 0;

signals:
	void signalSuspendStatusChanged( unsigned int stockpileUID );
	void signalStockpileDeleted( unsigned int stockpileUID );
	void signalStockpileAdded( unsigned int stockpileUID );
	void signalStockpileContentChanged( unsigned int stockpileUID );
	// Runtime observations for diagnostics. These signals do not affect save data.
	void signalHaulDispatched( unsigned int jobID );
	void signalHaulEnded( unsigned int jobID, bool completed );
};
