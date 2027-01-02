// "Call everyone home and close the gates." Uses only existing player systems:
// the alarm recall, ordinary wall orders at tiles the player marks, and deconstruction.
#pragma once
#include "../../src/base/gamestate.h"
#include "../../src/base/logger.h"
#include "../../src/base/selection.h"
#include "../../src/base/global.h"
#include "../../src/base/util.h"
#include "../../src/game/creaturemanager.h"
#include "../../src/game/eventmanager.h"
#include "../../src/game/game.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/inventory.h"
#include "../../src/game/job.h"
#include "../../src/game/jobmanager.h"
#include "../../src/game/plant.h"
#include "../../src/game/room.h"
#include "../../src/game/roommanager.h"
#include "../../src/game/siege.h"
#include "../../src/game/squadtactics.h"
#include "../../src/game/stockpile.h"
#include "../../src/game/stockpilemanager.h"
#include "../../src/game/workshopmanager.h"
#include "../../src/game/world.h"
#include <QHash>
#include <QQueue>
#include <QSet>

struct ColonyShelter {
    enum class Phase { Open, Recall, Closing, Closed, Admitting, Opening };
    QList<Position> gates;
    Phase phase = Phase::Open;
    QString status = "Mark a gate in your wall to use the shelter.";
    quint64 nextCheck = 0, strandedSince = 0, recallSince = 0;
    int admissions = 0;

    // Raids. The game schedules each raid days ahead, so arrivals are known.
    static constexpr int WarnHours = 12;
    bool automatic = false;  // close for raids and open again afterwards
    bool closedForRaid = false, held = false;  // held: the player opened during a raid
    int raiders = 0, leaving = 0;
    quint64 raidTick = 0, warnedTick = 0, nextWatch = 0;
    QString warning;

    // Ground enclosed when the wall was last whole, used to find a new gap.
    QSet<unsigned int> area;
    quint64 nextPatrol = 0;
    QSet<unsigned int> obstructed;   // gates with something on them no wall can be built over

    bool active() const { return phase != Phase::Open && phase != Phase::Opening; }

    void save() const {
        QVariantList tiles;
        for (const auto& gate : gates) tiles.append(gate.toString());
        GameState::colonyPlan.insert("Gates", tiles);
        GameState::colonyPlan.insert("ShelterPhase", int(phase));
        GameState::colonyPlan.insert("ShelterAuto", automatic);
        GameState::colonyPlan.insert("ShelterForRaid", closedForRaid);
        GameState::colonyPlan.insert("ShelterHeld", held);
    }

    void restore() {
        *this = {};
        for (const auto& tile : GameState::colonyPlan.value("Gates").toList()) gates.append(Position(tile.toString()));
        phase = Phase(qBound(0, GameState::colonyPlan.value("ShelterPhase").toInt(), int(Phase::Opening)));
        automatic = GameState::colonyPlan.value("ShelterAuto").toBool();
        closedForRaid = GameState::colonyPlan.value("ShelterForRaid").toBool();
        held = GameState::colonyPlan.value("ShelterHeld").toBool();
        if (gates.isEmpty()) phase = Phase::Open;
        else status = active() ? "Shelter restored." : "Gates ready.";
        // Nothing else in this shell can end an alarm, so never load into a stuck one.
        if (phase != Phase::Recall && GameState::alarm) stand(0);
    }

    // Marks an open tile as a gate, or removes the mark.
    void toggleGate(Game* game, Position tile) {
        if (!game || tile.isZero()) { status = "Select a tile first."; return; }
        if (phase != Phase::Open) { status = "Open the gates before changing them."; return; }
        if (gates.removeAll(tile)) status = QString("Gate removed. %1 marked.").arg(gates.size());
        else if (!game->w()->isWalkableGnome(tile) || game->rm()->getRoomAtPos(tile) || game->wsm()->workshopAt(tile) ||
                 (game->w()->getTile(tile).flags & (TileFlag::TF_STOCKPILE + TileFlag::TF_GROVE + TileFlag::TF_FARM + TileFlag::TF_NOPASS)))
            status = "A gate must be an open walkway, not part of a stockpile, farm or room.";
        else {
            gates.append(tile);
            status = QString("%1 gates marked.").arg(gates.size());
            if (clearPlant(game, tile)) status += " A plant there will be removed.";
        }
        area.clear();
        nextPatrol = 0;
        save();
    }

