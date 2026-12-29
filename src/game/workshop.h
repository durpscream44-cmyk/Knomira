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
/** @file workshop.h
 *  Individual workshop instance: crafting queue, input/output positions, components, and GUI state.
 */
#pragma once

#include "../base/position.h"
#include "../game/sourcematerial.h"
#include "../game/worldobject.h"
#include "../game/job.h"

#include <QMap>
#include <QVariantMap>

class Job;

#pragma region CraftQueue;
/** @brief Crafting mode controlling how many items a craft job produces. */
enum class CraftMode : unsigned char
{
	CraftNumber,
	CraftTo,
	Repeat
};

/** @brief A single required input item for a craft recipe, with material and quantity. */
struct InputItem
{
	QString itemSID;
	QString materialSID;
	int amount = 0;
	bool requireSame = false;
	int avail = 0;
	unsigned char minQuality = 0; // 0 accepts any quality
};

/** @brief Defines a single entry in a workshop's crafting queue, including recipe, mode, and required materials. */
struct CraftJob
{
	unsigned int id    = 0; // unique id for this craft job

	QString craftID;       // craft definition in DB table Crafts
	QString itemSID;       // the item to craft
	int itemsPerCraft = 1; // some recipes produce more than one item per single craft

	int numItemsToCraft = 1;
	CraftMode mode      = CraftMode::CraftNumber;
	int alreadyCrafted  = 0;

	QString skillID; // skill needed to accept this craft job

	QList<InputItem> requiredItems; // defined in DB::Crafts_Components, material is selected in the gui
	QString conversionMaterial;
	QString resultMaterial;

	int productionTime = 50;

	// crafting queue control
	bool moveToBackWhenDone = false; //move this job to the back of the queue when one item is finished
	bool paused             = false;
	bool urgent             = false; // goes before other work of the same skill
	bool spare              = false; // only for someone who has nothing else to do

	CraftJob() {};
	CraftJob( QVariantMap& in );
	void serialize( QVariantMap& out );
};
#pragma endregion CraftQueue;

#pragma region Properties;
/** @brief Persistent properties of a workshop: type, position, owner, linked stockpile, and behavioral flags. */
struct WorkshopProperties
{
	QString type = "";
	int rotation = 0;
	Position pos;
	Position posIn;
	Position posOut;

	unsigned int owner           = 0;
	unsigned int linkedStockpile = 0;

	bool toDestroy = false;
	bool canDelete = false;

	bool butcherExcess  = false;
	bool butcherCorpses = true;
	bool fish           = false;
	bool processFish    = false;
	QString bed;            // the stone a quarry stands on
	quint64 regrown  = 0;  // when the beds of a farmstead, nursery or lumber camp are ready again
	int keep         = 40; // a quarry works while there is less of its stone than this
	quint64 freeUntil = 0; // settlers without other work may break stone. Not saved, it is asked for again and again.
	quint64 askedFor = 0;  // or until this tick, because the colony needs stone now

	bool showMaterials    = true;
	bool showListControls = true;
	bool acceptGenerated  = true;
	bool craftIngredients = true;

	QList<SourceMaterial> sourceMaterials;
	QVariantList itemsToSell;

	// not saved in game, always loaded from DB
	QString gui;
	bool noAutoGenerate = false;
	QStringList crafts;

	void serialize( QVariantMap& out );
	WorkshopProperties() {};
	WorkshopProperties( QVariantMap& in );
};
#pragma endregion Properties;

/** @brief Represents a single workshop instance with its crafting queue, tile layout, input/output positions, and job management. */
class Workshop : public WorldObject
{
	friend class WorkshopManager;
	Q_DISABLE_COPY_MOVE( Workshop )
public:
	Workshop() = delete;
	Workshop( QString type, Position& pos, int rotation, Game* game );
	Workshop( QVariantMap values, Game* game );
	~Workshop();

	QVariant serialize();

	void onTick( quint64 tick );

	Position pos()
	{
		return m_properties.pos;
	}
	void setPos( Position& pos )
	{
		m_properties.pos = pos;
	}

	bool isOnTile( const Position& pos );
	QString type()
	{
		return m_properties.type;
	}

	void addJob( QString craftID, int mode, int number, QStringList mats, unsigned char minQuality = 0 );

	void checkAutoGenerate( CraftJob cj );

	void setJobSuspended( unsigned int jobDefID, bool suspended );
	bool moveJob( unsigned int jobDefID, QString moveCmd );
	void moveJob( int pos, int newPos );
	bool autoCraft( QString itemSID, QString materialSID, int amount );
	bool canCraft( QString itemSID, QString materialSID );

	bool setJobParams( unsigned int craftJobID, int mode, int numToCraft, bool suspended, bool moveBack );

	bool createJobFromCraftJob( CraftJob& cj );
	QSharedPointer<Job> createButcherJob();
	QSharedPointer<Job> createDyeSheepJob();
	QSharedPointer<Job> createFisherJob();
	QSharedPointer<Job> createQuarryJob();

