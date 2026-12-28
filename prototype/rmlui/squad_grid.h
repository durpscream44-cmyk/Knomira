// Squad screen: rows of buttons for squads, their members and rules. View and cursor logic
// only, free of engine and Qt types so the headless layout test can use it.
#pragma once
#include "squad_rows.h"
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

struct SquadGrid : SquadRows {
    std::vector<Row> rows;
    int row = 0, col = 0;

    static const char* Container(int region) { return region == Top ? "squads_top" : region == Body ? "squads_body" : "squads_foot"; }
    static int BodyHeight(int height) { return std::max(96, height - 316); }
    // The chart of the resource screen takes a fifth of the window.
    static int ChartHeight(int height) { return std::clamp(height / 5, 110, 320); }
    static float Scale(int width) { return std::clamp(float(width - Frame) / Units, .9f, 1.6f); }
    static std::string Id(int r, int c) { return "squads_cell_" + std::to_string(r) + "_" + std::to_string(c); }

    const Cell* At(int r, int c) const {
        return r >= 0 && r < int(rows.size()) && c >= 0 && c < int(rows[size_t(r)].cells.size()) ? &rows[size_t(r)].cells[size_t(c)] : nullptr;
    }
    static bool Usable(const Cell* cell) { return cell && !cell->act.empty(); }

    std::string Html(int region, int width) const {
        const float scale = Scale(width);
        std::string out;
        for (int r = 0; r < int(rows.size()); ++r) {
            const auto& line = rows[size_t(r)];
            if (line.region != region) continue;
            out += "<div class='squads_row squads_" + line.look + "'>";
            for (int c = 0; c < int(line.cells.size()); ++c)
                out += "<div id='" + Id(r, c) + "' style='width:" + std::to_string(int(float(line.cells[size_t(c)].width) * scale)) + "px;'></div>";
            out += "</div>";
        }
        return out;
    }

    // Whether the same boxes can be kept and only their text and color change.
    bool SameBoxes(const std::vector<Row>& other) const {
        return std::equal(rows.begin(), rows.end(), other.begin(), other.end(), [](const Row& a, const Row& b) {
            return a.region == b.region && a.look == b.look &&
                std::equal(a.cells.begin(), a.cells.end(), b.cells.begin(), b.cells.end(), [](const Cell& x, const Cell& y) { return x.width == y.width; });
        });
    }

    void Paint(Rml::ElementDocument* doc) const {
        for (int r = 0; r < int(rows.size()); ++r)
            for (int c = 0; c < int(rows[size_t(r)].cells.size()); ++c) {
                auto* e = doc->GetElementById(Id(r, c));
                if (!e) continue;
                const auto& cell = *At(r, c);
                static const char* const looks[] = {"squads_label", "squads_button", "squads_on", "squads_off", "squads_warn"};
                std::string names = "squads_cell " + (cell.style < Line0 ? std::string(looks[cell.style]) : "squads_line squads_line" + std::to_string(cell.style - Line0));
                if (r == row && c == col) names += " squads_cursor";
                if (e->GetInnerRML() != cell.text) e->SetInnerRML(cell.text);
                if (e->GetClassNames() != names) e->SetClassNames(names);
            }
    }

    // The button under the pointer, as row and column.
    static bool Resolve(Rml::Element* hover, int& r, int& c) {
        static const std::string prefix = "squads_cell_";
        for (; hover; hover = hover->GetParentNode()) {
            const std::string id = hover->GetId();
            if (id.rfind(prefix, 0) != 0) continue;
            r = std::atoi(id.c_str() + prefix.size());
            c = std::atoi(id.c_str() + id.find('_', prefix.size()) + 1);
            return true;
        }
        return false;
    }

    // Keeps the cursor on the same thing when rows come and go.
    void Follow(const std::string& key, const std::string& act) {
        for (int r = 0; r < int(rows.size()); ++r)
            for (int c = 0; c < int(rows[size_t(r)].cells.size()); ++c)
                if (rows[size_t(r)].key == key && rows[size_t(r)].cells[size_t(c)].act == act) { row = r; col = c; return; }
        row = std::clamp(row, 0, std::max(0, int(rows.size()) - 1));
        if (!Usable(At(row, col))) Settle(1);
    }

    // Up and down go to the nearest button by position, so columns of different width work.
    void Move(int down, int right) {
        if (rows.empty()) return;
        for (int step = 0; right && step < 40; ++step) {
            const int next = col + right;
            if (!At(row, next)) break;
            col = next;
            if (Usable(At(row, col))) return;
        }
        if (right) { if (!Usable(At(row, col))) Settle(-right); return; }
        const int want = Center(row, col);
        for (int r = row + down; r >= 0 && r < int(rows.size()); r += down) {
            int best = -1;
            for (int c = 0; c < int(rows[size_t(r)].cells.size()); ++c)
                if (Usable(At(r, c)) && (best < 0 || std::abs(Center(r, c) - want) < std::abs(Center(r, best) - want))) best = c;
            if (best < 0) continue;
            row = r;
            col = best;
            return;
        }
    }

private:
    int Center(int r, int c) const {
        int left = 0;
        for (int i = 0; At(r, i) && i < c; ++i) left += At(r, i)->width;
        return left + (At(r, c) ? At(r, c)->width / 2 : 0);
    }
    void Settle(int step) {
        for (int r = row; r >= 0 && r < int(rows.size()); r += step)
            for (int c = 0; c < int(rows[size_t(r)].cells.size()); ++c)
                if (Usable(At(r, c))) { row = r; col = c; return; }
    }
};
