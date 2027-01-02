/** @file grudges.h @brief Sworn enemies: raiders and beasts that did harm, got away and may come back. */
#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class Animal;
class Creature;
class Game;
class Gnome;
class Monster;
struct AttackResult;

/** @brief One of them. Number in the list is what the creature on the map carries. */
struct Foe
{
	enum State { Here, Away, Slain, Died, Gone };
	QString name, title; // "Grol", "the Butcher"
	QString species;     // how it looks
	QString folk;        // "goblin", or the species of a beast
	int realm      = -1;
	bool beast     = false;
	int kills = 0, maims = 0, thefts = 0;
	QStringList deeds;            // "killed Anna Smith (Year 2, Spring 3)"
	QList<unsigned int> haters;   // settlers and their families with a grudge
	QVariantList stolen;          // masterpieces: item, material, quality, maker
	int hostility  = 0;  // 0 to 100
	int visits     = 0;  // times it came back
	qint64 born    = 0;  // tick
	quint64 seen   = 0;  // tick
	int generation = 1;
	int state      = Here;
	QString by;
	QString full() const { return title.isEmpty() ? name : name + " " + title; }
	QVariantMap serialize() const;
	static Foe from( const QVariantMap& in );
};

class Grudges
{
public:
	Grudges( Game* game ) : g( game ) {}

	static constexpr int Base = 5, Near = 10, AtWar = 15, Hatred = 10, Most = 40; // percent that a raid brings one back
	static constexpr int BeastBack = 15; // percent each season
	static constexpr int People = 20, Beasts = 10; // that are remembered at once
	static constexpr int Rest = 48;      // days it stays away at least
	static constexpr int Flees = 60;     // percent that a wounded one with a deed runs for it
	static constexpr int Heir = 50;      // percent that a child takes over
	static constexpr int QuietLines = 3; // generations without a deed end a line
	static constexpr int Saved = 20;     // percent less stamina for a blow against the one you hate

	const QList<Foe>& foes() const { return m_foes; }
	static int lifespan( const QString& species );
	static double age( const Foe& foe );

	/** @brief After every blow somebody took. */
	void struck( Creature& attacker, Creature& target, const AttackResult& result );
	/** @brief A raider took something and is off. */
	void robbed( Monster& thief, unsigned int maker, const QString& item, const QString& material, int quality );
	/** @brief A raid is here. Percent that one of this realm is among them, and the one who is. */
	int chance( int realm ) const;
	int pick( int realm ) const;
	void join( Monster& raider, int foe );
	/** @brief It got off the map alive. */
	void escaped( Monster& raider );
	void slain( Creature& creature );

	bool hates( const Creature& gnome, const Creature& enemy ) const;
	/** @brief Squads go for it first. */
	bool named( const Creature& enemy ) const;

	QString takeNews();
	void onTick( bool dayChanged, bool seasonChanged );
	/** @brief Brings this beast back now. For the season and for tests. */
	bool comeBack( int foe );
	void yearPassed();
	QVariantMap serialize() const;
	void load( const QVariantMap& in );

private:
	int foeOf( Creature& creature );
	void title( Foe& foe ) const;
	void hate( Foe& foe, unsigned int gnome );
	void prune();
	void say( const QString& text );
	Game* g;
	QList<Foe> m_foes;
	QStringList m_news;
};
