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
/** @file gnome.h
 *  Player-controlled gnome creature. Extends CanWork with skills, professions,
 *  needs (hunger/thirst/sleep), schedules, equipment/uniforms, and combat.
 */
#pragma once

#include "../base/behaviortree/bt_node.h"
#include "mood.h"
#include "canwork.h"
#include "producers.h"

#include <QHash>

#include <functional>
#include <string>
#include <unordered_map>

struct Uniform;

/** @brief Player-controlled gnome with skills, needs, schedules, uniforms, and combat.
 *
 *  Gnomes can perform jobs (via CanWork), eat, drink, sleep, train, go on missions,
 *  manage equipment/uniforms, and engage in combat. Their behavior tree drives all
 *  autonomous decision-making each tick.
 */
class Gnome : public CanWork
{
public:
	Gnome( Position& pos, QString name, Gender gender, Game* game );
	Gnome( QVariantMap& in, Game* game );
	~Gnome();

	virtual void init();

	virtual void serialize( QVariantMap& out );

	virtual void updateSprite();
	QVariantList createSpriteDef( QString type, bool isBack );

	virtual CreatureTickResult onTick( quint64 tickNumber, bool seasonChanged, bool dayChanged, bool hourChanged, bool minuteChanged );

	void die() override;

	// return true if no floor present
	bool checkFloor();

	//return true if need needs action
	bool evalNeeds( bool seasonChanged, bool dayChanged, bool hourChanged, bool minuteChanged );

	void addNeed( QString id, float level );
	/** @brief What he learned where nobody could watch. */
	void practice( const QString& skill, int value ) { gainSkill( skill, value ); }
	/** @brief Something he will remember, see mood.cpp. */
	void feel( const QString& id );
	const Mood& mood() const { return m_mood; }
	int need( QString id ) const;

	void selectProfession( QString profession );

	QString profession()
	{
		return m_profession;
	}
	void setProfession( QString profession )
	{
		selectProfession( profession );
	}

	void updateLight( Position oldPos, Position newPos );

	void setJobAborted( QString caller );

	QStringList skillPrios()
	{
		return m_skillPriorities;
	}
	void setSkillPrios( QStringList prioList )
	{
		m_skillPriorities = prioList;
	}

	static constexpr int PracticeLevel = 8; // as far as dummies take him in his free time
	QString getActivity();
	/** @brief True if he would go to a training ground now. */
	bool wouldPractise() const;
	/** @brief At work, practising, looking after himself or with nothing to do. */
	Producers::State spends() const;

	void setOwnedRoom( unsigned int id );
	unsigned int ownedRoom();

	ScheduleActivity schedule( unsigned char hour );
	void setSchedule( unsigned char hour, ScheduleActivity activity );
	QList<ScheduleActivity> schedule() { return m_schedule; }

	virtual void updateMoveSpeed();
	virtual double drag() const;
	/** @brief True while he pulls a cart, which cannot use stairs. */
	bool pullsCart() const;
	bool wearsBackpack() const { return m_equipment.back.item == "Backpack"; }
	/** @brief Haulers wear a backpack if there is one to spare. */
	bool wantsBackpack() const;

	void assignWorkshop( unsigned int id );

	Equipment equipment();

	QString rightHandItem();
	QString rightHandAttackSkill();
	QString rightHandAttackValue();

	void updateAttackValues();
	bool attack( DamageType dt, AnatomyHeight da, int skill, int strength, Position sourcePos, unsigned int attackerID, AttackResult* result = nullptr, int penetration = 0 );

	void setAllowedCarryItems( bool bandages, bool food, bool drinks );

	bool equipItem();
	/** @brief A piece of the uniform this settler is on the way to, 0 if none. */
	unsigned int claimedGear() const { return m_btBlackBoard.value( "ClaimedUniformItem" ).toUInt(); }
	int bolts() const override;
	/** @brief Takes weapon and bolts that lie right here, for tests and practice. */
	void armNow();
	void spendBolt( const Position& landed, bool broken );
	int carriedBolts() const { return m_carriedBolts; }
	/** @brief The weapon he defends himself with when someone gets close to his crossbow. */
	unsigned int sidearm() const { return m_sidearm; }
	bool stabs() const { return m_sidearm && m_sidearmDrawn; }

protected:
	float m_gainFromSleep = 0.035f;

