#include "overworld.h"
#include "legendkinds.h"

#include <QSet>

#include <algorithm>
#include <cmath>
#include <queue>

QVariantMap Overworld::chosen;

// ---------------------------------------------------------------- chance and names

quint64 Overworld::Dice::next()
{
	state += 0x9E3779B97F4A7C15ull; // splitmix64
	quint64 z = state;
	z         = ( z ^ ( z >> 30 ) ) * 0xBF58476D1CE4E5B9ull;
	z         = ( z ^ ( z >> 27 ) ) * 0x94D049BB133111EBull;
	return z ^ ( z >> 31 );
}

QString Overworld::pick( const QStringList& words )
{
	return words.at( m_dice.roll( int( words.size() ) ) );
}

QString Overworld::townName( Folk folk )
{
	const auto& speech = Speech::table().at( People::table().at( folk ).speech );
	QSet<QString> used;
	for ( const auto& town : m_towns ) used.insert( town.name );
	QString name;
	for ( int i = 0; i < 30; ++i )
	{
		const auto a = pick( speech.townFirst ), b = pick( speech.townLast );
		if ( a.toLower() == b ) continue;
		name = a + b;
		if ( !used.contains( name ) ) return name;
	}
	static const QStringList before { "Upper ", "Lower ", "Old ", "New ", "Far ", "Little ", "East ", "West " };
	const auto base = name;
	for ( const auto& word : before )
		if ( !used.contains( word + base ) ) return word + base;
	return base + " " + QString::number( m_towns.size() );
}

QString Overworld::personName( Folk folk )
{
	const auto& speech = Speech::table().at( People::table().at( folk ).speech );
	const auto first   = pick( speech.first ); // in this order on every machine
	return first + " " + pick( speech.last );
}

QString Overworld::realmName( Folk folk, QString& people, int rank )
{
	const auto& speech = Speech::table().at( People::table().at( folk ).speech );
	const bool known   = !people.isEmpty(); // then it only gets another title
	for ( int i = 0; i < 60 && !known; ++i )
	{
		people    = pick( speech.realmFirst );
		people += pick( speech.realmLast );
		bool used = false;
		for ( const auto& realm : m_realms ) used |= realm.people == people;
		if ( !used ) break;
	}
	return QString( "the " ) + pick( speech.titles[qBound( 0, rank, 3 )] ).arg( people );
}

QString Overworld::relicName()
{
	static const QStringList a { "Dawn", "Night", "Storm", "Ember", "Frost", "Oath", "Grief", "Star", "Moon", "Doom", "Sun", "Raven", "Thunder", "Whisper", "Widow", "King", "Wyrm", "Ghost" };
	static const QStringList b { "bringer", "song", "bane", "keeper", "fall", "light", "ward", "edge", "maker", "caller", "heart", "thorn", "tooth" };
	QSet<QString> used;
	for ( const auto& relic : m_artifacts ) used.insert( relic.name );
	QString name;
	for ( int i = 0; i < 40; ++i )
	{
		name = pick( a ) + pick( b );
		if ( !used.contains( name ) ) break;
	}
	return name;
}

QString Overworld::landName( Land land )
{
	switch ( land )
	{
		case Sea: return "Sea";
		case Plain: return "Grassland";
		case Forest: return "Forest";
		case Swamp: return "Swamp";
		case Hills: return "Hills";
		case Mountain: return "Mountains";
		case Desert: return "Desert";
		case Tundra: return "Tundra";
	}
	return QString();
}

QString Overworld::whereabouts( int x, int y ) const
{
	int best = -1, gap = 1 << 30;
	for ( int i = 0; i < m_towns.size(); ++i )
	{
		const int dx = m_towns[i].x - x, dy = m_towns[i].y - y, d = dx * dx + dy * dy;
		if ( m_towns[i].ruined < 0 && d < gap ) { gap = d; best = i; }
	}
	const auto place = "the " + landName( land( x, y ) ).toLower();
	if ( best < 0 ) return place;
	const int dx = x - m_towns[best].x, dy = y - m_towns[best].y;
	if ( !dx && !dy ) return m_towns[best].name;
	QString way;
	if ( abs( dy ) * 2 >= abs( dx ) ) way += dy < 0 ? "north" : "south";
	if ( abs( dx ) * 2 >= abs( dy ) ) way += dx < 0 ? "west" : "east";
	return place + " " + way + " of " + m_towns[best].name;
}

// ---------------------------------------------------------------- land

namespace
{
double corner( quint32 seed, int x, int y )
{
	quint64 z = quint64( seed ) * 0x9E3779B97F4A7C15ull + quint64( quint32( x ) ) * 0xC2B2AE3D27D4EB4Full + quint64( quint32( y ) ) * 0x165667B19E3779F9ull;
	z         = ( z ^ ( z >> 30 ) ) * 0xBF58476D1CE4E5B9ull;
	z         = ( z ^ ( z >> 27 ) ) * 0x94D049BB133111EBull;
	return double( ( z ^ ( z >> 31 ) ) >> 11 ) / 9007199254740992.0;
}

// Smooth noise from 0 to 1: random corners, blended, in four sizes on top of one another.
double noise( quint32 seed, double x, double y, double size )
{
	double sum = 0, all = 0, share = 1;
	for ( int octave = 0; octave < 4; ++octave )
	{
		const double u = x / size, v = y / size;
		const int i = int( std::floor( u ) ), j = int( std::floor( v ) );
		const double fx = u - i, fy = v - j, sx = fx * fx * ( 3 - 2 * fx ), sy = fy * fy * ( 3 - 2 * fy );
		const quint32 s = seed + quint32( octave ) * 977u;
		const double top = corner( s, i, j ) * ( 1 - sx ) + corner( s, i + 1, j ) * sx;
		const double low = corner( s, i, j + 1 ) * ( 1 - sx ) + corner( s, i + 1, j + 1 ) * sx;
		sum += share * ( top * ( 1 - sy ) + low * sy );
		all += share;
		share *= .5;
		size *= .5;
	}
	return sum / all;
}
} // namespace

void Overworld::raise()
{
	static const int sizes[5][2] = { { 48, 30 }, { 64, 40 }, { 96, 60 }, { 128, 80 }, { 40, 25 } };
	m_width  = sizes[m_settings.size][0];
	m_height = sizes[m_settings.size][1];
	const int cells = m_width * m_height;
	const auto seed = m_settings.seed * 31u + 7u;
	QVector<double> high( cells );
	for ( int y = 0; y < m_height; ++y )
		for ( int x = 0; x < m_width; ++x )
		{
			const double dx = ( x + .5 ) / m_width * 2 - 1, dy = ( y + .5 ) / m_height * 2 - 1;
			const double edge = std::max( std::abs( dx ), std::abs( dy ) );
			high[at( x, y )] = noise( seed, x, y, 16 ) - .55 * edge * edge * edge * edge;
		}
	// Shares of the map instead of fixed heights: every seed gives a world that can be lived in, none is thrown away.
	auto sorted = high;
	std::sort( sorted.begin(), sorted.end() );
	const auto share = [&]( double part ) { return sorted.at( qBound( 0, int( part * cells ), cells - 1 ) ); };
	const double shore = share( .42 ), hill = share( .80 ), peak = share( .93 );
	m_land.fill( Sea, cells );
	for ( int y = 0; y < m_height; ++y )
		for ( int x = 0; x < m_width; ++x )
		{
			const double h = high[at( x, y )];
			if ( h < shore || !x || !y || x == m_width - 1 || y == m_height - 1 ) continue;
			const double warm = double( y ) / m_height + ( noise( seed + 5000, x, y, 12 ) - .5 ) * .5 - ( h > hill ? .1 : 0 );
			const double rain = noise( seed + 9000, x, y, 12 ), drain = noise( seed + 13000, x, y, 8 );
			Land land = Plain;
			if ( h >= peak ) land = Mountain;
			else if ( warm < .08 ) land = Tundra;
			else if ( h >= hill ) land = Hills;
			else if ( warm > .62 && rain < .42 ) land = Desert;
			else if ( rain > .56 && drain < .42 ) land = Swamp;
			else if ( rain > .48 ) land = Forest;
			m_land[at( x, y )] = land;
		}
	rivers();
}

