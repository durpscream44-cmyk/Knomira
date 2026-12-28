// Rows and buttons of the squad screen, without any drawing, so engine tests can press them.
#pragma once
#include <string>
#include <vector>

struct SquadRows {
    enum Style { Label, Button, On, Off, Warn, Line0 };   // Line0 to Line0 + 7: drawn on the chart in that color
    enum Region { Top, Body, Foot, Regions };
    static constexpr int Units = 950, Frame = 80, RowHeight = 32;   // cell widths add up to Units

    struct Cell {
        std::string act, text;   // text already escaped for RML
        int width = 100;
        Style style = Button;
    };
    struct Row {
        std::string key;         // what the row is about, stays the same while others come and go
        Region region = Body;
        std::string look;        // head, member, rule or info
        std::vector<Cell> cells;
    };
};