	QString m_profession = "Gnomad";

	bool m_hungryLog     = false;
	bool m_veryHungryLog = false;
	bool m_thirstyLog    = false;
	bool m_veryThirstLog = false;
	bool m_sleepyLog     = false;

	bool m_carryBandages            = false;
	bool m_carryFood                = false;
	bool m_carryDrinks              = false;
	unsigned char m_carriedBandages = 0;
	unsigned char m_carriedFood     = 0;
	unsigned char m_carriedDrinks   = 0;
	int m_carriedBolts              = 0;
	unsigned int m_sidearm          = 0; // one-handed weapon, among the things he carries
	bool m_sidearmDrawn             = false;
	unsigned int m_armsItem         = 0; // weapon or bolts on the way to
	quint64 m_nextArmsCheck         = 0;
	void dropBolts();
	void dropSidearm();

	QList<ScheduleActivity> m_schedule;

	void initTaskMap();

	void setConcealed( QString part, bool concealed );
	bool checkUniformItem( QString slot, Uniform* uniform, bool& dropped );
	bool m_uniformWorn             = false;
	quint64 m_nextUniformCheckTick = 0;

	BT_RESULT conditionIsHungry( bool halt = false );
	BT_RESULT conditionRecalled( bool halt );
	BT_RESULT conditionIsVeryHungry( bool halt = false );
	BT_RESULT conditionIsThirsty( bool halt = false );
	BT_RESULT conditionIsVeryThirsty( bool halt = false );
	BT_RESULT conditionIsSleepy( bool halt = false );
	BT_RESULT conditionAllItemsInPlaceForJob( bool halt = false );
	BT_RESULT conditionIsButcherJob( bool halt = false );
	BT_RESULT conditionAllPickedUp( bool halt = false );
	BT_RESULT conditionIsFull( bool halt = false );
	BT_RESULT conditionIsDrinkFull( bool halt = false );
	BT_RESULT conditionIsTrainingTime( bool halt = false );
	BT_RESULT conditionHasSpareTime( bool halt = false );
	/** @brief True if practice at this training ground still teaches him something. */
	bool learnsAt( Workshop& ground ) const;
	int trainerLevel( Workshop& ground, const QString& skill ) const;
	QString weaponSkill() const;
	BT_RESULT conditionIsTrainer( bool halt = false );
	BT_RESULT conditionIsCivilian( bool halt = false );
	/** @brief Tame animals belong to the colony. Squad orders for their species only mean wild ones. */
	static bool isLivestock( const Creature* creature );
	BT_RESULT conditionHasHuntTarget( bool halt = false );
	BT_RESULT conditionIsInCombat( bool halt = false );
	BT_RESULT conditionIsFallingBack( bool halt = false );
	BT_RESULT actionFallBack( bool halt = false );
	friend class Medicine;
	friend class Families;
	BT_RESULT conditionIsBaby( bool halt = false );
	BT_RESULT actionBeBaby( bool halt = false );
	BT_RESULT conditionHasFamilyDuty( bool halt = false );
	BT_RESULT actionFamilyDuty( bool halt = false );
	friend class Packs;
	friend class SquadTactics;
	BT_RESULT conditionHasSquadPatient( bool halt = false );
	BT_RESULT conditionHasSquadMove( bool halt = false );
	BT_RESULT actionSquadMove( bool halt = false );
	BT_RESULT conditionRingsBell( bool halt = false );
	BT_RESULT actionRingBell( bool halt = false );
	BT_RESULT conditionCelebrates( bool halt = false );
	BT_RESULT actionCelebrate( bool halt = false );
	/** @brief Free to go to the feast: what he had in hand is done, or he has kept them waiting long enough. */
	bool freeForFeast() const;
	Mood m_mood;
	quint64 m_mingle = 0; // stays at his place until then

