// Finds work that is waiting although nobody may do it, or nobody makes it his main work.
// Only reports. Nobody's numbers are changed.
#pragma once
#include "work_priorities.h"
#include "../../src/base/db.h"
#include "../../src/game/farmingmanager.h"
#include "../../src/game/job.h"
#include "../../src/game/jobmanager.h"
#include "../../src/game/squadtactics.h"
#include "../../src/game/workshop.h"
#include "../../src/game/workshopmanager.h"

struct WorkerCoverage {
    static constexpr int MainWork = WorkPriorities::Usual;   // 5 or higher counts as somebody's work
    static constexpr int First = 8;                          // hauling this high keeps a settler from everything else
    struct Report {
        QStringList nobody;   // skills with waiting work and no worker at all
        QStringList weak;     // only done when nothing else is left
        int haulersFirst = 0, settlers = 0;
        QString text() const {
            QStringList out;
            if (!nobody.isEmpty()) out << "Nobody does " + nobody.join(", ") + ", and work is waiting.";
            if (!weak.isEmpty()) out << "Nobody has " + weak.join(", ") + " at 5 or higher.";
            if (settlers >= 4 && 10 * haulersFirst > 4 * settlers)
                out << QString("%1 of %2 put hauling first. One or two in ten are enough.").arg(haulersFirst).arg(settlers);
            return out.join(" ");
        }
        bool operator==(const Report&) const = default;
    };

    // What there is to do right now, as skills.
    static QSet<QString> wanted(Game* game) {
        static const auto skillOf = [] {
            QHash<QString,QString> out;
            for (const auto& row : DB::selectRows("Crafts")) out.insert(row.value("ID").toString(),row.value("SkillID").toString());
            return out;
        }();
        QSet<QString> out;
        for (const auto& job : game->jm()->allJobs()) if (!job->isCanceled()) out.insert(job->requiredSkill());
        for (auto* shop : game->wsm()->workshops())
            for (const auto& order : shop->jobList()) if (!order.paused && !order.spare) out.insert(skillOf.value(order.craftID));
        if (game->fm()->countFarms()) out.insert("Farming");
        return out;
    }

    static Report check(Game* game, const WorkPriorities& work) {
        Report report;
        if (!game) return report;
        QMap<QString,int> best;
        for (auto* gnome : game->gm()->gnomes()) {
            // Whoever stands guard or trains does not work.
            if (gnome->isDead() || gnome->isOnMission() || game->tactics()->onDuty(gnome->id())) continue;
            ++report.settlers;
            const auto levels = work.planFor(gnome).levels;
            for (auto it = levels.begin(); it != levels.end(); ++it) best[it.key()] = qMax(best.value(it.key()),it.value());
            report.haulersFirst += levels.value("Hauling") >= First;
        }
        if (!report.settlers) return report;
        const auto needed = wanted(game);
        for (const auto& skill : WorkPriorities::skills()) {
            if (!needed.contains(skill)) continue;
            if (!best.value(skill)) report.nobody << name(skill);
            else if (best.value(skill) < MainWork) report.weak << name(skill);
        }
        return report;
    }

    // "AnimalHusbandry" reads better as "animal husbandry".
    static QString name(const QString& skill) {
        QString out;
        for (const auto c : skill) { if (c.isUpper() && !out.isEmpty()) out += ' '; out += c.toLower(); }
        return out;
    }
};