    // The player's button. Their choice wins over the automatic one until the raid is over.
    void toggle(Game* game) {
        if (!game) return;
        closedForRaid = false;
        held = active() && danger();
        if (active()) open();
        else close(game);
        save();
    }

    void toggleAutomatic() {
        automatic = !automatic;
        held = false;
        save();
    }

    // Raiders on the map, or close enough that settlers should stay near home.
    bool danger() const { return raiders || warningHours() > 0; }

    // Hours until a raid that is close enough to warn about, otherwise 0.
    int warningHours() const {
        const quint64 hour = Global::util->ticksPerMinute * Global::util->minutesPerHour;
        if (!raidTick) return 0;
        if (raidTick <= GameState::tick) return 1;  // landing this very moment
        if (raidTick - GameState::tick > WarnHours * hour) return 0;
        return int((raidTick - GameState::tick + hour - 1) / hour);
    }

    void watch(Game* game) {
        if (!game || GameState::tick < nextWatch) return;
        nextWatch = GameState::tick + 60;
        raiders = leaving = 0;
        for (auto* monster : game->cm()->monsters()) {
            if (!monster->isRaider() || monster->isDead()) continue;
            ++raiders;
            leaving += monster->isLeaving();
        }
        raidTick = game->em()->nextRaid();
        patrol(game);
        const int hours = warningHours();
        const auto in = QString("%1 %2").arg(hours).arg(hours == 1 ? "hour" : "hours");
        if (raiders) {
            warning = leaving == raiders ? QString("%1 raiders are leaving.").arg(raiders)
                                         : QString("Raid! %1 raiders on the map.").arg(raiders);
            if (game->siege()->battering()) warning += QString(" They are breaking in at %1 %2, %3% of it still stands.").arg(game->siege()->target().x).arg(game->siege()->target().y).arg(game->siege()->strength(game->siege()->target()));
            if (hours) warning += QString(" More in about %1.").arg(in);
        } else warning = hours ? QString("Raiders will arrive in about %1.").arg(in) : QString();
        if (hours && warnedTick != raidTick) {
            warnedTick = raidTick;
            Global::logger().log(LogType::RAID, QString("Scouts saw raiders. They will arrive in about %1.").arg(in), 0);
        }

        if (!danger()) {
            const bool changed = held || closedForRaid;
            if (closedForRaid && active()) open();
            held = closedForRaid = false;
            if (changed) save();
        } else if (automatic && !held && !active() && close(game)) {
            closedForRaid = true;
            save();
        }
    }

    void update(Game* game) {
        watch(game);
        if (!game || phase == Phase::Open || GameState::tick < nextCheck) return;
        nextCheck = GameState::tick + 60;
        const auto before = phase;
        step(game);
        keepIndoors(game);
        if (phase != before) save();
    }

    // Empty when the shelter can be used, otherwise what the player should fix.
    QString check(Game* game) const {
        if (gates.isEmpty()) return "Mark a gate in your wall first.";
        const auto start = home(game);
        if (start.isZero()) return "Build a dorm first. It is the meeting place.";
        bool leak = false;
        inside(game, start, leak);
        if (leak) {
            const auto hole = opening(game);
            return hole.isZero() ? QString("There are other openings in your wall.")
                : QString("There is another opening at %1 %2. Wall it up or mark it as a gate.").arg(hole.x).arg(hole.y);
        }
        const int open = openGates(game);
        if (open > material(game, "Block").second && open > material(game, "Plank").second)
            return QString("Needs %1 matching blocks or planks to close the gates.").arg(open);
        return {};
    }

    // A pile, bench, field or room laid over a gate would keep it from closing. Better known before the raid.
    void clearGates(Game* game) {
        for (auto gate : gates) {
            if (game->spm()->getStockpileAtPos(gate)) {
                game->spm()->removeTile(gate);
                say(QString("Took the gate at %1 %2 out of a stockpile. It could not have been closed.").arg(gate.x).arg(gate.y));
            }
            const bool stuck = game->w()->isWalkableGnome(gate) && (game->wsm()->workshopAt(gate) || game->rm()->getRoomAtPos(gate) || (game->w()->getTile(gate).flags & (TileFlag::TF_GROVE + TileFlag::TF_FARM)));
            if (!stuck) obstructed.remove(gate.toInt());
            else if (!obstructed.contains(gate.toInt())) {
                obstructed.insert(gate.toInt());
                say(QString("The gate at %1 %2 cannot be closed: something was built or planted on it. Clear it, or raiders walk in.").arg(gate.x).arg(gate.y));
            }
        }
    }