	BT_RESULT conditionIsInSafeRoom( bool halt );
	BT_RESULT actionGetSafeRoomPosition( bool halt );
	BT_RESULT conditionNeedsArms( bool halt = false );
	BT_RESULT actionArmUp( bool halt = false );
	BT_RESULT conditionHasSquadDuty( bool halt = false );
	BT_RESULT actionSquadDuty( bool halt = false );
	BT_RESULT conditionHasPatient( bool halt = false );
	BT_RESULT conditionIsPatient( bool halt = false );
	BT_RESULT actionHoldStill( bool halt = false );
	BT_RESULT actionTreat( bool halt = false );

	BT_RESULT actionSleep( bool halt );
	BT_RESULT actionFindBed( bool halt );

	BT_RESULT actionFindFood( bool halt );
	BT_RESULT actionFindDrink( bool halt );

	BT_RESULT actionFindDining( bool halt );
	BT_RESULT actionPickUpItem( bool halt );

	BT_RESULT actionEat( bool halt );
	BT_RESULT actionDrink( bool halt );

	BT_RESULT actionMove( bool halt );

	BT_RESULT actionClaimItems( bool halt );
	bool claimFromLinkedStockpile( QString itemSID, QString materialSID, int count, bool requireSame, QStringList restriction );

	BT_RESULT actionDropItem( bool halt );
	BT_RESULT actionDropAllItems( bool halt );
	BT_RESULT actionPickUpMore( bool halt );
	BT_RESULT actionCollectMore( bool halt );
	BT_RESULT actionDeliverMore( bool halt );
	/** @brief A haul that lies on the way to this job, 0 if there is none. */
	/** @brief Where a job takes him first: to the tool, the material or the workplace. */
	Position firstStop( Job& job );
	unsigned int haulOnTheWay( Job& job );
	unsigned int pickOnTheWay( Job& job );
	unsigned int pickNext();
	bool m_spare        = false; // he practises because there is no work
	quint64 m_practised = 0; // last tick of a training session
	quint64 m_strolled  = 0; // last wandered about for want of anything else
	static bool isPicking( const Job& job );
	static constexpr int MostPicked  = 10; // crops before he looks for the most important work again
	static constexpr int PickReach   = 8;  // tiles to the next one
	static constexpr int PickDetour  = 4;  // tiles
	static constexpr int MostErrands = 3;  // before the job he set out for
	int m_picked  = 0; // in a row
	int m_errands = 0; // before the job he set out for
	/** @brief Things he can carry for a site or a workshop at once. */
	int handLoad() const;
	BT_RESULT actionEquipTool( bool halt );
	BT_RESULT actionCheckUniform( bool halt );
	BT_RESULT actionCheckBandages( bool halt );
	BT_RESULT actionUniformCleanUp( bool halt );
	BT_RESULT actionFindTool( bool halt );
	BT_RESULT actionGetItemDropPosition( bool halt );
	BT_RESULT actionGetWorkPosition( bool halt );

	BT_RESULT actionGetJob( bool halt );
	BT_RESULT actionInitJob( bool halt );
	BT_RESULT actionAbortJob( bool halt );
	BT_RESULT actionFinishJob( bool halt );
	BT_RESULT actionWork( bool halt );

	BT_RESULT actionGetHaulTarget( bool halt );
	BT_RESULT actionNotifyParentJob( bool halt );

	BT_RESULT actionInitAnimalJob( bool halt );
	BT_RESULT actionGrabAnimal( bool halt );
	BT_RESULT actionReleaseAnimal( bool halt );
	BT_RESULT actionButcherAnimal( bool halt );
	BT_RESULT actionDyeAnimal( bool halt );
	BT_RESULT actionHarvestAnimal( bool halt );
	BT_RESULT actionTameAnimal( bool halt );
	BT_RESULT actionFinalMoveAnimal( bool halt );

	BT_RESULT actionAlwaysRunning( bool halt );

	BT_RESULT actionAttackTarget( bool halt );
	BT_RESULT actionFindTrainingGround( bool halt );
	BT_RESULT actionTrain( bool halt );
	BT_RESULT actionFindTrainerPosition( bool halt );
	BT_RESULT actionSuperviseTraining( bool halt );

	BT_RESULT actionGetTarget( bool halt );

	BT_RESULT actionDoMission( bool halt );
	BT_RESULT actionLeaveForMission( bool halt );
	BT_RESULT actionReturnFromMission( bool halt );
};
