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
/** @file itemhistory.h
 *  @brief Tracks item creation and destruction counts over time for statistics display.
 */
#pragma once

#include <QMap>
#include <QObject>
#include <QSet>

/** @brief Running totals and per-day deltas for a single item+material combination. */
struct IH_values
{
	int total = 0;
	int plus  = 0;
	int minus = 0;
};

/** @brief All item/material statistics recorded during a single game day. */
struct IH_dayData
{
	QMap<QString, QMap<QString, IH_values>> data;
};

/** @brief A single day's record, including calendar info and item statistics. */
struct IH_day
{
	int day    = 1;
	int season = 1;
	int year   = 1;
	int span   = 1; // days in this record. Days older than a year are added up by season.
	bool folded = false;

	IH_dayData dayData;
};

/** @brief One record of a group of items, all materials together. */
struct IH_point
{
	int day    = 1; // the last day of the record
	int season = 1;
	int year   = 1;
	int span   = 1;
	int total  = 0;
	int plus   = 0;
	int minus  = 0;
};

/** @brief Tracks item creation and destruction counts per day for the statistics UI.
 *
 *  Records running totals and daily created/destroyed counts for every
 *  item-type + material combination. Used by the stock history graph.
 */
class ItemHistory : public QObject
{
	Q_OBJECT
	Q_DISABLE_COPY_MOVE( ItemHistory )
public:
	ItemHistory( QObject* parent = nullptr );
	~ItemHistory();

	void serialize( QVariantMap& out );
	void deserialize( const QVariantMap& in );

	void reset();
	void init();
	void onTick( bool dayChanged );
	void plusItem( QString itemSID, QString materialSID );
	void minusItem( QString itemSID, QString materialSID );

	void finishStart();

	QMap<QString, QSet<QString>> allItems()
	{
		return m_itemsPresent;
	}

	static constexpr int DaysKept = 48; // one year day by day

	/** @brief Records of these items together, oldest first. The last one is today. */
	QVector<IH_point> points( const QStringList& items ) const;
	int records() const { return int( m_data.size() ) + 1; }

	QMap<QString, QVector<IH_values>> getHistory( QString itemSID );

	QMap<QString, QVector<IH_values>> getRandomHistory( QString itemSID );

private:
	void newDay();
	void fold();

	QList<IH_day> m_data;
	IH_day m_currentDay;

	QMap<QString, QSet<QString>> m_itemsPresent;

	bool m_startUp = true;
};
