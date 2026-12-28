// Lines over time as a RmlUi element. Free of engine and Qt types, so the headless layout test can use it.
#pragma once
#include "chart_data.h"
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/RenderManager.h>
#include <algorithm>
#include <cmath>
#include <vector>

class LineChart : public Rml::Element {
public:
    explicit LineChart(const Rml::String& tag) : Rml::Element(tag) {}

    // Before any document is loaded.
    static void Register() {
        static Rml::ElementInstancerGeneric<LineChart> maker;
        Rml::Factory::RegisterElementInstancer("linechart", &maker);
    }
    static LineChart* From(Rml::Element* element) { return dynamic_cast<LineChart*>(element); }

    void Set(ChartData data) { data_ = std::move(data); dirty_ = true; }

    static Rml::Colourb Color(int i, int alpha = 255) {
        const auto* c = ChartData::Color(i);
        return {c[0], c[1], c[2], Rml::byte(alpha)};
    }

    // Pixels from the top left corner.
    static Rml::Mesh Build(const ChartData& data, Rml::Vector2f size) {
        Rml::Mesh mesh;
        const auto at = [&](ChartData::Point p) { return Rml::Vector2f{p.x * size.x, (1.f - std::clamp(p.y, 0.f, 1.f)) * (size.y - 4.f) + 2.f}; };
        const auto quad = [&](Rml::Vector2f a, Rml::Vector2f b, Rml::Vector2f c, Rml::Vector2f d, Rml::Colourb color) {
            const int first = int(mesh.vertices.size());
            for (auto p : {a, b, c, d}) mesh.vertices.push_back({p, color.ToPremultiplied(), {}});
            for (int i : {0, 1, 2, 0, 2, 3}) mesh.indices.push_back(first + i);
        };
        const auto box = [&](float x, float y, float w, float h, Rml::Colourb color) { quad({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, color); };
        for (const auto& band : data.bands) box(band.from * size.x, 0, std::max(1.f, (band.to - band.from) * size.x), size.y, {190, 70, 50, 60});
        for (int i = 0; i <= 4; ++i) box(0, at({0, float(i) / 4}).y, size.x, 1, {255, 255, 255, Rml::byte(i ? 22 : 90)});
        for (float x : data.marks) box(x * size.x, 0, 1, size.y, {255, 255, 255, 60});
        for (const auto& level : data.levels)
            for (float x = 0; x < size.x; x += 12) box(x, at({0, level.y}).y - .5f, std::min(6.f, size.x - x), 1.5f, Color(level.color, 170));
        for (const auto& line : data.lines) {
            const auto color = Color(line.color);
            for (size_t i = 0; i < line.points.size(); ++i) {
                const auto to = at(line.points[i]);
                // Square joints hide the gaps between the pieces.
                box(to.x - 1.5f, to.y - 1.5f, 3, 3, color);
                if (!i) continue;
                const auto from = at(line.points[i - 1]);
                const auto along = to - from;
                const float length = std::sqrt(along.x * along.x + along.y * along.y);
                if (length < .01f) continue;
                const Rml::Vector2f side{-along.y / length * 1.25f, along.x / length * 1.25f};
                quad(from + side, to + side, to - side, from - side, color);
            }
        }
        return mesh;
    }

protected:
    void OnRender() override {
        const auto size = GetBox().GetSize(Rml::BoxArea::Content);
        if (size.x < 2 || size.y < 2) return;
        if (dirty_ || size != size_) {
            dirty_ = false;
            size_ = size;
            if (auto* manager = GetRenderManager()) geometry_ = manager->MakeGeometry(Build(data_, size));
        }
        geometry_.Render(GetAbsoluteOffset(Rml::BoxArea::Content));
    }

private:
    ChartData data_;
    Rml::Vector2f size_;
    Rml::Geometry geometry_;
    bool dirty_ = true;
};
