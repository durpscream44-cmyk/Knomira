// The world as a RmlUi element, drawn as one shape. Free of engine and Qt types, like the line chart.
#pragma once
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/RenderManager.h>
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

struct WorldPicture {
    enum Sign { Town, Capital, Ruin, Monster, Sleeper, Home, Market, Travellers };
    struct Road { int x = 0, y = 0, toX = 0, toY = 0; };
    std::vector<Road> roads;     // of the caravans of the chosen trade city
    struct Mark { float x = 0, y = 0; Sign sign = Town; int color = 0; };
    int width = 0, height = 0;
    std::string land;            // letters of Overworld::Land
    std::vector<bool> river;
    std::vector<int> owner;      // realm or -1
    std::vector<int> colors;     // of each realm
    std::vector<Mark> marks;     // with colors, not realms
    int chosenX = -1, chosenY = -1;
    bool allowed = true;         // whether one may settle on the chosen place

    // Sixteen colors that stay apart on green, sand and snow.
    static const unsigned char* Color(int realm) {
        static const unsigned char colors[16][3] = {
            {214, 66, 58}, {58, 110, 214}, {240, 196, 48}, {150, 72, 190}, {245, 138, 40}, {48, 190, 190}, {232, 110, 170}, {120, 70, 40},
            {250, 250, 250}, {40, 40, 60}, {150, 220, 70}, {110, 140, 250}, {180, 30, 90}, {255, 220, 150}, {20, 120, 110}, {200, 160, 230}};
        return colors[size_t(realm < 0 ? 0 : realm % 16)];
    }
};

class WorldMap : public Rml::Element {
public:
    explicit WorldMap(const Rml::String& tag) : Rml::Element(tag) {}

    static void Register() {
        static Rml::ElementInstancerGeneric<WorldMap> maker;
        Rml::Factory::RegisterElementInstancer("worldmap", &maker);
    }
    static WorldMap* From(Rml::Element* element) { return dynamic_cast<WorldMap*>(element); }

    void Set(WorldPicture picture) { picture_ = std::move(picture); dirty_ = true; }

    // The place under a point of the window, or false beside the map.
    bool Cell(Rml::Vector2f point, int& x, int& y) {
        const auto size = GetBox().GetSize(Rml::BoxArea::Content);
        const auto at = point - GetAbsoluteOffset(Rml::BoxArea::Content);
        if (!picture_.width || size.x < 2 || at.x < 0 || at.y < 0 || at.x >= size.x || at.y >= size.y) return false;
        x = std::min(picture_.width - 1, int(at.x / size.x * float(picture_.width)));
        y = std::min(picture_.height - 1, int(at.y / size.y * float(picture_.height)));
        return true;
    }

