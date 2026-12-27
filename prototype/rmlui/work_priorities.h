// Work importance per settler: 10 is done first, 1 last, 0 never. The numbers are
// turned into the ordered skill list the job system already uses.
#pragma once
#include "../../src/base/gamestate.h"
#include "../../src/game/game.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include <algorithm>

struct WorkPriorities {
    using Levels = QMap<QString,int>;
    struct Plan { QString job; Levels levels; };
    static constexpr int Highest = 10, Usual = 5, Spare = 3, MaxCustom = 5;

    QMap<unsigned int,Plan> plans; // Settlers without a plan keep the engine's order.
    QMap<QString,Levels> custom;

    static const QStringList& skills() {
        // Same order as the engine's default profession: ties are settled left to right,
        // so equal numbers behave like a settler without a plan.
        static const QStringList all{"Mining","Masonry","Stonecarving","Woodcutting","Carpentry","Woodcarving",
            "Smelting","Blacksmithing","Metalworking","WeaponCrafting","ArmorCrafting","Gemcutting","JewelryMaking",
            "Weaving","Tailoring","Dyeing","Pottery","Leatherworking","Bonecarving","Prospecting",
            "Tinkering","Machining","Engineering","Mechanic","AnimalHusbandry","Butchery","Fishing","Horticulture",
            "Farming","Cooking","Brewing","Construction","Hauling","Medic","GlassMaking"};
        return all;
    }

    // Each job leads with its own work and still helps elsewhere when that runs out.
    static Levels preset(const QString& job) {
        static const QMap<QString,Levels> leads{
            {"General",{}},
            {"Farmer",{{"Farming",10},{"Horticulture",9}}},
            {"Miner",{{"Mining",10},{"Prospecting",8}}},
            {"Woodcutter",{{"Woodcutting",10},{"Carpentry",9},{"Woodcarving",8}}},
            {"Builder",{{"Construction",10},{"Masonry",9},{"Stonecarving",8}}},
            {"Cook",{{"Cooking",10},{"Brewing",9}}},
            {"Hauler",{{"Hauling",10}}},
            {"Rancher",{{"AnimalHusbandry",10},{"Butchery",9},{"Fishing",8}}},
            {"Smith",{{"Smelting",10},{"Blacksmithing",10},{"Metalworking",9},{"WeaponCrafting",8},{"ArmorCrafting",8}}},
            {"Medic",{{"Medic",10},{"Tailoring",9},{"Weaving",8}}}};
        Levels out;
        if (!leads.contains(job)) return out;
        const auto lead = leads.value(job);
        for (const auto& id : skills()) out.insert(id,lead.isEmpty() ? Usual : lead.value(id,Spare));
        return out;
    }

    QStringList jobs() const {
        return QStringList{"General","Farmer","Miner","Woodcutter","Builder","Cook","Hauler","Rancher","Smith","Medic"} + custom.keys();
    }

    Plan planFor(Gnome* gnome) const {
        const auto order = gnome->skillPrios();
        if (plans.contains(gnome->id())) {
            // Plans saved before a column existed say nothing about it.
            auto plan = plans.value(gnome->id());
            for (const auto& id : skills()) if (!plan.levels.contains(id)) plan.levels.insert(id,order.contains(id) ? Usual : 0);
            return plan;
        }
        Plan plan{"Default",{}};
        for (const auto& id : skills()) plan.levels.insert(id,order.contains(id) ? Usual : 0);
        return plan;
    }

    // Highest number first, ties in column order. Skills outside the grid stay last.
    static QStringList ordered(const Levels& levels, const QStringList& previous) {
        QStringList list;
        for (const auto& id : skills() + previous)
            if (!list.contains(id) && (levels.contains(id) ? levels.value(id) > 0 : previous.contains(id))) list.append(id);
        std::stable_sort(list.begin(),list.end(),[&](const QString& a, const QString& b) {
            return levels.value(a,0) > levels.value(b,0);
        });
        return list;
    }

    void assign(Gnome* gnome, const Plan& plan) {
        const auto order = ordered(plan.levels,gnome->skillPrios());
        for (auto it = plan.levels.begin(); it != plan.levels.end(); ++it) gnome->setSkillActive(it.key(),it.value() > 0);
        gnome->setSkillPrios(order);
        plans[gnome->id()] = plan;
    }

    void setLevel(Game* game, Gnome* gnome, const QString& skill, int level) {
        auto plan = planFor(gnome);
        level = qBound(0,level,Highest);
        if (plan.levels.value(skill) == level) return;
        plan.levels[skill] = level;
        plan.job = "Personal";
        assign(gnome,plan);
        save(game);
    }