    static Position homeTile(Game* game) { return home(game); }

    // Everything a settler at home can reach without a gate.
    QSet<unsigned int> sheltered(Game* game, bool& leak) const { return inside(game, home(game), leak); }

    // Always the same tile of the dorm, to measure distances from. Zero without a dorm.
    static Position anchor(Game* game) {
        auto* room = homeRoom(game);
        return room && !room->getFields().isEmpty() ? room->getFields().first()->pos : Position();
    }

    // Where the colony is: its dorm, or a settler while there is none. Zero without either.
    static Position base(Game* game) {
        if (const auto dorm = home(game); !dorm.isZero()) return dorm;
        for (const auto* gnome : game->gm()->gnomes()) if (!gnome->isDead()) return gnome->getPos();
        return Position();
    }

    // Ground inside a wall whose only openings are gates, without the lanes next to them. Empty without such a wall.
    QSet<unsigned int> homeGround(Game* game) const {
        const auto start = home(game);
        if (gates.isEmpty() || start.isZero()) return {};
        bool leak = false;
        auto ground = inside(game, start, leak);
        if (leak) return {};
        for (const auto& gate : gates) for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x)
            if (const Position at(gate.x + x, gate.y + y, gate.z); at.valid()) ground.remove(at.toInt());
        return ground;
    }

    // The one tile that still lets walkers out besides the gates. Zero when there is none or more than one.
    Position opening(Game* game) const {
        const auto start = home(game);
        if (gates.isEmpty() || start.isZero()) return Position();
        const auto edge = [](const Position& at) {
            return at.x <= 1 || at.y <= 1 || at.x >= Global::dimX - 2 || at.y >= Global::dimY - 2;
        };
        const auto next = [&](const Position& at) {
            QList<Position> tiles;
            for (const auto& to : game->w()->connectedNeighbors(at))
                if (!gates.contains(to) && game->w()->isWalkableGnome(to)) tiles.append(to);
            return tiles;
        };
        // The shortest way out.
        QHash<unsigned int, Position> from{{start.toInt(), start}};
        QQueue<Position> queue;
        queue.enqueue(start);
        QList<Position> way;
        while (!queue.isEmpty() && way.isEmpty()) {
            const auto at = queue.dequeue();
            if (edge(at)) for (auto step = at; way.prepend(step), !(step == start);) step = from.value(step.toInt());
            else for (const auto& to : next(at)) if (!from.contains(to.toInt())) {
                from.insert(to.toInt(), at);
                queue.enqueue(to);
            }
        }
        // Follow it and look for detours. A tile no detour gets around is a bottleneck. The tiles just before and
        // after a hole are bottlenecks too, so take the narrowest one.
        queue.clear();
        QHash<unsigned int, int> onWay;
        for (int i = 0; i < way.size(); ++i) onWay.insert(way[i].toInt(), i);
        QSet<unsigned int> seen;
        Position hole;
        int reach = 0, narrowest = 9;
        for (int i = 0; i + 1 < way.size() && reach < way.size(); ++i) {
            queue.enqueue(way[i]);
            while (!queue.isEmpty()) {
                const auto at = queue.dequeue();
                if (edge(at)) reach = int(way.size());
                for (const auto& to : next(at)) {
                    if (onWay.contains(to.toInt())) reach = qMax(reach, onWay.value(to.toInt()));
                    else if (!seen.contains(to.toInt())) { seen.insert(to.toInt()); queue.enqueue(to); }
                }
            }
            if (reach != i + 1 || edge(way[i + 1])) continue;
            const int width = int(next(way[i + 1]).size());
            if (width <= narrowest) { hole = way[i + 1]; narrowest = width; }
        }
        return hole;
    }

