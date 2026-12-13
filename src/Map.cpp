#include "Saved.hpp"
#include "Screens.hpp"
#include "Ui.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>

using namespace geode::prelude;

// A trail as a tall mountain. The path winds up it, every level is a stop on the path, and each
// stop opens only after the one before it has been beaten. Scroll to climb.

namespace {
    ccColor4F col(int r, int g, int b, int a = 255) {
        return ccColor4F{r / 255.f, g / 255.f, b / 255.f, a / 255.f};
    }

    ccColor4F col3(ccColor3B c, float lighten = 0.f, float alpha = 1.f) {
        auto up = [&](GLubyte v) { return std::clamp(v / 255.f + lighten, 0.f, 1.f); };
        return ccColor4F{up(c.r), up(c.g), up(c.b), alpha};
    }

    ccColor3B tierColor(double rating) { return ui::tierColor(rating); }

    // ---------------------------------------------------------------- drawing helpers
    // Everything is drawn from filled polygons. (Round dots and round line ends come out as
    // squares in this game, so they are never used.)

    using Pts = std::vector<CCPoint>;

    void poly(CCDrawNode* node, Pts pts, ccColor4F color) {
        if (pts.size() < 3) return;
        node->drawPolygon(pts.data(), static_cast<unsigned int>(pts.size()), color, 0.f, ccColor4F{0.f, 0.f, 0.f, 0.f});
    }

    void blob(CCDrawNode* node, CCPoint c, float rx, float ry, ccColor4F color, int segs = 22) {
        Pts p;
        for (int i = 0; i < segs; i++) {
            float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(segs);
            p.push_back(ccp(c.x + std::cos(a) * rx, c.y + std::sin(a) * ry));
        }
        poly(node, std::move(p), color);
    }

    void disc(CCDrawNode* node, CCPoint c, float r, ccColor4F color, int segs = 22) {
        blob(node, c, r, r, color, segs);
    }

