#include "overworld.h"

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
	static const QStringList first { "Elm", "Oak", "Copper", "Barrow", "Thistle", "Moss", "Fern", "Amber", "Stone", "Mill", "Honey", "Hollow", "Bramble", "Clover", "Lantern", "Cinder", "Apple", "Silver", "Winter", "Kettle", "Badger", "Heather", "Willow", "Tinker", "Marrow", "Raven", "Salt", "Dusk", "Bright", "Alder" };
	static const QStringList last { "brook", "ford", "wick", "ham", "dale", "hollow", "stead", "bridge", "gate", "burrow", "haven", "field", "moor", "well", "fell", "watch", "rest", "march", "cross", "ton" };
	static const QStringList rough { "Gra", "Zog", "Mur", "Skar", "Ruk", "Vash", "Nag", "Ghol", "Drub", "Krath", "Ush", "Bol", "Thrag", "Snik", "Urz", "Gash", "Hruk", "Yag", "Dur", "Mog" };
	static const QStringList tail { "gash", "nar", "duk", "mok", "rend", "ashar", "zug", "gol", "thak", "burz", "nak", "lug", "gar", "ruk", "mauth", "dush" };
	QSet<QString> used;
	for ( const auto& town : m_towns ) used.insert( town.name );
	QString name;
	for ( int i = 0; i < 30; ++i )
	{
		const auto a = pick( folk == Goblins ? rough : first ), b = pick( folk == Goblins ? tail : last );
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
	static const QStringList first { "Bartle", "Dimble", "Fizz", "Wilda", "Tansy", "Orrin", "Hob", "Nettie", "Quill", "Marta", "Jory", "Pim", "Rosalin", "Tobin", "Edda", "Corwin", "Ysolde", "Bram", "Odette", "Alaric", "Merry", "Gideon", "Hazel", "Lucan", "Wren", "Ambrose", "Isolde", "Percy", "Brunhild", "Osric" };
	static const QStringList house { "Copperkettle", "Underhill", "Thornwood", "Brightwater", "Ironbottom", "Fairweather", "Goldleaf", "Pennywhistle", "Stonemantle", "Blackbarrow", "Lampwick", "Deepwell", "Hartsong", "Mossbeard", "Greycloak", "Oakenshaw", "Larkspur", "Nightingale", "Tallow", "Ashford" };
	static const QStringList rough { "Grukk", "Zarna", "Mogg", "Skarn", "Uzga", "Vrak", "Snagga", "Drogh", "Hurza", "Krell", "Nazg", "Bolga", "Thrug", "Yazra", "Gorm", "Rhuk" };
	static const QStringList clan { "Bonegnaw", "Red-Hand", "Skullsplit", "Ash-Eater", "Ironfang", "Blacktooth", "Wolfkin", "Rotmaw", "Half-Ear", "Stormcaller", "Man-Bane", "Nine-Fingers" };
	return folk == Goblins ? pick( rough ) + " " + pick( clan ) : pick( first ) + " " + pick( house );
}

