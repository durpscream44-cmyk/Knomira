/** @file mood.h @brief What settlers feel about their life, and what it changes. */
#pragma once

#include <QList>
#include <QString>
#include <QVariantMap>

/** @brief One reason to feel better or worse. A new line in the table in mood.cpp adds one. */
struct Feeling
{
	const char* id   = "";
	const char* text = "";
	int value        = 0;  // moves the mood by this much, out of a hundred
	double days      = 0;  // how long it is remembered, 0 while it lasts

	static const QList<Feeling>& table();
	static const Feeling* find( const QString& id );
};

/** @brief The memories of one settler. The mood itself is the need "Happiness", from 0 to 100. */
class Mood
{
public:
	static constexpr int Normal  = 50;
	static constexpr int Hourly  = 4;   // the mood changes slowly
	static constexpr int Glad    = 65, Happy = 80, Low = 20;

	/** @brief Remembers this from now on. Again only makes it last longer. */
	void feel( const QString& id, quint64 now, int ticksPerDay );
	void forget( const QString& id ) { m_until.remove( id ); }
	/** @brief Something that lasts as long as it is so. */
	void now( const QString& id, bool so );
	/** @brief Everything on his mind, strongest first. */
	QList<const Feeling*> all( quint64 now ) const;
	/** @brief Where the mood goes with these feelings. */
	int target( quint64 now ) const;
	/** @brief An hour passed: the mood after it. */
	float after( float mood, quint64 now );

	/** @brief Percent of the usual time a job takes. */
	static int pace( float mood ) { return mood >= Happy ? 90 : mood >= Glad ? 95 : mood < Low ? 110 : 100; }
	static QString word( float mood );

	QVariantMap serialize() const { return m_until; }
	void load( const QVariantMap& in ) { m_until = in; }

private:
	QVariantMap m_until; // id, last tick
};
