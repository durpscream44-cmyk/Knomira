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

/** @file logger.cpp
 *  @brief Implementation of Logger, a thread-safe game event message log.
 */

#include "logger.h"

#include "../base/gamestate.h"

/** @brief Constructs an empty Logger instance. */
Logger::Logger()
{
}

/** @brief Destructor. */
Logger::~Logger()
{
}

/** @brief Clears all stored log messages. */
void Logger::reset()
{
	QMutexLocker lock( &m_mutex );
	m_messages.clear();
	m_major.clear();
}

/** @brief Adds a timestamped log message to the message list.
 *
 *  Creates a LogMessage stamped with the current game tick and appends
 *  it to the internal message buffer. Access is mutex-protected for
 *  thread safety.
 *
 *  @param lt            The log type/category of the message.
 *  @param msg           The human-readable log message text.
 *  @param sourceEntity  The ID of the entity that generated the message (0 if none).
 */
void Logger::log( LogType lt, QString msg, unsigned int sourceEntity )
{
	QMutexLocker lock( &m_mutex );
	// A fight logs many lines in the same minute. Build the time only when it changes.
	const std::array<int, 5> clock { GameState::year, GameState::season, GameState::day, GameState::hour, GameState::minute };
	if ( m_stamp.isEmpty() || clock != m_stampClock || m_stampSeason != GameState::seasonString )
	{
		m_stampClock  = clock;
		m_stampSeason = GameState::seasonString;
		m_stamp       = QString( "Y%1 %2 %3  %4:%5" ).arg( GameState::year ).arg( GameState::seasonString )
			.arg( GameState::day ).arg( GameState::hour, 2, 10, QChar( '0' ) ).arg( GameState::minute, 2, 10, QChar( '0' ) );
	}
	LogMessage lm { GameState::tick, m_stamp, lt, msg, sourceEntity };
	++m_sequence;
	m_messages.push_back( lm );
	if ( m_messages.size() > 4096 ) m_messages.pop_front();
	if ( lt == LogType::RAID || lt == LogType::DEATH || lt == LogType::COLONY )
	{
		m_major.push_back( lm );
		if ( m_major.size() > 256 ) m_major.pop_front();
	}
}

std::vector<LogMessage> Logger::since( quint64& cursor )
{
	QMutexLocker lock( &m_mutex );
	auto count = qMin<quint64>( m_messages.size(), m_sequence - qMin( cursor, m_sequence ) );
	cursor = m_sequence;
	return { m_messages.end() - count, m_messages.end() };
}

std::vector<LogMessage> Logger::history( bool combat )
{
	QMutexLocker lock( &m_mutex );
	if ( !combat ) return { m_major.rbegin(), m_major.rend() };
	std::vector<LogMessage> result;
	for ( auto it = m_messages.rbegin(); it != m_messages.rend() && result.size() < 256; ++it )
		if ( it->type == LogType::COMBAT || it->type == LogType::RAID || it->type == LogType::DEATH )
			result.push_back( *it );
	return result;
}
