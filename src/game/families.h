/** @file families.h @brief Ages, couples, children, schools and the family tree of the colony. */
#pragma once

#include "../base/position.h"

#include <QHash>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class Game;
class Gnome;
class Room;

/** @brief The stages of a life in years. Change a number here and everything follows it. */
struct Ages
{
	static constexpr double PerYear   = 2.5; // years a gnome ages in one year of the calendar
	static constexpr int DaysPerYear  = 48;  // of the calendar
	static constexpr int TicksPerDay  = 14400; // also where a test lets the days fly by
	static constexpr int Child        = 2;   // walks and goes to the preschool
	static constexpr int Youth        = 8;   // learns a craft or goes to school
	static constexpr int Adult        = 12;
	static constexpr int Marries      = 16;
	static constexpr int LastChild    = 60;  // of the mother
	static constexpr int Elder        = 95;
	static constexpr int Life         = 125; // on average, give or take
	static constexpr int LifeSpread   = 15;
	static constexpr double Pregnancy = 0.5;
	static constexpr double Between   = 2;   // from one child to the next
};

/** @brief Somebody who lives or lived here. Kept for ever, so that the family tree stays whole. */
struct Person
{
	unsigned int id = 0;
	QString name, family, maiden; // the name of the family before the wedding, if it changed
	bool male          = false;
	qint64 born        = 0; // tick, below zero for those who were born long before the colony
	quint64 came       = 0; // tick
	bool native        = false; // born here
	unsigned int mother = 0, father = 0, partner = 0;
	quint64 died       = 0; // tick, 0 while alive
	QString cause;
	double span        = Ages::Life; // years he would live
	QString craft;                   // skill he is best at
	// A mother to be
	quint64 due        = 0;
	quint64 lastChild  = 0;
	unsigned int expecting = 0; // the father
	// A child
	float care         = 100;
	int neglected      = 0; // hours without any care
	Position crib;
	double lessons     = 0; // hours, weighed by how good they were
	int path           = 0; // Families::Path
	unsigned int master = 0;
	int stage          = 0;
	QStringList story;
	QVariantMap serialize() const;
	static Person from( const QVariantMap& in );
	bool alive() const { return !died; }
};

/** @brief What somebody has to do for a child, or a child for itself. */
struct FamilyDuty
{
	enum Kind { Carry, Care, Teach, Learn, Follow };
	Kind kind           = Care;
	unsigned int target = 0; // the baby, the room or the master
	Position to;
	quint64 until       = 0;
	quint64 since       = 0; // there since
};

class Families
{
public:
	Families( Game* game ) : g( game ) {}

	enum Stage { Baby, Child, Youth, Adult, Elder };
	enum Path { Parents, School, Apprentice };

	static constexpr int Cribs      = 3;  // for a nursery
	static constexpr int Chairs     = 3;  // for a classroom
	static constexpr int Pupils     = 8;  // for one teacher
	static constexpr int Begins = 9, Ends = 13; // lessons
	static constexpr int Hungry     = 60; // care below which somebody comes
	static constexpr int CareTicks  = 300;
	static constexpr double CarePerHour = 100. / 30;
	static constexpr int WarnAfter  = 24, LostAfter = 120; // hours without care
	static constexpr int MostChildren = 4;  // of a couple
	static constexpr int Courting   = 4;  // percent a day for somebody who is single
	static constexpr int TilesEach  = 8;  // of field for one settler. 144 tiles fed 27 through a year only just, and not 30
	static constexpr int StoreDays  = 60; // of food that are as good as fields
	static constexpr int Conceiving = 3;  // percent a day for a couple
	static constexpr int StoryLines = 12;

	bool children = true; // the player may want none for now

	const QMap<unsigned int, Person>& people() const { return m_people; }
	const Person* person( unsigned int id ) const;
	double age( const Person& person ) const;
	double age( unsigned int id ) const;
	Stage stage( unsigned int id ) const;
	static QString stageName( Stage stage );
	/** @brief Whoever is not known yet is grown up. */
	bool adult( unsigned int id ) const { return stage( id ) >= Adult; }
	bool baby( unsigned int id ) const { return stage( id ) == Baby; }
	/** @brief How large he is drawn. */
	double size( unsigned int id ) const;

	/** @brief How many the fields feed. */
	int feeds() const;
	/** @brief Couples wait with children while there is not enough for everybody who is here. */
	bool room() const;
	/** @brief Writes down everybody who is new. */
	void meet();
	QString fullName( unsigned int id ) const;
	/** @brief "son of Anna and Bert Smith", or empty. */
	QString lineage( unsigned int id ) const;
	QList<unsigned int> childrenOf( unsigned int id ) const;
	/** @brief Three in a row with one craft make a name for the family: "the Smiths, masters of Carpentry". */
	QString title( unsigned int id ) const;
	static QString craftName( const QString& skill );
	int generations( unsigned int id, const QString& craft ) const;
	bool related( unsigned int a, unsigned int b ) const;

	QString setPath( unsigned int child, int path, unsigned int master = 0 );
	bool hasDesk() const { return m_desk; }
	static bool isNursery( Room* room );
	static bool isClassroom( Room* room );
	/** @brief What the room lacks, or empty. */
	static QString lacks( Room* room );

	FamilyDuty* duty( unsigned int id );
	/** @brief He stands where the duty is done. */
	void work( Gnome& gnome );
	/** @brief A master finished a job. His apprentice learns from it. */
	void worked( const Gnome& master, const QString& skill, int gain );
	void died( const Gnome& gnome, const QString& cause );
	QString dyingOf( unsigned int id ) const { return id && id == m_dying ? m_reason : QString(); }

	/** @brief A line in the life of somebody. */
	void remember( unsigned int id, const QString& text );
	QString takeNews();
	static QString date();

	/** @brief For the chances of a day, the wedding and the birth right away. Also for tests. */
	void wed( unsigned int a, unsigned int b );
	void expect( unsigned int mother, quint64 due );
	Gnome* birth( unsigned int mother );
	void setAge( unsigned int id, double years );

	void onTick( quint64 tick, bool dayChanged, bool hourChanged );
	QVariantMap serialize() const;
	void load( const QVariantMap& in );

private:
	Person* known( unsigned int id );
	void enroll( Gnome& gnome );
	void day();
	void hour();
	void look();
	void grow( Person& person, Gnome& gnome );
	void court();
	void carry();
	void nurse();
	void school();
	void follow();
	void end( Gnome& gnome, const QString& reason );
	bool free( Gnome& gnome ) const;
	Gnome* carer( const Position& to, unsigned int baby ) const;
	Position beside( const Position& at ) const;
	Gnome* holder( const Person& baby ) const;
	QString freshName() const;
	void say( const QString& text );
	int roll( unsigned int a, unsigned int b, int sides ) const;

	Game* g;
	QMap<unsigned int, Person> m_people;
	QHash<unsigned int, FamilyDuty> m_duties;
	QHash<unsigned int, unsigned int> m_teachers; // room, teacher of today
	QStringList m_news;
	bool m_desk  = false;
	bool m_fresh = true;
	quint64 m_wed = 0;
	unsigned int m_dying = 0;
	QString m_reason;
};