QString Overworld::realmName( Folk folk, QString& people )
{
	static const QStringList a { "El", "Bran", "Cor", "Thal", "Wen", "Ald", "Mar", "Os", "Dun", "Fal", "Hel", "Ist", "Kar", "Lor", "Nor", "Per", "Rav", "Sel", "Tar", "Val" };
	static const QStringList b { "mar", "oria", "wick", "dor", "land", "eth", "mere", "ovia", "ion", "gard", "wen", "ia" };
	static const QStringList c { "Zar", "Grim", "Mok", "Ur", "Drak", "Gnash", "Khaz", "Shug", "Vor", "Brak" };
	static const QStringList d { "gul", "ruk", "dash", "mog", "nak", "goth", "zul", "bur" };
	static const QStringList crown { "Kingdom of %1", "Realm of %1", "Crown of %1", "Duchy of %1", "League of %1", "Principality of %1" };
	static const QStringList horde { "%1 Horde", "Clans of %1", "%1 Warhost", "Tribes of %1", "Dominion of %1" };
	for ( int i = 0; i < 60; ++i )
	{
		people    = folk == Goblins ? pick( c ) + pick( d ) : pick( a ) + pick( b );
		bool used = false;
		for ( const auto& realm : m_realms ) used |= realm.people == people;
		if ( !used ) break;
	}
	return QString( "the " ) + pick( folk == Goblins ? horde : crown ).arg( people );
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
	static const int sizes[3][2] = { { 48, 30 }, { 64, 40 }, { 96, 60 } };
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
	// Goblins live well enough where nobody else would.
	const auto here   = land( town.x, town.y );
	const double rich = fertility( town.x, town.y ) + ( m_realms.value( town.realm ).folk == Goblins && here != Plain && here != Forest ? .1 : 0 );
	return 300 + 3200 * rich * ( m_realms.value( town.realm ).capital >= 0 && &m_towns[m_realms[town.realm].capital] == &town ? 1.8 : 1 );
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
	for ( int weight = 1; weight <= 2 && m_events.size() > MaxEvents; ++weight )
	{
		int extra = int( m_events.size() ) - MaxEvents * 9 / 10;
		m_events.removeIf( [&]( const Event& event ) { return extra > 0 && event.weight <= weight && event.year < m_year && extra-- > 0; } );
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

int Overworld::found( Folk folk, int x, int y )
{
	Realm realm;
	realm.name    = realmName( folk, realm.people );
	realm.folk    = folk;
	realm.founded = m_year;
	realm.temper  = folk == Goblins ? 55 + m_dice.roll( 45 ) : 10 + m_dice.roll( 60 );
	const auto here = land( x, y );
	realm.craft   = here == Hills || here == Mountain ? 3 : here == Forest ? 2 : here == Plain ? ( m_dice.roll( 2 ) ? 1 : 4 ) : 0;
	m_realms.append( realm );
	const int id = int( m_realms.size() ) - 1;
	m_realms[id].capital = build( id, x, y, 250 + m_dice.roll( 200 ) );
	crown( id );
	return id;
}

bool Overworld::newTribe( Folk folk )
{
	// Goblins like it rough, gnomes green.
	double best = 0;
	int bx = -1, by = -1;
	for ( int i = 0; i < 80; ++i )
	{
		const int x = 1 + m_dice.roll( m_width - 2 ), y = 1 + m_dice.roll( m_height - 2 );
		if ( land( x, y ) == Sea || land( x, y ) == Mountain ) continue;
		const int away = gap( x, y );
		if ( away < 4 ) continue;
		const bool rough   = land( x, y ) == Hills || land( x, y ) == Swamp || land( x, y ) == Tundra || land( x, y ) == Desert;
		const double score = ( folk == Goblins ? ( rough ? 1.2 : .6 ) : fertility( x, y ) ) + qMin( away, 14 ) * .08 + m_dice.unit() * .1;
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
		realm.founded = m_year;
		realm.temper  = folk == Goblins ? 55 + m_dice.roll( 45 ) : 10 + m_dice.roll( 60 );
		realm.capital = prey;
		realm.rest    = 8;
		m_realms.append( realm );
		const int id        = int( m_realms.size() ) - 1;
		m_towns[prey].realm = id;
		crown( id );
		tell( Founding, 3, QString( "%1 seized %2 from %3 and founded %4 there." ).arg( m_figures[m_realms[id].ruler].name, m_towns[prey].name, m_realms[loser].name, m_realms[id].name ), id, loser, prey );
		return true;
	}
	const int id     = found( folk, bx, by );
	const auto& town = m_towns[m_realms[id].capital];
	tell( Founding, 3, QString( "%1 founded %2 in %3." ).arg( m_figures[m_realms[id].ruler].name, m_realms[id].name, town.name ), id, -1, m_realms[id].capital );
	return true;
}

void Overworld::addBeast( bool sealed )
{
	static const QStringList kinds { "troll", "giant", "ogre lord", "wyvern", "hydra", "great spider", "demon", "dragon", "colossus" };
	static const int might[]       = { 3, 4, 4, 5, 6, 5, 8, 9, 7 };
	static const QStringList a { "Mor", "Vor", "Xal", "Skel", "Ygr", "Thul", "Az", "Bael", "Kro", "Nyx", "Ur", "Zeth" };
	static const QStringList b { "gath", "drax", "thar", "mora", "kesh", "goroth", "vane", "ulon", "rix", "moth", "zar", "ith" };
	static const QStringList c { "the Devourer", "the Pale", "the Ember", "Gate-Breaker", "the Hungry", "the Old", "Night-Walker", "the Unburied", "Crown-Eater", "the Red Ruin", "the Drowned", "World-Gnawer", "the Patient", "Child-Thief" };
	Beast beast;
	const int kind = sealed ? 6 + m_dice.roll( 3 ) : m_dice.roll( int( kinds.size() ) );
	beast.kind     = kinds.at( kind );
	for ( int i = 0; i < 20; ++i )
	{
		const auto first = pick( a ) + pick( b );
		beast.name       = first + " " + pick( c );
		bool used        = false;
		for ( const auto& other : m_beasts ) used |= other.name.startsWith( first + " " );
		if ( !used ) break;
	}
	beast.strength = qBound( 1, might[kind] + m_dice.roll( 3 ) - 1, 10 );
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
	const int great = 1 + m_settings.monsters, wild = ( 3 + 4 * m_settings.monsters ) * ( m_settings.size + 2 ) / 3;
	for ( int i = 0; i < great; ++i ) addBeast( true );
	for ( int i = 0; i < wild; ++i ) addBeast( false );
	for ( int i = 0; i < m_beasts.size(); ++i )
		if ( m_beasts[i].state == 1 )
			m_events.append( { m_beasts[i].since, Monster, 3, -1, -1, -1, i, QString( "Before the first kingdoms, %1 sealed %2, a %3, beneath %4." ).arg( m_beasts[i].by, m_beasts[i].name, m_beasts[i].kind, whereabouts( m_beasts[i].x, m_beasts[i].y ) ) } );
	std::sort( m_events.begin(), m_events.end(), []( const Event& a, const Event& b ) { return a.year < b.year; } );
	for ( auto& event : m_events ) event.text[0] = event.text[0].toUpper();
	m_year = 1;
	for ( int i = 0; i < m_settings.kingdoms; ++i ) newTribe( i % 5 == 1 || i % 5 == 3 ? Goblins : Gnomes );
}

void Overworld::generate( const Settings& settings )
{
	*this      = Overworld();
	m_settings = settings;
	m_settings.size     = qBound( 0, settings.size, 2 );
	m_settings.kingdoms = qBound( MinKingdoms, settings.kingdoms, MaxKingdoms );
	m_settings.years    = qBound( 0, settings.years, MaxYears );
	m_settings.monsters = qBound( 0, settings.monsters, 2 );
	m_settings.people   = qBound( 0, settings.people, 2 );
	m_dice.state        = quint64( settings.seed ) * 2654435761ull + 11;
	raise();
	populate();
	for ( int i = 0; i < m_settings.years * 4; ++i ) step();
	// There is always someone to trade with, someone to fear, and something that sleeps.
	int folk[2] = { 0, 0 };
	for ( const auto& realm : m_realms )
		if ( realm.fell < 0 ) ++folk[realm.folk];
	for ( const auto kind : { Gnomes, Goblins } )
		for ( int n = folk[kind]; n < qMax( 1, m_settings.kingdoms / 4 ); ++n ) newTribe( kind );
	bool sleeper = false;
	for ( const auto& beast : m_beasts ) sleeper |= beast.state == 1;
	if ( !sleeper ) addBeast( true );
	claim();
}

// ---------------------------------------------------------------- history

QList<Overworld::Event> Overworld::step()
{
	const int before = int( m_events.size() );
	grow();
	fight();
	roam();
	if ( ++m_season == 4 )
	{
		m_season = 0;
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
		town.people += town.people * .009 * ( 1 - town.people / room( town ) );
		town.wealth += ( town.people * living[m_realms[town.realm].craft] * ( m_realms[town.realm].rest ? .8 : 1.1 ) - town.wealth ) * .03;
		if ( town.people > 900 && m_dice.chance( .0006 ) )
		{
			town.people *= .65 + m_dice.unit() * .2;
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
		if ( realm.fell >= 0 || alive >= full * ( townsOf( i ) < 2 ? 2 : 1 ) || !m_dice.chance( .035 ) ) continue;
		QList<int> own;
		for ( int t = 0; t < m_towns.size(); ++t )
			if ( m_towns[t].realm == i && m_towns[t].ruined < 0 && m_towns[t].people > 550 ) own.append( t );
		if ( own.isEmpty() ) continue;
		const int from = own.at( m_dice.roll( int( own.size() ) ) );
		double best = .3;
		int bx = -1, by = -1;
		for ( int n = 0; n < 24; ++n )
		{
			const int x = m_towns[from].x + m_dice.roll( 17 ) - 8, y = m_towns[from].y + m_dice.roll( 17 ) - 8;
			if ( !inside( x, y ) || land( x, y ) == Sea || land( x, y ) == Mountain || gap( x, y ) < 3 || beastAt( x, y ) >= 0 ) continue;
			const double score = fertility( x, y ) + m_dice.unit() * .3;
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
			tell( Ruler, 2, QString( "%1 murdered %2 and took the throne of %3." ).arg( m_figures[next].name, m_figures[old].name, m_realms[i].name ), i );
		}
		else if ( age )
		{
			bury( old, "died of old age" );
			const bool tyrant = m_figures[old].role == 2;
			const int next    = crown( i, m_dice.chance( .8 ) && m_realms[i].folk == Gnomes ? m_figures[old].name.section( ' ', 1 ) : QString() );
			m_realms[i].temper = qBound( 5, m_realms[i].temper + m_dice.roll( 21 ) - 10 - ( tyrant ? 25 : 0 ), 100 );
			tell( Ruler, 1, QString( "%1 followed %2 as ruler of %3." ).arg( m_figures[next].name, m_figures[old].name, m_realms[i].name ), i );
			if ( tyrant && m_dice.chance( .2 ) )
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
		if ( town.realm == realm && town.ruined < 0 ) out += town.people * .06 + town.wealth * .03;
	return out * ( .6 + r.temper * .008 );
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
			const int heat   = ( m_realms[a].temper + m_realms[b].temper ) / 2;
			const int nature = ( m_realms[a].folk == m_realms[b].folk ? 30 : -35 ) - ( heat - 45 ) - ( gap < 7 ? 12 : 0 );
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
					m_towns[to].people *= .7;
					for ( auto& relic : m_artifacts )
						if ( relic.town == to )
						{
							relic.town = m_realms[attacker].capital;
							tell( Relic, 2, QString( "%1 was carried off from %2 to %3." ).arg( relic.name, where, m_towns[relic.town].name ), attacker, defender, relic.town );
						}
					if ( m_towns[to].people < 130 || m_dice.chance( m_realms[attacker].folk == Goblins ? .22 : .06 ) )
					{
						lose( to, m_year );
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
			tell( Monster, 3, QString( "The seal broke. %1, a %2 sealed %3 years ago by %4, walks again." ).arg( beast.name, beast.kind ).arg( m_year - beast.since ).arg( beast.by ), -1, -1, -1, i );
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
			tell( Monster, 3, seal ? QString( "%1 of %2 could not kill %3, a %4, and sealed it beneath %5." ).arg( who.name, m_realms[realm].people, beast.name, beast.kind, whereabouts( beast.x, beast.y ) )
			                       : QString( "%1 of %2 slew %3, a %4, at %5." ).arg( who.name, m_realms[realm].people, beast.name, beast.kind, town ), realm, -1, prey, i );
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
			tell( Monster, 3, QString( "%1, a %2, destroyed %3." ).arg( beast.name, beast.kind, town ), realm, -1, prey, i );
			checkFall( realm, -1 );
		}
		else tell( Monster, dead > 300 ? 2 : 1, QString( "%1, a %2, came down on %3. %4 died." ).arg( beast.name, beast.kind, town ).arg( dead ), realm, -1, prey, i );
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
			static const QHash<QString, QString> words { { "BattleAxe", "battle axe" }, { "PlateChest", "breastplate" }, { "PlateHelm", "helmet" }, { "GemmedRing", "ring" }, { "GemmedNecklace", "necklace" }, { "RoseGold", "rose gold" } };
			const int t = rich.at( m_dice.roll( int( rich.size() ) ) );
			Artifact relic;
			relic.name     = relicName();
			relic.item     = pick( items );
			relic.material = relic.item.startsWith( "Gemmed" ) ? pick( metals.mid( 1 ) ) : pick( metals );
			relic.maker    = personName( m_realms[m_towns[t].realm].folk );
			relic.made     = m_year;
			relic.town     = t;
			m_artifacts.append( relic );
			tell( Relic, 2, QString( "%1 of %2 made %3, a %4 of %5." ).arg( relic.maker, m_towns[t].name, relic.name, words.value( relic.item, relic.item.toLower() ), words.value( relic.material, relic.material.toLower() ) ), m_towns[t].realm, -1, t );
		}
	}
	// Something new crawls out now and then.
	int awake = 0;
	for ( const auto& beast : m_beasts ) awake += !beast.state;
	if ( awake < 2 + m_settings.monsters * 3 && m_dice.chance( .02 + .015 * m_settings.monsters ) )
	{
		const auto count = m_beasts.size();
		addBeast( false );
		if ( m_beasts.size() > count )
		{
			const auto& beast = m_beasts.last();
			tell( Monster, 2, QString( "%1, a %2, was first seen in %3." ).arg( beast.name, beast.kind, whereabouts( beast.x, beast.y ) ), -1, -1, -1, int( count ) );
		}
	}
}

void Overworld::split()
{
	int alive = 0, folk[2] = { 0, 0 };
	for ( const auto& realm : m_realms )
		if ( realm.fell < 0 ) { ++alive; ++folk[realm.folk]; }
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
		young.name    = realmName( young.folk, young.people );
		young.founded = m_year;
		young.temper  = qBound( 5, m_realms[i].temper + m_dice.roll( 41 ) - 20, 100 );
		young.craft   = m_dice.roll( 5 );
		young.capital = far;
		young.rest    = 12;
		m_realms.append( young );
		const int id = int( m_realms.size() ) - 1;
		for ( auto& town : m_towns )
			if ( town.realm == i && town.ruined < 0 && qMax( abs( town.x - m_towns[far].x ), abs( town.y - m_towns[far].y ) ) * 2 < most ) town.realm = id;
		m_towns[far].realm = id;
		crown( id );
		m_relations[pair( i, id )] = -40;
		tell( Founding, 3, QString( "%1 led %2 out of %3. %4 was born." ).arg( m_figures[m_realms[id].ruler].name, m_towns[far].name, m_realms[i].name, m_realms[id].name ), id, i, far );
		checkFall( i, id );
		++alive;
	}
	// Empty land draws somebody new, more often the folk of which few are left.
	const auto rare = folk[Goblins] * 3 < alive ? Goblins : folk[Gnomes] * 3 < alive ? Gnomes : m_dice.roll( 2 ) ? Goblins : Gnomes;
	const bool scarce = folk[rare] * 4 < alive;
	if ( !folk[rare] || ( alive < m_settings.kingdoms + ( scarce ? 3 : 0 ) && m_dice.chance( scarce ? .15 : .05 ) ) ) newTribe( rare );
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
					auto& near = m_realms[town.realm].folk == Goblins ? hostile : friendly;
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
		realm.toPlayer = realm.folk == Goblins ? -40 - realm.temper / 2 : 45 - realm.temper / 2 + m_dice.roll( 21 ) - 10;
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

// ---------------------------------------------------------------- saving

QVariantMap Overworld::serialize() const
{
	QVariantMap out;
	if ( isEmpty() ) return out;
	out["Settings"] = QVariantList { m_settings.seed, m_settings.size, m_settings.kingdoms, m_settings.years, m_settings.monsters, m_settings.people };
	out["Dice"]     = QString::number( m_dice.state );
	out["Now"]      = QVariantList { m_year, m_season, m_age };
	out["Home"]     = QVariantList { m_homeX, m_homeY, m_homeName };
	out["Size"]     = QVariantList { m_width, m_height };
	out["Land"]     = QString::fromLatin1( m_land );
	QString wet;
	for ( bool river : m_river ) wet += river ? '1' : '0';
	out["Rivers"] = wet;
	QVariantList towns, realms, figures, beasts, relics, wars, events, relations;
	for ( const auto& t : m_towns ) towns << QVariant( QVariantList { t.name, t.x, t.y, t.realm, t.founded, t.ruined, t.people, t.wealth } );
	for ( const auto& r : m_realms ) realms << QVariant( QVariantList { r.name, r.people, int( r.folk ), r.capital, r.ruler, r.founded, r.fell, r.temper, r.craft, r.rest, r.before, r.trend, r.toPlayer } );
	for ( const auto& f : m_figures ) figures << QVariant( QVariantList { f.name, f.realm, f.born, f.died, f.life, f.role, f.deeds, f.by } );
	for ( const auto& b : m_beasts ) beasts << QVariant( QVariantList { b.name, b.kind, b.x, b.y, b.strength, b.state, b.since, b.kills, b.by } );
	for ( const auto& a : m_artifacts ) relics << QVariant( QVariantList { a.name, a.item, a.material, a.maker, a.made, a.town, a.beast, a.x, a.y } );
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
	world.m_dice.state = in.value( "Dice" ).toString().toULongLong();
	world.m_year       = now[0].toInt();
	world.m_season     = now[1].toInt();
	world.m_age        = qBound( 0, now[2].toInt(), 3 );
	world.m_homeX      = home[0].toInt();
	world.m_homeY      = home[1].toInt();
	world.m_homeName   = home[2].toString();
	for ( QChar c : wet ) world.m_river.append( c == '1' );
	const auto each = [&]( const char* key, int fields, auto add ) { for ( const auto& one : in.value( key ).toList() ) { const auto v = one.toList(); if ( v.size() < fields ) return false; add( v ); } return true; };
	const bool whole =
		each( "Towns", 8, [&]( const QVariantList& v ) { world.m_towns.append( { v[0].toString(), v[1].toInt(), v[2].toInt(), v[3].toInt(), v[4].toInt(), v[5].toInt(), v[6].toDouble(), v[7].toDouble() } ); } ) &&
		each( "Realms", 13, [&]( const QVariantList& v ) { world.m_realms.append( { v[0].toString(), v[1].toString(), Folk( v[2].toInt() ), v[3].toInt(), v[4].toInt(), v[5].toInt(), v[6].toInt(), v[7].toInt(), v[8].toInt(), v[9].toInt(), v[10].toDouble(), v[11].toDouble(), v[12].toInt() } ); } ) &&
		each( "Figures", 8, [&]( const QVariantList& v ) { world.m_figures.append( { v[0].toString(), v[1].toInt(), v[2].toInt(), v[3].toInt(), v[4].toInt(), v[5].toInt(), v[6].toInt(), v[7].toString() } ); } ) &&
		each( "Beasts", 9, [&]( const QVariantList& v ) { world.m_beasts.append( { v[0].toString(), v[1].toString(), v[2].toInt(), v[3].toInt(), v[4].toInt(), v[5].toInt(), v[6].toInt(), v[7].toInt(), v[8].toString() } ); } ) &&
		each( "Relics", 9, [&]( const QVariantList& v ) { world.m_artifacts.append( { v[0].toString(), v[1].toString(), v[2].toString(), v[3].toString(), v[4].toInt(), v[5].toInt(), v[6].toInt(), v[7].toInt(), v[8].toInt() } ); } ) &&
		each( "Wars", 7, [&]( const QVariantList& v ) { world.m_wars.append( { v[0].toString(), v[1].toInt(), v[2].toInt(), v[3].toInt(), v[4].toInt(), v[5].toInt(), v[6].toInt() } ); } ) &&
		each( "Events", 8, [&]( const QVariantList& v ) { world.m_events.append( { v[0].toInt(), Kind( v[1].toInt() ), v[2].toInt(), v[3].toInt(), v[4].toInt(), v[5].toInt(), v[6].toInt(), v[7].toString() } ); } ) &&
		each( "Relations", 2, [&]( const QVariantList& v ) { world.m_relations.insert( v[0].toInt(), v[1].toInt() ); } );
	if ( !whole ) return false;
	// A damaged save must not crash the world screen.
	const auto fits = []( int i, qsizetype n ) { return i >= -1 && i < n; };
	for ( const auto& t : world.m_towns )
		if ( t.realm < 0 || !fits( t.realm, world.m_realms.size() ) || !world.inside( t.x, t.y ) ) return false;
	for ( const auto& r : world.m_realms )
		if ( r.capital < 0 || r.ruler < 0 || !fits( r.capital, world.m_towns.size() ) || !fits( r.ruler, world.m_figures.size() ) || r.craft < 0 || r.craft > 4 || r.folk < 0 || r.folk > 1 ) return false;
	for ( const auto& b : world.m_beasts )
		if ( !world.inside( b.x, b.y ) ) return false;
	for ( const auto& a : world.m_artifacts )
		if ( !fits( a.town, world.m_towns.size() ) || !fits( a.beast, world.m_beasts.size() ) || !world.inside( a.x, a.y ) ) return false;
	for ( const auto& w : world.m_wars )
		if ( w.a < 0 || w.b < 0 || !fits( w.a, world.m_realms.size() ) || !fits( w.b, world.m_realms.size() ) ) return false;
	*this = world;
	claim();
	return true;
}