    void changeJob(Game* game, Gnome* gnome, int step) {
        const auto list = jobs();
        const int at = int(list.indexOf(planFor(gnome).job)), size = int(list.size());
        const auto job = list.at(at < 0 ? (step > 0 ? 0 : size - 1) : (at + step + size) % size);
        assign(gnome,{job,custom.contains(job) ? custom.value(job) : preset(job)});
        save(game);
    }

    // Returns what to tell the player.
    QString saveJob(Game* game, Gnome* gnome) {
        auto plan = planFor(gnome);
        for (int i = 1; i <= MaxCustom; ++i) {
            const auto name = QString("Custom %1").arg(i);
            if (custom.contains(name)) continue;
            custom.insert(name,plan.levels);
            plan.job = name;
            plans[gnome->id()] = plan;
            save(game);
            return "Saved as " + name + ". Give it to anyone with their job button.";
        }
        return "All five custom jobs are in use. Delete one first.";
    }

    // Settlers who had the job keep their numbers.
    QString forgetJob(Game* game, Gnome* gnome) {
        const auto job = planFor(gnome).job;
        if (!custom.remove(job)) return gnome->name() + " does not have a custom job.";
        for (auto& plan : plans) if (plan.job == job) plan.job = "Personal";
        save(game);
        return job + " deleted. Everyone who had it keeps their numbers.";
    }

    static QString meaning(int level) {
        return level == 0 ? "never" : level == Highest ? "10, before anything else" : QString("%1 of 10").arg(level);
    }

    static QVariantMap pack(const Levels& levels) {
        QVariantMap out;
        for (auto it = levels.begin(); it != levels.end(); ++it) out.insert(it.key(),it.value());
        return out;
    }

    static Levels unpack(const QVariant& in) {
        Levels out;
        const auto map = in.toMap();
        for (auto it = map.begin(); it != map.end(); ++it)
            if (skills().contains(it.key())) out.insert(it.key(),qBound(0,it.value().toInt(),Highest));
        return out;
    }

    void save(Game* game) {
        QVariantMap people, jobsOut;
        for (auto* gnome : game->gm()->gnomes())
            if (plans.contains(gnome->id())) {
                const auto& plan = plans[gnome->id()];
                people.insert(QString::number(gnome->id()),QVariantMap{{"Job",plan.job},{"Levels",pack(plan.levels)}});
            }
        for (auto it = custom.begin(); it != custom.end(); ++it) jobsOut.insert(it.key(),pack(it.value()));
        GameState::colonyPlan.insert("Work",QVariantMap{{"Settlers",people},{"Jobs",jobsOut}});
    }

    // Everyone's numbers in one go, to try something else and come back.
    static bool hasKept() { return !GameState::colonyPlan.value("WorkKept").toMap().isEmpty(); }

    QString keepAll(Game* game) const {
        QVariantMap people;
        for (auto* gnome : game->gm()->gnomes()) {
            const auto plan = planFor(gnome);
            people.insert(QString::number(gnome->id()),QVariantMap{{"Job",plan.job},{"Levels",pack(plan.levels)}});
        }
        GameState::colonyPlan.insert("WorkKept",people);
        return QString("Saved the numbers of %1 settlers.").arg(people.size());
    }

    // Settlers who came later keep what they have.
    QString bringBack(Game* game) {
        const auto people = GameState::colonyPlan.value("WorkKept").toMap();
        int count = 0;
        for (auto* gnome : game->gm()->gnomes()) {
            const auto kept = people.value(QString::number(gnome->id())).toMap();
            if (kept.isEmpty()) continue;
            assign(gnome,{kept.value("Job").toString(),unpack(kept.value("Levels"))});
            ++count;
        }
        save(game);
        return count ? QString("Brought back the numbers of %1 settlers.").arg(count) : QString("Save everyone's numbers first.");
    }

    // The engine saves each settler's order itself. This restores the numbers behind it.
    void restore() {
        *this = {};
        const auto in = GameState::colonyPlan.value("Work").toMap();
        const auto people = in.value("Settlers").toMap(), jobsIn = in.value("Jobs").toMap();
        for (auto it = people.begin(); it != people.end(); ++it)
            plans.insert(it.key().toUInt(),{it.value().toMap().value("Job").toString(),unpack(it.value().toMap().value("Levels"))});
        for (auto it = jobsIn.begin(); it != jobsIn.end(); ++it) custom.insert(it.key(),unpack(it.value()));
    }
};
