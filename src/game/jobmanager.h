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
/** @file jobmanager.h
 *  @brief Job manager: creates, assigns, and manages all jobs. Handles phase transitions
 *         (PENDING -> HAULING -> READY), item claiming, haul sub-job creation, priority
 *         queuing, and job sprite visualization.
 */
#pragma once


#include "../base/priorityqueue.h"
#include "../game/job.h"

#include <QPointer>
#include <QColor>
#include <QHash>
#include <QList>
#include <QMap>
#include <QQueue>
#include <QString>

class Game;

/** @brief Manages all jobs in the game: creation, assignment, phase transitions,
 *         item claiming, haul sub-jobs, priority queuing, and sprite visualization. */
class JobManager : public QObject
{
	Q_OBJECT
	Q_DISABLE_COPY_MOVE( JobManager )
private:
	QPointer<Game> g;

	QHash<unsigned int, QSharedPointer<Job>> m_jobList;
	QHash<QString, QMultiHash<int, unsigned int>> m_jobsPerType;

	QHash<QString, int> m_skillToInt;

	QHash<Position, unsigned int> m_jobPositions;

	QQueue<unsigned int> m_returnedJobQueue;

	QHash<QString, QStringList> m_jobIDs;

	QSet<QString> m_workshopSkills;

	int m_startIndex;

	bool workPositionWalkable( unsigned int jobID );
	bool isReachable( unsigned int jobID, unsigned int regionID );

	bool isEnclosedBySameType( unsigned int jobID );

	bool requiredToolExists( unsigned int jobID );
	bool requiredItemsAvail( unsigned int jobID );

	bool insertIntoPositionHash( unsigned int jobID );
	void removeFromPositionHash( unsigned int jobID );

	void processJobPhases();
	unsigned int findJob( const QStringList& skills, Position& gnomePos, int lowest );
	void movePrio( const QSharedPointer<Job>& job, int step );
	bool tryAtomicClaimItems( QSharedPointer<Job> job, const Position& from, QList<unsigned int>& claimedItemIDs );
	void createHaulSubJobs( QSharedPointer<Job> parentJob, const QList<unsigned int>& itemIDs );
	void cancelDeliveries( QSharedPointer<Job> parent );

public:
	JobManager() = delete;
	JobManager( Game* parent );
	~JobManager();

	void onTick();

	QString jobManagerInfo();

	//QSharedPointer<Job> getJob( QVariantList& profs, Position& pos );
	//QSharedPointer<Job> getJob( unsigned int jobID );

	/** @brief A ripe crop or fruit tree on the way from one place to another, within @p detour tiles. Zero if none. */
	unsigned int ripeOnTheWay( const Position& from, const Position& to, int detour, const QStringList& skills );
	/** @brief Leaves a job for settlers who find nothing else to do. */
	void whenFree( const QSharedPointer<Job>& job );
	/** @brief Makes such a job ordinary work again, because it is needed now. */
	void promote( const QSharedPointer<Job>& job );
	/** @brief True while an emergency or a hurried order waits for someone. */
	bool hurried() const;
	bool harvestTrips = true; // settlers pick several at once and along their way

	static constexpr int Urgent = 9;
	unsigned int getJob( QStringList profs, unsigned int gnomeID, Position& pos );
	QSharedPointer<Job> getJob( unsigned int jobID );
	QSharedPointer<Job> getJobAtPos( Position pos );

	void giveBackJob( unsigned int jobID );

	unsigned int addJob( QString type, Position pos, int rotation, bool noJobSprite = false );
	unsigned int addJob( QString type, Position pos, QString item, QList<QString> materials, int rotation, bool noJobSprite = false );

	void setJobAvailable( unsigned int jobID );
	void setJobBeingWorked( unsigned int jobID, bool hasNeededTool = false );
	void finishJob( unsigned int jobID );

	void setJobSprites( unsigned int jobID, bool busy, bool remove );

	void addLoadedJob( QVariant vals );

	const QHash<unsigned int, QSharedPointer<Job>>& allJobs()
	{
		return m_jobList;
	}

	void cancelJob( const Position& pos );
	void deleteJob( unsigned int jobID );
	void deleteJobAt( const Position& pos );
	/** @brief Before all other work of its skill, but after emergencies. */
	void hurry( const QSharedPointer<Job>& job );
	void raisePrio( Position& pos );
	void lowerPrio( Position& pos );

	void onHaulSubJobComplete( unsigned int haulJobID );
	/** @brief Deliveries that save walking if they come along with this one. Marks them as worked.
	 *  @param first The delivery whose item was just picked up.
	 *  @param from  Where the hauler stands.
	 *  @param room  How many more things he can carry. */
	QList<unsigned int> moreDeliveries( const Job& first, const Position& from, int room );

	/** @brief Building at these sites uses only material lying in this area, such as inside the wall while its gates are being closed. */
	void setSheltered( const QSet<unsigned int>& sites, const QSet<unsigned int>& area )
	{
		m_shelteredSites = sites;
		m_shelteredArea  = area;
	}

private:
	QSet<unsigned int> m_shelteredSites;
	QSet<unsigned int> m_shelteredArea;
	unsigned int closestMaterial( const Job& job, const Position& from, const QString& item, const QString& material ) const;

public:
	static constexpr int DueDeliveries = 24; // the oldest ones, of which the hauler takes the nearest
};
