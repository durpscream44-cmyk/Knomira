// Jobs screen: one row per settler, one column per kind of work. View and cursor
// logic only, free of engine and Qt types so the headless layout test can use it.
#pragma once
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

struct JobsGrid {
    struct Row {
        unsigned int id = 0;
        std::string name, job;          // Already escaped for RML.
        std::vector<int> levels, skills;
        bool operator==(const Row& o) const { return id == o.id && name == o.name; }
    };
    struct Target {
        enum Kind { None, Cell, Job, Head, Close, Save, Forget } kind = None;
        int row = 0, col = 0;
    };
    static constexpr int NameWidth = 140, JobWidth = 112, Frame = 60;

    std::vector<std::string> columns; // Labels, already escaped for RML.
    std::vector<Row> rows;
    int row = 0, col = 0;             // Row -1 is the heading, column -1 the job button.

    // Fit every kind of work across the window, so nothing needs sideways scrolling.
    static int CellSize(int width, int count) {
        return count ? std::clamp((width - Frame - NameWidth - JobWidth) / count, 18, 40) : 18;
    }

    // Space for settlers after the title, headings, detail line and buttons.
    // Longer lists scroll, so the buttons stay on screen in a small window.
    static int BodyHeight(int height) { return std::max(60, height - 400); }

    static std::string Id(const char* kind, int r, int c) {
        return std::string("jobs_") + kind + "_" + std::to_string(r) + "_" + std::to_string(c);
    }

    std::string Header(int cell) const {
        const auto px = [](int n) { return std::to_string(n) + "px"; };
        std::string out = "<div class='jobs_corner'>Settler</div>";
        for (int c = 0; c < int(columns.size()); ++c)
            out += "<div class='jobs_head' id='" + Id("head", 0, c) + "' style='width:" + px(cell) + ";'>"
                   "<p style='height:" + px(cell) + ";line-height:" + px(cell) + ";font-size:" + px(FontSize(cell)) +
                   ";transform:translateX(" + px(cell) + ") rotate(-90deg);'>" + columns[size_t(c)] + "</p></div>";
        return out;
    }

    std::string Body(int cell) const {
        const auto px = [](int n) { return std::to_string(n) + "px"; };
        const int height = RowHeight(cell);
        std::string out;
        for (int r = 0; r < int(rows.size()); ++r) {
            out += "<div class='jobs_row' id='" + Id("row", r, 0) + "' style='height:" + px(height) + ";line-height:" + px(height - 2) + ";'>"
                   "<div class='jobs_name' style='height:" + px(height) + ";'>" + rows[size_t(r)].name + "</div>"
                   "<div class='jobs_job' id='" + Id("job", r, 0) + "' style='height:" + px(height) + ";'></div>";
            for (int c = 0; c < int(columns.size()); ++c)
                out += "<div id='" + Id("cell", r, c) + "' style='width:" + px(cell) + ";height:" + px(height) + ";font-size:" + px(FontSize(cell)) + ";'></div>";
            out += "</div>";
        }
        return out;
    }

    // Only touches elements whose text or style changed.
    void Paint(Rml::ElementDocument* doc) const {
        const auto put = [&](const std::string& id, const std::string& text, const std::string& names) {
            auto* e = doc->GetElementById(id);
            if (!e) return;
            if (e->GetInnerRML() != text) e->SetInnerRML(text);
            if (e->GetClassNames() != names) e->SetClassNames(names);
        };
        for (int c = 0; c < int(columns.size()); ++c)
            if (auto* head = doc->GetElementById(Id("head", 0, c))) {
                head->SetClass("jobs_cursor", row == -1 && col == c);
                head->SetClass("jobs_column", row >= 0 && col == c);
            }
        for (int r = 0; r < int(rows.size()); ++r) {
            const auto& line = rows[size_t(r)];
            put(Id("job", r, 0), line.job, row == r && col == -1 ? "jobs_job jobs_cursor" : "jobs_job");
            for (int c = 0; c < int(columns.size()); ++c) {
                const int level = Value(line.levels, c);
                std::string names = std::string("jobs_cell ") + Shade(level);
                if (Best(r, c)) names += " jobs_best";
                if (row == r && col == c) names += " jobs_cursor";
                put(Id("cell", r, c), level ? std::to_string(level) : std::string(), names);
            }
        }
    }

    // The most skilled settlers for this work, unless everyone is equal.
    bool Best(int r, int c) const {
        int high = 0, low = 1 << 30;
        for (const auto& line : rows) {
            high = std::max(high, Value(line.skills, c));
            low = std::min(low, Value(line.skills, c));
        }
        return high > low && Value(rows[size_t(r)].skills, c) == high;
    }

    static Target Resolve(Rml::Element* hover) {
        for (; hover; hover = hover->GetParentNode()) {
            const std::string id = hover->GetId();
            if (id == "jobs_close") return {Target::Close};
            if (id == "jobs_save") return {Target::Save};
            if (id == "jobs_forget") return {Target::Forget};
            for (const auto& [prefix, kind] : {std::pair<std::string, Target::Kind>{"jobs_cell_", Target::Cell},
                                              {"jobs_job_", Target::Job}, {"jobs_head_", Target::Head}})
                if (id.rfind(prefix, 0) == 0) {
                    const auto split = id.find('_', prefix.size());
                    return {kind, std::atoi(id.c_str() + prefix.size()), split == std::string::npos ? 0 : std::atoi(id.c_str() + split + 1)};
                }
        }
        return {};
    }

    Target Cursor() const {
        if (rows.empty()) return {};
        if (row < 0) return {Target::Head, 0, std::max(0, col)};
        return col < 0 ? Target{Target::Job, row, 0} : Target{Target::Cell, row, col};
    }

    void Place(const Target& t) {
        if (t.kind == Target::Cell) { row = t.row; col = t.col; }
        if (t.kind == Target::Job) { row = t.row; col = -1; }
        if (t.kind == Target::Head) { row = -1; col = t.col; }
        pendingOne_ = false;
    }

    void Move(int down, int right) {
        row = std::clamp(row + down, -1, std::max(0, int(rows.size()) - 1));
        col = std::clamp(col + right, row < 0 ? 0 : -1, std::max(0, int(columns.size()) - 1));
        pendingOne_ = false;
    }

    // Typed numbers: a 0 straight after a 1 makes 10, any other 0 means never.
    int Digit(int digit, long long nowMs) {
        const bool ten = digit == 0 && pendingOne_ && nowMs - typedAt_ < 1200;
        pendingOne_ = digit == 1;
        typedAt_ = nowMs;
        return ten ? 10 : digit;
    }

    static int Value(const std::vector<int>& list, int c) { return c >= 0 && c < int(list.size()) ? list[size_t(c)] : 0; }
    static int FontSize(int cell) { return std::clamp(cell / 2 + 2, 11, 18); }
    static int RowHeight(int cell) { return std::clamp(cell, 26, 34); }

private:
    bool pendingOne_ = false;
    long long typedAt_ = 0;

    static const char* Shade(int level) {
        return level <= 0 ? "jobs_never" : level <= 3 ? "jobs_low" : level <= 6 ? "jobs_mid" : level <= 9 ? "jobs_high" : "jobs_top";
    }
};