	/** @brief The one kind of natural stone under a place for this workshop, empty if it is not all of one kind. */
	static QString stoneBed( const QString& type, const Position& pos, int rotation, Game* game );
	static constexpr int QuarryPerDay = 8; // about what one settler gets out of a quarry, for planning
	bool isQuarry() const { return m_properties.type == "Quarry"; }
	/** @brief Farmstead, tree nursery and lumber camp: they stand on open soil and rest in winter. */
	static bool growsThings( const QString& type ) { return type == "Farmstead" || type == "TreeNursery" || type == "LumberCamp"; }
	bool growsThings() const { return growsThings( m_properties.type ); }
	static bool growBed( const QString& type, const Position& pos, int rotation, Game* game );
	static bool growingSeason();
	/** @brief Rest after each batch: about three batches a day on a farmstead, two with trees. */
	static int regrowTicks( const QString& type ) { return type == "Farmstead" ? 3000 : 6000; }
	bool regrowing() const;
	/** @brief Puts an order first in this workshop and before other work of its skill. */
	void hurry( unsigned int jobDefID );
	/** @brief Leaves an order for settlers without work. */
	void whenFree( unsigned int jobDefID );
	QString bed() const { return m_properties.bed; }
	int keep() const { return m_properties.keep; }
	void setKeep( int items ) { m_properties.keep = qBound( 0, items, 990 ); }
	/** @brief Lets a quarry work beyond what it keeps, for a day. */
	void ask( bool whenFree = false );
	bool quarryNeeded() const;
	bool quarryWanted() const;
	QSharedPointer<Job> createFishButcherJob();

	void setLinkedStockpile( bool link );
	unsigned int linkedStockpile();

	Position inputPos()
	{
		return m_properties.posIn;
	}
	Position outputPos()
	{
		return m_properties.posOut;
	}

	void setSprites( QVariantList sprites )
	{
		m_spriteComposition = sprites;
	}
	QVariantList sprites()
	{
		return m_spriteComposition;
	}

	void destroy();
	bool canDelete();

	bool outputTileFree();

	QMap<unsigned int, Position>& tiles()
	{
		return m_tiles;
	}

	QList<QPair<unsigned int, QString>>& toDyeList()
	{
		return m_toDye;
	}

	void setButcherExcess( bool value )
	{
		m_properties.butcherExcess = value;
	}
	void setButcherCorpses( bool value )
	{
		m_properties.butcherCorpses = value;
	}
	bool butcherExcess()
	{
		return m_properties.butcherExcess;
	}
	bool butcherCorpses()
	{
		return m_properties.butcherCorpses;
	}

	void setFish( bool value )
	{
		m_properties.fish = value;
	}
	void setProcessFish( bool value )
	{
		m_properties.processFish = value;
	}
	bool fish()
	{
		return m_properties.fish;
	}
	bool processFish()
	{
		return m_properties.processFish;
	}

	QList<CraftJob> jobList()
	{
		return m_jobList;
	}

	QString gui()
	{
		return m_properties.gui;
	}

	const QStringList& crafts()
	{
		return m_properties.crafts;
	}

	void setAcceptGenerated( bool accept );
	bool isAcceptingGenerated();

	void setAutoCraftMissing( bool autoCraft );
	bool getAutoCraftMissing();

	void setItemsToSell( QVariantList items );
	QVariantList getItemsToSell();

	void assignGnome( unsigned int gnomeID );
	unsigned int assignedGnome();

	int rotation();

	void setSourceItems( QVariantList items );
	const QList<SourceMaterial>& getSourceMaterials() const;

	void checkLinkedStockpile();
	unsigned int getPossibleStockpile();

	bool noAutoGenerate();

	void cancelJob( unsigned int jobDefID );

	bool hasCraftJob( const QString& itemSID, const QString& materialSID );

	int numJobs() { return m_jobList.size(); }
	/** @brief What is waiting for a worker or being worked on. */
	QSharedPointer<Job> currentJob() const { const auto job = m_job.toStrongRef(); return job ? job : m_fishingJob.toStrongRef(); }
	bool hasJob( unsigned int jobID ) const;

private:
	//only access through workshop manager
	bool finishJob( unsigned int craftJobID );

	WorkshopProperties m_properties;

	QMap<unsigned int, Position> m_tiles;
	QList<CraftJob> m_jobList;
	QList<CraftJob> m_autoCraftList;

	QWeakPointer<Job> m_job;
	unsigned int m_currentCraftJobID = 0;
	unsigned int m_currentJobID = 0; // only needed to retrieve the job pointer after load
	
	QWeakPointer<Job> m_fishingJob;

	QVariantList m_spriteComposition;

	bool checkItemsAvailable( CraftJob& cj );

	QList<QPair<unsigned int, QString>> m_toDye;
};
