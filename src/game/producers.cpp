/*
	This file is part of Ingnomia https://github.com/rschurade/Ingnomia
    Copyright (C) 2017-2020  Ralph Schurade, Ingnomia Team

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU Affero General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU Affero General Public License for more details.

    You should have received a copy of the GNU Affero General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/
#include "producers.h"
#include "families.h"

#include "../base/gamestate.h"
#include "farm.h"
#include "farmingmanager.h"
#include "game.h"
#include "gnome.h"
#include "gnomemanager.h"
#include "inventory.h"
#include "job.h"
#include "squadtactics.h"
#include "workshop.h"
#include "workshopmanager.h"

#include <QSet>

#include <algorithm>

void Producers::Report::add( const Report& other )
{
	for ( auto it = other.made.cbegin(); it != other.made.cend(); ++it ) made[it.key()] += it.value();
	for ( int i = 0; i < STATES; ++i ) seen[i] += other.seen[i];
	looks += other.looks;
	days = qMax( days, other.days ); // side by side, not one after the other
}

int Producers::Report::total() const
{
	int out = 0;
	for ( auto amount : made ) out += amount;
	return out;
}

QString Producers::Report::main() const
{
	QString best;
	for ( auto it = made.cbegin(); it != made.cend(); ++it )
		if ( best.isEmpty() || it.value() > made.value( best ) ) best = it.key();
	return best;
}

Producers::Report Producers::report( unsigned int id ) const
{
	Report out;
	const auto it = m_days.constFind( id );
	if ( it == m_days.cend() ) return out;
	for ( const auto& day : *it )
	{
		for ( auto item = day.made.cbegin(); item != day.made.cend(); ++item ) out.made[item.key()] += item.value();
		for ( int i = 0; i < STATES; ++i )
		{
			out.seen[i] += day.seen[i];
			out.looks += day.seen[i];
		}
	}
	out.days = double( out.looks ) * LookEvery / 14400;
	return out;
}

Producers::State Producers::look( Workshop& shop ) const
{
	if ( !shop.active() ) return PAUSED;
	const auto job = shop.currentJob();
	if ( job && job->isWorked() ) return WORKING;
	if ( auto out = shop.outputPos(); g->inv()->countItemsAtPos( out ) >= 20 ) return FULL;
	if ( job ) return NO_WORKER;
	const auto orders = shop.jobList();
	const bool wanted = std::any_of( orders.begin(), orders.end(), []( const CraftJob& cj ) { return !cj.paused; } );
	if ( shop.growsThings() && ( shop.regrowing() || !Workshop::growingSeason() ) ) return RESTING;
	return wanted ? NO_MATERIAL : IDLE;
}

Producers::State Producers::look( Farm& farm ) const
{
	if ( !farm.active() ) return PAUSED;
	int plots = 0, tilled = 0, planted = 0, ready = 0, open = 0, worked = 0;
	farm.getInfo( plots, tilled, planted, ready );
	farm.getJobs( open, worked );
	if ( worked ) return WORKING;
	if ( open ) return NO_WORKER;
	// Ripe without a job yet is only a moment, unless nobody is meant to pick it.
	if ( ready ) return farm.harvest() ? NO_WORKER : FULL;
	return planted ? RESTING : NO_MATERIAL;
}

Producers::State Producers::look( Gnome& gnome ) const
{
	const auto use = gnome.spends();
	if ( use == BUSY || use == PRACTICE ) return use;
	const auto* tactics = g->tactics();
	return tactics->raidAlert() || tactics->onDuty( gnome.id() ) ? ON_DUTY : use;
}

unsigned int Producers::sourceOf( const Job& job ) const
{
	for ( auto* shop : g->wsm()->workshops() )
		if ( shop->hasJob( job.id() ) ) return shop->id();
	auto* farm = g->fm()->getFarmAtPos( job.pos() );
	return farm ? farm->id() : 0;
}

Producers::Scope::Scope( Producers* producers, Job* job ) : m_producers( producers )
{
	m_producers->m_source = job ? m_producers->sourceOf( *job ) : 0;
}

Producers::Day& Producers::today( unsigned int id )
{
	auto& days = m_days[id];
	if ( days.isEmpty() ) days.append( Day() );
	return days.last();
}

void Producers::made( const QString& itemSID )
{
	if ( m_source ) ++today( m_source ).made[itemSID];
}

void Producers::onTick( quint64 tick, bool dayChanged )
{
	if ( dayChanged )
	{
		QSet<unsigned int> there { Crew };
		for ( auto* shop : g->wsm()->workshops() ) there.insert( shop->id() );
		for ( auto* farm : g->fm()->allFarms() ) there.insert( farm->id() );
		m_days.removeIf( [&]( auto it ) { return !there.contains( it.key() ); } );
		for ( auto& days : m_days )
		{
			days.append( Day() );
			while ( days.size() > DaysKept + 1 ) days.removeFirst();
		}
	}
	if ( tick % LookEvery ) return;
	for ( auto* shop : g->wsm()->workshops() ) ++today( shop->id() ).seen[look( *shop )];
	for ( auto* farm : g->fm()->allFarms() ) ++today( farm->id() ).seen[look( *farm )];
	for ( auto* gnome : g->gm()->gnomes() )
		if ( !gnome->isDead() && !gnome->isOnMission() && g->families()->adult( gnome->id() ) ) ++today( Crew ).seen[look( *gnome )];
}

QVariantMap Producers::serialize() const
{
	QVariantMap out;
	for ( auto it = m_days.cbegin(); it != m_days.cend(); ++it )
	{
		QVariantList days;
		for ( const auto& day : *it )
		{
			QVariantMap made;
			for ( auto item = day.made.cbegin(); item != day.made.cend(); ++item ) made.insert( item.key(), item.value() );
			QVariantList seen;
			for ( auto count : day.seen ) seen.append( count );
			days.append( QVariantMap { { "Made", made }, { "Seen", seen } } );
		}
		out.insert( QString::number( it.key() ), days );
	}
	return out;
}

void Producers::init()
{
	m_days.clear();
	for ( auto it = GameState::producers.cbegin(); it != GameState::producers.cend(); ++it )
	{
		QList<Day> days;
		for ( const auto& entry : it.value().toList() )
		{
			Day day;
			const auto made = entry.toMap().value( "Made" ).toMap();
			for ( auto item = made.cbegin(); item != made.cend(); ++item ) day.made.insert( item.key(), item.value().toInt() );
			const auto seen = entry.toMap().value( "Seen" ).toList();
			for ( int i = 0; i < STATES && i < seen.size(); ++i ) day.seen[i] = seen[i].toInt();
			days.append( day );
		}
		if ( !days.isEmpty() ) m_days.insert( it.key().toUInt(), days );
	}
}
