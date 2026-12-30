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
/** @file trade.h @brief Merchants at the market stall, what they pay, and the credit the colony has with them. */
#pragma once
#include "../base/position.h"

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class Game;
class GnomeTrader;
class Workshop;

/**
 * @brief Brings a merchant to a market stall every ten days or so and keeps the accounts.
 *
 * Selling adds to the colony's credit, buying takes from it. The credit stays for the next merchant.
 * A merchant has only so much to spend on one visit.
 *
 * He comes from a town of the world around. What it makes and what it lacks decides what he brings and what he pays more for.
 */
class Trade
{
public:
	Trade( Game* game ) : g( game ) {}

	static constexpr int Every     = 10; // days between two visits, give or take three, of those who come from nowhere
	static constexpr int Loading = 4, Soonest = 6, Latest = 16; // days to pack a caravan, and until the next one comes in all
	static constexpr int First     = 2;  // days until the first one, once there is a stall
	static constexpr int StaysFor  = 2;  // days
	static constexpr int PurseBase = 1500;
	static constexpr int PurseYear = 500; // more for each year

	/** @brief Something of the colony that a merchant would take. */
	struct Good
	{
		QString item, material;
		int quality = 0, count = 0, value = 0;
		bool trade = false; // made for sale, no use in the colony
		bool wanted = false; // short where the merchant comes from
	};

	/** @brief The merchant who stands at his stall now, or nothing. */
	GnomeTrader* merchant() const;
	/** @brief One who is on the map, at the stall or on his way. */
	GnomeTrader* visitor() const;
	Workshop* stall() const;
	static constexpr int WaresEach = 5, SeedsEach = 10, WaresMixed = 3, FromHub = 2; // kinds he brings of one sort of goods
	static QString inWords( const QStringList& goods );
	static QString kindOf( const GnomeTrader& merchant );
	static constexpr double Wanted  = 1.4; // times the usual price for what his town needs
	static constexpr int FarthestHours = 300; // on foot. Nobody comes from farther away
	/** @brief "Millham, a city of the Kingdom of Elmar", or empty for one from nowhere. */
	QString origin() const;
	int town() const { return m_town; }
	/** @brief The trade city this one, or the next one, passed through. A town or -1. */
	int via() const { return visitor() ? m_via : m_comingVia; }
	/** @brief Who is on the road to the colony. A town or -1. */
	int coming() const { return m_coming; }
	const QStringList& needs() const { return m_needs; }
	/** @brief The word in traits.h for a kind of item, or empty. */
	static QString goodOf( const QString& itemSID );
	/** @brief What can be had of such goods, as rows of Traders_Items. */
	static QList<QVariantMap> shelf( const QString& good );
	/** @brief What the merchant who is here pays for one piece. */
	int value( const QString& item, const QString& material, int quality ) const;

	int credit() const { return m_credit; }
	int purse() const { return m_purse; }
	/** @brief Money earned or spent in a town, by a caravan. */
	void book( int amount ) { m_credit = qMax( 0, m_credit + amount ); }
	/** @brief "Copper sword", "Male yak". */
	static QString label( const QString& item, const QString& material );
	quint64 nextVisit() const { return m_next; }

	/** @brief Free goods in the stockpiles, what is made for sale first. */
	QList<Good> goods() const;
	/** @brief What he asks for one piece of his stock. */
	int price( int ware ) const;

	/** @brief Both return how many changed hands. */
	int sell( const QString& item, const QString& material, int quality, int amount );
	int buy( int ware, int amount );

	/** @brief Goods that are only good for selling. */
	static bool isTradeGood( const QString& itemSID );
	static const QSet<QString>& tradeGoods();

	void onTick( quint64 tick );
	/** @brief Sends one now. For the tests, and for the visit that is due. */
	bool arrive( const QString& type = QString() );
	/** @brief Sends one from this town of the world. */
	bool arriveFrom( int town );

	QVariantMap serialize() const;
	void init();

	/** @brief Free pieces in a stockpile or on the output of a workshop. */
	QList<unsigned int> pieces( const QString& item, const QString& material ) const;

private:
	int choose( int& via, int& hours ) const; // a town, near ones and busy ones more often
	void plan();
	bool send( const QString& type, int town );
	Game* g;
	int m_town = -1, m_lastTown = -1, m_via = -1;
	int m_coming = -1, m_comingVia = -1;
	QStringList m_needs;
	int m_credit    = 0;
	int m_purse     = 0;
	quint64 m_next  = 0;
	int m_lastKind  = -1;
};
