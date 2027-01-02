// The chronicle with its trophies, and who the colony has a score to settle with.
#pragma once
#include "../../src/game/chronicle.h"
#include "../../src/game/families.h"
#include "../../src/game/game.h"
#include "../../src/game/grudges.h"

#include <QStringList>

struct ChronicleBoard {
    /** One year on each page, the newest first. */
    static int pages(Game* game) { return std::max(1, int(game->chronicle()->years().size())); }

    static QStringList page(Game* game, int number) {
        const auto* all = game->chronicle();
        const auto years = all->years();
        if (years.isEmpty()) return {"Nothing worth telling has happened yet. Births, weddings, battles, masterpieces and great hunts will stand here."};
        const int year = years.at(std::clamp(int(years.size()) - 1 - number, 0, int(years.size()) - 1));
        QStringList out{QString("Year %1").arg(year)};
        for (const auto& tale : all->tales()) if (tale.year == year) out << tale.when.section(", ", 1) + ": " + tale.text;
        if (number || all->trophies().isEmpty()) return out;
        out << QString() << "Trophies";
        for (const auto& one : all->trophies())
            out << QString(one.what).replace(0, 1, one.what.left(1).toUpper()) + (one.at ? ". On show." : one.beast ? ". Waiting for a trophy mount." : ". Waiting for a weapon altar.");
        if (all->hall()) out << QString("The trophy hall shows %1.%2").arg(all->hall()).arg(all->hall() < Chronicle::HallNeeds ? QString(" With %1 everybody would be proud of it.").arg(Chronicle::HallNeeds) : QString(" Everybody is proud of it."));
        return out;
    }

    static QStringList enemies(Game* game) {
        QStringList out;
        for (const auto& foe : game->grudges()->foes()) {
            if (foe.state != Foe::Here && foe.state != Foe::Away) continue;
            QString line = QString("%1, %2%3.").arg(foe.full(), foe.folk, foe.state == Foe::Here ? QString(", is here now") : QString());
            if (!foe.deeds.isEmpty()) line += " Has " + foe.deeds.last() + (foe.deeds.size() > 1 ? QString(", and %1 more.").arg(foe.deeds.size() - 1) : QString("."));
            QStringList who;
            for (auto id : foe.haters) if (const auto* one = game->families()->person(id); one && one->alive() && who.size() < 3) who << one->name;
            if (!who.isEmpty()) line += " Hated by " + who.join(", ") + ".";
            out.prepend(line);
        }
        if (out.isEmpty()) out << "None. Whoever kills, maims or robs us of a masterpiece and gets away will be remembered here, and may return.";
        return out;
    }
};
