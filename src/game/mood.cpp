#include "mood.h"

#include <algorithm>

const QList<Feeling>& Feeling::table()
{
	static const QList<Feeling> all {
		// Every day
		{ "cooked", "Ate a cooked meal", 6, 1 },
		{ "raw", "Ate raw food", -3, 1 },
		{ "table", "Ate at a table", 4, 1 },
		{ "bed", "Slept in a room", 5, 1.5 },
		{ "ground", "Slept outside", -5, 1.5 },
		// What happens to the colony
		{ "feast", "A feast to remember", 18, 8 },
		{ "supper", "A small feast", 10, 6 },
		{ "victory", "We beat the raiders", 8, 4 },
		{ "legend", "We slew a legend", 12, 12 },
		{ "loss", "Somebody died", -15, 8 },
		{ "kin", "Lost one of the family", -15, 16 },
		{ "revenge", "Our enemy is dead", 12, 12 },
		{ "grudge", "The one I hate is here. I will stand", 10, 2 },
		{ "tomb", "Our dead rests in a tomb", 8, 12 },
		{ "hall", "Proud of our trophy hall", 3, 1 },
		{ "wed", "Just married", 15, 12 },
		{ "born", "A child was born", 12, 10 },
		{ "neglect", "My child is neglected", -15, 3 },
		{ "taught", "Taught the children", 3, 1 },
		// As long as it lasts
		{ "hungry", "Hungry", -10 },
		{ "thirsty", "Thirsty", -10 },
		{ "tired", "Tired", -5 },
		{ "hurt", "Wounded", -8 },
		{ "siege", "Raiders are here", -5 },
	};
	return all;
}

const Feeling* Feeling::find( const QString& id )
{
	for ( const auto& one : table() )
		if ( id == one.id ) return &one;
	return nullptr;
}

void Mood::feel( const QString& id, quint64 now, int ticksPerDay )
{
	const auto* one = Feeling::find( id );
	if ( !one ) return;
	// The last meal, the last night and the best feast are what counts.
	static const QList<QPair<QString, QString>> either { { "cooked", "raw" }, { "bed", "ground" }, { "feast", "supper" } };
	for ( const auto& pair : either )
	{
		if ( id == pair.first ) forget( pair.second );
		else if ( id == pair.second && pair.first != "feast" ) forget( pair.first );
		else if ( id == pair.second && m_until.value( pair.first ).toULongLong() > now ) return;
	}
	m_until.insert( id, now + quint64( one->days * ticksPerDay ) );
}

void Mood::now( const QString& id, bool so )
{
	if ( so ) m_until.insert( id, ~quint64( 0 ) );
	else forget( id );
}

QList<const Feeling*> Mood::all( quint64 now ) const
{
	QList<const Feeling*> out;
	for ( auto it = m_until.begin(); it != m_until.end(); ++it )
		if ( const auto* one = Feeling::find( it.key() ); one && it.value().toULongLong() > now ) out << one;
	std::stable_sort( out.begin(), out.end(), []( const Feeling* a, const Feeling* b ) { return qAbs( a->value ) > qAbs( b->value ); } );
	return out;
}

int Mood::target( quint64 now ) const
{
	int sum = Normal;
	for ( const auto* one : all( now ) ) sum += one->value;
	return qBound( 0, sum, 100 );
}

float Mood::after( float mood, quint64 now )
{
	m_until.removeIf( [now]( const auto& it ) { return it.value().toULongLong() <= now; } );
	return mood + qBound( float( -Hourly ), target( now ) - mood, float( Hourly ) );
}

QString Mood::word( float mood )
{
	return mood >= Happy ? "Happy" : mood >= Glad ? "Glad" : mood >= 35 ? "Content" : mood >= Low ? "Low" : "Miserable";
}
