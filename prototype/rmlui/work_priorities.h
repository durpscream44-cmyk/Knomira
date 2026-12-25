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
    unsigned int settler = 0;
    QString skill = "Farming", message;

    static const QStringList& skills() {
        static const QStringList all{"Farming","Horticulture","Cooking","Brewing","Hauling","Construction","Mining",
            "Woodcutting","Carpentry","Woodcarving","Masonry","Stonecarving","AnimalHusbandry","Butchery","Fishing",
            "Smelting","Blacksmithing","Metalworking","WeaponCrafting","ArmorCrafting","Gemcutting","JewelryMaking",
            "GlassMaking","Weaving","Tailoring","Dyeing","Pottery","Leatherworking","Bonecarving","Prospecting",
            "Tinkering","Machining","Engineering","Mechanic"};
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
            {"Smith",{{"Smelting",10},{"Blacksmithing",10},{"Metalworking",9},{"WeaponCrafting",8},{"ArmorCrafting",8}}}};
        Levels out;
        if (!leads.contains(job)) return out;
        const auto lead = leads.value(job);
        for (const auto& id : skills()) out.insert(id,lead.isEmpty() ? Usual : lead.value(id,Spare));
        return out;
    }

    QStringList jobs() const {
        return QStringList{"General","Farmer","Miner","Woodcutter","Builder","Cook","Hauler","Rancher","Smith"} + custom.keys();
    }

    Plan planFor(Gnome* gnome) const {
        if (plans.contains(gnome->id())) return plans.value(gnome->id());
        Plan plan{"Default",{}};
        const auto order = gnome->skillPrios();
        for (const auto& id : skills()) plan.levels.insert(id,order.contains(id) ? Usual : 0);
        return plan;
    }

    // Highest number first. Equal numbers keep the order the settler already had.
    static QStringList ordered(const Levels& levels, const QStringList& previous) {
        QStringList list;
        for (const auto& id : previous + skills())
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

    Gnome* selected(Game* game) {
        if (!game || game->gm()->gnomes().isEmpty()) return nullptr;
        for (auto* gnome : game->gm()->gnomes()) if (gnome->id() == settler) return gnome;
        auto* first = game->gm()->gnomes().first();
        settler = first->id();
        return first;
    }

    void act(Game* game, const std::string& action) {
        auto* gnome = selected(game);
        if (!gnome) return;
        message.clear();
        const auto& crew = game->gm()->gnomes();
        const int at = int(crew.indexOf(gnome)), step = action.find("next") != std::string::npos ? 1 : -1;
        const auto cycle = [](int from, int by, int size) { return (from + by + size) % size; };
        if (action == "work_prev" || action == "work_next") {
            settler = crew.at(cycle(at,step,int(crew.size())))->id();
            return;
        }
        if (action == "work_skill_prev" || action == "work_skill_next") {
            skill = skills().at(cycle(int(skills().indexOf(skill)),step,int(skills().size())));
            return;
        }
        auto plan = planFor(gnome);
        if (action == "work_job") {
            const auto list = jobs();
            plan.job = list.at((int(list.indexOf(plan.job)) + 1) % list.size());
            plan.levels = custom.contains(plan.job) ? custom.value(plan.job) : preset(plan.job);
            assign(gnome,plan);
        } else if (action == "work_less" || action == "work_more") {
            plan.levels[skill] = qBound(0,plan.levels.value(skill) + (action == "work_more" ? 1 : -1),Highest);
            if (plan.job != "Personal") plan.job = "Personal";
            assign(gnome,plan);
        } else if (action == "work_save_job") {
            QString name;
            for (int i = 1; i <= MaxCustom && name.isEmpty(); ++i)
                if (const auto id = QString("Custom %1").arg(i); !custom.contains(id)) name = id;
            if (name.isEmpty()) { message = "All five custom jobs are in use."; return; }
            custom.insert(name,plan.levels);
            plan.job = name;
            plans[gnome->id()] = plan;
            message = "Saved as " + name + ". Give it to anyone with Change job.";
        }
        save(game);
    }

    // Short enough for the panel: what comes first and what is switched off.
    static QString summary(const Levels& levels) {
        QStringList first, never;
        for (int level = Highest; level > Usual && first.size() < 4; --level)
            for (const auto& id : skills())
                if (levels.value(id) == level && first.size() < 4) first.append(QString("%1 %2").arg(id).arg(level));
        for (const auto& id : skills()) if (!levels.value(id)) never.append(id);
        QString text = first.isEmpty() ? "No work stands out." : "First: " + first.join(", ") + ".";
        if (!never.isEmpty()) text += never.size() > 4 ? QString(" Never: %1 kinds.").arg(never.size()) : " Never: " + never.join(", ") + ".";
        return text;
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
