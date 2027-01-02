// The families of the colony: who lives here, one person with the family tree, and what the children learn.
#pragma once
#include "../../src/game/families.h"
#include "../../src/game/game.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/room.h"
#include "../../src/game/roommanager.h"

#include <functional>
#include <string>

struct FamilyBoard {
    using Button = std::function<std::string(const std::string& id, const QString& text, bool chosen)>;
    unsigned int person = 0, master = 0;

    static QString years(const Families& all, const Person& one) {
        const int age = int(all.age(one));
        return one.died ? QString("lived %1 years").arg(age) : age < 1 ? QString("newborn") : QString::number(age);
    }

    static QString status(Game* game) {
        auto* all = game->families();
        int couples = 0, young = 0;
        for (const auto& one : all->people()) if (one.alive()) { couples += one.partner > one.id; young += !all->adult(one.id); }
        QString out = QString("%1, %2.").arg(couples == 1 ? QString("1 couple") : QString("%1 couples").arg(couples)).arg(young == 1 ? QString("1 child") : QString("%1 children").arg(young));
        if (all->children && couples && !all->room()) out += " Couples wait with children until there are more fields or food.";
        for (auto* room : game->rm()->allRooms()) if (const auto lacks = Families::lacks(room); !lacks.isEmpty()) out += " The " + room->name().toLower() + " still needs " + lacks + ".";
        return out;
    }

    std::string list(Game* game, const Button& button) const {
        std::string out;
        auto* all = game->families();
        auto people = game->gm()->gnomes();
        // Families stand together, the oldest first.
        std::stable_sort(people.begin(), people.end(), [&](const Gnome* a, const Gnome* b) {
            const auto *x = all->person(a->id()), *y = all->person(b->id());
            return !x || !y ? a->id() < b->id() : x->family != y->family ? x->family < y->family : x->born < y->born;
        });
        for (const auto* gnome : people) if (const auto* one = all->person(gnome->id()))
            out += button("family_see_" + std::to_string(one->id), all->fullName(one->id) + ", " + years(*all, *one), one->id == person);
        return out;
    }

    QString text(Game* game) const {
        auto* all = game->families();
        const auto* one = all->person(person);
        if (!one) return "Click a settler here or on the map.";
        QStringList out;
        const auto stage = all->stage(person);
        QString first = one->died ? QString("%1, %2. %3.").arg(all->fullName(person), years(*all, *one), QString(one->cause).replace(0, 1, one->cause.left(1).toUpper()))
            : QString("%1, %2, %3.").arg(all->fullName(person), years(*all, *one), Families::stageName(stage));
        if (!one->maiden.isEmpty()) first += " Born " + one->maiden + ".";
        out << first;
        if (const auto from = all->lineage(person); !from.isEmpty()) out << QString(from).replace(0, 1, from.left(1).toUpper()) + ".";
        if (!one->craft.isEmpty()) out << "Best at " + Families::craftName(one->craft) + ".";
        if (const auto title = all->title(person); !title.isEmpty()) out << "Of " + title + ".";
        if (one->due) out << "Expecting a child.";
        if (!one->died && stage == Families::Baby) out << (one->care >= 50 ? "Well looked after." : one->care > 0 ? "Will need somebody soon." : "Nobody looks after this baby!") + QString(one->crib.isZero() ? " Carried around, for want of a crib." : "");
        if (!one->died && stage > Families::Baby && stage < Families::Adult) {
            if (stage == Families::Child) out << QString("Goes to the preschool, if there is one. Learns a craft from the age of %1.").arg(Ages::Youth);
            if (stage == Families::Youth || one->path != Families::Parents) out << (one->path == Families::School ? QString("Goes to school.") : one->path == Families::Apprentice ? "Apprentice of " + all->fullName(one->master) + "." : QString("Learns the craft of the parents."));
        }
        return out.join("\n");
    }

    // The tree around this person. Every name opens that person.
    std::string tree(Game* game, const Button& button) const {
        auto* all = game->families();
        const auto* one = all->person(person);
        if (!one) return {};
        std::string out;
        const auto add = [&](const QString& what, unsigned int id) {
            if (const auto* other = all->person(id)) out += button("family_see_" + std::to_string(id), what + ": " + all->fullName(id) + (other->died ? ", dead" : ", " + years(*all, *other)), false);
        };
        for (auto parent : {one->mother, one->father}) if (const auto* p = all->person(parent)) for (auto id : {p->mother, p->father}) if (const auto* old = all->person(id)) add(old->male ? "Grandfather" : "Grandmother", id);
        add("Mother", one->mother);
        add("Father", one->father);
        add(all->person(one->partner) && all->person(one->partner)->male ? "Husband" : "Wife", one->partner);
        QSet<unsigned int> siblings;
        for (auto parent : {one->mother, one->father}) for (auto id : all->childrenOf(parent)) if (id != person && !siblings.contains(id)) { siblings << id; add(all->person(id)->male ? "Brother" : "Sister", id); }
        for (auto id : all->childrenOf(person)) {
            add(all->person(id)->male ? "Son" : "Daughter", id);
            for (auto grand : all->childrenOf(id)) add(all->person(grand)->male ? "Grandson" : "Granddaughter", grand);
        }
        return out;
    }

    bool learns(Game* game) const {
        const auto* one = game->families()->person(person);
        return one && one->alive() && !game->families()->adult(person);
    }

    // The masters a child could have, the most skilled of each craft.
    static QList<unsigned int> masters(Game* game) {
        QMap<QString, Gnome*> best;
        for (auto* gnome : game->gm()->gnomes()) if (const auto* one = game->families()->person(gnome->id()); one && game->families()->adult(one->id) && !one->craft.isEmpty())
            if (auto& now = best[one->craft]; !now || now->getSkillXP(one->craft) < gnome->getSkillXP(one->craft)) now = gnome;
        QList<unsigned int> out;
        for (auto* gnome : best) out << gnome->id();
        return out;
    }

    QString act(Game* game, const std::string& id) {
        auto* all = game->families();
        if (id.rfind("family_see_", 0) == 0) { person = QString::fromStdString(id.substr(11)).toUInt(); return {}; }
        if (id == "family_children") { all->children = !all->children; return all->children ? "Couples may have children." : "No more children for now."; }
        if (id == "family_parents") return all->setPath(person, Families::Parents);
        if (id == "family_school") return all->setPath(person, Families::School);
        if (id == "family_master") {
            const auto list = masters(game);
            if (list.isEmpty()) return "Nobody here knows a craft well enough.";
            const auto* one = all->person(person);
            return all->setPath(person, Families::Apprentice, list.at((list.indexOf(one ? one->master : 0) + 1) % list.size()));
        }
        return {};
    }
};
