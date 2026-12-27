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
/** @file medicine.h
 *  Treating wounded settlers. One place decides who helps whom, so that nobody searches for
 *  patients on their own and two medics never run to the same one.
 */
#pragma once

#include <QHash>

class Game;
class Gnome;

/** @brief One settler on the way to a patient, or at work on one. */
struct Treatment
{
	unsigned int patient = 0; // the medic itself for self-treatment
	unsigned int bandage = 0; // claimed from the stock, 0 for one from the own pack or none at all
	bool holding         = false; // that bandage is in hand
	quint64 until        = 0; // gives up after this tick
	quint64 done         = 0; // tick the work ends, 0 while still on the way
	bool ordered         = false; // by a squad rule, in the middle of a fight
};

/** @brief Hands patients to medics.
 *
 *  A bandage stops all bleeding, and a medic also dresses the worst wound, which then heals half as
 *  fast again for one night. Without a bandage pressing on the wound halves the bleeding.
 *  Settlers with the Medic skill switched off only help when someone is losing blood.
 */
class Medicine
{
public:
	Medicine( Game* game ) : g( game ) {}

	static constexpr float Urgent      = 0.25f; // blood per tick. One fresh wound costs 0.5
	static constexpr float ByHand      = 0.5f;  // worth pressing without a bandage. Two halvings end it
	static constexpr float DressBelow  = 0.75f; // worst body part
	static constexpr int EnemyDistance = 3;
	static constexpr int GiveUp        = 1200; // two hours
	static constexpr int Experience    = 25;

	/** @brief Looks for patients a few times a second. */
	void onTick( quint64 tick );

	Treatment* treatment( unsigned int medic );
	void drop( unsigned int medic ) { m_byMedic.remove( medic ); }
	/** @brief Sends one settler to one patient because a squad rule says so. False if that is not possible now. */
	bool order( Gnome& medic, Gnome& patient );
	/** @brief True while this settler should stand still because its medic is near. */
	bool waits( Gnome& patient ) const;
	/** @brief Ticks a treatment takes. */
	static int duration( int level, bool self, bool bandaged );

	quint64 treated  = 0; // finished treatments, for tests
	quint64 bandages = 0;

private:
	Game* g;
	QHash<unsigned int, Treatment> m_byMedic;

	bool treatable( Gnome& patient, bool bandage, bool dress ) const;
	void assign( Gnome& patient, bool urgent );
	bool start( Gnome& medic, Gnome& patient, bool urgent, bool ordered );
};