// Water runs from the mountains to the sea by the shortest way, which looks right at this scale and never gets stuck.
void Overworld::rivers()
{
	const int cells = m_width * m_height;
	m_river.fill( false, cells );
	QVector<int> way( cells, -1 );
	using Entry = QPair<double, int>;
	std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
	QVector<double> cost( cells, 1e9 );
	for ( int i = 0; i < cells; ++i )
		if ( m_land[i] == Sea ) { cost[i] = 0; open.push( { 0, i } ); }
	static const int step[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
	const auto seed = m_settings.seed * 31u + 17000u;
	while ( !open.empty() )
	{
		const auto [c, i] = open.top();
		open.pop();
		if ( c > cost[i] ) continue;
		const int x = i % m_width, y = i / m_width;
		for ( const auto& s : step )
		{
			if ( !inside( x + s[0], y + s[1] ) ) continue;
			const int n    = at( x + s[0], y + s[1] );
			const double w = c + 1 + 9 * noise( seed, x + s[0], y + s[1], 5 ) * corner( seed, x + s[0], y + s[1] ) + ( m_land[n] == Hills ? 2 : m_land[n] == Mountain ? 4 : 0 );
			if ( w < cost[n] ) { cost[n] = w; way[n] = i; open.push( { w, n } ); }
		}
	}
	QList<int> springs;
	for ( int i = 0; i < cells; ++i )
		if ( m_land[i] == Mountain && cost[i] > 10 ) springs.append( i );
	for ( int n = cells / 300; n > 0 && !springs.isEmpty(); --n )
	{
		int i = springs.takeAt( m_dice.roll( int( springs.size() ) ) );
		for ( ; i >= 0 && m_land[i] != Sea && !m_river[i]; i = way[i] ) m_river[i] = m_land[i] != Mountain;
	}
}

double Overworld::fertility( int x, int y ) const
{
	double out = 0;
	switch ( land( x, y ) )
	{
		case Sea: return 0;
		case Plain: out = 1; break;
		case Forest: out = .8; break;
		case Hills: out = .6; break;
		case Swamp: out = .35; break;
		case Mountain: out = .15; break;
		case Desert: out = .15; break;
		case Tundra: out = .2; break;
	}
	bool water = false;
	for ( int dy = -1; dy <= 1; ++dy )
		for ( int dx = -1; dx <= 1; ++dx )
			if ( inside( x + dx, y + dy ) ) water |= river( x + dx, y + dy ) || land( x + dx, y + dy ) == Sea;
	return out + ( water ? .35 : 0 );
}

double Overworld::room( const Town& town ) const
{
	// Everyone lives better at home than a stranger would.
	const auto here   = land( town.x, town.y );
	const auto folk   = m_realms.at( town.realm ).folk;
	const bool native = here != Plain && QString( People::table().at( folk ).lands ).contains( QLatin1Char( char( here ) ) );
	const double rich = fertility( town.x, town.y ) + ( native ? ( here == Forest ? .25 : .35 ) : 0 );
	return ( 300 + 3200 * rich ) * all( town, &Trait::room ) * ( folk == People::undead() ? .8 : 1 ) * ( m_realms.at( town.realm ).capital >= 0 && &m_towns.at( m_realms.at( town.realm ).capital ) == &town ? 1.8 : 1 );
}

int Overworld::gap( int x, int y ) const
{
	int best = 1000;
	for ( const auto& town : m_towns )
		if ( town.ruined < 0 ) best = qMin( best, qMax( abs( town.x - x ), abs( town.y - y ) ) );
	if ( settled() ) best = qMin( best, qMax( abs( m_homeX - x ), abs( m_homeY - y ) ) );
	return best;
}

void Overworld::claim()
{
	m_owner.fill( -1, m_width * m_height );
	for ( int y = 0; y < m_height; ++y )
		for ( int x = 0; x < m_width; ++x )
		{
			if ( land( x, y ) == Sea ) continue;
			int best = 7 * 7 + 1;
			for ( const auto& town : m_towns )
			{
				const int d = ( town.x - x ) * ( town.x - x ) + ( town.y - y ) * ( town.y - y );
				if ( town.ruined < 0 && d < best ) { best = d; m_owner[at( x, y )] = town.realm; }
			}
		}
}

QVector<int> Overworld::travel( int x, int y ) const
{
	QVector<int> hours( m_width * m_height, 1 << 28 );
	if ( !inside( x, y ) ) return hours;
	std::priority_queue<QPair<int, int>, std::vector<QPair<int, int>>, std::greater<QPair<int, int>>> open;
	hours[at( x, y )] = 0;
	open.push( { 0, at( x, y ) } );
	while ( !open.empty() )
	{
		const auto [h, i] = open.top();
		open.pop();
		if ( h > hours[i] ) continue;
		const int cx = i % m_width, cy = i / m_width;
		for ( int dy = -1; dy <= 1; ++dy )
			for ( int dx = -1; dx <= 1; ++dx )
			{
				if ( ( !dx && !dy ) || !inside( cx + dx, cy + dy ) ) continue;
				int cost = 0;
				switch ( land( cx + dx, cy + dy ) )
				{
					case Sea: cost = 16; break; // by boat, with the wait for one
					case Mountain: cost = 20; break;
					case Swamp: cost = 12; break;
					case Hills: cost = 10; break;
					case Tundra:
					case Desert: cost = 9; break;
					case Forest: cost = 8; break;
					case Plain: cost = 6; break;
				}
				if ( dx && dy ) cost = cost * 7 / 5;
				const int n = at( cx + dx, cy + dy );
				if ( h + cost < hours[n] ) { hours[n] = h + cost; open.push( { h + cost, n } ); }
			}
	}
	return hours;
}

// ---------------------------------------------------------------- making things

void Overworld::tell( Kind kind, int weight, const QString& text, int a, int b, int town, int beast )
{
	auto line = text;
	// Realms begin with a small "the", which may open a sentence.
	for ( int i = 0; i >= 0 && i < line.size(); i = int( line.indexOf( ". ", i ) ), i = i < 0 ? i : i + 2 ) line[i] = line[i].toUpper();
	m_events.append( { m_year, kind, weight, a, b, town, beast, line } );
}

void Overworld::trim()
{
	for ( int weight = 1; weight <= 3 && m_events.size() > MaxEvents; ++weight )
	{
		int extra = int( m_events.size() ) - MaxEvents * 9 / 10;
		m_events.removeIf( [&]( const Event& event ) { return extra > 0 && event.weight <= weight && event.year < m_year && ( weight < 3 || event.year > 0 ) && extra-- > 0; } );
	}
}

int Overworld::build( int realm, int x, int y, double people )
{
	Town town;
	town.name    = townName( m_realms[realm].folk );
	town.x       = x;
	town.y       = y;
	town.realm   = realm;
	town.founded = m_year;
	town.people  = people;
	town.wealth  = people;
	roll( m_dice, town );
	m_towns.append( town );
	return int( m_towns.size() ) - 1;
}

int Overworld::crown( int realm, const QString& house )
{
	Figure figure;
	figure.name = personName( m_realms[realm].folk );
	if ( !house.isEmpty() ) figure.name = figure.name.section( ' ', 0, 0 ) + " " + house;
	figure.realm = realm;
	figure.born  = m_year - 18 - m_dice.roll( 25 );
	figure.life  = 45 + m_dice.roll( 45 );
	m_figures.append( figure );
	return m_realms[realm].ruler = int( m_figures.size() ) - 1;
}

int Overworld::found( Folk folk, bool foe, int x, int y )
{
	Realm realm;
	realm.name    = realmName( folk, realm.people );
	realm.folk    = folk;
	realm.foe     = foe;
	realm.founded = m_year;
	realm.temper  = foe ? 55 + m_dice.roll( 45 ) : 10 + m_dice.roll( 60 );
	const auto here = land( x, y );
	realm.craft   = here == Hills || here == Mountain ? 3 : here == Forest ? 2 : here == Plain ? ( m_dice.roll( 2 ) ? 1 : 4 ) : 0;
	roll( m_dice, realm );
	m_realms.append( realm );
	const int id = int( m_realms.size() ) - 1;
	m_realms[id].capital = build( id, x, y, 250 + m_dice.roll( 200 ) );
	crown( id );
	return id;
}

bool Overworld::newTribe( bool foe )
{
	const auto folk = some( foe );
	if ( folk < 0 ) return false;
	// The dead rise where a town died.
	if ( folk == People::undead() )
	{
		QList<int> graves;
		for ( int t = 0; t < m_towns.size(); ++t )
			if ( m_towns[t].ruined >= 0 && m_towns[t].ruined < m_year - 8 && gap( m_towns[t].x, m_towns[t].y ) >= 3 ) graves.append( t );
		if ( !graves.isEmpty() && m_dice.chance( .7 ) )
		{
			const int t   = graves.at( m_dice.roll( int( graves.size() ) ) );
			const int id  = found( folk, foe, m_towns[t].x, m_towns[t].y );
			auto& town    = m_towns[m_realms[id].capital];
			const int ago = m_year - m_towns[t].ruined;
			tell( Founding, 3, QString( "The dead of %1 rose, %2 years after its end, and %3 led them. They call the place %4 now, and themselves %5." ).arg( m_towns[t].name ).arg( ago ).arg( m_figures[m_realms[id].ruler].name, town.name, m_realms[id].name ), id, -1, m_realms[id].capital );
			return true;
		}
	}
	// To their own kind of land, if there is any left.
	const QString homeland = People::table().at( folk ).lands;
	double best = 0;
	int bx = -1, by = -1;
	for ( int i = 0; i < 80; ++i )
	{
		const int x = 1 + m_dice.roll( m_width - 2 ), y = 1 + m_dice.roll( m_height - 2 );
		if ( land( x, y ) == Sea || ( land( x, y ) == Mountain && !homeland.contains( '^' ) ) ) continue;
		const int away = gap( x, y );
		if ( away < 4 ) continue;
		const double score = ( homeland.contains( QLatin1Char( char( land( x, y ) ) ) ) ? 1.25 : .35 + fertility( x, y ) * .3 ) + qMin( away, 14 ) * .08 + m_dice.unit() * .1;
		if ( score > best ) { best = score; bx = x; by = y; }
	}
	if ( bx < 0 )
	{
		// No free land. They take a town away from somebody who has more than one.
		int prey = -1;
		for ( int t = 0; t < m_towns.size(); ++t )
		{
			const auto& town = m_towns[t];
			if ( town.ruined < 0 && townsOf( town.realm ) > 1 && m_realms[town.realm].capital != t && ( prey < 0 || town.people < m_towns[prey].people ) ) prey = t;
		}
		if ( prey < 0 ) return false;
		const int loser = m_towns[prey].realm;
		Realm realm;
		realm.name    = realmName( folk, realm.people );
		realm.folk    = folk;
		realm.foe     = foe;
		realm.founded = m_year;
		realm.temper  = foe ? 55 + m_dice.roll( 45 ) : 10 + m_dice.roll( 60 );
		realm.capital = prey;
		realm.rest    = 8;
		roll( m_dice, realm );
		m_realms.append( realm );
		const int id        = int( m_realms.size() ) - 1;
		m_towns[prey].realm = id;
		crown( id );
		tell( Founding, 3, QString( "%1 seized %2 from %3 and founded %4 there." ).arg( m_figures[m_realms[id].ruler].name, m_towns[prey].name, m_realms[loser].name, m_realms[id].name ), id, loser, prey );
		return true;
	}
	const int id     = found( folk, foe, bx, by );
	const auto& town = m_towns[m_realms[id].capital];
	tell( Founding, 3, QString( "%1 founded %2 in %3." ).arg( m_figures[m_realms[id].ruler].name, m_realms[id].name, town.name ), id, -1, m_realms[id].capital );
	return true;
}

void Overworld::addBeast( bool sealed )
{
	const auto& kinds = LegendKind::table();
	static const QStringList a { "Mor", "Vor", "Xal", "Skel", "Ygr", "Thul", "Az", "Bael", "Kro", "Nyx", "Ur", "Zeth" };
	static const QStringList b { "gath", "drax", "thar", "mora", "kesh", "goroth", "vane", "ulon", "rix", "moth", "zar", "ith" };
	static const QStringList c { "the Devourer", "the Pale", "the Ember", "Gate-Breaker", "the Hungry", "the Old", "Night-Walker", "the Unburied", "Crown-Eater", "the Red Ruin", "the Drowned", "World-Gnawer", "the Patient", "Child-Thief" };
	Beast beast;
	int sum = 0, kind = 0;
	for ( const auto& one : kinds ) sum += sealed ? one.sealed : one.weight;
	for ( int point = m_dice.roll( sum ); kind + 1 < kinds.size(); ++kind )
		if ( ( point -= sealed ? kinds.at( kind ).sealed : kinds.at( kind ).weight ) < 0 ) break;
	beast.kind = kinds.at( kind ).id;
	for ( int i = 0; i < 20; ++i )
	{
		const auto first = pick( a ) + pick( b );
		beast.name       = first + " " + pick( c );
		bool used        = false;
		for ( const auto& other : m_beasts ) used |= other.name.startsWith( first + " " );
		if ( !used ) break;
	}
	beast.strength = qBound( 1, kinds.at( kind ).might + m_dice.roll( 3 ) - 1, 10 );
	beast.since    = m_year;
	double best    = -1;
	for ( int i = 0; i < 60; ++i )
	{
		const int x = 1 + m_dice.roll( m_width - 2 ), y = 1 + m_dice.roll( m_height - 2 );
		if ( land( x, y ) == Sea || gap( x, y ) < 3 || beastAt( x, y ) >= 0 ) continue;
		const double score = ( land( x, y ) == Mountain ? 2 : land( x, y ) == Swamp || land( x, y ) == Hills ? 1.4 : .5 ) + m_dice.unit();
		if ( score > best ) { best = score; beast.x = x; beast.y = y; }
	}
	if ( best < 0 ) return;
	if ( sealed )
	{
		static const QStringList who { "the First Smiths", "the Lantern Order", "seven nameless heroes", "the Mountain Queen", "the Old Gods", "the Rune-Carvers" };
		beast.state = 1;
		beast.by    = pick( who );
		beast.since = -200 - m_dice.roll( 900 );
	}
	m_beasts.append( beast );
}

int Overworld::hero( int realm, bool create )
{
	for ( int i = int( m_figures.size() ) - 1; i >= 0 && i > m_figures.size() - 400; --i )
		if ( m_figures[i].realm == realm && m_figures[i].role == 1 && m_figures[i].died < 0 ) return i;
	if ( !create ) return -1;
	Figure figure;
	figure.name  = personName( m_realms[realm].folk );
	figure.realm = realm;
	figure.role  = 1;
	figure.born  = m_year - 18 - m_dice.roll( 15 );
	figure.life  = 40 + m_dice.roll( 45 );
	m_figures.append( figure );
	return int( m_figures.size() ) - 1;
}

void Overworld::bury( int figure, const QString& how )
{
	m_figures[figure].died = m_year;
	m_figures[figure].by   = how;
}

void Overworld::populate()
{
	// Before anyone counted the years.
	// None, or a few more on more land.
	const int all = great() < 0 ? 0 : 1 + great(), wild = great() < 0 ? 0 : ( 3 + 4 * great() ) * ( m_width + 32 ) / 96 + 1;
	for ( int i = 0; i < all; ++i ) addBeast( true );
	for ( int i = 0; i < wild; ++i ) addBeast( false );
	for ( int i = 0; i < m_beasts.size(); ++i )
		if ( m_beasts[i].state == 1 )
			m_events.append( { m_beasts[i].since, Monster, 3, -1, -1, -1, i, QString( "Before the first kingdoms, %1 sealed %2, %3, beneath %4." ).arg( m_beasts[i].by, m_beasts[i].name, LegendKind::one( m_beasts[i].kind ), whereabouts( m_beasts[i].x, m_beasts[i].y ) ) } );
	std::sort( m_events.begin(), m_events.end(), []( const Event& a, const Event& b ) { return a.year < b.year; } );
	for ( auto& event : m_events ) event.text[0] = event.text[0].toUpper();
	m_year = 1;
	const double share = foes( m_settings.threat );
	for ( int i = 0; i < m_settings.kingdoms; ++i ) newTribe( int( ( i + 1 ) * share + .3 ) > int( i * share + .3 ) );
}

void Overworld::generate( const Settings& settings )
{
	*this      = Overworld();
	m_settings = settings;
	m_settings.size     = qBound( 0, settings.size, 4 );
	m_settings.kingdoms = qBound( MinKingdoms, settings.kingdoms, MaxKingdoms );
	m_settings.years    = qBound( 0, settings.years, MaxYears );
	m_settings.monsters = qBound( 0, settings.monsters, 3 );
	m_settings.threat   = qBound( 0, settings.threat, 4 );
	m_settings.wildlife = qBound( 0, settings.wildlife, 3 );
	m_settings.people   = qBound( 0, settings.people, 2 );
	m_dice.state        = quint64( settings.seed ) * 2654435761ull + 11;
	raise();
	populate();
	for ( int i = 0; i < m_settings.years * 4; ++i ) step();
	// There is always someone to trade with, someone to fear, and something that sleeps.
	int side[2] = { 0, 0 };
	for ( const auto& realm : m_realms )
		if ( realm.fell < 0 && !realm.hub ) ++side[realm.foe];
	const double foesShare = foes( m_settings.threat );
	for ( const bool foe : { false, true } )
	{
		const double part = foe ? foesShare : 1 - foesShare;
		for ( int n = side[foe]; part > 0 && n < qMax( 1, int( m_settings.kingdoms * part * .6 ) ); ++n ) newTribe( foe );
	}
	bool sleeper = false;
	for ( const auto& beast : m_beasts ) sleeper |= beast.state == 1;
	if ( !sleeper && great() >= 0 ) addBeast( true );
	bool market = false;
	for ( const auto& realm : m_realms ) market |= realm.hub && realm.fell < 0;
	if ( !market && newHub() )
		for ( int i = 0; i < 4; ++i ) caravans();
	trim();
	claim();
}

// ---------------------------------------------------------------- what makes them different

double Overworld::all( const Town& town, double Trait::*what ) const
{
	const auto& table = Trait::table();
	double out        = 1;
	for ( const auto& mark : town.marks ) out *= table.at( mark.trait ).*what;
	for ( const auto& mark : m_realms.at( town.realm ).marks ) out *= table.at( mark.trait ).*what;
	return out;
}

Overworld::Folk Overworld::some( bool foe )
{
	const auto& table = People::table();
	QHash<int, int> known;
	for ( const auto& realm : m_realms ) known[realm.folk] += realm.fell < 0;
	QList<QPair<int, int>> open;
	int sum = 0;
	for ( int i = 0; i < table.size(); ++i )
	{
		static const int often[] = { 0, 1, 4, 16 };
		if ( !table.at( i ).weight || !m_settings.folk( i ) || table.at( i ).side == ( foe ? People::Friendly : People::Hostile ) ) continue;
		sum += qMax( 1, table.at( i ).weight * often[qBound( 0, m_settings.folk( i ), 3 )] * 3 / ( 1 + ( m_settings.folk( i ) == 3 ? 1 : 2 ) * known.value( i ) ) );
		open.append( { i, sum } );
	}
	if ( open.isEmpty() ) return -1;
	const int point = m_dice.roll( sum );
	for ( const auto& one : open )
		if ( point < one.second ) return one.first;
	return -1;
}

int Overworld::draw( Dice& dice, Trait::Scope scope, Folk folk, bool foe, const Town& place, const QList<Mark>& has, const char* group, bool passing )
{
	const auto& table = Trait::table();
	const QString of  = group, who = People::table().at( folk ).id;
	const bool dead   = folk == People::undead();
	const char here   = inside( place.x, place.y ) ? char( land( place.x, place.y ) ) : char( Sea );
	bool water        = false;
	for ( int dy = -1; dy <= 1; ++dy )
		for ( int dx = -1; dx <= 1; ++dx )
			if ( inside( place.x + dx, place.y + dy ) ) water |= river( place.x + dx, place.y + dy ) || land( place.x + dx, place.y + dy ) == Sea;
	// How many have it already: what is common becomes rare, so that neighbors differ.
	QHash<int, int> known;
	if ( scope == Trait::Realm )
	{
		for ( const auto& realm : m_realms )
			for ( const auto& mark : realm.marks ) known[mark.trait] += realm.fell < 0;
	}
	else
	{
		for ( const auto& town : m_towns )
			for ( const auto& mark : town.marks ) known[mark.trait] += town.ruined < 0;
	}
	QList<QPair<int, int>> open;
	int sum = 0;
	for ( int i = 0; i < table.size(); ++i )
	{
		const auto& trait = table.at( i );
		if ( trait.scope != scope || trait.weight <= 0 || ( *trait.folk && who != trait.folk ) || ( ( trait.who & Trait::Living ) && dead ) || ( trait.who == Trait::Friendly && foe ) || ( trait.who == Trait::Hostile && !foe ) || ( trait.years > 0 ) != passing || ( !of.isEmpty() && of != trait.group ) ) continue;
		const QString lands = trait.lands;
		if ( !lands.isEmpty() && !lands.contains( QLatin1Char( here ) ) && !( water && lands.contains( 'w' ) ) ) continue;
		bool taken = false;
		for ( const auto& mark : has ) taken |= QString( table.at( mark.trait ).group ) == trait.group;
		if ( taken ) continue;
		const int weight = qMax( 1, trait.weight * 12 / ( 2 + ( scope == Trait::Realm ? 4 : 1 ) * known.value( i ) ) );
		sum += weight;
		open.append( { i, sum } );
	}
	const int point = dice.roll( sum );
	for ( const auto& one : open )
		if ( point < one.second ) return one.first;
	return -1;
}

void Overworld::roll( Dice& dice, Realm& realm )
{
	Town seat;
	if ( realm.capital >= 0 && realm.capital < m_towns.size() ) seat = m_towns.at( realm.capital );
	const auto add = [&]( const char* group ) {
		const int trait = draw( dice, Trait::Realm, realm.folk, realm.foe, seat, realm.marks, group, false );
		if ( trait < 0 ) return;
		realm.marks.append( { trait, -1 } );
		realm.temper = qBound( 5, realm.temper + Trait::table().at( trait ).temper, 100 );
	};
	if ( realm.folk == People::undead() ) add( "dead" );
	const bool arms = dice.chance( .65 ), ways = dice.chance( .55 );
	if ( realm.folk != People::undead() && ( dice.chance( .8 ) || ( !arms && !ways ) ) ) add( "hearth" );
	if ( arms && realm.folk != People::undead() ) add( "arms" );
	if ( ways ) add( "ways" );
}

void Overworld::roll( Dice& dice, Town& town )
{
	const auto folk = town.realm >= 0 && town.realm < m_realms.size() ? m_realms.at( town.realm ).folk : 0;
	const bool foe  = town.realm >= 0 && town.realm < m_realms.size() && m_realms.at( town.realm ).foe;
	const auto add  = [&]( const char* group ) {
		const int trait = draw( dice, Trait::Town, folk, foe, town, town.marks, group, false );
		if ( trait >= 0 ) town.marks.append( { trait, -1 } );
	};
	const bool place = dice.chance( .5 );
	if ( dice.chance( .8 ) || !place ) add( "trade" );
	if ( place ) add( "place" );
}

bool Overworld::afflict( QList<Mark>& marks, const char* id )
{
	const int trait = Trait::find( id );
	if ( trait < 0 ) return false;
	const int until = m_year + qMax( 1, Trait::table().at( trait ).years );
	for ( auto& mark : marks )
		if ( mark.trait == trait ) { mark.until = until; return false; }
	marks.append( { trait, until } );
	return true;
}

void Overworld::fortunes()
{
	const auto& table = Trait::table();
	const auto over   = [&]( QList<Mark>& marks, const QString& name, int realm, int town ) {
		for ( int i = int( marks.size() ) - 1; i >= 0; --i )
		{
			if ( marks[i].until < 0 || marks[i].until > m_year ) continue;
			const QString ends = table.at( marks[i].trait ).ends;
			marks.removeAt( i );
			if ( !ends.isEmpty() ) tell( Turn, 1, ends.arg( name ), realm, -1, town );
		}
	};
	const auto begin = [&]( QList<Mark>& marks, const Town& place, Trait::Scope scope, const QString& name, int realm, int town ) {
		const int trait = draw( m_dice, scope, m_realms.at( realm ).folk, m_realms.at( realm ).foe, place, marks, "", true );
		if ( trait < 0 ) return;
		marks.append( { trait, m_year + qMax( 1, table.at( trait ).years / 2 + m_dice.roll( table.at( trait ).years + 1 ) ) } );
		if ( const QString begins = table.at( trait ).begins; !begins.isEmpty() ) tell( Turn, scope == Trait::Realm ? 2 : 1, begins.arg( name ), realm, -1, town );
	};
	for ( int t = 0; t < m_towns.size(); ++t )
	{
		if ( m_towns[t].ruined >= 0 ) continue;
		over( m_towns[t].marks, m_towns[t].name, m_towns[t].realm, t );
		if ( m_dice.chance( .016 ) ) begin( m_towns[t].marks, m_towns[t], Trait::Town, m_towns[t].name, m_towns[t].realm, t );
	}
	for ( int i = 0; i < m_realms.size(); ++i )
	{
		if ( m_realms[i].fell >= 0 ) continue;
		over( m_realms[i].marks, m_realms[i].name, i, -1 );
		if ( m_dice.chance( .014 ) ) begin( m_realms[i].marks, m_towns[m_realms[i].capital], Trait::Realm, m_realms[i].name, i, -1 );
	}
}

// A place with as many different neighbors as can be, and with water.
bool Overworld::newHub()
{
	double best = -1;
	int bx = -1, by = -1;
	for ( int i = 0; i < 160; ++i )
	{
		const int x = 1 + m_dice.roll( m_width - 2 ), y = 1 + m_dice.roll( m_height - 2 );
		if ( land( x, y ) == Sea || land( x, y ) == Mountain || gap( x, y ) < 3 || beastAt( x, y ) >= 0 ) continue;
		QSet<int> realms, folks;
		double near  = 0;
		bool another = false; // one market is enough here
		for ( const auto& town : m_towns )
		{
			const int d = qMax( abs( town.x - x ), abs( town.y - y ) );
			if ( town.ruined >= 0 || d > HubReach ) continue;
			another |= m_realms.at( town.realm ).hub;
			realms << town.realm;
			folks << m_realms.at( town.realm ).folk;
			near += .1;
		}
		if ( another ) continue;
		const double score = realms.size() + folks.size() * .7 + near + fertility( x, y );
		if ( score > best ) { best = score; bx = x; by = y; }
	}
	if ( bx < 0 ) return false;
	const int folk = some( false ), id = found( folk < 0 ? 0 : folk, false, bx, by );
	auto& realm  = m_realms[id];
	auto& town   = m_towns[realm.capital];
	realm.hub    = true;
	realm.people = town.name;
	realm.name   = pick( { "the Trade City of %1", "the Free Port of %1", "the Market City of %1" } ).arg( town.name );
	realm.temper = 5;
	realm.craft  = 0;
	town.people  = 900;
	town.wealth  = 1800;
	realm.marks.clear();
	town.marks.clear();
	if ( const int trait = Trait::find( "tradecity" ); trait >= 0 ) realm.marks.append( { trait, -1 } );
	if ( const int trait = Trait::find( "crossroads" ); trait >= 0 ) town.marks.append( { trait, -1 } );
	if ( settled() ) realm.toPlayer = 40;
	tell( Founding, 3, QString( "Merchants of many peoples founded %1 in %2, open to all and at war with none." ).arg( realm.name, whereabouts( bx, by ) == town.name ? "the " + landName( land( bx, by ) ).toLower() : whereabouts( bx, by ) ), id, -1, realm.capital );
	return true;
}

// Each season a trade city sends out some caravans. What they bring home is what it can sell, to whoever comes, or to the colony.
void Overworld::caravans()
{
	for ( int i = 0; i < m_realms.size(); ++i )
	{
		if ( !m_realms.at( i ).hub || m_realms.at( i ).fell >= 0 ) continue;
		const int home = m_realms.at( i ).capital;
		// What is not sold in time is given away or rots.
		auto& stock = m_realms[i].stock;
		for ( auto& ware : stock ) ware.amount *= .75;
		stock.removeIf( []( const Ware& ware ) { return ware.amount < .15; } );
		if ( !m_season || m_realms.at( i ).route.isEmpty() )
		{
			// The nearest towns, but not more than two of one kingdom.
			QList<QPair<int, int>> near;
			for ( int t = 0; t < m_towns.size(); ++t )
			{
				const int d = qMax( abs( m_towns.at( t ).x - m_towns.at( home ).x ), abs( m_towns.at( t ).y - m_towns.at( home ).y ) );
				if ( t != home && m_towns.at( t ).ruined < 0 && d <= HubReach && !isHub( t ) ) near.append( { d, t } );
			}
			std::sort( near.begin(), near.end() );
			QMap<int, int> each;
			QList<int> route;
			for ( const auto& one : near )
				if ( route.size() < HubTowns && ++each[m_towns.at( one.second ).realm] <= 2 ) route << one.second;
			m_realms[i].route = route;
		}
		const auto route = m_realms.at( i ).route;
		if ( route.isEmpty() ) continue;
		for ( int n = 0; n < 3; ++n )
		{
			const int t = route.at( m_dice.roll( int( route.size() ) ) );
			if ( m_towns.at( t ).ruined >= 0 ) continue;
			if ( m_dice.chance( .012 ) )
			{
				m_towns[home].wealth *= .97;
				tell( Turn, 1, QString( "A caravan from %1 to %2 never arrived." ).arg( m_towns.at( home ).name, m_towns.at( t ).name ), i, m_towns.at( t ).realm, home );
				continue;
			}
			const auto there = market( t );
			// It brings what they lack, if it has any. Bread ends a hunger sooner.
			for ( auto& ware : m_realms[i].stock )
				if ( there.needs.contains( ware.good ) && ware.from != t && ware.amount > .3 )
				{
					ware.amount *= .7;
					if ( ware.good == "food" )
						for ( auto& mark : m_towns[t].marks )
							if ( mark.until > m_year && QString( Trait::table().at( mark.trait ).group ) == "food" && *Trait::table().at( mark.trait ).needs ) --mark.until;
				}
			const int kinds = qMin( 2, int( there.sells.size() ) );
			for ( int k = 0; k < kinds; ++k )
			{
				const auto good = there.sells.at( ( k + m_dice.roll( int( there.sells.size() ) ) ) % int( there.sells.size() ) );
				Ware* same      = nullptr;
				for ( auto& ware : m_realms[i].stock )
					if ( ware.good == good && ware.from == t ) same = &ware;
				if ( same ) same->amount = qMin( 3., same->amount + there.volume * .7 );
				else m_realms[i].stock.append( { good, t, there.volume * .7 } );
			}
			m_towns[t].wealth *= 1.015;
			m_towns[home].wealth += m_towns.at( home ).people * .02;
		}
	}
}

QList<Overworld::Journey> Overworld::journeys( int x, int y ) const
{
	QList<Journey> out;
	const auto direct = travel( x, y );
	QList<QPair<int, QVector<int>>> hubs;
	for ( const auto& realm : m_realms )
		if ( realm.hub && realm.fell < 0 ) hubs.append( { realm.capital, travel( m_towns.at( realm.capital ).x, m_towns.at( realm.capital ).y ) } );
	for ( int t = 0; t < m_towns.size(); ++t )
	{
		const int place = at( m_towns.at( t ).x, m_towns.at( t ).y );
		Journey one { direct.at( place ), -1 };
		if ( !isHub( t ) )
		{
			int best = one.hours + one.hours * 6 / 10; // sixty percent more is still worth the company and the market
			for ( const auto& hub : hubs )
			{
				const int way = hub.second.at( place ) + 12 + direct.at( at( m_towns.at( hub.first ).x, m_towns.at( hub.first ).y ) );
				if ( way < best ) { best = way; one = { way, hub.first }; }
			}
		}
		out.append( one );
	}
	return out;
}

void Overworld::rename( int realm, int rank )
{
	auto& r        = m_realms[realm];
	const auto was = r.name;
	r.rank         = rank;
	r.name         = realmName( r.folk, r.people, rank );
	tell( Turn, rank > 1 ? 2 : 1, QString( "%1 had grown. It called itself %2 from then on." ).arg( was, r.name ), realm );
}

int Overworld::tier( int town ) const
{
	const double people = m_towns.at( town ).people;
	return people < 300 ? 0 : people < 1000 ? 1 : people < 3000 ? 2 : people < 6000 ? 3 : 4;
}

QString Overworld::tierName( int tier )
{
	static const QStringList names { "Hamlet", "Village", "Town", "City", "Great city" };
	return names.at( qBound( 0, tier, 4 ) );
}

Overworld::Market Overworld::market( int town ) const
{
	static const char* const living[] = { "trinkets cloth", "seeds food", "wood", "ore stone", "animals leather" }; // as KingdomEconomy
	Market out;
	const auto& place = m_towns.at( town );
	const auto& realm = m_realms.at( place.realm );
	const auto& table = Trait::table();
	const auto add    = []( QStringList& to, const QStringList& words ) { for ( const auto& word : words ) if ( !to.contains( word ) ) to << word; };
	// The town first: with little to offer, that is what is left.
	for ( const auto* marks : { &place.marks, &realm.marks } )
		for ( const auto& mark : *marks )
		{
			add( out.sells, Trait::words( table.at( mark.trait ).sells ) );
			add( out.needs, Trait::words( table.at( mark.trait ).needs ) );
		}
	add( out.sells, Trait::words( living[realm.craft] ) );
	const auto here = land( place.x, place.y );
	if ( realm.folk != People::undead() && ( here == Desert || here == Tundra || here == Mountain ) ) add( out.needs, { "food" } );
	for ( const auto& war : m_wars )
		if ( war.a == place.realm || war.b == place.realm ) { add( out.needs, { "weapons", "armor" } ); break; }
	if ( realm.hub )
	{
		// Whatever the caravans brought, the most of it first, and what the towns on the way ask for.
		out.sells.clear();
		out.needs.clear();
		QMap<QString, double> much, asked;
		for ( const auto& ware : realm.stock )
		{
			much[ware.good] += ware.amount;
			if ( !out.from[ware.good].contains( ware.from ) ) out.from[ware.good] << ware.from;
		}
		out.sells = much.keys();
		std::stable_sort( out.sells.begin(), out.sells.end(), [&]( const QString& a, const QString& b ) { return much[a] > much[b]; } );
		out.sells = out.sells.mid( 0, MostWares + 3 );
		for ( int t : realm.route )
			if ( m_towns.at( t ).ruined < 0 && !isHub( t ) )
				for ( const auto& word : market( t ).needs ) asked[word] += 1;
		auto wish = asked.keys();
		std::stable_sort( wish.begin(), wish.end(), [&]( const QString& a, const QString& b ) { return asked[a] > asked[b]; } );
		for ( const auto& word : wish )
			if ( out.needs.size() < 3 && !out.sells.contains( word ) ) out.needs << word;
	}
	for ( const auto& need : out.needs ) out.sells.removeAll( need );
	static const double sizes[] = { .5, .75, 1, 1.3, 1.6 };
	const double trade = all( place, &Trait::trade ), wealth = all( place, &Trait::wealth );
	out.volume         = qBound( .25, sizes[tier( town )] * trade, 3. );
	out.purse          = qBound( .3, sizes[tier( town )] * qMin( 1.5, .5 + trade / 2 ) * wealth, 3. );
	// A few things each, what the town itself is known for first, so that it matters where one goes.
	if ( !realm.hub ) out.sells = out.sells.mid( 0, trade < .7 ? 2 : MostWares );
	return out;
}

Overworld::Host Overworld::host( int realm ) const
{
	Host out;
	const auto& r     = m_realms.at( realm );
	const auto& table = Trait::table();
	const auto add    = []( QStringList& to, const QStringList& words ) { for ( const auto& word : words ) if ( !to.contains( word ) ) to << word; };
	for ( const auto* marks : { &r.marks, &m_towns.at( r.capital ).marks } )
		for ( const auto& mark : *marks )
		{
			const auto& trait = table.at( mark.trait );
			out.size *= trait.raid;
			out.gear += trait.gear;
			add( out.species, Trait::words( trait.sends ) );
			add( out.loot, Trait::words( trait.sells ) );
		}
	if ( out.species.isEmpty() ) out.species = r.folk == People::undead() ? QStringList { "Skeleton", "Zombie" } : QStringList { "Goblin" };
	static const double more[] = { 1, .8, 1, 1.2, 1.5 };
	static const int better[]  = { 0, -1, 0, 0, 1 };
	out.size = qBound( .5, out.size * .9 * more[m_settings.threat], 2.5 );
	out.gear = qBound( -3, out.gear + better[m_settings.threat], 4 );
	return out;
}

// ---------------------------------------------------------------- history

QList<Overworld::Event> Overworld::step()
{
	const int before = int( m_events.size() );
	grow();
	fight();
	roam();
	caravans();
	if ( ++m_season == 4 )
	{
		m_season = 0;
		fortunes();
		rule();
		deal();
		craft();
		split();
		turnAge();
		for ( int i = 0; i < m_realms.size(); ++i )
		{
			auto& realm = m_realms[i];
			if ( realm.fell >= 0 ) continue;
			const double now = wealthOf( i );
			realm.trend      = realm.before > 0 ? now / realm.before - 1 : 0;
			realm.before     = now;
		}
		++m_year;
	}
	const auto news = m_events.mid( before );
	trim();
	return news;
}

void Overworld::grow()
{
	static const double living[] = { 1.6, 1.0, 1.1, 1.5, 1.2 }; // trading, farming, logging, mining, animals
	for ( auto& town : m_towns )
	{
		if ( town.ruined >= 0 ) continue;
		double toll = 0;
		for ( const auto& mark : town.marks ) toll += Trait::table().at( mark.trait ).toll;
		for ( const auto& mark : m_realms.at( town.realm ).marks ) toll += Trait::table().at( mark.trait ).toll;
		town.people += town.people * ( .009 * ( 1 - town.people / room( town ) ) - toll );
		town.people = qMax( town.people, 60. );
		town.wealth += ( town.people * all( town, &Trait::wealth ) * living[m_realms[town.realm].craft] * ( m_realms[town.realm].rest ? .8 : 1.1 ) - town.wealth ) * .03;
		if ( town.people > 900 && m_realms.at( town.realm ).folk != People::undead() && m_dice.chance( .0006 ) )
		{
			town.people *= .65 + m_dice.unit() * .2;
			afflict( town.marks, "sickness" );
			tell( Plague, 1, QString( "A plague emptied the streets of %1." ).arg( town.name ), town.realm, -1, int( &town - m_towns.data() ) );
		}
	}
	static const int most[3] = { 260, 150, 95 }; // cells for each town
	int alive = 0;
	for ( const auto& town : m_towns ) alive += town.ruined < 0;
	const int full = m_width * m_height / most[m_settings.people];
	for ( int i = 0; i < m_realms.size(); ++i )
	{
		auto& realm = m_realms[i];
		if ( realm.rest ) --realm.rest;
		if ( realm.fell >= 0 || realm.hub || alive >= full * ( townsOf( i ) < 2 ? 2 : 1 ) || !m_dice.chance( .035 ) ) continue;
		QList<int> own;
		for ( int t = 0; t < m_towns.size(); ++t )
			if ( m_towns[t].realm == i && m_towns[t].ruined < 0 && m_towns[t].people > 550 ) own.append( t );
		if ( own.isEmpty() ) continue;
		const int from = own.at( m_dice.roll( int( own.size() ) ) );
		const QString homeland = People::table().at( realm.folk ).lands;
		double best = .3;
		int bx = -1, by = -1;
		for ( int n = 0; n < 24; ++n )
		{
			const int x = m_towns[from].x + m_dice.roll( 17 ) - 8, y = m_towns[from].y + m_dice.roll( 17 ) - 8;
			if ( !inside( x, y ) || land( x, y ) == Sea || ( land( x, y ) == Mountain && !homeland.contains( '^' ) ) || gap( x, y ) < 3 || beastAt( x, y ) >= 0 ) continue;
			const double score = fertility( x, y ) + m_dice.unit() * .3 + ( homeland.contains( QLatin1Char( char( land( x, y ) ) ) ) ? .45 : 0 );
			if ( score > best ) { best = score; bx = x; by = y; }
		}
		if ( bx < 0 ) continue;
		// Old walls are worth something.
		int ruin = -1;
		for ( int t = 0; t < m_towns.size(); ++t )
			if ( m_towns[t].ruined >= 0 && m_towns[t].ruined < m_year - 5 && qMax( abs( m_towns[t].x - bx ), abs( m_towns[t].y - by ) ) < 3 && gap( m_towns[t].x, m_towns[t].y ) >= 3 ) ruin = t;
		m_towns[from].people -= 150;
		if ( ruin >= 0 )
		{
			auto& town  = m_towns[ruin];
			town.realm  = i;
			town.ruined = -1;
			town.people = town.wealth = 150;
			town.marks.clear();
			roll( m_dice, town );
			if ( const int ashes = Trait::find( "burned" ); ashes >= 0 && m_dice.chance( .5 ) )
			{
				town.marks.removeIf( []( const Mark& mark ) { return QString( Trait::table().at( mark.trait ).group ) == "place"; } );
				town.marks.append( { ashes, -1 } );
			}
			tell( Founding, 1, QString( "Settlers from %1 rebuilt the ruins of %2." ).arg( m_towns[from].name, town.name ), i, -1, ruin );
		}
		else
		{
			const int t = build( i, bx, by, 150 );
			tell( Founding, 1, QString( "Settlers from %1 founded %2." ).arg( m_towns[from].name, m_towns[t].name ), i, -1, t );
		}
		++alive;
	}
}

void Overworld::rule()
{
	for ( auto& figure : m_figures )
		if ( figure.died < 0 && figure.role && m_year - figure.born > figure.life ) { figure.died = m_year; figure.by = "died of old age"; }
	for ( int i = 0; i < m_realms.size(); ++i )
	{
		if ( m_realms[i].fell >= 0 ) continue;
		const int old  = m_realms[i].ruler;
		const bool age = m_year - m_figures[old].born > m_figures[old].life;
		if ( !age && m_dice.chance( .0035 + m_realms[i].temper * .00004 ) )
		{
			// Someone wants the crown.
			const int next = crown( i );
			bury( old, "was murdered by " + m_figures[next].name );
			m_figures[next].role  = 2;
			m_figures[next].deeds = 1;
			m_realms[i].temper    = qMin( 100, m_realms[i].temper + 30 );
			afflict( m_realms[i].marks, "tyranny" );
			tell( Ruler, 2, QString( "%1 murdered %2 and took the throne of %3." ).arg( m_figures[next].name, m_figures[old].name, m_realms[i].name ), i );
		}
		else if ( age )
		{
			bury( old, "died of old age" );
			const bool tyrant = m_figures[old].role == 2;
			const int next    = crown( i, m_dice.chance( .8 ) && Speech::table().at( People::table().at( m_realms[i].folk ).speech ).houses ? m_figures[old].name.section( ' ', 1 ) : QString() );
			m_realms[i].temper = qBound( 5, m_realms[i].temper + m_dice.roll( 21 ) - 10 - ( tyrant ? 25 : 0 ), 100 );
			tell( Ruler, 1, QString( "%1 followed %2 as ruler of %3." ).arg( m_figures[next].name, m_figures[old].name, m_realms[i].name ), i );
			// Another ruler, other ways.
			if ( !m_realms[i].hub && m_dice.chance( .12 ) )
			{
				auto& realm = m_realms[i];
				static const char* const groups[] = { "arms", "hearth", "ways" };
				const QString group = groups[m_dice.roll( 3 )];
				QList<Mark> kept;
				for ( const auto& mark : realm.marks )
					if ( group != Trait::table().at( mark.trait ).group ) kept.append( mark );
				const int next2 = draw( m_dice, Trait::Realm, realm.folk, realm.foe, m_towns.at( realm.capital ), kept, group.toLatin1().constData(), false );
				bool same       = false;
				for ( const auto& mark : realm.marks ) same |= mark.trait == next2;
				if ( next2 >= 0 && !same )
				{
					realm.marks = kept;
					realm.marks.append( { next2, -1 } );
					realm.temper = qBound( 5, realm.temper + Trait::table().at( next2 ).temper, 100 );
					tell( Turn, 2, QString( "Under %1, %2 became known for something new: %3." ).arg( m_figures[next].name, realm.name, QString( Trait::table().at( next2 ).title ).toLower() ), i );
				}
			}
			if ( tyrant && !m_realms[i].hub && m_settings.threat && m_settings.folk( People::undead() ) && m_realms[i].folk != People::undead() && m_dice.chance( .05 ) )
			{
				auto& realm        = m_realms[i];
				const auto was     = realm.name;
				realm.folk         = People::undead();
				realm.foe          = true;
				realm.name         = realmName( realm.folk, realm.people, realm.rank );
				realm.temper       = qMax( realm.temper, 70 );
				realm.marks.clear();
				roll( m_dice, realm );
				for ( int b = 0; b < m_realms.size(); ++b )
					if ( b != i && m_realms[b].fell < 0 ) m_relations[pair( i, b )] = -60;
				if ( realm.toPlayer ) realm.toPlayer = -80;
				m_figures[next].died = m_year;
				m_figures[next].by   = "was the first to die that night";
				const int lord       = crown( i );
				m_figures[lord].name = m_figures[old].name.section( ' ', 0, 0 ) + " the Deathless";
				m_figures[lord].role = 2;
				m_figures[lord].deeds = 3;
				tell( Turn, 3, QString( "The tyrant %1 rose from the tomb, and the dead of %2 rose too. It is %3 now." ).arg( m_figures[old].name, was, realm.name ), i );
				continue;
			}
			if ( tyrant && great() >= 0 && m_dice.chance( .2 ) )
			{
				Beast lich;
				lich.name     = m_figures[old].name + " the Undying";
				lich.kind     = "lich";
				lich.strength = 7 + m_dice.roll( 3 );
				lich.since    = m_year;
				lich.x        = m_towns[m_realms[i].capital].x;
				lich.y        = m_towns[m_realms[i].capital].y;
				for ( int n = 0; n < 40; ++n )
				{
					const int x = lich.x + m_dice.roll( 21 ) - 10, y = lich.y + m_dice.roll( 21 ) - 10;
					if ( !inside( x, y ) || land( x, y ) == Sea || gap( x, y ) < 3 || beastAt( x, y ) >= 0 ) continue;
					lich.x = x;
					lich.y = y;
					m_beasts.append( lich );
					tell( Monster, 3, QString( "The tyrant %1 would not stay dead. A lich now sits in %2." ).arg( m_figures[old].name, whereabouts( x, y ) ), i, -1, -1, int( m_beasts.size() ) - 1 );
					break;
				}
			}
		}
	}
}

int Overworld::realmGap( int a, int b, int* from, int* to ) const
{
	int best = 1000;
	for ( int i = 0; i < m_towns.size(); ++i )
	{
		if ( m_towns[i].realm != a || m_towns[i].ruined >= 0 ) continue;
		for ( int j = 0; j < m_towns.size(); ++j )
		{
			if ( m_towns[j].realm != b || m_towns[j].ruined >= 0 ) continue;
			const int d = qMax( abs( m_towns[i].x - m_towns[j].x ), abs( m_towns[i].y - m_towns[j].y ) );
			if ( d < best )
			{
				best = d;
				if ( from ) *from = i;
				if ( to ) *to = j;
			}
		}
	}
	return best;
}

double Overworld::army( int realm ) const
{
	const auto& r = m_realms[realm];
	double out    = 0;
	for ( const auto& town : m_towns )
		if ( town.realm == realm && town.ruined < 0 ) out += ( town.people * .06 + town.wealth * .03 ) * all( town, &Trait::army );
	// In a calm world the wild peoples are no match for the others, in a brutal one it is the other way round.
	static const double might[] = { 1, .5, .7, .95, 1.5 };
	return out * ( .6 + r.temper * .008 ) * ( r.foe ? might[m_settings.threat] : 1 );
}

void Overworld::deal()
{
	for ( int a = 0; a < m_realms.size(); ++a )
		for ( int b = a + 1; b < m_realms.size(); ++b )
		{
			if ( m_realms[a].fell >= 0 || m_realms[b].fell >= 0 || atWar( a, b ) ) continue;
			const int gap = realmGap( a, b );
			if ( gap > 24 ) continue; // too far to care
			auto& now        = m_relations[pair( a, b )];
			if ( m_realms[a].hub || m_realms[b].hub )
			{
				// Everybody needs the market more than the loot.
				now = 30;
				continue;
			}
			const int heat   = ( m_realms[a].temper + m_realms[b].temper ) / 2;
			const int nature = ( m_realms[a].foe != m_realms[b].foe ? -35 : m_realms[a].folk == m_realms[b].folk ? 30 : m_realms[a].foe ? -5 : 20 ) - ( heat - 45 ) - ( gap < 7 ? 12 : 0 );
			const int was    = now;
			now              = qBound( -100, now + ( nature - now ) / 12 + m_dice.roll( 25 ) - 12, 100 );
			if ( was < 70 && now >= 70 && [&] {
					 // Not every year again, only if there was a war since.
					 for ( int i = int( m_events.size() ) - 1; i >= 0; --i )
						 if ( ( m_events[i].kind == Pact || m_events[i].kind == War ) && qMin( m_events[i].a, m_events[i].b ) == a && qMax( m_events[i].a, m_events[i].b ) == b ) return m_events[i].kind == War;
					 return true;
				 }() )
				tell( Pact, 2, QString( "%1 and %2 swore a pact of friendship." ).arg( m_realms[a].name, m_realms[b].name ), a, b );
			if ( now < -45 && !m_realms[a].rest && !m_realms[b].rest && m_dice.chance( .05 + heat * .0012 ) )
			{
				static const QStringList cause { "over a stolen crown", "over the border", "over a broken oath", "after a murdered envoy", "over old gold", "over grazing land", "after an insult at a wedding", "over a holy spring" };
				static const QStringList word { "Broken Oaths", "the Long Winter", "Ash and Iron", "the Two Crowns", "the Black Banner", "the Burning Fields", "the Last Harvest", "the Silent Bells", "the Red Snow", "the Iron Road" };
				Strife war;
				war.a     = a;
				war.b     = b;
				war.began = m_year;
				war.name  = m_dice.roll( 3 ) ? QString( "%1-%2 War" ).arg( m_realms[a].people, m_realms[b].people ) : "War of " + pick( word );
				m_wars.append( war );
				tell( War, 2, QString( "%1 and %2 went to war %3: the %4." ).arg( m_realms[a].name, m_realms[b].name, pick( cause ), war.name ), a, b );
			}
		}
}

void Overworld::support( int friendly, int enemy, int battles )
{
	for ( auto& war : m_wars )
		if ( war.a == friendly && war.b == enemy ) war.wonA += battles;
		else if ( war.b == friendly && war.a == enemy ) war.wonB += battles;
	// The next months go better for them too.
	if ( const int seat = m_realms.at( enemy ).capital; seat >= 0 ) m_towns[seat].wealth *= 1 - .04 * qMin( battles, 5 );
	if ( const int seat = m_realms.at( friendly ).capital; seat >= 0 ) m_towns[seat].wealth *= 1 + .04 * qMin( battles, 5 );
}

bool Overworld::atWar( int a, int b ) const
{
	for ( const auto& war : m_wars )
		if ( ( war.a == a && war.b == b ) || ( war.a == b && war.b == a ) ) return true;
	return false;
}

void Overworld::lose( int town, int year )
{
	auto& t  = m_towns[town];
	t.ruined = year;
	t.people = t.wealth = 0;
	t.marks.clear();
	for ( auto& relic : m_artifacts )
		if ( relic.town == town ) { relic.town = -1; relic.x = t.x; relic.y = t.y; }
}

void Overworld::checkFall( int realm, int by )
{
	auto& r = m_realms[realm];
	if ( r.fell >= 0 ) return;
	if ( !townsOf( realm ) )
	{
		r.fell = m_year;
		if ( m_figures[r.ruler].died < 0 ) bury( r.ruler, "died with the realm" );
		m_wars.removeIf( [&]( const Strife& war ) { return war.a == realm || war.b == realm; } );
		tell( Fall, 3, QString( "%1 fell after %2 years.%3" ).arg( r.name ).arg( qMax( 1, m_year - r.founded ) ).arg( by >= 0 ? QString( " %1 took the last of it." ).arg( m_realms[by].people ) : QString() ), realm, by );
		return;
	}
	if ( m_towns[r.capital].realm == realm && m_towns[r.capital].ruined < 0 ) return;
	double most = -1;
	for ( int i = 0; i < m_towns.size(); ++i )
		if ( m_towns[i].realm == realm && m_towns[i].ruined < 0 && m_towns[i].people > most ) { most = m_towns[i].people; r.capital = i; }
}

void Overworld::fight()
{
	for ( int w = int( m_wars.size() ) - 1; w >= 0; --w )
	{
		if ( w >= m_wars.size() ) continue; // a fallen realm takes its wars along
		auto war = m_wars[w];
		++war.steps;
		if ( m_dice.chance( .45 ) )
		{
			const double a = army( war.a ), b = army( war.b );
			const bool first = m_dice.unit() < a / qMax( 1., a + b );
			const int attacker = first ? war.a : war.b, defender = first ? war.b : war.a;
			int from = -1, to = -1;
			realmGap( attacker, defender, &from, &to );
			if ( to >= 0 )
			{
				const int champion = hero( attacker, false ), guard = hero( defender, false );
				const double strike = army( attacker ) * ( .5 + m_dice.unit() ) * ( champion >= 0 ? 1.2 : 1 );
				// Friends of the defender send what they can.
				double friends = 0;
				for ( int i = 0; i < m_realms.size(); ++i )
					if ( i != attacker && i != defender && m_realms[i].fell < 0 && relation( i, defender ) >= 60 && !atWar( i, defender ) && realmGap( i, defender ) < 16 ) friends += army( i ) * .4;
				const double hold   = ( army( defender ) + friends ) * ( .6 + m_dice.unit() ) * ( guard >= 0 ? 1.2 : 1 );
				const auto where    = m_towns[to].name;
				const auto &us = m_realms[attacker].name, &them = m_realms[defender].name;
				if ( strike > hold )
				{
					first ? ++war.wonA : ++war.wonB;
					const double loot = m_towns[to].wealth * .5;
					m_towns[to].wealth -= loot;
					m_towns[from].wealth += loot * .6;
					// The dead recruit from both sides.
					if ( m_realms[attacker].folk == People::undead() ) m_towns[from].people += m_towns[to].people * .06;
					m_towns[to].people *= .7;
					afflict( m_towns[to].marks, "wartorn" );
					for ( auto& relic : m_artifacts )
						if ( relic.town == to )
						{
							relic.town = m_realms[attacker].capital;
							tell( Relic, 2, QString( "%1 was carried off from %2 to %3." ).arg( relic.name, where, m_towns[relic.town].name ), attacker, defender, relic.town );
						}
					if ( m_towns[to].people < 130 || m_dice.chance( m_realms[attacker].foe ? .22 : .06 ) )
					{
						lose( to, m_year );
						for ( int t = 0; t < m_towns.size(); ++t )
							if ( m_towns[t].realm == defender && m_towns[t].ruined < 0 && m_dice.chance( .35 ) && afflict( m_towns[t].marks, "refugees" ) ) break;
						tell( Battle, 2, QString( "%1 burned %2 to the ground." ).arg( us, where ), attacker, defender, to );
					}
					else if ( m_dice.chance( .4 ) )
					{
						m_towns[to].realm = attacker;
						tell( Battle, 2, QString( "%1 took %2 from %3." ).arg( us, where, them ), attacker, defender, to );
					}
					else tell( Battle, 1, QString( "%1 sacked %2." ).arg( us, where ), attacker, defender, to );
				}
				else
				{
					first ? ++war.wonB : ++war.wonA;
					m_towns[from].people *= .93;
					tell( Battle, 1, QString( "%1 held %2 against %3." ).arg( them, where, us ), defender, attacker, to );
				}
				const int winner = strike > hold ? attacker : defender;
				if ( m_dice.chance( .16 ) )
				{
					const bool known = hero( winner, false ) >= 0;
					const int who    = hero( winner, true );
					++m_figures[who].deeds;
					if ( !known ) tell( Hero, 2, QString( "%1 of %2 became a hero in the battle of %3." ).arg( m_figures[who].name, m_realms[winner].people, where ), winner, -1, to );
				}
				const int loser = hero( winner == attacker ? defender : attacker, false );
				if ( loser >= 0 && m_dice.chance( .2 ) )
				{
					bury( loser, "fell in the battle of " + where );
					tell( Hero, 2, QString( "The hero %1 fell in the battle of %2." ).arg( m_figures[loser].name, where ), m_figures[loser].realm, -1, to );
				}
				if ( w < m_wars.size() ) m_wars[w] = war;
				checkFall( defender, attacker );
				if ( m_realms[defender].fell >= 0 ) continue;
			}
		}
		m_wars[w] = war;
		if ( war.steps > 4 && m_dice.chance( .08 + war.steps * .012 ) )
		{
			const int winner = war.wonA == war.wonB ? -1 : war.wonA > war.wonB ? war.a : war.b;
			tell( Peace, 2, winner < 0 ? QString( "The %1 ended with nobody the winner." ).arg( war.name ) : QString( "The %1 ended. %2 had the better of it." ).arg( war.name, m_realms[winner].name ), war.a, war.b );
			m_relations[pair( war.a, war.b )] = -15;
			m_realms[war.a].rest = m_realms[war.b].rest = 24 + m_dice.roll( 40 );
			m_wars.removeAt( w );
		}
	}
}

void Overworld::roam()
{
	for ( int i = 0; i < m_beasts.size(); ++i )
	{
		if ( m_beasts[i].state == 1 && m_year > 1 && m_dice.chance( .00012 ) )
		{
			auto& beast = m_beasts[i];
			tell( Monster, 3, QString( "The seal broke. %1, %2 sealed %3 years ago by %4, walks again." ).arg( beast.name, LegendKind::one( beast.kind ) ).arg( m_year - beast.since ).arg( beast.by ), -1, -1, -1, i );
			beast.state = 0;
			beast.since = m_year;
		}
		if ( m_beasts[i].state || !m_dice.chance( .012 ) ) continue;
		auto& beast = m_beasts[i];
		int prey = -1, near = 12 * 12;
		for ( int t = 0; t < m_towns.size(); ++t )
		{
			const int d = ( m_towns[t].x - beast.x ) * ( m_towns[t].x - beast.x ) + ( m_towns[t].y - beast.y ) * ( m_towns[t].y - beast.y );
			if ( m_towns[t].ruined < 0 && d < near ) { near = d; prey = t; }
		}
		if ( prey < 0 ) continue;
		const int realm = m_towns[prey].realm;
		const auto town = m_towns[prey].name;
		int champion    = hero( realm, false );
		const double odds = ( champion >= 0 ? .45 : .12 ) + qMin( .3, m_towns[prey].people / 12000. ) - beast.strength * .035;
		if ( m_dice.chance( odds ) )
		{
			if ( champion < 0 ) champion = hero( realm, true );
			auto& who = m_figures[champion];
			who.deeds += 2;
			// What cannot be killed is locked away.
			const bool seal = beast.strength >= 7 && m_dice.chance( .5 );
			beast.state     = seal ? 1 : 2;
			beast.since     = m_year;
			beast.by        = who.name;
			tell( Monster, 3, seal ? QString( "%1 of %2 could not kill %3, %4, and sealed it beneath %5." ).arg( who.name, m_realms[realm].people, beast.name, LegendKind::one( beast.kind ), whereabouts( beast.x, beast.y ) )
			                       : QString( "%1 of %2 slew %3, %4, at %5." ).arg( who.name, m_realms[realm].people, beast.name, LegendKind::one( beast.kind ), town ), realm, -1, prey, i );
			for ( auto& relic : m_artifacts )
				if ( relic.beast == i && !seal )
				{
					relic.beast = -1;
					relic.town  = m_realms[realm].capital;
					tell( Relic, 2, QString( "%1 was found in the hoard of %2 and brought to %3." ).arg( relic.name, beast.name, m_towns[relic.town].name ), realm, -1, relic.town, i );
				}
			continue;
		}
		const int dead = int( m_towns[prey].people * ( .04 + beast.strength * .025 ) * ( .6 + m_dice.unit() * .8 ) );
		m_towns[prey].people -= dead;
		m_towns[prey].wealth *= .75;
		beast.kills += dead;
		if ( champion >= 0 && m_dice.chance( .4 ) )
		{
			bury( champion, "was killed by " + beast.name );
			tell( Hero, 2, QString( "%1 met %2 before the gates of %3 and died." ).arg( m_figures[champion].name, beast.name, town ), realm, -1, prey, i );
		}
		for ( auto& relic : m_artifacts )
			if ( relic.town == prey && m_dice.chance( .5 ) )
			{
				relic.town  = -1;
				relic.beast = i;
				tell( Relic, 2, QString( "%1 took %2 from %3 into its hoard." ).arg( beast.name, relic.name, town ), realm, -1, prey, i );
			}
		if ( m_towns[prey].people < 100 )
		{
			lose( prey, m_year );
			tell( Monster, 3, QString( "%1, %2, destroyed %3." ).arg( beast.name, LegendKind::one( beast.kind ), town ), realm, -1, prey, i );
			checkFall( realm, -1 );
		}
		else tell( Monster, dead > 300 ? 2 : 1, QString( "%1, %2, came down on %3. %4 died." ).arg( beast.name, LegendKind::one( beast.kind ), town ).arg( dead ), realm, -1, prey, i );
	}
}

void Overworld::craft()
{
	if ( m_artifacts.size() < 60 && m_dice.chance( .07 ) )
	{
		QList<int> rich;
		for ( int i = 0; i < m_towns.size(); ++i )
			if ( m_towns[i].ruined < 0 && m_towns[i].wealth > 1500 ) rich.append( i );
		if ( !rich.isEmpty() )
		{
			static const QStringList items { "Sword", "Claymore", "BattleAxe", "Warhammer", "Crossbow", "PlateChest", "PlateHelm", "GemmedRing", "GemmedNecklace" };
			static const QStringList metals { "Steel", "Silver", "Gold", "RoseGold", "Platinum" };
			const int t = rich.at( m_dice.roll( int( rich.size() ) ) );
			Artifact relic;
			relic.name     = relicName();
			relic.item     = pick( items );
			relic.material = relic.item.startsWith( "Gemmed" ) ? pick( metals.mid( 1 ) ) : pick( metals );
			relic.maker    = personName( m_realms[m_towns[t].realm].folk );
			relic.made     = m_year;
			relic.town     = t;
			m_artifacts.append( relic );
			tell( Relic, 2, QString( "%1 of %2 made %3, %4." ).arg( relic.maker, m_towns[t].name, relic.name, relicKind( relic ) ), m_towns[t].realm, -1, t );
		}
	}
	// Something new crawls out now and then.
	int awake = 0;
	for ( const auto& beast : m_beasts ) awake += !beast.state;
	if ( great() >= 0 && awake < 2 + great() * 3 && m_dice.chance( .02 + .015 * great() ) )
	{
		const auto count = m_beasts.size();
		addBeast( false );
		if ( m_beasts.size() > count )
		{
			const auto& beast = m_beasts.last();
			tell( Monster, 2, QString( "%1, %2, was first seen in %3." ).arg( beast.name, LegendKind::one( beast.kind ), whereabouts( beast.x, beast.y ) ), -1, -1, -1, int( count ) );
		}
	}
}

void Overworld::split()
{
	int alive = 0, side[2] = { 0, 0 };
	for ( const auto& realm : m_realms )
		if ( realm.fell < 0 && !realm.hub ) { ++alive; ++side[realm.foe]; }
	// Large realms come apart, so history does not end with one winner.
	for ( int i = 0; i < m_realms.size() && alive < m_settings.kingdoms + 3; ++i )
	{
		if ( m_realms[i].fell >= 0 || townsOf( i ) < 5 || !m_dice.chance( .006 * townsOf( i ) ) ) continue;
		const auto& seat = m_towns[m_realms[i].capital];
		int far = -1, most = 0;
		for ( int t = 0; t < m_towns.size(); ++t )
		{
			const int d = qMax( abs( m_towns[t].x - seat.x ), abs( m_towns[t].y - seat.y ) );
			if ( m_towns[t].realm == i && m_towns[t].ruined < 0 && d > most ) { most = d; far = t; }
		}
		if ( far < 0 ) continue;
		Realm young;
		young.folk    = m_realms[i].folk;
		young.foe     = m_realms[i].foe;
		young.name    = realmName( young.folk, young.people );
		young.founded = m_year;
		young.temper  = qBound( 5, m_realms[i].temper + m_dice.roll( 41 ) - 20, 100 );
		young.craft   = m_dice.roll( 5 );
		young.capital = far;
		young.rest    = 12;
		roll( m_dice, young );
		m_realms.append( young );
		const int id = int( m_realms.size() ) - 1;
		for ( auto& town : m_towns )
			if ( town.realm == i && town.ruined < 0 && qMax( abs( town.x - m_towns[far].x ), abs( town.y - m_towns[far].y ) ) * 2 < most ) town.realm = id;
		m_towns[far].realm = id;
		if ( const int towns = townsOf( id ); towns >= 2 )
		{
			m_realms[id].rank = towns >= 7 ? 3 : towns >= 4 ? 2 : 1;
			m_realms[id].name = realmName( m_realms[id].folk, m_realms[id].people, m_realms[id].rank );
		}
		crown( id );
		m_relations[pair( i, id )] = -40;
		tell( Founding, 3, QString( "%1 led %2 out of %3. %4 was born." ).arg( m_figures[m_realms[id].ruler].name, m_towns[far].name, m_realms[i].name, m_realms[id].name ), id, i, far );
		checkFall( i, id );
		++alive;
	}
	// Empty land draws somebody new, more often the side of which few are left.
	const double share = foes( m_settings.threat ), wanted[2] = { alive * ( 1 - share ), alive * share };
	const bool rare    = side[1] < wanted[1] * .75 ? true : side[0] < wanted[0] * .75 ? false : m_dice.chance( share );
	const bool scarce  = side[rare] < wanted[rare] * .6;
	if ( ( !side[rare] && ( !rare || share > 0 ) ) || ( alive < m_settings.kingdoms + ( scarce ? 3 : 0 ) && m_dice.chance( scarce ? .15 : .05 ) ) ) newTribe( rare );
	int hubs = 0;
	for ( const auto& realm : m_realms ) hubs += realm.hub && realm.fell < 0;
	if ( hubs < m_width / 32 && m_year >= 15 && m_dice.chance( hubs ? .03 : .3 ) ) newHub();
	for ( int i = 0; i < m_realms.size(); ++i )
	{
		const int towns = m_realms[i].fell < 0 && !m_realms[i].hub ? townsOf( i ) : 0, rank = towns >= 7 ? 3 : towns >= 4 ? 2 : towns >= 2 ? 1 : 0;
		if ( rank > m_realms[i].rank ) rename( i, rank );
	}
}

void Overworld::turnAge()
{
	int great = 0, awake = 0;
	for ( const auto& beast : m_beasts )
		if ( beast.strength >= 5 ) { ++great; awake += !beast.state; }
	const double share = great ? double( awake ) / great : 0;
	const int now      = m_year < 20 ? 0 : share > .6 ? 0 : share > .35 ? 1 : share > .12 ? 2 : 3;
	if ( now <= m_age ) return; // no way back
	m_age = now;
	tell( Age, 3, QString( "The %1 began." ).arg( age() ) );
}

void Overworld::note( Kind kind, int weight, const QString& text, int beast )
{
	tell( kind, weight, text, -1, -1, -1, beast );
}

QString Overworld::relicKind( const Artifact& relic )
{
	static const QHash<QString, QString> words { { "BattleAxe", "battle axe" }, { "PlateChest", "breastplate" }, { "PlateHelm", "helmet" }, { "GemmedRing", "ring" }, { "GemmedNecklace", "necklace" }, { "RoseGold", "rose gold" } };
	return "a " + words.value( relic.item, relic.item.toLower() ) + " of " + words.value( relic.material, relic.material.toLower() );
}

int Overworld::forge()
{
	static const QStringList items { "Sword", "Claymore", "BattleAxe", "Warhammer", "PlateChest", "PlateHelm" }, metals { "Steel", "Silver", "Gold", "Platinum" };
	Artifact relic;
	relic.name     = relicName();
	relic.item     = pick( items );
	relic.material = pick( metals );
	relic.maker    = "a smith nobody remembers";
	relic.made     = -m_dice.roll( 900 );
	m_artifacts.append( relic );
	return int( m_artifacts.size() ) - 1;
}

QString Overworld::someone( Folk folk )
{
	const auto& speech = Speech::table().at( People::table().at( folk ).speech );
	return speech.first.at( rand() % speech.first.size() ) + " " + speech.last.at( rand() % speech.last.size() );
}

QString Overworld::age() const
{
	static const QStringList names { "Age of Monsters", "Age of Legends", "Age of Heroes", "Age of Kingdoms" };
	return names.at( m_age );
}

// ---------------------------------------------------------------- looking at it

int Overworld::townAt( int x, int y ) const
{
	int ruin = -1;
	for ( int i = 0; i < m_towns.size(); ++i )
		if ( m_towns[i].x == x && m_towns[i].y == y )
		{
			if ( m_towns[i].ruined < 0 ) return i;
			ruin = i;
		}
	return ruin;
}

int Overworld::beastAt( int x, int y ) const
{
	for ( int i = 0; i < m_beasts.size(); ++i )
		if ( m_beasts[i].x == x && m_beasts[i].y == y && m_beasts[i].state < 2 ) return i;
	return -1;
}

int Overworld::townsOf( int realm ) const
{
	int out = 0;
	for ( const auto& town : m_towns ) out += town.realm == realm && town.ruined < 0;
	return out;
}

double Overworld::peopleOf( int realm ) const
{
	double out = 0;
	for ( const auto& town : m_towns )
		if ( town.realm == realm && town.ruined < 0 ) out += town.people;
	return out;
}

double Overworld::wealthOf( int realm ) const
{
	double out = 0;
	for ( const auto& town : m_towns )
		if ( town.realm == realm && town.ruined < 0 ) out += town.wealth;
	return out;
}

QString Overworld::refusal( int x, int y ) const
{
	if ( !inside( x, y ) || land( x, y ) == Sea ) return "Nobody can settle on the open sea.";
	if ( land( x, y ) == Mountain ) return "Too steep. Settle at the foot of the mountains instead.";
	if ( beastAt( x, y ) >= 0 ) return m_beasts[beastAt( x, y )].name + " lies here.";
	for ( const auto& town : m_towns )
		if ( town.ruined < 0 && qMax( abs( town.x - x ), abs( town.y - y ) ) < 2 ) return "Too close to " + town.name + ".";
	return QString();
}

QPair<int, int> Overworld::suggest( int number ) const
{
	QList<QPair<double, QPair<int, int>>> places;
	for ( int y = 1; y < m_height - 1; ++y )
		for ( int x = 1; x < m_width - 1; ++x )
		{
			if ( !refusal( x, y ).isEmpty() ) continue;
			int friendly = 40, hostile = 40, monster = 40;
			for ( const auto& town : m_towns )
				if ( town.ruined < 0 )
				{
					auto& near = m_realms[town.realm].foe ? hostile : friendly;
					near       = qMin( near, qMax( abs( town.x - x ), abs( town.y - y ) ) );
				}
			for ( const auto& beast : m_beasts )
				if ( !beast.state ) monster = qMin( monster, qMax( abs( beast.x - x ), abs( beast.y - y ) ) );
			const double score = fertility( x, y ) * 2 - std::abs( friendly - 4 ) * .25 - ( hostile < 6 ? ( 6 - hostile ) * .4 : 0 ) - ( monster < 5 ? ( 5 - monster ) * .4 : 0 ) + corner( m_settings.seed + 77u, x, y ) * .2 - ( owner( x, y ) >= 0 ? .6 : 0 );
			places.append( { score, { x, y } } );
		}
	std::sort( places.begin(), places.end(), []( const auto& a, const auto& b ) { return a.first > b.first; } );
	if ( places.isEmpty() ) return { -1, -1 };
	// Not the same corner twice in a row.
	QList<QPair<int, int>> chosenOnes;
	for ( const auto& place : places )
	{
		bool apart = true;
		for ( const auto& other : chosenOnes ) apart &= qMax( abs( other.first - place.second.first ), abs( other.second - place.second.second ) ) > 5;
		if ( apart ) chosenOnes.append( place.second );
		if ( chosenOnes.size() == 8 ) break;
	}
	return chosenOnes.at( number % chosenOnes.size() );
}

void Overworld::settle( int x, int y, const QString& name )
{
	m_homeX    = x;
	m_homeY    = y;
	m_homeName = name;
	for ( auto& realm : m_realms )
		realm.toPlayer = realm.hub ? 40 : realm.foe ? -40 - realm.temper / 2 : 45 - realm.temper / 2 + m_dice.roll( 21 ) - 10;
	// Nobody likes a stranger who settles on his land.
	if ( const int host = owner( x, y ); host >= 0 ) m_realms[host].toPlayer -= 25;
	tell( Founding, 3, QString( "%1 was founded in %2." ).arg( name, whereabouts( x, y ) ) );
}

QList<Overworld::Neighbor> Overworld::neighbors( int x, int y ) const
{
	QList<Neighbor> out;
	if ( x < 0 ) { x = m_homeX; y = m_homeY; }
	if ( isEmpty() || !inside( x, y ) ) return out;
	const auto hours = travel( x, y );
	double rich = 1, strong = 1;
	int alive = 0;
	for ( int i = 0; i < m_realms.size(); ++i )
		if ( m_realms[i].fell < 0 ) { ++alive; rich += wealthOf( i ); strong += army( i ); }
	const auto grade = [&]( double value, double all ) { const double r = value * qMax( 1, alive ) / all; return r < .4 ? 0 : r < .75 ? 1 : r < 1.35 ? 2 : r < 2 ? 3 : 4; };
	for ( int i = 0; i < m_realms.size(); ++i )
	{
		if ( m_realms[i].fell >= 0 ) continue;
		Neighbor one;
		one.realm = i;
		one.hours = 1 << 28;
		for ( int t = 0; t < m_towns.size(); ++t )
			if ( m_towns[t].realm == i && m_towns[t].ruined < 0 && hours[at( m_towns[t].x, m_towns[t].y )] < one.hours ) { one.hours = hours[at( m_towns[t].x, m_towns[t].y )]; one.town = t; }
		one.wealth   = grade( wealthOf( i ), rich );
		one.military = grade( army( i ), strong );
		out.append( one );
	}
	std::sort( out.begin(), out.end(), []( const Neighbor& a, const Neighbor& b ) { return a.hours < b.hours; } );
	return out;
}

// ---------------------------------------------------------------- codes

namespace
{
// Letters that cannot be mistaken for one another, also when read out loud. Five bits each.
const char Letters[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

struct Bits
{
	QVector<bool> all;
	int at = 0;
	void put( quint32 value, int count ) { for ( int i = count - 1; i >= 0; --i ) all << bool( value >> i & 1 ); }
	quint32 take( int count )
	{
		quint32 out = 0;
		for ( int i = 0; i < count; ++i, ++at ) out = out << 1 | quint32( at < all.size() && all.at( at ) );
		return out;
	}
	quint32 check( int upTo ) const
	{
		quint32 sum = 2166136261u; // FNV
		for ( int i = 0; i < upTo; ++i ) sum = ( sum ^ quint32( all.at( i ) + 1 + i % 7 ) ) * 16777619u;
		return ( sum ^ sum >> 15 ) & 1023;
	}
};
} // namespace

QString Overworld::encode( const Settings& s, int x, int y )
{
	Bits bits;
	bits.put( Recipe, 6 );
	bits.put( s.seed, 32 );
	bits.put( quint32( qBound( 0, s.size, 4 ) ), 3 );
	bits.put( quint32( qBound( 0, s.kingdoms, 31 ) ), 5 );
	bits.put( quint32( qBound( 0, s.years, 4095 ) ), 12 );
	bits.put( quint32( qBound( 0, s.monsters, 3 ) ), 2 );
	bits.put( quint32( qBound( 0, s.people, 3 ) ), 2 );
	bits.put( quint32( qBound( 0, s.threat, 4 ) ), 3 );
	bits.put( quint32( qBound( 0, s.wildlife, 3 ) ), 2 );
	const bool place = x >= 0 && y >= 0 && x < 256 && y < 128;
	bits.put( place, 1 );
	if ( place )
	{
		bits.put( quint32( x ), 8 );
		bits.put( quint32( y ), 7 );
	}
	// Only up to the last people that is not as usual.
	int last = -1;
	for ( int i = 0; i < People::table().size(); ++i )
		if ( s.folk( i ) != 2 ) last = i;
	bits.put( quint32( last + 1 ), 6 );
	for ( int i = 0; i <= last; ++i ) bits.put( quint32( qBound( 0, s.folk( i ), 3 ) ), 2 );
	while ( ( bits.all.size() + 10 ) % 5 ) bits.put( 0, 1 );
	bits.put( bits.check( int( bits.all.size() ) ), 10 );
	QString out = "KNO";
	for ( int i = 0; i * 5 < bits.all.size(); ++i )
	{
		if ( i % 5 == 0 ) out += '-';
		out += Letters[bits.take( 5 )];
	}
	return out;
}

bool Overworld::decode( const QString& text, Code& out )
{
	auto word = text.trimmed().toUpper();
	if ( !word.startsWith( "KNO" ) || word.size() > 200 ) return false;
	Bits bits;
	for ( QChar c : word.mid( 3 ) )
	{
		if ( c == '-' || c.isSpace() ) continue;
		c = c == 'O' ? QChar( '0' ) : c == 'I' || c == 'L' ? QChar( '1' ) : c == 'U' ? QChar( 'V' ) : c;
		const auto place = QLatin1String( Letters ).indexOf( c );
		if ( place < 0 ) return false;
		bits.put( quint32( place ), 5 );
	}
	const int size = int( bits.all.size() );
	if ( size < 80 ) return false;
	bits.at = size - 10;
	if ( bits.take( 10 ) != bits.check( size - 10 ) ) return false;
	bits.at = 0;
	Code code;
	code.recipe            = int( bits.take( 6 ) );
	code.settings.seed     = bits.take( 32 );
	code.settings.size     = int( bits.take( 3 ) );
	code.settings.kingdoms = int( bits.take( 5 ) );
	code.settings.years    = int( bits.take( 12 ) );
	code.settings.monsters = int( bits.take( 2 ) );
	code.settings.people   = int( bits.take( 2 ) );
	code.settings.threat   = int( bits.take( 3 ) );
	code.settings.wildlife = int( bits.take( 2 ) );
	if ( bits.take( 1 ) )
	{
		code.x = int( bits.take( 8 ) );
		code.y = int( bits.take( 7 ) );
	}
	const int folks = int( bits.take( 6 ) );
	for ( int i = 0; i < folks; ++i )
		if ( const int level = int( bits.take( 2 ) ); level != 2 && i < People::table().size() ) code.settings.folks[People::table().at( i ).id] = level;
	const auto& s = code.settings;
	if ( s.size > 4 || s.kingdoms < MinKingdoms || s.kingdoms > MaxKingdoms || s.years > MaxYears || s.people > 2 || s.threat > 4 || bits.at > size - 10 ) return false;
	out = code;
	return true;
}

quint32 Overworld::seedOf( const QString& word )
{
	const auto text = word.trimmed();
	bool number     = false;
	const auto seed = text.toUInt( &number );
	if ( number ) return seed;
	quint32 out = 2166136261u;
	for ( QChar c : text.toLower() ) out = ( out ^ c.unicode() ) * 16777619u;
	return out;
}

// ---------------------------------------------------------------- saving

QVariantMap Overworld::serialize() const
{
	QVariantMap out;
	if ( isEmpty() ) return out;
	QVariantMap levels;
	for ( auto it = m_settings.folks.begin(); it != m_settings.folks.end(); ++it ) levels[it.key()] = it.value();
	out["Settings"] = QVariantList { m_settings.seed, m_settings.size, m_settings.kingdoms, m_settings.years, m_settings.monsters, m_settings.people, m_settings.threat, m_settings.wildlife, levels };
	out["Dice"]     = QString::number( m_dice.state );
	out["Now"]      = QVariantList { m_year, m_season, m_age };
	out["Home"]     = QVariantList { m_homeX, m_homeY, m_homeName };
	out["Size"]     = QVariantList { m_width, m_height };
	out["Land"]     = QString::fromLatin1( m_land );
	QString wet;
	for ( bool river : m_river ) wet += river ? '1' : '0';
	out["Rivers"] = wet;
	// By name, so that the table can change between two versions.
	const auto marked = []( const QList<Mark>& marks ) {
		QStringList all;
		for ( const auto& mark : marks ) all << QString( Trait::table().at( mark.trait ).id ) + ":" + QString::number( mark.until );
		return all.join( ',' );
	};
	const auto goods = []( const QList<Ware>& stock ) {
		QStringList all;
		for ( const auto& ware : stock ) all << ware.good + ":" + QString::number( ware.from ) + ":" + QString::number( ware.amount, 'g', 17 );
		return all.join( ',' );
	};
	const auto numbers = []( const QList<int>& list ) { QVariantList all; for ( int n : list ) all << n; return all; };
	QVariantList towns, realms, figures, beasts, relics, wars, events, relations;
	for ( const auto& t : m_towns ) towns << QVariant( QVariantList { t.name, t.x, t.y, t.realm, t.founded, t.ruined, t.people, t.wealth, marked( t.marks ) } );
	for ( const auto& r : m_realms ) realms << QVariant( QVariantList { r.name, r.people, People::table().at( r.folk ).id, r.capital, r.ruler, r.founded, r.fell, r.temper, r.craft, r.rest, r.before, r.trend, r.toPlayer, r.rank, marked( r.marks ), r.hub, goods( r.stock ), numbers( r.route ), r.foe } );
	for ( const auto& f : m_figures ) figures << QVariant( QVariantList { f.name, f.realm, f.born, f.died, f.life, f.role, f.deeds, f.by } );
	for ( const auto& b : m_beasts ) beasts << QVariant( QVariantList { b.name, b.kind, b.x, b.y, b.strength, b.state, b.since, b.kills, b.by } );
	for ( const auto& a : m_artifacts ) relics << QVariant( QVariantList { a.name, a.item, a.material, a.maker, a.made, a.town, a.beast, a.x, a.y, a.held } );
	for ( const auto& w : m_wars ) wars << QVariant( QVariantList { w.name, w.a, w.b, w.began, w.steps, w.wonA, w.wonB } );
	for ( const auto& e : m_events ) events << QVariant( QVariantList { e.year, int( e.kind ), e.weight, e.a, e.b, e.town, e.beast, e.text } );
	for ( auto it = m_relations.begin(); it != m_relations.end(); ++it ) relations << QVariant( QVariantList { it.key(), it.value() } );
	out["Towns"]     = towns;
	out["Realms"]    = realms;
	out["Figures"]   = figures;
	out["Beasts"]    = beasts;
	out["Relics"]    = relics;
	out["Wars"]      = wars;
	out["Events"]    = events;
	out["Relations"] = relations;
	return out;
}

bool Overworld::load( const QVariantMap& in )
{
	*this = Overworld();
	Overworld world;
	const auto list = [&]( const char* key, int least ) { const auto l = in.value( key ).toList(); return l.size() >= least ? l : QVariantList(); };
	const auto set = list( "Settings", 6 ), now = list( "Now", 3 ), home = list( "Home", 3 ), size = list( "Size", 2 );
	world.m_land = in.value( "Land" ).toString().toLatin1();
	const auto wet = in.value( "Rivers" ).toString();
	if ( set.isEmpty() || now.isEmpty() || home.isEmpty() || size.isEmpty() ) return false;
	world.m_width  = size[0].toInt();
	world.m_height = size[1].toInt();
	const int cells = world.m_width * world.m_height;
	if ( cells <= 0 || world.m_land.size() != cells || wet.size() != cells ) return false;
	world.m_settings   = { set[0].toUInt(), set[1].toInt(), set[2].toInt(), set[3].toInt(), set[4].toInt(), set[5].toInt() };
	if ( set.size() > 8 )
	{
		world.m_settings.threat   = qBound( 0, set[6].toInt(), 4 );
		world.m_settings.wildlife = qBound( 0, set[7].toInt(), 3 );
		const auto levels         = set[8].toMap();
		for ( auto it = levels.begin(); it != levels.end(); ++it ) world.m_settings.folks[it.key()] = it.value().toInt();
	}
	world.m_dice.state = in.value( "Dice" ).toString().toULongLong();
	world.m_year       = now[0].toInt();
	world.m_season     = now[1].toInt();
	world.m_age        = qBound( 0, now[2].toInt(), 3 );
	world.m_homeX      = home[0].toInt();
	world.m_homeY      = home[1].toInt();
	world.m_homeName   = home[2].toString();
	for ( QChar c : wet ) world.m_river.append( c == '1' );
	const auto each = [&]( const char* key, int fields, auto add ) { for ( const auto& one : in.value( key ).toList() ) { const auto v = one.toList(); if ( v.size() < fields ) return false; add( v ); } return true; };
	const auto marks = []( const QVariant& in ) {
		QList<Mark> out;
		for ( const auto& one : in.toString().split( ',', Qt::SkipEmptyParts ) )
			if ( const int trait = Trait::find( one.section( ':', 0, 0 ) ); trait >= 0 ) out.append( { trait, one.section( ':', 1 ).toInt() } );
		return out;
	};
	// The first worlds had numbers for two peoples.
	const auto folkOf = []( const QVariant& in ) { const auto id = in.toString(); return id == "0" ? 0 : id == "1" ? 1 : People::find( id ); };
	bool bare = false; // from before there were traits
	const bool whole =
		each( "Towns", 8, [&]( const QVariantList& v ) { world.m_towns.append( { v[0].toString(), v[1].toInt(), v[2].toInt(), v[3].toInt(), v[4].toInt(), v[5].toInt(), v[6].toDouble(), v[7].toDouble(), v.size() > 8 ? marks( v[8] ) : QList<Mark>() } ); bare |= v.size() < 9; } ) &&
		each( "Realms", 13, [&]( const QVariantList& v ) { world.m_realms.append( { v[0].toString(), v[1].toString(), folkOf( v[2] ), v[3].toInt(), v[4].toInt(), v[5].toInt(), v[6].toInt(), v[7].toInt(), v[8].toInt(), v[9].toInt(), v[10].toDouble(), v[11].toDouble(), v[12].toInt(), v.size() > 13 ? qBound( 0, v[13].toInt(), 3 ) : 0, v.size() > 14 ? marks( v[14] ) : QList<Mark>() } );
			auto& realm = world.m_realms.last();
			realm.foe   = v.size() > 18 ? v[18].toBool() : v[2].toString() == "1";
			if ( v.size() < 18 ) return;
			realm.hub   = v[15].toBool();
			for ( const auto& one : v[16].toString().split( ',', Qt::SkipEmptyParts ) ) realm.stock.append( { one.section( ':', 0, 0 ), one.section( ':', 1, 1 ).toInt(), one.section( ':', 2 ).toDouble() } );
			for ( const auto& one : v[17].toList() ) realm.route << one.toInt(); } ) &&
		each( "Figures", 8, [&]( const QVariantList& v ) { world.m_figures.append( { v[0].toString(), v[1].toInt(), v[2].toInt(), v[3].toInt(), v[4].toInt(), v[5].toInt(), v[6].toInt(), v[7].toString() } ); } ) &&
		each( "Beasts", 9, [&]( const QVariantList& v ) { world.m_beasts.append( { v[0].toString(), v[1].toString(), v[2].toInt(), v[3].toInt(), v[4].toInt(), v[5].toInt(), v[6].toInt(), v[7].toInt(), v[8].toString() } ); } ) &&
		each( "Relics", 9, [&]( const QVariantList& v ) { world.m_artifacts.append( { v[0].toString(), v[1].toString(), v[2].toString(), v[3].toString(), v[4].toInt(), v[5].toInt(), v[6].toInt(), v[7].toInt(), v[8].toInt(), v.size() > 9 ? v[9].toUInt() : 0u } ); } ) &&
		each( "Wars", 7, [&]( const QVariantList& v ) { world.m_wars.append( { v[0].toString(), v[1].toInt(), v[2].toInt(), v[3].toInt(), v[4].toInt(), v[5].toInt(), v[6].toInt() } ); } ) &&
		each( "Events", 8, [&]( const QVariantList& v ) { world.m_events.append( { v[0].toInt(), Kind( v[1].toInt() ), v[2].toInt(), v[3].toInt(), v[4].toInt(), v[5].toInt(), v[6].toInt(), v[7].toString() } ); } ) &&
		each( "Relations", 2, [&]( const QVariantList& v ) { world.m_relations.insert( v[0].toInt(), v[1].toInt() ); } );
	if ( !whole ) return false;
	// A damaged save must not crash the world screen.
	const auto fits = []( int i, qsizetype n ) { return i >= -1 && i < n; };
	for ( const auto& t : world.m_towns )
		if ( t.realm < 0 || !fits( t.realm, world.m_realms.size() ) || !world.inside( t.x, t.y ) ) return false;
	for ( const auto& r : world.m_realms )
		if ( r.capital < 0 || r.ruler < 0 || !fits( r.capital, world.m_towns.size() ) || !fits( r.ruler, world.m_figures.size() ) || r.craft < 0 || r.craft > 4 || r.folk < 0 || r.folk >= People::table().size() ) return false;
	for ( const auto& r : world.m_realms )
	{
		for ( const auto& ware : r.stock )
			if ( ware.from < 0 || !fits( ware.from, world.m_towns.size() ) ) return false;
		for ( int t : r.route )
			if ( t < 0 || !fits( t, world.m_towns.size() ) ) return false;
	}
	for ( const auto& b : world.m_beasts )
		if ( !world.inside( b.x, b.y ) ) return false;
	for ( const auto& a : world.m_artifacts )
		if ( !fits( a.town, world.m_towns.size() ) || !fits( a.beast, world.m_beasts.size() ) || !world.inside( a.x, a.y ) ) return false;
	for ( const auto& w : world.m_wars )
		if ( w.a < 0 || w.b < 0 || !fits( w.a, world.m_realms.size() ) || !fits( w.b, world.m_realms.size() ) ) return false;
	*this = world;
	if ( bare )
	{
		// Always the same ones, without touching the chances of the world itself.
		Dice dice;
		dice.state = quint64( m_settings.seed ) * 7919u + 162;
		for ( auto& realm : m_realms ) roll( dice, realm );
		for ( auto& town : m_towns )
			if ( town.ruined < 0 ) roll( dice, town );
		for ( int i = 0; i < m_realms.size(); ++i )
		{
			const int count  = townsOf( i );
			m_realms[i].rank = count >= 7 ? 3 : count >= 4 ? 2 : count >= 2 ? 1 : 0;
		}
	}
	claim();
	return true;
}
