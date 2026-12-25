// "Call everyone home and close the gates." Uses only existing player systems:
// the alarm recall, ordinary wall orders at tiles the player marks, and deconstruction.
#pragma once
#include "../../src/base/gamestate.h"
#include "../../src/base/logger.h"
#include "../../src/base/selection.h"
#include "../../src/base/global.h"
#include "../../src/game/game.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/inventory.h"
#include "../../src/game/job.h"
#include "../../src/game/jobmanager.h"
#include "../../src/game/room.h"
#include "../../src/game/roommanager.h"
#include "../../src/game/workshopmanager.h"
#include "../../src/game/world.h"
#include <QQueue>
#include <QSet>

struct ColonyShelter {
    enum class Phase { Open, Recall, Closing, Closed, Admitting, Opening };
    QList<Position> gates;
    Phase phase = Phase::Open;
    QString status = "Mark a gate in your wall to use the shelter.";
    quint64 nextCheck = 0, strandedSince = 0;
    int admissions = 0;

    bool active() const { return phase != Phase::Open && phase != Phase::Opening; }

    void save() const {
        QVariantList tiles;
        for (const auto& gate : gates) tiles.append(gate.toString());
        GameState::colonyPlan.insert("Gates", tiles);
        GameState::colonyPlan.insert("ShelterPhase", int(phase));
    }

    void restore() {
        *this = {};
        for (const auto& tile : GameState::colonyPlan.value("Gates").toList()) gates.append(Position(tile.toString()));
        phase = Phase(qBound(0, GameState::colonyPlan.value("ShelterPhase").toInt(), int(Phase::Opening)));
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
        else if (!game->w()->isWalkableGnome(tile) || game->rm()->getRoomAtPos(tile) || game->wsm()->workshopAt(tile))
            status = "A gate must be an open walkway.";
        else {
            gates.append(tile);
            status = QString("%1 gates marked.").arg(gates.size());
        }
        save();
    }

    void toggle(Game* game) {
        if (!game) return;
        if (active()) {
            stand(0);
            phase = Phase::Opening;
            say("Opening the gates.");
        } else {
            const auto problem = check(game);
            if (!problem.isEmpty()) { status = problem; return; }
            begin(game);
            say("Everyone is called home.");
        }
        nextCheck = 0;
        save();
    }

    void update(Game* game) {
        if (!game || phase == Phase::Open || GameState::tick < nextCheck) return;
        nextCheck = GameState::tick + 60;
        const auto before = phase;
        step(game);
        if (phase != before) save();
    }

    // Empty when the shelter can be used, otherwise what the player should fix.
    QString check(Game* game) const {
        if (gates.isEmpty()) return "Mark a gate in your wall first.";
        const auto start = home(game);
        if (start.isZero()) return "Build a dorm first. It is the meeting place.";
        bool leak = false;
        inside(game, start, leak);
        if (leak) return "There is another opening in your wall.";
        const int open = openGates(game);
        if (open > material(game, "Block").second && open > material(game, "Plank").second)
            return QString("Needs %1 matching blocks or planks to close the gates.").arg(open);
        return {};
    }

private:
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
        while (!next.isEmpty()) {
            const auto at = next.dequeue();
            if (at.x <= 1 || at.y <= 1 || at.x >= Global::dimX - 2 || at.y >= Global::dimY - 2) { leak = true; continue; }
            for (const auto& to : {at.northOf(), at.southOf(), at.eastOf(), at.westOf()})
                if (!found.contains(to.toInt()) && !blocked.contains(to.toInt()) && game->w()->isWalkableGnome(to)) {
                    found.insert(to.toInt());
                    next.enqueue(to);
                }
        }
        return found;
    }

    int openGates(Game* game) const {
        int open = 0;
        for (const auto& gate : gates) if (game->w()->isWalkableGnome(gate)) ++open;
        return open;
    }

    static QPair<QString,int> material(Game* game, const QString& item) {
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

    static void urgent(Game* game, Position tile) {
        for (int i = 0; i < 9; ++i) game->jm()->raisePrio(tile);
    }

    void begin(Game* game) {
        phase = Phase::Recall;
        strandedSince = 0;
        if (auto* room = homeRoom(game)) stand(room->id());
    }

    // Settlers not standing on sheltered ground, and the gate nearest to one of them.
    int away(Game* game, bool& leak, Position& nearest) const {
        const auto start = home(game);
        if (start.isZero()) { leak = true; return 0; }
        const auto safe = inside(game, start, leak);
        int count = 0;
        for (const auto& gnome : game->gm()->gnomes()) {
            if (gnome->isOnMission() || gnome->isDead() || safe.contains(gnome->getPos().toInt())) continue;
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
            if (out) { status = QString("Waiting for %1 to get home.").arg(out); break; }
            stand(0);
            phase = Phase::Closing;
            say("Everyone is home. Closing the gates.");
            Q_FALLTHROUGH();
        case Phase::Closing: {
            int open = 0, blocked = 0;
            for (const auto& gate : gates) {
                if (!game->w()->isWalkableGnome(gate)) continue;
                ++open;
                if (!game->jm()->getJobAtPos(gate).isNull()) continue;
                const auto block = material(game, "Block"), plank = material(game, "Plank");
                const bool stone = block.second > 0;
                if ((stone || plank.second > 0) &&
                    order("BuildWall", gate, stone ? "BlockWall" : "PlankWall", stone ? block.first : plank.first))
                    urgent(game, gate);
                else ++blocked;
            }
            if (!open) { phase = Phase::Closed; strandedSince = 0; say("Gates closed."); }
            else status = blocked ? QString("Cannot close %1 gates. Check blocks and planks.").arg(blocked)
                                  : QString("Closing %1 gates.").arg(open);
            break;
        }
        case Phase::Closed:
            if (openGates(game)) { phase = Phase::Closing; break; }
            if (!out) { strandedSince = 0; status = "Gates closed. Everyone is inside."; break; }
            if (!strandedSince) strandedSince = GameState::tick;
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
