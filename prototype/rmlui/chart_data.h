// What the chart of the resource screen draws. Free of engine, Qt and RmlUi types.
#pragma once
#include <vector>

struct ChartData {
    struct Point { float x = 0, y = 0; };       // 0 to 1, y upwards
    struct Line { int color = 0; std::vector<Point> points; };
    struct Level { int color = 0; float y = 0; };  // a target, drawn dashed
    struct Band { float from = 0, to = 0; };    // days below a target
    std::vector<Line> lines;
    std::vector<Level> levels;
    std::vector<Band> bands;
    std::vector<float> marks;                   // a new season

    static constexpr int Colors = 8;
    // The same colors as .squads_line0 to 7 in game_shell.rml.
    static const unsigned char* Color(int i) {
        static constexpr unsigned char table[Colors][3] = {{230, 159, 0}, {86, 180, 233}, {70, 190, 130}, {240, 228, 66}, {213, 110, 70}, {204, 121, 167}, {150, 140, 235}, {220, 220, 220}};
        return table[(i % Colors + Colors) % Colors];
    }
};
