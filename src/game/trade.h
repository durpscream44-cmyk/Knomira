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
#include <QVariantMap>

class Game;
class GnomeTrader;
class Workshop;

/**
 * @brief Brings a merchant to a market stall every ten days or so and keeps the accounts.
 *
 * Selling adds to the colony's credit, buying takes from it. The credit stays for the next merchant.
 * A merchant has only so much to spend on one visit.
 */
class Trade
{
public:
	Trade( Game* game ) : g( game ) {}

	static constexpr int Every     = 10; // days between two visits, give or take three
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
	};

	/** @brief The merchant who stands at his stall now, or nothing. */
	GnomeTrader* merchant() const;
	/** @brief One who is on the map, at the stall or on his way. */
	GnomeTrader* visitor() const;
	Workshop* stall() const;
	static QString kindOf( const GnomeTrader& merchant );

	int credit() const { return m_credit; }
	int purse() const { return m_purse; }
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

	QVariantMap serialize() const;
	void init();

private:
	/** @brief Free pieces in a stockpile or on the output of a workshop. */
	QList<unsigned int> pieces( const QString& item, const QString& material ) const;
	Game* g;
	int m_credit    = 0;
	int m_purse     = 0;
	quint64 m_next  = 0;
	int m_lastKind  = -1;
};