    void seg(CCDrawNode* node, CCPoint a, CCPoint b, float hw, ccColor4F color) {
        float dx = b.x - a.x, dy = b.y - a.y;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 0.001f) return;
        float nx = -dy / len * hw, ny = dx / len * hw;
        poly(node, {ccp(a.x + nx, a.y + ny), ccp(b.x + nx, b.y + ny), ccp(b.x - nx, b.y - ny), ccp(a.x - nx, a.y - ny)}, color);
    }

    // a thick line through several points; the joints are filled so there are no gaps
    void strokeLine(CCDrawNode* node, Pts const& pts, float hw, ccColor4F color, bool joints = true) {
        for (size_t i = 1; i < pts.size(); i++) seg(node, pts[i - 1], pts[i], hw, color);
        if (joints && hw > 0.9f) {
            for (auto const& p : pts) disc(node, p, hw, color, 10);
        }
    }

    float noise(int a, int b = 0) {
        float v = std::sin(static_cast<float>(a) * 12.9898f + static_cast<float>(b) * 78.233f) * 43758.5453f;
        return v - std::floor(v);
    }

    ccColor3B mixC(ccColor3B a, ccColor3B b, float t) {
        auto m = [&](GLubyte x, GLubyte y) { return static_cast<GLubyte>(x + (y - x) * t); };
        return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b)};
    }

    // The colour of the mountain at a given height (0 = foot, 1 = summit): meadow, forest,
    // bare rock, cold rock, then snow.
    ccColor3B zoneColor(float f, bool lit) {
        struct Zone { float at; ccColor3B lit, shade; };
        static Zone const zones[] = {
            {0.00f, {98, 150, 92}, {50, 92, 72}},
            {0.22f, {126, 152, 100}, {64, 88, 76}},
            {0.42f, {158, 138, 124}, {88, 72, 92}},
            {0.64f, {150, 164, 206}, {76, 88, 148}},
            {0.82f, {220, 230, 252}, {124, 140, 198}},
            {1.00f, {252, 253, 255}, {178, 192, 238}},
        };
        f = std::clamp(f, 0.f, 1.f);
        for (size_t i = 1; i < std::size(zones); i++) {
            if (f <= zones[i].at) {
                float t = (f - zones[i - 1].at) / (zones[i].at - zones[i - 1].at);
                return lit ? mixC(zones[i - 1].lit, zones[i].lit, t) : mixC(zones[i - 1].shade, zones[i].shade, t);
            }
        }
        return lit ? zones[std::size(zones) - 1].lit : zones[std::size(zones) - 1].shade;
    }

    void pine(CCDrawNode* node, float x, float y, float s, bool outline) {
        poly(node, {ccp(x - 1.3f * s, y), ccp(x + 1.3f * s, y), ccp(x + 1.3f * s, y + 5.f * s), ccp(x - 1.3f * s, y + 5.f * s)}, col(72, 50, 36));
        struct Tier { float half, base, height; ccColor4F color; };
        Tier const tiers[] = {
            {9.f, 3.f, 12.f, col(26, 88, 56)},
            {7.2f, 9.f, 12.f, col(38, 114, 68)},
            {5.2f, 15.f, 11.f, col(60, 142, 84)},
        };
        for (auto const& t : tiers) {
            Pts tri = {ccp(x - t.half * s, y + t.base * s), ccp(x + t.half * s, y + t.base * s), ccp(x, y + (t.base + t.height) * s)};
            poly(node, tri, t.color);
            if (outline) {
                tri.push_back(tri.front());
                strokeLine(node, tri, 0.55f, col(0, 0, 0, 200), false);
            }
        }
    }

    enum class Vis { Locked, Open, Beaten };

    struct Stop {
        CCPoint pos;
        CCMenuItemSpriteExtra* item = nullptr;
        CCNode* lockGroup = nullptr;
        CCNode* openGroup = nullptr;
        CCNode* doneGroup = nullptr;
        CCSprite* glow = nullptr;
        Vis vis = Vis::Locked;
    };

    constexpr float kStopSize = 36.f;

    class MapLayer : public CCLayer {
    protected:
        Trail m_trail;
        ScrollLayer* m_scroll = nullptr;
        CCNode* m_world = nullptr;
        float m_W = 0.f, m_H = 0.f, m_Hc = 0.f;
        CCPoint m_peak;
        std::vector<CCPoint> m_left, m_right, m_ridge;
        std::vector<Stop> m_stops;
        std::vector<CCPoint> m_route;
        std::vector<int> m_routeAt;       // where each stop sits in m_route
        std::vector<bool> m_beaten;
        int m_current = 0;                // levels beaten in a row from the start
        std::set<int> m_forced;           // level ids you unlocked by clicking them three times
        int m_unlockIndex = -1;
        int m_unlockClicks = 0;
        double m_unlockTime = 0.0;
        CCLabelBMFont* m_sub = nullptr;
        bool m_ready = false;
        CCDrawNode* m_gold = nullptr;
        CCNode* m_marker = nullptr;
        CCNode* m_tip = nullptr;
        CCMenuItemSpriteExtra* m_saveBtn = nullptr;
        float m_saveX = 0.f;
        CCNode* m_ring = nullptr;
        int m_hover = -1;
        int m_selected = -1;
        bool m_following = false;

        // ---------------------------------------------------------------- small helpers

        static float edgeX(std::vector<CCPoint> const& edge, float y) {
            for (size_t i = 1; i < edge.size(); i++) {
                if (y <= edge[i].y) {
                    float t = (y - edge[i - 1].y) / std::max(0.001f, edge[i].y - edge[i - 1].y);
                    return edge[i - 1].x + (edge[i].x - edge[i - 1].x) * t;
                }
            }
            return edge.back().x;
        }

        CCSprite* fx(char const* file, CCPoint at, float scale, ccColor3B color, GLubyte opacity, int z, bool additive = true) {
            auto spr = CCSprite::create(file);
            if (!spr) return nullptr;
            spr->setPosition(at);
            spr->setScale(scale);
            spr->setColor(color);
            spr->setOpacity(opacity);
            if (additive) spr->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
            m_world->addChild(spr, z);
            return spr;
        }

        void burst(CCPoint at, int count, ccColor3B color, float reach) {
            for (int i = 0; i < count; i++) {
                auto spr = fx("fx_sparkle.png"_spr, at, 0.18f + CCRANDOM_0_1() * 0.28f, color, 255, 40);
                if (!spr) return;
                float angle = (static_cast<float>(i) / static_cast<float>(count) + CCRANDOM_0_1() * 0.08f) * 6.2832f;
                float dist = reach * (0.5f + CCRANDOM_0_1() * 0.7f);
                float time = 0.55f + CCRANDOM_0_1() * 0.45f;
                spr->runAction(CCSequence::create(
                    CCSpawn::create(
                        CCEaseOut::create(CCMoveBy::create(time, ccp(std::cos(angle) * dist, std::sin(angle) * dist)), 2.f),
                        CCScaleTo::create(time, 0.02f),
                        CCFadeTo::create(time, 0),
                        nullptr),
                    CCRemoveSelf::create(),
                    nullptr));
            }
            if (auto flash = fx("fx_glow.png"_spr, at, 0.4f, color, 230, 39)) {
                flash->runAction(CCSequence::create(
                    CCSpawn::create(CCScaleTo::create(0.5f, reach / 22.f), CCFadeTo::create(0.5f, 0), nullptr),
                    CCRemoveSelf::create(), nullptr));
            }
        }

        // ---------------------------------------------------------------- the scenery

        void paintSky() {
            float W = m_W, Hc = m_Hc;
            struct SkyStop { float at; ccColor3B c; };
            static SkyStop const sky[] = {
                {0.00f, {255, 178, 116}}, {0.20f, {244, 124, 128}}, {0.46f, {156, 88, 164}},
                {0.74f, {62, 58, 132}}, {1.00f, {12, 16, 56}},
            };
            for (size_t i = 0; i + 1 < std::size(sky); i++) {
                float y0 = sky[i].at * Hc, y1 = sky[i + 1].at * Hc;
                auto g = CCLayerGradient::create(
                    ccc4(sky[i + 1].c.r, sky[i + 1].c.g, sky[i + 1].c.b, 255),
                    ccc4(sky[i].c.r, sky[i].c.g, sky[i].c.b, 255));
                g->setContentSize({W, y1 - y0 + 1.f});
                g->setPosition({0.f, y0});
                m_world->addChild(g, -30);
            }

            // a pale moon high up, with a soft glow
            auto moon = CCDrawNode::create();
            CCPoint mp = {W * 0.17f, Hc - 78.f};
            disc(moon, mp, 19.f, col(250, 246, 224), 30);
            disc(moon, {mp.x + 5.f, mp.y + 4.f}, 4.2f, col(232, 226, 204), 14);
            disc(moon, {mp.x - 6.f, mp.y - 5.f}, 5.4f, col(236, 230, 208), 14);
            disc(moon, {mp.x + 7.f, mp.y - 8.f}, 2.6f, col(234, 228, 206), 12);
            m_world->addChild(moon, -24);
            fx("fx_glow.png"_spr, mp, 2.6f, {255, 244, 200}, 70, -25);

            // northern lights across the upper sky
            struct Ribbon { float x, y, sx, sy, rot; ccColor3B color; GLubyte op; };
            Ribbon const ribbons[] = {
                {W * 0.62f, Hc - 64.f, 7.5f, 0.55f, -7.f, {90, 255, 180}, 38},
                {W * 0.40f, Hc - 104.f, 8.5f, 0.45f, 6.f, {170, 120, 255}, 34},
                {W * 0.78f, Hc - 124.f, 6.5f, 0.4f, -3.f, {110, 220, 255}, 30},
            };
            for (auto const& r : ribbons) {
                auto s = fx("fx_glow.png"_spr, {r.x, r.y}, 1.f, r.color, r.op, -23);
                if (!s) continue;
                s->setScaleX(r.sx);
                s->setScaleY(r.sy);
                s->setRotation(r.rot);
                s->runAction(CCRepeatForever::create(CCSequence::create(
                    CCEaseSineInOut::create(CCFadeTo::create(3.f + CCRANDOM_0_1() * 2.f, static_cast<GLubyte>(r.op / 3))),
                    CCEaseSineInOut::create(CCFadeTo::create(3.f + CCRANDOM_0_1() * 2.f, r.op)), nullptr)));
            }

            // far mountain ranges, hazy
            auto range = [&](float base, float amp, float seed, ccColor4F color, int z) {
                auto n = CCDrawNode::create();
                auto height = [&](float x) {
                    auto peak = [](float t) { return 1.f - std::abs(std::sin(t)); };
                    return base + amp * (0.62f * peak(x * 0.016f + seed) + 0.38f * peak(x * 0.043f + seed * 1.7f));
                };
                float step = 12.f;
                for (float x = -12.f; x < W + 12.f; x += step) {
                    poly(n, {ccp(x, 0.f), ccp(x + step, 0.f), ccp(x + step, height(x + step)), ccp(x, height(x))}, color);
                }
                m_world->addChild(n, z);
            };
            range(60.f, 96.f, 0.6f, col(168, 112, 150), -22);
            range(34.f, 84.f, 2.3f, col(138, 92, 146), -21);
        }

        void paintMountain() {
            float W = m_W, cx = W / 2.f;
            float peakY = m_peak.y;
            auto art = CCDrawNode::create();
            m_world->addChild(art, -10);

            auto tri = [&](CCPoint a, CCPoint b, CCPoint c, ccColor4F color) { poly(art, {a, b, c}, color); };
            auto lerp = [](CCPoint a, CCPoint b, float t) { return ccp(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t); };

            int M = static_cast<int>(m_left.size()) - 1;
            for (int k = 0; k < M; k++) {
                float f = (static_cast<float>(k) + 0.5f) / static_cast<float>(M);
                float shift = (k % 2 == 0) ? 0.f : 0.04f;
                auto lit = zoneColor(f, true);
                auto shade = zoneColor(f, false);
                // lit face (left)
                tri(m_left[k], m_left[k + 1], m_ridge[k + 1], col3(lit, shift));
                tri(m_left[k], m_ridge[k + 1], m_ridge[k], col3(lit, shift - 0.03f));
                // shadow face (right)
                tri(m_right[k], m_right[k + 1], m_ridge[k + 1], col3(shade, -shift));
                tri(m_right[k], m_ridge[k + 1], m_ridge[k], col3(shade, -shift - 0.03f));
                // a brighter facet on the lit side, a darker one in the shade
                CCPoint mid = lerp(m_left[k], m_ridge[k + 1], 0.5f);
                tri(m_left[k], mid, m_left[k + 1], col3(lit, 0.12f, 0.55f));
                tri(m_right[k + 1], lerp(m_right[k], m_ridge[k], 0.5f), m_right[k], col3(shade, -0.14f, 0.55f));
                // cracks and ledges in the rock
                for (int j = 0; j < 2; j++) {
                    float u = 0.25f + 0.6f * noise(k, j + 11);
                    CCPoint a = lerp(m_ridge[k], m_left[k], u);
                    CCPoint b = lerp(m_ridge[k + 1], m_left[k + 1], std::clamp(u + 0.25f * (noise(k, j + 5) - 0.5f), 0.f, 1.f));
                    strokeLine(art, {lerp(a, b, 0.15f), lerp(a, b, 0.85f)}, 0.5f, col(0, 0, 0, 55), false);
                    CCPoint c = lerp(m_ridge[k], m_right[k], 0.3f + 0.5f * noise(k, j + 21));
                    CCPoint d = lerp(m_ridge[k + 1], m_right[k + 1], 0.3f + 0.5f * noise(k, j + 31));
                    strokeLine(art, {lerp(c, d, 0.1f), lerp(c, d, 0.8f)}, 0.5f, col(255, 255, 255, 28), false);
                }
            }

            // rim light on the left edge, and a darker line down the ridge
            Pts rim;
            for (auto const& p : m_left) rim.push_back(ccp(p.x + 3.2f, p.y));
            strokeLine(art, rim, 0.9f, col(255, 255, 255, 70), false);
            strokeLine(art, m_ridge, 0.8f, col(20, 24, 70, 150), false);

            // the outline
            Pts outline = m_left;
            for (int k = M - 1; k >= 0; k--) outline.push_back(m_right[k]);
            outline.push_back(m_left[0]);
            strokeLine(art, outline, 1.6f, col(0, 0, 0));

            // snow on the top, with a ragged lower edge
            float snowY = peakY - (peakY - 12.f) * 0.2f;
            float sl = edgeX(m_left, snowY), sr = edgeX(m_right, snowY);
            Pts snow;
            int teeth = 8;
            for (int i = 0; i <= teeth; i++) {
                float t = static_cast<float>(i) / static_cast<float>(teeth);
                float dip = (i % 2 == 0) ? 0.f : -15.f - 4.f * std::sin(static_cast<float>(i) * 1.7f);
                snow.push_back(ccp(sl + (sr - sl) * t, snowY + dip));
            }
            for (size_t i = 1; i < snow.size(); i++) {
                bool shadowSide = snow[i].x > m_peak.x;
                tri(m_peak, snow[i - 1], snow[i], shadowSide ? col(196, 212, 244) : col(250, 252, 255));
            }
            strokeLine(art, snow, 0.8f, col(40, 52, 110, 200), false);

            // trees on the lower slopes: the furthest first, so the nearest overlap them
            auto decor = CCDrawNode::create();
            m_world->addChild(decor, -9);
            struct Tree { float x, y, s; };
            std::vector<Tree> trees;
            int treeCount = 12 + static_cast<int>(m_trail.levels.size());
            float forestTop = std::max(120.f, peakY * 0.34f);
            for (int i = 0; i < treeCount; i++) {
                float y = 22.f + noise(i, 1) * (forestTop - 22.f);
                float xl = edgeX(m_left, y) + 12.f, xr = edgeX(m_right, y) - 12.f;
                if (xr - xl < 30.f) continue;
                float x = xl + noise(i, 2) * (xr - xl);
                float s = (0.5f + 0.35f * noise(i, 3)) * (1.f - 0.5f * y / forestTop);
                trees.push_back({x, y, s});
            }
            std::sort(trees.begin(), trees.end(), [](Tree const& a, Tree const& b) { return a.y > b.y; });
            for (auto const& t : trees) pine(decor, t.x, t.y, t.s, true);

            // rocks and snow patches higher up
            int rocks = 4 + static_cast<int>(m_trail.levels.size()) / 2;
            for (int i = 0; i < rocks; i++) {
                float y = peakY * (0.36f + 0.4f * noise(i, 41));
                float xl = edgeX(m_left, y) + 10.f, xr = edgeX(m_right, y) - 10.f;
                if (xr - xl < 24.f) continue;
                float x = xl + noise(i, 42) * (xr - xl);
                float s = 0.7f + 0.8f * noise(i, 43);
                Pts rock = {ccp(x - 6.f * s, y), ccp(x - 3.f * s, y + 5.f * s), ccp(x + 2.f * s, y + 6.f * s), ccp(x + 6.f * s, y + 1.f * s), ccp(x + 4.f * s, y - 2.f * s)};
                poly(decor, rock, col(118, 110, 128));
                poly(decor, {rock[0], rock[1], rock[2], ccp(x, y + 1.f * s)}, col(156, 148, 164));
                rock.push_back(rock.front());
                strokeLine(decor, rock, 0.5f, col(0, 0, 0, 190), false);
            }
            for (int i = 0; i < 5 + static_cast<int>(m_trail.levels.size()) / 3; i++) {
                float y = peakY * (0.6f + 0.2f * noise(i, 51));
                float xl = edgeX(m_left, y) + 8.f, xr = edgeX(m_right, y) - 8.f;
                if (xr - xl < 20.f) continue;
                blob(decor, ccp(xl + noise(i, 52) * (xr - xl), y), 6.f + 6.f * noise(i, 53), 2.4f, col(255, 255, 255, 150), 14);
            }

            // low mist around the foot of the mountain
            auto mist = CCLayerGradient::create(ccc4(255, 196, 166, 0), ccc4(255, 190, 160, 150));
            mist->setContentSize({W, 150.f});
            mist->setPosition({0.f, 0.f});
            m_world->addChild(mist, -8);

            // ground, and big pines either side of where the trail starts
            auto ground = CCDrawNode::create();
            Pts tops;
            for (float x = 0.f; x < W + 20.f; x += 20.f) tops.push_back(ccp(std::min(x, W), 14.f + 5.f * noise(static_cast<int>(x), 9)));
            for (size_t i = 1; i < tops.size(); i++) {
                poly(ground, {ccp(tops[i - 1].x, 0.f), tops[i - 1], tops[i], ccp(tops[i].x, 0.f)}, col(30, 72, 52));
            }
            strokeLine(ground, tops, 1.1f, col(0, 0, 0, 220), false);
            m_world->addChild(ground, -3);
            auto front = CCDrawNode::create();
            for (int i = 0; i < 17; i++) {
                float x = 8.f + static_cast<float>(i) * (W - 16.f) / 16.f;
                if (std::abs(x - (cx - 6.f)) < 52.f) continue;
                pine(front, x, 4.f + 9.f * noise(i, 61), 0.95f + 0.6f * noise(i, 62), true);
            }
            m_world->addChild(front, -2);

            // a wooden sign where the trail begins
            auto signNode = CCDrawNode::create();
            CCPoint sp = {cx + 40.f, 30.f};
            poly(signNode, {ccp(sp.x - 1.5f, sp.y - 10.f), ccp(sp.x + 1.5f, sp.y - 10.f), ccp(sp.x + 1.5f, sp.y + 4.f), ccp(sp.x - 1.5f, sp.y + 4.f)}, col(96, 66, 42));
            Pts plank = {ccp(sp.x - 19.f, sp.y), ccp(sp.x + 17.f, sp.y), ccp(sp.x + 22.f, sp.y + 6.5f), ccp(sp.x + 17.f, sp.y + 13.f), ccp(sp.x - 19.f, sp.y + 13.f)};
            poly(signNode, plank, col(176, 130, 84));
            poly(signNode, {ccp(sp.x - 19.f, sp.y + 7.f), ccp(sp.x + 19.f, sp.y + 7.f), ccp(sp.x + 17.f, sp.y + 13.f), ccp(sp.x - 19.f, sp.y + 13.f)}, col(196, 152, 104));
            plank.push_back(plank.front());
            strokeLine(signNode, plank, 0.8f, col(0, 0, 0));
            m_world->addChild(signNode, -1);
            auto signText = CCLabelBMFont::create("START", "goldFont.fnt");
            signText->setScale(0.3f);
            signText->setPosition({sp.x, sp.y + 6.5f});
            m_world->addChild(signText, 0);
        }

        void makeCloud(float y, float scale, GLubyte opacity, int z, float speed, float startX) {
            static float const bx[] = {0.f, 24.f, 48.f, 72.f, 38.f, 14.f, 62.f};
            static float const by[] = {0.f, 9.f, 5.f, -1.f, -6.f, -6.f, -6.f};
            static float const bs[] = {0.75f, 1.0f, 0.9f, 0.7f, 0.85f, 0.62f, 0.62f};
            auto cloud = CCNode::create();
            for (int i = 0; i < 7; i++) {
                auto spr = CCSprite::create("fx_glow.png"_spr);
                if (!spr) continue;
                spr->setScaleX(bs[i] * 1.5f * scale);
                spr->setScaleY(bs[i] * 0.95f * scale);
                spr->setPosition({bx[i] * scale, by[i] * scale});
                spr->setColor({255, 238, 232});
                spr->setOpacity(opacity);
                spr->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
                cloud->addChild(spr);
            }
            float W = m_W;
            cloud->setPosition({startX, y});
            m_world->addChild(cloud, z);
            float full = (W + 220.f) / speed;
            cloud->runAction(CCSequence::create(
                CCMoveTo::create((W + 110.f - startX) / speed, ccp(W + 110.f, y)),
                CCPlace::create(ccp(-110.f, y)),
                CCRepeatForever::create(CCSequence::create(
                    CCMoveTo::create(full, ccp(W + 110.f, y)),
                    CCPlace::create(ccp(-110.f, y)),
                    nullptr)),
                nullptr));
        }

        void paintAmbient() {
            float W = m_W, Hc = m_Hc, cx = W / 2.f;

            // stars that twinkle
            for (int i = 0; i < 52; i++) {
                float x = CCRANDOM_0_1() * W;
                float y = Hc * (0.32f + 0.68f * CCRANDOM_0_1());
                auto star = fx("fx_glow.png"_spr, {x, y}, 0.1f + CCRANDOM_0_1() * 0.14f, {255, 255, 255}, 230, -26);
                if (!star) break;
                float t = 0.8f + CCRANDOM_0_1();
                star->runAction(CCRepeatForever::create(CCSequence::create(
                    CCDelayTime::create(CCRANDOM_0_1() * 2.f),
                    CCFadeTo::create(t, 50), CCFadeTo::create(t, 240), nullptr)));
            }

            // clouds: some far behind the mountain, some drifting in front of it (but behind the stops)
            for (int i = 0; i < 4; i++) {
                float y = 90.f + (Hc - 190.f) * (static_cast<float>(i) + CCRANDOM_0_1() * 0.7f) / 4.f;
                this->makeCloud(y, 0.8f + CCRANDOM_0_1() * 0.5f, 120, -19, 4.f + CCRANDOM_0_1() * 4.f, CCRANDOM_0_1() * W);
            }
            int nearClouds = std::max(4, static_cast<int>(Hc / 220.f));
            for (int i = 0; i < nearClouds; i++) {
                float y = 120.f + (Hc - 240.f) * (static_cast<float>(i) + CCRANDOM_0_1() * 0.6f) / static_cast<float>(nearClouds);
                this->makeCloud(y, 0.9f + CCRANDOM_0_1() * 0.7f, 105, 3, 6.f + CCRANDOM_0_1() * 7.f, CCRANDOM_0_1() * W);
            }

            // a few birds
            for (int i = 0; i < 3; i++) {
                auto bird = CCDrawNode::create();
                strokeLine(bird, {ccp(-6.f, 2.f), ccp(0.f, -1.5f), ccp(6.f, 2.f)}, 0.8f, col(30, 20, 40), false);
                float y = 120.f + CCRANDOM_0_1() * std::min(Hc * 0.5f, 520.f);
                float x0 = CCRANDOM_0_1() * W;
                float speed = 16.f + CCRANDOM_0_1() * 10.f;
                bird->setScale(0.8f + CCRANDOM_0_1() * 0.5f);
                bird->setPosition({x0, y});
                m_world->addChild(bird, 4);
                bird->runAction(CCRepeatForever::create(CCSequence::create(
                    CCScaleTo::create(0.22f, bird->getScaleX(), bird->getScaleY() * 0.35f),
                    CCScaleTo::create(0.22f, bird->getScaleX(), bird->getScaleY()), nullptr)));
                float full = (W + 80.f) / speed;
                bird->runAction(CCSequence::create(
                    CCMoveTo::create((W + 40.f - x0) / speed, ccp(W + 40.f, y)),
                    CCPlace::create(ccp(-40.f, y)),
                    CCRepeatForever::create(CCSequence::create(
                        CCMoveTo::create(full, ccp(W + 40.f, y)), CCPlace::create(ccp(-40.f, y)), nullptr)),
                    nullptr));
            }

            // fireflies
            for (int i = 0; i < 28; i++) {
                float x = CCRANDOM_0_1() * W;
                float y = 24.f + CCRANDOM_0_1() * std::min(m_Hc * 0.75f, m_peak.y);
                auto fly = fx("fx_glow.png"_spr, {x, y}, 0.2f + CCRANDOM_0_1() * 0.2f, {255, 238, 130}, 220, 8);
                if (!fly) break;
                float dx = (CCRANDOM_0_1() - 0.5f) * 60.f, dy = (CCRANDOM_0_1() - 0.5f) * 40.f;
                float t = 2.f + CCRANDOM_0_1() * 2.5f;
                fly->runAction(CCRepeatForever::create(CCSequence::create(
                    CCEaseSineInOut::create(CCMoveBy::create(t, ccp(dx, dy))),
                    CCEaseSineInOut::create(CCMoveBy::create(t, ccp(-dx, -dy))),
                    nullptr)));
                float f = 0.6f + CCRANDOM_0_1() * 0.9f;
                fly->runAction(CCRepeatForever::create(CCSequence::create(
                    CCFadeTo::create(f, 30), CCFadeTo::create(f, 235), nullptr)));
            }

            // snow blowing around the summit
            for (int i = 0; i < 24; i++) {
                float x = cx - 130.f + CCRANDOM_0_1() * 260.f;
                float top = m_peak.y + 24.f;
                float y = top - CCRANDOM_0_1() * 150.f;
                auto flake = fx("fx_glow.png"_spr, {x, y}, 0.07f + CCRANDOM_0_1() * 0.08f, {255, 255, 255}, 210, 9);
                if (!flake) break;
                float fall = 3.f + CCRANDOM_0_1() * 3.f;
                float sway = (CCRANDOM_0_1() - 0.3f) * 50.f;
                float run = y - (top - 170.f);
                flake->runAction(CCRepeatForever::create(CCSequence::create(
                    CCMoveBy::create(fall * run / 170.f, ccp(sway * run / 170.f, -run)),
                    CCPlace::create(ccp(x, top)),
                    CCMoveBy::create(fall, ccp(sway, -170.f)),
                    CCPlace::create(ccp(x, top)),
                    nullptr)));
            }

            // a glow around the summit
            if (auto aura = fx("fx_glow.png"_spr, {m_peak.x, m_peak.y - 4.f}, 3.4f, {255, 226, 150}, 95, -6)) {
                aura->runAction(CCRepeatForever::create(CCSequence::create(
                    CCEaseSineInOut::create(CCScaleTo::create(2.2f, 3.9f)),
                    CCEaseSineInOut::create(CCScaleTo::create(2.2f, 3.1f)), nullptr)));
            }

            // a shooting star now and then
            if (auto streak = fx("fx_glow.png"_spr, {W * 0.8f, Hc - 30.f}, 0.5f, {255, 255, 255}, 0, -7)) {
                streak->setScaleX(1.8f);
                streak->setScaleY(0.1f);
                streak->setRotation(28.f);
                float start = Hc - 30.f - CCRANDOM_0_1() * 80.f;
                streak->runAction(CCRepeatForever::create(CCSequence::create(
                    CCDelayTime::create(4.f + CCRANDOM_0_1() * 6.f),
                    CCPlace::create(ccp(W * (0.5f + CCRANDOM_0_1() * 0.45f), start)),
                    CCFadeTo::create(0.05f, 255),
                    CCSpawn::create(CCMoveBy::create(0.8f, ccp(-190.f, -100.f)), CCFadeTo::create(0.8f, 0), nullptr),
                    nullptr)));
            }

            // the flag on the summit
            auto pole = CCDrawNode::create();
            seg(pole, {m_peak.x, m_peak.y - 6.f}, {m_peak.x, m_peak.y + 28.f}, 1.7f, col(0, 0, 0));
            seg(pole, {m_peak.x, m_peak.y - 6.f}, {m_peak.x, m_peak.y + 28.f}, 0.85f, col(255, 255, 255));
            m_world->addChild(pole, 6);
            auto cloth = CCDrawNode::create();
            Pts outer = {ccp(-1.f, 1.f), ccp(22.f, -6.f), ccp(-1.f, -14.f)};
            poly(cloth, outer, col(0, 0, 0));
            poly(cloth, {ccp(0.5f, -0.2f), ccp(19.f, -6.f), ccp(0.5f, -12.8f)}, col(236, 52, 52));
            cloth->setPosition({m_peak.x + 1.f, m_peak.y + 28.f});
            m_world->addChild(cloth, 6);
            cloth->runAction(CCRepeatForever::create(CCSequence::create(
                CCEaseSineInOut::create(CCSkewTo::create(0.6f, 0.f, 9.f)),
                CCEaseSineInOut::create(CCSkewTo::create(0.6f, 0.f, -9.f)), nullptr)));
        }

        // ---------------------------------------------------------------- the path

        void drawRoute(CCDrawNode* node, size_t upTo, float outer, float inner, ccColor4F color, ccColor4F shade, bool outline) {
            if (m_route.empty()) return;
            size_t last = std::min(upTo, m_route.size() - 1);
            if (last < 1) return;
            Pts pts(m_route.begin(), m_route.begin() + static_cast<std::ptrdiff_t>(last) + 1);
            if (outline) strokeLine(node, pts, outer, col(0, 0, 0));
            Pts low = pts;
            for (auto& p : low) p.y -= 0.9f;
            strokeLine(node, low, inner, shade);
            strokeLine(node, pts, inner, color);
        }

        void drawGold(size_t upToRoute) {
            m_gold->clear();
            drawRoute(m_gold, upToRoute, 0.f, 3.1f, col(255, 216, 72), col(206, 142, 24), false);
        }

        // ---------------------------------------------------------------- stops

        CCNode* makeGroup(ccColor3B color, bool lock, bool done, int number) {
            auto group = CCNode::create();
            group->setContentSize({kStopSize, kStopSize});
            group->setAnchorPoint({0.5f, 0.5f});
            group->setPosition({kStopSize / 2.f, kStopSize / 2.f});
            auto art = CCDrawNode::create();
            float c = kStopSize / 2.f;
            disc(art, {c, c - 2.4f}, 17.8f, col(0, 0, 0, 85), 30);          // soft shadow
            disc(art, {c, c}, 16.4f, col(0, 0, 0), 30);                      // outline
            disc(art, {c, c}, 14.4f, col3(color, -0.13f), 30);               // darker rim
            disc(art, {c, c + 0.8f}, 12.6f, col3(color), 30);                // body
            disc(art, {c, c + 2.2f}, 9.6f, col3(color, 0.15f), 30);          // lighter top
            blob(art, {c - 4.6f, c + 7.6f}, 4.4f, 2.1f, col(255, 255, 255, 120), 14); // shine
            group->addChild(art);
            if (lock) {
                if (auto spr = CCSprite::createWithSpriteFrameName("GJ_lock_001.png")) {
                    spr->setScale(0.6f);
                    spr->setPosition({c, c});
                    group->addChild(spr, 2);
                }
            } else {
                auto num = CCLabelBMFont::create(std::to_string(number).c_str(), "bigFont.fnt");
                num->setScale(number >= 10 ? 0.38f : 0.48f);
                num->setPosition({c, c});
                group->addChild(num, 2);
                if (done) {
                    if (auto tick = CCSprite::createWithSpriteFrameName("GJ_completesIcon_001.png")) {
                        tick->setScale(0.5f);
                        tick->setPosition({kStopSize - 6.f, kStopSize - 6.f});
                        group->addChild(tick, 3);
                    }
                }
            }
            return group;
        }

        Vis visOf(int i) const {
            if (m_beaten[i]) return Vis::Beaten;
            if (i <= m_current || m_forced.contains(m_trail.levels[i].id)) return Vis::Open;
            return Vis::Locked;
        }

        void showVis(int i, Vis v, bool animate) {
            auto& s = m_stops[i];
            auto reveal = [&](CCNode* group, bool on) {
                group->stopAllActions();
                group->setVisible(on);
                group->setScale(1.f);
            };
            Vis old = s.vis;
            s.vis = v;

            if (!animate || old == v) {
                reveal(s.lockGroup, v == Vis::Locked);
                reveal(s.openGroup, v == Vis::Open);
                reveal(s.doneGroup, v == Vis::Beaten);
                if (s.glow) s.glow->setVisible(v == Vis::Beaten);
                return;
            }

            // the old look shrinks away, the new one pops in
            CCNode* from = old == Vis::Locked ? s.lockGroup : (old == Vis::Open ? s.openGroup : s.doneGroup);
            CCNode* to = v == Vis::Locked ? s.lockGroup : (v == Vis::Open ? s.openGroup : s.doneGroup);
            reveal(s.lockGroup, false);
            reveal(s.openGroup, false);
            reveal(s.doneGroup, false);
            from->setVisible(true);
            from->runAction(CCSequence::create(
                CCEaseBackIn::create(CCScaleTo::create(0.22f, 0.f)),
                CCHide::create(), nullptr));
            to->setScale(0.f);
            to->setVisible(true);
            to->runAction(CCSequence::create(
                CCDelayTime::create(0.2f),
                CCEaseBackOut::create(CCScaleTo::create(0.35f, 1.f)), nullptr));
            if (s.glow) {
                s.glow->setVisible(v == Vis::Beaten);
                if (v == Vis::Beaten) {
                    s.glow->setOpacity(0);
                    s.glow->runAction(CCFadeTo::create(0.6f, 150));
                }
            }
        }

        // ---------------------------------------------------------------- the player marker

        CCPoint markerSpot(int stop) const {
            if (stop >= static_cast<int>(m_stops.size())) return CCPoint(m_peak.x, m_peak.y + 14.f);
            return CCPoint(m_stops[stop].pos.x, m_stops[stop].pos.y + 25.f);
        }

        void makeMarker() {
            auto holder = CCNode::create();
            auto shadow = CCDrawNode::create();
            blob(shadow, {0.f, -17.f}, 9.f, 3.6f, col(0, 0, 0, 70), 16);
            holder->addChild(shadow);
            auto gm = GameManager::sharedState();
            if (auto player = SimplePlayer::create(gm->getPlayerFrame())) {
                player->setColor(gm->colorForIdx(gm->getPlayerColor()));
                player->setSecondColor(gm->colorForIdx(gm->getPlayerColor2()));
                player->setScale(0.62f);
                holder->addChild(player);
                // a little hop, forever
                player->runAction(CCRepeatForever::create(CCSequence::create(
                    CCEaseSineOut::create(CCMoveBy::create(0.45f, ccp(0.f, 6.f))),
                    CCEaseSineIn::create(CCMoveBy::create(0.45f, ccp(0.f, -6.f))),
                    nullptr)));
            }
            m_marker = holder;
            m_world->addChild(m_marker, 15);
        }

        // ---------------------------------------------------------------- build

        bool init(Trail trail) {
            if (!CCLayer::init()) return false;
            m_trail = std::move(trail);
            this->setKeypadEnabled(true);

            auto size = CCDirector::get()->getWinSize();
            m_W = size.width;
            m_H = size.height;
            float cx = m_W / 2.f;
            int n = static_cast<int>(m_trail.levels.size());

            // what is beaten, and how far you have got
            auto gsm = GameStatsManager::sharedState();
            m_beaten.assign(n, false);
            for (int i = 0; i < n; i++) m_beaten[i] = gsm && gsm->hasCompletedOnlineLevel(m_trail.levels[i].id);
            m_current = 0;
            while (m_current < n && m_beaten[m_current]) m_current++;
            for (int id : Mod::get()->getSavedValue<std::vector<int>>("forced-unlocks")) m_forced.insert(id);
            int beatenCount = static_cast<int>(std::count(m_beaten.begin(), m_beaten.end(), true));

            // the shape of the mountain
            float stepY = 36.f;
            float yLow = 76.f;
            float yHigh = yLow + stepY * static_cast<float>(std::max(0, n - 1));
            float peakY = yHigh + 74.f;
            m_Hc = std::max(m_H, peakY + 44.f);
            float baseHalf = std::min(m_W * 0.46f, 205.f + peakY * 0.05f);
            int M = std::clamp(static_cast<int>(static_cast<float>(n) * 0.8f) + 2, 9, 26);
            m_peak = CCPoint(cx + 6.f, peakY);
            for (int k = 0; k <= M; k++) {
                float f = static_cast<float>(k) / static_cast<float>(M);
                float y = 12.f + (peakY - 12.f) * f;
                float hw = baseHalf * std::pow(1.f - f, 0.88f);
                if (k == M) {
                    m_left.push_back(m_peak);
                    m_right.push_back(m_peak);
                    m_ridge.push_back(m_peak);
                    break;
                }
                m_left.push_back({cx - hw * (1.f + 0.07f * std::sin(k * 2.3f + 0.4f)), y});
                m_right.push_back({cx + hw * (1.f + 0.07f * std::sin(k * 2.1f + 2.1f)), y});
                m_ridge.push_back({cx - 12.f + 9.f * std::sin(k * 1.6f), y});
            }

            // the scrolling view
            m_scroll = ScrollLayer::create(CCSize(m_W, m_H));
            m_scroll->setAnchorPoint({0.f, 0.f});
            m_scroll->setPosition({0.f, 0.f});
            m_scroll->m_contentLayer->setContentSize({m_W, m_Hc});
            this->addChild(m_scroll, 0);
            m_world = CCNode::create();
            m_world->setContentSize({m_W, m_Hc});
            m_world->setAnchorPoint({0.f, 0.f});
            m_world->setPosition({0.f, 0.f});
            m_scroll->m_contentLayer->addChild(m_world);

            this->paintSky();
            this->paintMountain();

            // where each stop sits on the mountain
            std::vector<CCPoint> stopPos;
            for (int i = 0; i < n; i++) {
                float y = yLow + stepY * static_cast<float>(i);
                float xl = edgeX(m_left, y) + 28.f;
                float xr = edgeX(m_right, y) - 28.f;
                float side = 0.5f + ((i % 2 == 0) ? -0.34f : 0.34f) + 0.05f * std::sin(i * 1.9f);
                float x = xr - xl < 12.f ? (xl + xr) / 2.f : xl + (xr - xl) * side;
                stopPos.push_back({x, y});
            }

            // the winding path: start of the trail, every stop, then the summit
            std::vector<CCPoint> key;
            key.push_back({cx - 6.f, 16.f});
            for (auto const& p : stopPos) key.push_back(p);
            key.push_back({m_peak.x, m_peak.y - 8.f});
            for (size_t i = 0; i + 1 < key.size(); i++) {
                if (i >= 1) m_routeAt.push_back(static_cast<int>(m_route.size()));
                for (int s = 0; s < 8; s++) {
                    float t = static_cast<float>(s) / 8.f;
                    float e = t * t * (3.f - 2.f * t);
                    m_route.push_back({key[i].x + (key[i + 1].x - key[i].x) * e, key[i].y + (key[i + 1].y - key[i].y) * t});
                }
            }
            if (n > 0) m_routeAt.resize(n);
            m_route.push_back(key.back());

            auto pathDrawn = CCDrawNode::create();
            m_world->addChild(pathDrawn, -4);
            drawRoute(pathDrawn, m_route.size() - 1, 6.3f, 4.5f, col(170, 142, 100), col(108, 86, 58), true);
            m_gold = CCDrawNode::create();
            m_world->addChild(m_gold, -3);

            this->paintAmbient();
            this->makeMarker();

            // the stops
            auto stopMenu = CCMenu::create();
            stopMenu->setPosition({0.f, 0.f});
            m_world->addChild(stopMenu, 10);
            for (int i = 0; i < n; i++) {
                auto const& lvl = m_trail.levels[i];
                Stop s;
                s.pos = stopPos[i];
                if (auto glow = fx("fx_glow.png"_spr, s.pos, 0.9f, {255, 214, 80}, 150, 5)) {
                    glow->setVisible(false);
                    s.glow = glow;
                }
                auto holder = CCNode::create();
                holder->setContentSize({kStopSize, kStopSize});
                holder->setAnchorPoint({0.5f, 0.5f});
                s.lockGroup = makeGroup({104, 108, 124}, true, false, i + 1);
                s.openGroup = makeGroup(tierColor(lvl.rating), false, false, i + 1);
                s.doneGroup = makeGroup({255, 208, 64}, false, true, i + 1);
                holder->addChild(s.lockGroup);
                holder->addChild(s.openGroup);
                holder->addChild(s.doneGroup);
                s.item = CCMenuItemSpriteExtra::create(holder, this, menu_selector(MapLayer::onStop));
                s.item->setTag(i);
                s.item->setPosition(s.pos);
                stopMenu->addChild(s.item);
                m_stops.push_back(s);
            }

            // how far you had got the last time you looked, so the climb can play out
            int before = saved::lastSeen(m_trail);
            bool climb = before >= 0 && before < m_current;
            int shownCurrent = climb ? before : m_current;
            for (int i = 0; i < n; i++) {
                Vis v;
                if (climb && i >= shownCurrent) v = (i == shownCurrent) ? Vis::Open : (m_beaten[i] && i > m_current ? Vis::Beaten : Vis::Locked);
                else v = visOf(i);
                showVis(i, v, false);
            }

            // a ring pulsing on the level you are on now
            if (m_current < n) {
                this->addRing(m_current, m_trail.levels[m_current].rating);
            }

            // light that runs up the part of the path you have already climbed
            size_t goldTo = m_current < n ? static_cast<size_t>(m_routeAt[m_current]) : m_route.size() - 1;
            if (climb) goldTo = static_cast<size_t>(m_routeAt[shownCurrent]);
            this->drawGold(goldTo);
            this->startSpark(goldTo);

            // the marker
            CCPoint spot = markerSpot(climb ? shownCurrent : m_current);
            m_marker->setPosition(spot);

            this->buildOverlay(beatenCount);

            // start with the level you are on in view
            float focus = (climb ? m_stops[shownCurrent].pos.y : (m_current < n ? m_stops[m_current].pos.y : m_peak.y));
            this->scrollTo(focus);

            if (before < 0) {
                // first time: the marker drops in
                m_marker->setPositionY(spot.y + 90.f);
                m_marker->runAction(CCEaseBounceOut::create(CCMoveTo::create(0.9f, spot)));
            } else if (climb) {
                this->playClimb(before);
            }
            saved::setLastSeen(m_trail, m_current);
            saved::remember(m_trail);
            m_ready = true;

            if (m_current >= n && n > 0) {
                // the whole trail is done: fireworks at the summit now and then
                m_world->runAction(CCRepeatForever::create(CCSequence::create(
                    CCDelayTime::create(1.6f),
                    CallFuncExt::create([this]() {
                        float a = (CCRANDOM_0_1() - 0.5f) * 120.f;
                        float b = (CCRANDOM_0_1() - 0.2f) * 90.f;
                        static ccColor3B const palette[] = {{255, 214, 70}, {255, 110, 90}, {120, 230, 255}, {170, 255, 120}};
                        this->burst({m_peak.x + a, m_peak.y + 20.f + b}, 14, palette[rand() % 4], 46.f);
                    }),
                    nullptr)));
            }

            this->scheduleUpdate();
            return true;
        }

        void addRing(int index, double rating) {
            if (m_ring) {
                m_ring->removeFromParent();
                m_ring = nullptr;
            }
            auto tint = tierColor(rating);
            auto ring = fx("fx_ring.png"_spr, m_stops[index].pos, 0.3f, tint, 230, 9);
            if (!ring) return;
            m_ring = ring;
            ring->runAction(CCRepeatForever::create(CCSequence::create(
                CCSpawn::create(CCScaleTo::create(1.3f, 0.82f), CCFadeTo::create(1.3f, 0), nullptr),
                CCScaleTo::create(0.f, 0.3f),
                CCFadeTo::create(0.f, 230),
                nullptr)));
        }

        // a small light that runs along the climbed part of the path, again and again
        void startSpark(size_t upTo) {
            if (upTo < 4) return;
            auto spark = fx("fx_glow.png"_spr, m_route[0], 0.5f, {255, 236, 150}, 255, 7);
            if (!spark) return;
            auto seq = CCArray::create();
            for (size_t i = 3; i <= upTo; i += 3) {
                float len = ccpDistance(m_route[i - 3], m_route[i]);
                seq->addObject(CCMoveTo::create(len / 110.f, m_route[i]));
            }
            seq->addObject(CCFadeTo::create(0.3f, 0));
            seq->addObject(CCDelayTime::create(1.2f));
            seq->addObject(CCPlace::create(m_route[0]));
            seq->addObject(CCFadeTo::create(0.01f, 255));
            spark->runAction(CCRepeatForever::create(CCSequence::create(seq)));
        }

        void scrollTo(float worldY) {
            float maxScroll = std::max(0.f, m_Hc - m_H);
            float bottom = std::clamp(worldY - m_H * 0.42f, 0.f, maxScroll);
            m_scroll->m_contentLayer->setPositionY(-bottom);
        }

        // the marker walks up from the level you were on to the one you are on now
        void playClimb(int from) {
            int n = static_cast<int>(m_stops.size());
            m_following = true;
            auto seq = CCArray::create();
            for (int i = from; i < m_current; i++) {
                int a = m_routeAt[i];
                int b = (i + 1 < n) ? m_routeAt[i + 1] : static_cast<int>(m_route.size()) - 1;
                for (int r = a + 1; r <= b; r++) {
                    float len = ccpDistance(m_route[r - 1], m_route[r]);
                    CCPoint to = r == b && i + 1 < n ? markerSpot(i + 1) : CCPoint(m_route[r].x, m_route[r].y + 25.f);
                    seq->addObject(CCMoveTo::create(len / 150.f, to));
                }
                seq->addObject(CallFuncExt::create([this, i, b]() { this->reached(i, b); }));
                seq->addObject(CCDelayTime::create(0.45f));
            }
            seq->addObject(CallFuncExt::create([this]() { this->finishClimb(); }));
            m_marker->runAction(CCSequence::create(seq));
        }

        // the marker got to the end of level i: it is beaten, and the next one opens
        void reached(int i, int routeIndex) {
            int n = static_cast<int>(m_stops.size());
            this->drawGold(static_cast<size_t>(routeIndex));
            showVis(i, Vis::Beaten, true);
            burst(m_stops[i].pos, 10, {255, 214, 70}, 34.f);
            if (i + 1 < n) {
                showVis(i + 1, m_beaten[i + 1] ? Vis::Beaten : Vis::Open, true);
                this->addRing(i + 1, m_trail.levels[i + 1].rating);
            } else if (auto ring = m_ring) {
                ring->removeFromParent();
                m_ring = nullptr;
            }
        }

        void finishClimb() {
            m_following = false;
            int n = static_cast<int>(m_stops.size());
            FMODAudioEngine::sharedEngine()->playEffect("achievement_01.ogg");
            if (m_current < n) {
                auto where = m_stops[m_current].pos;
                burst(where, 22, tierColor(m_trail.levels[m_current].rating), 54.f);
                auto text = CCLabelBMFont::create("LEVEL UNLOCKED!", "goldFont.fnt");
                text->setScale(0.1f);
                text->setPosition({where.x, where.y + 52.f});
                m_world->addChild(text, 45);
                text->runAction(CCSequence::create(
                    CCEaseBackOut::create(CCScaleTo::create(0.35f, 0.6f)),
                    CCDelayTime::create(1.4f),
                    CCSpawn::create(CCMoveBy::create(0.5f, ccp(0.f, 18.f)), CCFadeTo::create(0.5f, 0), nullptr),
                    CCRemoveSelf::create(), nullptr));
            } else {
                burst({m_peak.x, m_peak.y + 20.f}, 36, {255, 214, 70}, 90.f);
                auto text = CCLabelBMFont::create("TRAIL COMPLETE!", "goldFont.fnt");
                text->setScale(0.1f);
                text->setPosition({m_peak.x, m_peak.y - 40.f});
                m_world->addChild(text, 45);
                text->runAction(CCSequence::create(
                    CCEaseBackOut::create(CCScaleTo::create(0.4f, 0.8f)),
                    CCDelayTime::create(2.2f),
                    CCSpawn::create(CCMoveBy::create(0.6f, ccp(0.f, 18.f)), CCFadeTo::create(0.6f, 0), nullptr),
                    CCRemoveSelf::create(), nullptr));
            }
        }

        // ---------------------------------------------------------------- fixed screen parts

        void buildOverlay(int beatenCount) {
            float W = m_W, H = m_H;
            int n = static_cast<int>(m_trail.levels.size());

            // a dark fade along the top, so the title stays readable over the mountain
            auto fade = CCLayerGradient::create(ccc4(0, 0, 0, 215), ccc4(0, 0, 0, 0));
            fade->setContentSize({W, 74.f});
            fade->setPosition({0.f, H - 74.f});
            this->addChild(fade, 8);

            auto title = ui::fitLabel(m_trail.title, "bigFont.fnt", 0.6f, W - 240.f);
            title->setAnchorPoint({0.f, 0.5f});
            title->setPosition({54.f, H - 18.f});
            this->addChild(title, 9);

            if (n > 0) {
                auto sub = CCLabelBMFont::create(
                    fmt::format("{} / {} beaten   -   Tier {:.1f} to {:.1f}", beatenCount, n,
                        m_trail.levels.front().rating, m_trail.levels.back().rating).c_str(), "goldFont.fnt");
                sub->setAnchorPoint({0.f, 0.5f});
                sub->setScale(0.4f);
                sub->setPosition({54.f, H - 38.f});
                this->addChild(sub, 9);
                m_sub = sub;
            }

            // the back arrow sits above the dark fade
            if (auto back = ui::addBackButton(this, menu_selector(MapLayer::onBack))) back->setZOrder(20);

            auto side = CCMenu::create();
            side->setPosition({0.f, 0.f});
            auto listBtn = ui::textButton("List", 40, this, menu_selector(MapLayer::onList), "GJ_button_04.png", 0.6f, 24.f);
            listBtn->setPosition({W - 34.f, H - 20.f});
            side->addChild(listBtn);
            float nextX = W - 34.f - 56.f;
            if (!saved::contains(m_trail)) {
                auto saveBtn = ui::textButton("Save", 40, this, menu_selector(MapLayer::onSave), "GJ_button_01.png", 0.6f, 24.f);
                saveBtn->setPosition({nextX, H - 20.f});
                side->addChild(saveBtn);
                m_saveBtn = saveBtn;
                m_saveX = nextX;
                nextX -= 56.f;
            }
            if (m_trail.title == "Your Trail") {
                auto newBtn = ui::textButton("New", 40, this, menu_selector(MapLayer::onRebuild), "GJ_button_04.png", 0.6f, 24.f);
                newBtn->setPosition({nextX, H - 20.f});
                side->addChild(newBtn);
            }
            this->addChild(side, 21);

#ifdef GEODE_IS_DESKTOP
            char const* hintText = "Scroll to climb. Hover a stop for its name, click to open it.";
#else
            char const* hintText = "Swipe to climb. Tap a stop for its name, tap again to open it.";
#endif
            auto hint = CCLabelBMFont::create(hintText, "goldFont.fnt");
            hint->setScale(0.4f);
            hint->setPosition({W / 2.f, 12.f});
            hint->setOpacity(0);
            hint->runAction(CCSequence::create(
                CCDelayTime::create(0.8f), CCFadeTo::create(0.5f, 255),
                CCDelayTime::create(4.5f), CCFadeTo::create(1.f, 0), CCRemoveSelf::create(), nullptr));
            this->addChild(hint, 9);
        }

        // ---------------------------------------------------------------- names on hover

        void clearTip() {
            if (m_tip) {
                m_tip->removeFromParent();
                m_tip = nullptr;
            }
        }

        void showTip(int index) {
            this->clearTip();
            auto const& lvl = m_trail.levels[index];
            bool locked = m_stops[index].vis == Vis::Locked;

            auto name = ui::fitLabel(fmt::format("{}. {}", index + 1, lvl.name), "bigFont.fnt", 0.46f, 210.f);
            std::string detail;
            if (locked && m_unlockIndex == index && m_unlockClicks > 0) {
                int left = 3 - m_unlockClicks;
                detail = fmt::format("Locked. Click {} more {} to unlock", left, left == 1 ? "time" : "times");
            } else if (locked && index > 0) {
                detail = fmt::format("Beat {} to unlock (or click 3 times)", m_trail.levels[index - 1].name);
            } else {
                detail = fmt::format("by {}   {}", lvl.creator, ui::tierText(lvl.rating));
            }
            auto sub = ui::fitLabel(detail, "chatFont.fnt", 0.72f, 230.f);
            sub->setColor(locked ? ccColor3B{255, 170, 120} : ccColor3B{225, 225, 225});

            float w = std::max(name->getContentSize().width * name->getScale(), sub->getContentSize().width * sub->getScale()) + 22.f;
            float h = 38.f;
            auto tip = CCNode::create();
            auto back = CCScale9Sprite::create("square02b_001.png");
            back->setContentSize({w, h});
            back->setColor({0, 0, 0});
            back->setOpacity(200);
            tip->addChild(back);
            name->setPosition({0.f, 7.f});
            tip->addChild(name, 1);
            sub->setPosition({0.f, -9.f});
            tip->addChild(sub, 1);

            auto const& p = m_stops[index].pos;
            float x = std::clamp(p.x, w / 2.f + 6.f, m_W - w / 2.f - 6.f);
            float y = p.y + 34.f + h / 2.f;
            if (y + h / 2.f > m_Hc - 4.f) y = p.y - 34.f - h / 2.f;
            tip->setPosition({x, y});
            tip->setScale(0.85f);
            tip->runAction(CCEaseBackOut::create(CCScaleTo::create(0.15f, 1.f)));
            m_world->addChild(tip, 60);
            m_tip = tip;
        }

        void setHover(int index) {
            if (m_hover >= 0 && m_hover < static_cast<int>(m_stops.size()) && m_hover != m_selected) {
                m_stops[m_hover].item->setScale(1.f);
                m_stops[m_hover].item->m_baseScale = 1.f;
            }
            m_hover = index;
            if (index >= 0) {
                m_stops[index].item->setScale(1.18f);
                m_stops[index].item->m_baseScale = 1.18f;
                this->showTip(index);
            } else if (m_selected < 0) {
                this->clearTip();
            }
        }

    public:
        static MapLayer* create(Trail trail) {
            auto ret = new MapLayer();
            if (ret->init(std::move(trail))) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        void onEnter() override {
            CCLayer::onEnter();
            if (m_ready) this->refreshProgress();
        }

        void update(float) override {
            if (m_following && m_marker) {
                float maxScroll = std::max(0.f, m_Hc - m_H);
                float want = std::clamp(m_marker->getPositionY() - m_H * 0.42f, 0.f, maxScroll);
                float now = -m_scroll->m_contentLayer->getPositionY();
                m_scroll->m_contentLayer->setPositionY(-(now + (want - now) * 0.12f));
            }
#ifdef GEODE_IS_DESKTOP
            if (m_stops.empty()) return;
            auto local = m_world->convertToNodeSpace(geode::cocos::getMousePos());
            int best = -1;
            float bestDist = 22.f * 22.f;
            for (int i = 0; i < static_cast<int>(m_stops.size()); i++) {
                float dx = m_stops[i].pos.x - local.x, dy = m_stops[i].pos.y - local.y;
                float d = dx * dx + dy * dy;
                if (d < bestDist) {
                    bestDist = d;
                    best = i;
                }
            }
            if (best != m_hover) this->setHover(best);
#endif
        }

        void onStop(CCObject* sender) {
            int index = static_cast<CCNode*>(sender)->getTag();
            if (index < 0 || index >= static_cast<int>(m_stops.size())) return;
            auto& s = m_stops[index];
            if (s.vis == Vis::Locked) {
                // three quick clicks unlock it anyway
                double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
                if (m_unlockIndex != index || now - m_unlockTime > 3.0) {
                    m_unlockIndex = index;
                    m_unlockClicks = 0;
                }
                m_unlockClicks++;
                m_unlockTime = now;
                if (m_unlockClicks >= 3) {
                    this->forceUnlock(index);
                    return;
                }
                // not yet: a little shake and how many clicks are left
                s.item->stopAllActions();
                s.item->runAction(CCSequence::create(
                    CCMoveBy::create(0.05f, ccp(-4.f, 0.f)), CCMoveBy::create(0.1f, ccp(8.f, 0.f)),
                    CCMoveBy::create(0.1f, ccp(-8.f, 0.f)), CCMoveBy::create(0.05f, ccp(4.f, 0.f)), nullptr));
                m_selected = index;
                this->showTip(index);
                return;
            }
#ifdef GEODE_IS_DESKTOP
            this->open(index);
#else
            if (m_selected == index) {
                this->open(index);
            } else {
                m_selected = index;
                this->showTip(index);
            }
#endif
        }

        void forceUnlock(int index) {
            m_unlockIndex = -1;
            m_unlockClicks = 0;
            int id = m_trail.levels[index].id;
            m_forced.insert(id);
            auto list = Mod::get()->getSavedValue<std::vector<int>>("forced-unlocks");
            if (std::find(list.begin(), list.end(), id) == list.end()) list.push_back(id);
            if (list.size() > 600) list.erase(list.begin(), list.begin() + 100);
            Mod::get()->setSavedValue<std::vector<int>>("forced-unlocks", list);

            this->clearTip();
            m_selected = -1;
            showVis(index, m_beaten[index] ? Vis::Beaten : Vis::Open, true);
            burst(m_stops[index].pos, 14, tierColor(m_trail.levels[index].rating), 40.f);
            FMODAudioEngine::sharedEngine()->playEffect("achievement_01.ogg");
            if (m_hover == index) this->showTip(index);
        }

        // you come back to this screen after playing a level: did you beat anything new?
        void refreshProgress() {
            int n = static_cast<int>(m_trail.levels.size());
            auto gsm = GameStatsManager::sharedState();
            std::vector<bool> now(n, false);
            for (int i = 0; i < n; i++) now[i] = gsm && gsm->hasCompletedOnlineLevel(m_trail.levels[i].id);
            if (now == m_beaten) return;
            m_beaten = now;

            int cur = 0;
            while (cur < n && m_beaten[cur]) cur++;
            int before = m_current;
            int beatenCount = static_cast<int>(std::count(m_beaten.begin(), m_beaten.end(), true));
            if (m_sub) {
                m_sub->setString(fmt::format("{} / {} beaten   -   Tier {:.1f} to {:.1f}", beatenCount, n,
                    m_trail.levels.front().rating, m_trail.levels.back().rating).c_str());
            }
            m_current = cur;
            saved::setLastSeen(m_trail, m_current);
            if (cur > before) {
                this->playClimb(before);   // the marker walks up and the next level opens
            } else {
                for (int i = 0; i < n; i++) showVis(i, visOf(i), false);
            }
        }

        void open(int index) {
            ui::openLevelSearch(std::to_string(m_trail.levels[index].id));
        }

        void onSave(CCObject*) {
            saved::add(m_trail);
            if (m_saveBtn) {
                m_saveBtn->removeFromParent();
                m_saveBtn = nullptr;
            }
            auto label = CCLabelBMFont::create("Saved!", "goldFont.fnt");
            label->setScale(0.5f);
            label->setPosition({m_saveX, m_H - 20.f});
            this->addChild(label, 10);
        }

        void onRebuild(CCObject*) {
            Ref<MapLayer> self = this;
            createQuickPopup("New trail", "Build a brand new <cy>Your Trail</c> from your current level? This one will be replaced.",
                "No", "Build", [self](FLAlertLayer*, bool yes) {
                    if (!yes || !self->getParent()) return;
                    Ref<LoadingCircle> circle = ui::busy(self.data());
                    flows::yourTrail([self, circle](flows::Outcome out) {
                        circle->fadeAndRemove();
                        if (!self->getParent()) return;
                        if (!out.ok) {
                            ui::showError(out.error.empty() ? "Something went wrong." : out.error);
                            return;
                        }
                        screens::showMap(std::move(out.trail), true);
                    }, true);
                });
        }

        void onList(CCObject*) { screens::showTrail(m_trail, false); }
        void onBack(CCObject*) { this->keyBackClicked(); }
        void keyBackClicked() override { ui::popLayer(); }
    };
}

void screens::showMap(Trail trail, bool replaceCurrent) {
    if (trail.levels.empty()) {
        ui::showError("This trail is empty.");
        return;
    }
    auto layer = MapLayer::create(std::move(trail));
    if (!layer) return;
    if (replaceCurrent) ui::replaceLayer(layer);
    else ui::pushLayer(layer);
}