    static Rml::Mesh Build(const WorldPicture& p, Rml::Vector2f size) {
        Rml::Mesh mesh;
        if (p.width <= 0 || p.height <= 0 || int(p.land.size()) < p.width * p.height) return mesh;
        const float w = size.x / float(p.width), h = size.y / float(p.height);
        const auto shape = [&](std::initializer_list<Rml::Vector2f> points, Rml::Colourb color) {
            const int first = int(mesh.vertices.size());
            for (auto point : points) mesh.vertices.push_back({point, color.ToPremultiplied(), {}});
            for (int i = 2; i < int(points.size()); ++i) for (int k : {0, i - 1, i}) mesh.indices.push_back(first + k);
        };
        const auto box = [&](float x, float y, float bw, float bh, Rml::Colourb c) { shape({{x, y}, {x + bw, y}, {x + bw, y + bh}, {x, y + bh}}, c); };
        const auto tri = [&](float x, float y, float tw, float th, Rml::Colourb c) { shape({{x, y - th}, {x + tw / 2, y}, {x - tw / 2, y}}, c); };
        const auto diamond = [&](float x, float y, float r, Rml::Colourb c) { shape({{x, y - r}, {x + r, y}, {x, y + r}, {x - r, y}}, c); };
        const auto land = [&](int x, int y) { return x < 0 || y < 0 || x >= p.width || y >= p.height ? '~' : p.land[size_t(x + y * p.width)]; };
        const auto owner = [&](int x, int y) { return x < 0 || y < 0 || x >= p.width || y >= p.height || p.owner.empty() ? -1 : p.owner[size_t(x + y * p.width)]; };
        const auto river = [&](int x, int y) { return x >= 0 && y >= 0 && x < p.width && y < p.height && p.river[size_t(x + y * p.width)]; };
        const auto realm = [&](int i, int alpha) { const auto* c = WorldPicture::Color(i); return Rml::Colourb(c[0], c[1], c[2], Rml::byte(alpha)); };
        const auto paint = [&](int i) { return i < int(p.colors.size()) ? p.colors[size_t(i)] : i; };
        for (int y = 0; y < p.height; ++y) for (int x = 0; x < p.width; ++x) {
            const float px = float(x) * w, py = float(y) * h, cx = px + w / 2;
            const uint32_t mix = (uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u) * 2654435761u;
            const int shade = int(mix >> 29) - 4;   // a little unrest, so that plains are not one flat patch
            int c[3] = {112, 152, 84};
            const auto set = [&](int r, int g, int b) { c[0] = r; c[1] = g; c[2] = b; };
            switch (land(x, y)) {
                case '~': {
                    bool shore = false;
                    for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) shore |= land(x + dx, y + dy) != '~';
                    shore ? set(62, 104, 138) : set(38, 70, 104);
                    break;
                }
                case 'f': set(74, 118, 66); break;
                case 's': set(84, 106, 82); break;
                case 'h': set(138, 142, 88); break;
                case '^': set(118, 114, 112); break;
                case 'd': set(206, 184, 124); break;
                case 't': set(206, 214, 214); break;
                default: break;
            }
            box(px, py, w + .5f, h + .5f, {Rml::byte(std::clamp(c[0] + shade, 0, 255)), Rml::byte(std::clamp(c[1] + shade, 0, 255)), Rml::byte(std::clamp(c[2] + shade, 0, 255)), 255});
            if (owner(x, y) >= 0) box(px, py, w + .5f, h + .5f, realm(paint(owner(x, y)), 34));
        }
        for (int y = 0; y < p.height; ++y) for (int x = 0; x < p.width; ++x) {
            if (!river(x, y)) continue;
            // From the middle to each neighbor that is wet.
            const float cx = (float(x) + .5f) * w, cy = (float(y) + .5f) * h, t = std::max(1.5f, w * .22f);
            const Rml::Colourb blue(70, 120, 168, 255);
            box(cx - t / 2, cy - t / 2, t, t, blue);
            const auto wet = [&](int nx, int ny) { return river(nx, ny) || land(nx, ny) == '~'; };
            if (wet(x + 1, y)) box(cx, cy - t / 2, w / 2 + .5f, t, blue);
            if (wet(x - 1, y)) box(cx - w / 2, cy - t / 2, w / 2, t, blue);
            if (wet(x, y + 1)) box(cx - t / 2, cy, t, h / 2 + .5f, blue);
            if (wet(x, y - 1)) box(cx - t / 2, cy - h / 2, t, h / 2, blue);
        }
        for (int y = 0; y < p.height; ++y) for (int x = 0; x < p.width; ++x) {
            const float cx = (float(x) + .5f) * w, py = float(y) * h;
            const uint32_t mix = (uint32_t(x) * 2246822519u ^ uint32_t(y) * 3266489917u) * 668265263u;
            const float off = (float(mix >> 28) / 15.f - .5f) * w * .4f;
            if (!river(x, y)) switch (land(x, y)) {
                case 'f':
                    tri(cx - w * .22f, py + h * .8f, w * .42f, h * .58f, {42, 84, 46, 255});
                    tri(cx + w * .2f, py + h * .95f, w * .42f, h * .62f, {50, 96, 52, 255});
                    break;
                case 'h': if (mix & 64) tri(cx + off, py + h * .8f, w * .9f, h * .4f, {110, 114, 66, 255}); break;
                case '^':
                    if ((mix & 192) == 0) break;
                    tri(cx + off, py + h * .95f, w * 1.1f, h * 1.05f, {84, 80, 82, 255});
                    tri(cx + off, py + h * .25f, w * .38f, h * .35f, {232, 236, 240, 255});
                    break;
                case 's': box(cx - w * .3f, py + h * .4f, w * .5f, std::max(1.f, h * .1f), {52, 78, 70, 255}); box(cx - w * .1f, py + h * .7f, w * .45f, std::max(1.f, h * .1f), {52, 78, 70, 255}); break;
                case 'd': if (mix & 128) box(cx - w * .3f + off, py + h * .6f, w * .6f, std::max(1.f, h * .1f), {180, 156, 98, 255}); break;
                default: break;
            }
            if (const int here = owner(x, y); here >= 0) {
                // Borders, inside each realm, so that two of them lie side by side.
                const float t = std::max(1.5f, w * .16f);
                const auto line = realm(paint(here), 235);
                if (owner(x + 1, y) != here) box(float(x + 1) * w - t, py, t, h, line);
                if (owner(x - 1, y) != here) box(float(x) * w, py, t, h, line);
                if (owner(x, y + 1) != here) box(float(x) * w, py + h - t, w, t, line);
                if (owner(x, y - 1) != here) box(float(x) * w, py, w, t, line);
            }
        }
        const Rml::Colourb ink(24, 22, 26, 255);
        for (const auto& road : p.roads) {
            const float ax = (float(road.x) + .5f) * w, ay = (float(road.y) + .5f) * h, dx = float(road.toX - road.x) * w, dy = float(road.toY - road.y) * h;
            const int dots = std::max(2, int(std::max(std::abs(dx), std::abs(dy)) / (w * .7f)));
            const float t = std::max(2.f, w * .22f);
            for (int i = 1; i < dots; ++i) {
                const float x = ax + dx * float(i) / float(dots), y = ay + dy * float(i) / float(dots);
                box(x - t / 2 - 1, y - t / 2 - 1, t + 2, t + 2, ink);
                box(x - t / 2, y - t / 2, t, t, {255, 232, 150, 255});
            }
        }
        for (const auto& mark : p.marks) {
            const float cx = (float(mark.x) + .5f) * w, cy = (float(mark.y) + .5f) * h;
            const auto house = [&](float r, Rml::Colourb c) {
                box(cx - r - 1.5f, cy - r * .5f - 1.5f, r * 2 + 3, r * 1.5f + 3, ink); tri(cx, cy - r * .3f, r * 3.2f, r * 1.35f, ink);
                box(cx - r, cy - r * .5f, r * 2, r * 1.5f, c); tri(cx, cy - r * .45f, r * 2.4f, r * .95f, {250, 240, 214, 255});
            };
            const float r = std::min(w, h);
            switch (mark.sign) {
                case WorldPicture::Town: house(r * .38f, realm(mark.color, 255)); break;
                case WorldPicture::Capital: house(r * .62f, realm(mark.color, 255)); break;
                case WorldPicture::Market: box(cx - r * .95f, cy - r * .95f, r * 1.9f, r * 1.9f, ink); box(cx - r * .8f, cy - r * .8f, r * 1.6f, r * 1.6f, {255, 206, 60, 255}); house(r * .45f, realm(mark.color, 255)); break;
                case WorldPicture::Travellers: box(cx - r * .55f, cy - r * .35f, r * 1.1f, r * .7f, ink); box(cx - r * .45f, cy - r * .25f, r * .9f, r * .45f, {255, 246, 214, 255}); box(cx - r * .4f, cy + r * .25f, r * .25f, r * .25f, ink); box(cx + r * .15f, cy + r * .25f, r * .25f, r * .25f, ink); break;
                case WorldPicture::Ruin: box(cx - r * .4f, cy - r * .1f, r * .3f, r * .5f, {70, 66, 64, 255}); box(cx + r * .1f, cy - r * .35f, r * .3f, r * .75f, {70, 66, 64, 255}); break;
                case WorldPicture::Monster: diamond(cx, cy, r * .75f, ink); diamond(cx, cy, r * .55f, {226, 44, 36, 255}); diamond(cx, cy, r * .2f, {255, 226, 120, 255}); break;
                case WorldPicture::Sleeper: diamond(cx, cy, r * .75f, ink); diamond(cx, cy, r * .55f, {128, 72, 190, 255}); diamond(cx, cy, r * .2f, {226, 206, 255, 255}); break;
                case WorldPicture::Home: diamond(cx, cy, r * 1.15f, ink); diamond(cx, cy, r * .95f, {255, 206, 60, 255}); house(r * .38f, {255, 255, 255, 255}); break;
            }
        }
        if (p.chosenX >= 0) {
            const float x = float(p.chosenX) * w, y = float(p.chosenY) * h, t = std::max(2.f, w * .2f), g = w * .45f;
            const Rml::Colourb c = p.allowed ? Rml::Colourb(255, 240, 150, 255) : Rml::Colourb(255, 90, 70, 255);
            const auto ring = [&](float out, float thick, Rml::Colourb color) {
                box(x - out, y - out, w + out * 2, thick, color); box(x - out, y + h + out - thick, w + out * 2, thick, color);
                box(x - out, y - out, thick, h + out * 2, color); box(x + w + out - thick, y - out, thick, h + out * 2, color);
            };
            ring(g + 1.5f, t + 3, ink);
            ring(g, t, c);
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
            if (auto* manager = GetRenderManager()) geometry_ = manager->MakeGeometry(Build(picture_, size));
        }
        geometry_.Render(GetAbsoluteOffset(Rml::BoxArea::Content));
    }

private:
    WorldPicture picture_;
    Rml::Vector2f size_;
    Rml::Geometry geometry_;
    bool dirty_ = true;
};