private:
    mutable Position breach;  // first tile the last search reached beyond the known area

    void open() {
        stand(0);
        phase = Phase::Opening;
        nextCheck = 0;
        say("Opening the gates.");
    }

    bool close(Game* game) {
        const auto problem = check(game);
        if (!problem.isEmpty()) { status = problem; return false; }
        begin(game);
        nextCheck = 0;
        say("Everyone is called home.");
        return true;
    }

    void say(const QString& text) {
        status = text;
        Global::logger().log(LogType::COLONY, "Shelter: " + text, 0);
    }

    static void stand(unsigned int room) {
        GameState::alarm = room ? 2 : 0;
        GameState::alarmRoomID = room;
    }

    static Room* homeRoom(Game* game) {
        for (auto id : game->rm()->getDorms())
            if (auto* room = game->rm()->getRoom(id)) return room;
        return nullptr;
    }

    static Position home(Game* game) {
        auto* room = homeRoom(game);
        for (int i = 0; room && i < 50; ++i) {
            const auto tile = room->randomTilePos();
            if (!tile.isZero() && game->w()->isWalkableGnome(tile)) return tile;
        }
        return Position();
    }

    // Ground reachable from home without passing a gate. Leaks when it meets the map edge.
    QSet<unsigned int> inside(Game* game, Position start, bool& leak) const {
        QSet<unsigned int> blocked, found{start.toInt()};
        for (const auto& gate : gates) blocked.insert(gate.toInt());
        QQueue<Position> next;
        next.enqueue(start);
        leak = false;
        breach = Position();
        while (!next.isEmpty()) {
            const auto at = next.dequeue();
            if (breach.isZero() && !area.contains(at.toInt())) breach = at;
            if (at.x <= 1 || at.y <= 1 || at.x >= Global::dimX - 2 || at.y >= Global::dimY - 2) { leak = true; continue; }
            for (const auto& to : game->w()->connectedNeighbors(at))
                if (!found.contains(to.toInt()) && !blocked.contains(to.toInt()) && game->w()->isWalkableGnome(to)) {
                    found.insert(to.toInt());
                    next.enqueue(to);
                }
        }
        return found;
    }

    // A tree in the wall line can fall, or a wall can be taken down. Close the new gap with the gates.
    void patrol(Game* game) {
        if (gates.isEmpty() || GameState::tick < nextPatrol) return;
        nextPatrol = GameState::tick + 600;
        if (phase == Phase::Open) clearGates(game);
        const auto start = home(game);
        if (start.isZero()) return;
        const auto before = gates;
        for (int i = 0; i <= 8; ++i) {
            bool leak = false;
            const auto found = inside(game, start, leak);
            if (!leak) {
                area = found;
                if (phase == Phase::Open) for (const auto& gate : gates) clearPlant(game, gate);
                if (gates.size() == before.size()) return;
                say(QString("Found a new opening in your wall at %1. It is now a gate.").arg(gates.last().toString()));
                save();
                return;
            }
            if (area.isEmpty() || breach.isZero()) break;
            gates.append(breach);
        }
        gates = before;
    }

    // Gates someone can walk through from home. One blocked by a tree or a workshop needs no wall.
    QList<Position> exits(Game* game) const {
        QList<Position> open;
        const auto start = home(game);
        if (start.isZero()) return open;
        bool leak = false;
        const auto safe = inside(game, start, leak);
        for (const auto& gate : gates) {
            if (!game->w()->isWalkableGnome(gate)) continue;
            for (const auto& to : game->w()->connectedNeighbors(gate))
                if (safe.contains(to.toInt())) { open.append(gate); break; }
        }
        return open;
    }

    int openGates(Game* game) const { return int(exits(game).size()); }

    static QPair<QString,int> material(Game* game, const QString& item, const QSet<unsigned int>& area = {}) {
        if (!area.isEmpty()) {
            QPair<QString,int> most{{}, 0};
            QMap<QString,int> found;
            for (const auto& one : game->inv()->allItems()) if (one.itemSID() == item && one.isFree() && area.contains(one.getPos().toInt())) ++found[one.materialSID()];
            for (auto it = found.begin(); it != found.end(); ++it) if (it.value() > most.second) most = {it.key(), it.value()};
            return most;
        }
        QPair<QString,int> best{{}, 0};
        const auto counts = game->inv()->materialCountsForItem(item);
        for (auto it = counts.begin(); it != counts.end(); ++it)
            if (it.key() != "any" && it.value() > best.second) best = {it.key(), it.value()};
        return best;
    }

    // Keep the player's own selection tool from being left in a half-finished state.
    static bool order(const QString& action, Position tile, const QString& item = {}, const QString& mat = {}) {
        Global::sel->clear();
        Global::sel->setAction(action);
        if (!item.isEmpty()) {
            Global::sel->setItemID(item);
            Global::sel->setMaterials({mat});
        }
        Global::sel->updateSelection(tile, false, false);
        const auto& tiles = Global::sel->getSelection();
        bool placed = !tiles.isEmpty() && tiles.first().second;
        if (placed && !Global::sel->leftClick(tile, false, false)) {
            Global::sel->updateSelection(tile, false, false);
            placed = Global::sel->leftClick(tile, false, false);
        }
        Global::sel->clear();
        return placed;
    }

    // Walkers pass through a small plant, but no wall can stand on it.
    static bool clearPlant(Game* game, Position tile) {
        auto plant = game->w()->plants().find(tile.toInt());
        return plant != game->w()->plants().end() && plant->isPlant() && game->jm()->getJobAtPos(tile).isNull() &&
               order("RemovePlant", tile);
    }

    static void urgent(Game* game, Position tile) {
        for (int i = 0; i < 9; ++i) game->jm()->raisePrio(tile);
    }

    // Whoever closes a gate must stand indoors, or they would shut themselves out.
    void buildFromInside(Game* game, Position gate) const {
        const auto job = game->jm()->getJobAtPos(gate);
        const auto start = home(game);
        if (job.isNull() || start.isZero()) return;
        bool leak = false;
        const auto safe = inside(game, start, leak);
        QList<Position> spots;
        for (const auto& offset : job->origWorkPosOffsets())
            if (safe.contains((gate + offset).toInt())) spots.append(offset);
        if (spots.isEmpty()) return;
        job->setOrigWorkPosOffsets(spots);
        job->clearPossibleWorkPositions();
    }

    // While gates are being closed nobody may walk out through one. Coming in is fine.
    void keepIndoors(Game* game) const {
        QSet<QPair<unsigned int, unsigned int>> steps;
        QSet<unsigned int> sites, area;
        if (phase == Phase::Closing) {
            bool leak = false;
            const auto start = home(game);
            if (!start.isZero()) {
                const auto safe = inside(game, start, leak);
                // A block lying outside is out of reach now, even if it is the nearest.
                for (const auto& gate : gates) { sites.insert(gate.toInt()); area.insert(gate.toInt()); }
                area += safe;
                for (const auto& gate : gates)
                    for (const auto& to : game->w()->connectedNeighbors(gate))
                        if (!safe.contains(to.toInt()) && !gates.contains(to)) steps.insert({gate.toInt(), to.toInt()});
                        else if (safe.contains(to.toInt())) {
                            // Whoever has something to do outside would wait in the opening. Only the builder may stand there.
                            const auto job = game->jm()->getJobAtPos(gate);
                            Position here = gate;
                            for (auto* gnome : game->gm()->gnomesAtPosition(here))
                                if (!gnome->isDead() && !gnome->isOnMission() && !builds(game, job, gnome->id())) gnome->forceMove(to);
                        }
            }
        }
        game->gm()->setBlockedSteps(steps);
        game->jm()->setSheltered(sites, area);
    }

    // Whether somebody builds this or brings the material for it.
    static bool builds(Game* game, const QSharedPointer<Job>& job, unsigned int gnome) {
        if (job.isNull()) return false;
        if (job->workedBy() == gnome) return true;
        for (auto id : job->haulSubJobs()) {
            const auto haul = game->jm()->getJob(id);
            if (haul && haul->workedBy() == gnome) return true;
        }
        return false;
    }

    bool besieged() const { return raiders > leaving; }

    void begin(Game* game) {
        phase = Phase::Recall;
        strandedSince = 0;
        recallSince = GameState::tick;
        if (auto* room = homeRoom(game)) stand(room->id());
    }

    // Settlers not standing on sheltered ground, and the gate nearest to one of them.
    int away(Game* game, bool& leak, Position& nearest) const {
        const auto start = home(game);
        if (start.isZero()) { leak = true; return 0; }
        const auto safe = inside(game, start, leak);
        int count = 0;
        for (const auto& gnome : game->gm()->gnomes()) {
            // Squads with a post of their own are not waited for.
            if (gnome->isOnMission() || gnome->isDead() || game->tactics()->onDuty(gnome->id()) || safe.contains(gnome->getPos().toInt())) continue;
            ++count;
            for (const auto& gate : gates)
                if (nearest.isZero() || gate.distSquare(gnome->getPos()) < nearest.distSquare(gnome->getPos())) nearest = gate;
        }
        return count;
    }

    void step(Game* game) {
        bool leak = false;
        Position nearest;
        const int out = phase == Phase::Opening ? 0 : away(game, leak, nearest);
        switch (phase) {
        case Phase::Open: break;
        case Phase::Recall:
            if (leak) { stand(0); phase = Phase::Open; say("Stopped. There is another opening in your wall."); break; }
            if (out && !openGates(game)) {
                // Nobody can come in until a gate opens, and settlers called home cannot open one.
                stand(0);
                phase = Phase::Closed;
                break;
            }
            if (out && !(besieged() && GameState::tick - recallSince >= 600)) {
                status = QString("Waiting for %1 to get home.").arg(out);
                break;
            }
            stand(0);
            phase = Phase::Closing;
            say(out ? QString("Raiders are here. Closing the gates with %1 still outside.").arg(out)
                    : QString("Everyone is home. Closing the gates."));
            Q_FALLTHROUGH();
        case Phase::Closing: {
            const auto ways = exits(game);
            int open = 0, blocked = 0;
            QString where;
            for (const auto& gate : gates) {
                const auto job = game->jm()->getJobAtPos(gate);
                if (!ways.contains(gate)) {
                    // Withdraw an opening order that has not been carried out yet.
                    if (!job.isNull() && job->type() == "Deconstruct") game->jm()->cancelJob(gate);
                    continue;
                }
                ++open;
                if (!game->jm()->getJobAtPos(gate).isNull()) continue;
                if (clearPlant(game, gate)) { urgent(game, gate); continue; }
                bool hole = false;
                const auto safe = inside(game, home(game), hole);
                const auto block = material(game, "Block", safe), plank = material(game, "Plank", safe);
                const bool stone = block.second > 0;
                if ((stone || plank.second > 0) &&
                    order("BuildWall", gate, stone ? "BlockWall" : "PlankWall", stone ? block.first : plank.first))
                {
                    buildFromInside(game, gate);
                    urgent(game, gate);
                }
                else {
                    ++blocked;
                    where += QString(" %1 %2,").arg(gate.x).arg(gate.y);
                }
            }
            if (!open) { phase = Phase::Closed; strandedSince = 0; say("Gates closed."); }
            else status = blocked ? QString("Cannot wall the gate at%1. Check blocks and planks inside the wall, or what stands there.").arg(where.chopped(1))
                                  : QString("Closing %1 gates.").arg(open);
            break;
        }
        case Phase::Closed:
            // Nobody builds a wall among raiders. After the raid the gate is put back in order.
            if (besieged() && game->siege()->breached()) { status = "The raiders have broken in!"; break; }
            if (openGates(game)) { phase = Phase::Closing; break; }
            if (!out) { strandedSince = 0; status = "Gates closed. Everyone is inside."; break; }
            if (!strandedSince) strandedSince = GameState::tick;
            if (besieged()) {
                strandedSince = GameState::tick;
                status = QString("%1 shut outside. The gates stay closed while raiders are here.").arg(out);
                break;
            }
            status = QString("%1 shut outside.").arg(out);
            if (GameState::tick - strandedSince >= 600 && order("Deconstruct", nearest)) {
                urgent(game, nearest);
                phase = Phase::Admitting;
                ++admissions;
                say(QString("Opening one gate to let %1 in.").arg(out));
            }
            break;
        case Phase::Admitting:
            if (openGates(game)) { begin(game); say("Gate open. Calling everyone in."); }
            break;
        case Phase::Opening: {
            int closed = 0;
            for (const auto& gate : gates) {
                const bool walkable = game->w()->isWalkableGnome(gate);
                const auto job = game->jm()->getJobAtPos(gate);
                if (walkable) {
                    // Withdraw a closing order that has not been built yet.
                    if (!job.isNull() && job->type() == "BuildWall") game->jm()->cancelJob(gate);
                    continue;
                }
                ++closed;
                if (job.isNull() && order("Deconstruct", gate)) urgent(game, gate);
            }
            if (!closed) { phase = Phase::Open; say("Gates open."); }
            else status = QString("Opening %1 gates.").arg(closed);
            break;
        }
        }
    }
};
