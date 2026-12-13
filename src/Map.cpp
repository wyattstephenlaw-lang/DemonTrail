#include "Draw.hpp"
#include "Builder.hpp"
#include "Saved.hpp"
#include "Scenery.hpp"
#include "ThemeArt.hpp"
#include <Geode/ui/GeodeUI.hpp>
#include "Screens.hpp"
#include "Ui.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <set>

using namespace geode::prelude;
using namespace draw;
using draw::Pts;

// A trail as a tall mountain. The path winds up it, every level is a stop on the path, and each
// stop opens only after the one before it has been beaten. Scroll to climb.

namespace {
    ccColor3B tierColor(double rating) { return ui::tierColor(rating); }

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
    constexpr float kRawW = 84.f, kRawH = 86.f;       // the size the castle is drawn at
    constexpr float kCastleScale = 0.6f;               // and how much smaller it is on the map
    constexpr float kCastleW = kRawW * kCastleScale, kCastleH = kRawH * kCastleScale;
    constexpr float kCastleLift = 21.f; // how far above the peak the middle of the castle sits


    int g_focusNext = -1; // after a level was swapped, the map opens scrolled to it

    class MapLayer : public CCLayer {
    protected:
        Trail m_trail;
        ScrollLayer* m_scroll = nullptr;
        CCNode* m_world = nullptr;
        float m_W = 0.f, m_H = 0.f, m_Hc = 0.f;
        float m_baseY = 0.f;     // where the grass of the island is (the mountain stands on it)
        float m_baseHalf = 0.f;  // half the width of the mountain at its foot
        CCPoint m_peak;
        std::vector<CCPoint> m_left, m_right, m_ridge;
        std::vector<Stop> m_stops;
        std::vector<CCPoint> m_route;
        std::vector<int> m_routeAt;       // where each stop sits in m_route
        std::vector<bool> m_beaten;
        int m_current = 0;                // levels beaten in a row from the start
        bool m_unlockAll = false;         // the "unlock every level" setting
        int m_holdIndex = -1;             // which stop is being held down
        float m_holdTime = 0.f;
        bool m_holdFired = false;
        int m_suppress = -1;              // a hold opened the menu, so the tap that ends it must not open the level
        float m_suppressClear = -1.f;
        bool m_busyChange = false;
        CCNode* m_options = nullptr;      // the little menu above a level
        int m_optionsFor = -1;
        float m_optionsScroll = 0.f;
        float m_optionsAge = 0.f;
        float m_clock = 0.f;
        float m_lastRight = -10.f;
        ui::Bar m_bar;
#ifdef GEODE_IS_DESKTOP
        ListenerHandle m_mouseHandle;
#endif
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

        // ---------------------------------------------------------------- settings

        static bool flag(char const* key) { return Mod::get()->getSettingValue<bool>(key); }

        // the colour of the light that shows how far you have climbed
        static void progressColors(ccColor4F& light, ccColor4F& shade, ccColor3B& spark) {
            auto name = Mod::get()->getSettingValue<std::string>("progress-color");
            if (name == "Green") { light = col(120, 235, 90); shade = col(40, 140, 40); spark = {200, 255, 170}; }
            else if (name == "Cyan") { light = col(90, 225, 255); shade = col(30, 120, 190); spark = {200, 245, 255}; }
            else if (name == "Pink") { light = col(255, 130, 200); shade = col(190, 60, 140); spark = {255, 210, 235}; }
            else if (name == "White") { light = col(255, 255, 255); shade = col(170, 180, 200); spark = {255, 255, 255}; }
            else { light = col(255, 216, 72); shade = col(206, 142, 24); spark = {255, 236, 150}; }
        }

        void chime() {
            if (flag("sounds")) FMODAudioEngine::sharedEngine()->playEffect("achievement_01.ogg");
        }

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
            if (!flag("celebration-effects")) return;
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

        // makes a node drift across the sky from left to right, forever
        void drift(CCNode* node, float y, float speed, float startX, float margin) {
            float W = m_W;
            node->setPosition({startX, y});
            float full = (W + margin * 2.f) / speed;
            node->runAction(CCSequence::create(
                CCMoveTo::create(std::max(0.1f, (W + margin - startX) / speed), ccp(W + margin, y)),
                CCPlace::create(ccp(-margin, y)),
                CCRepeatForever::create(CCSequence::create(
                    CCMoveTo::create(full, ccp(W + margin, y)),
                    CCPlace::create(ccp(-margin, y)),
                    nullptr)),
                nullptr));
        }

        void paintSky() {
            float W = m_W, Hc = m_Hc;
            scenery::sky(m_world, W, Hc, -30);
            scenery::sun(m_world, ccp(W * 0.8f, Hc - 78.f), 1.f, -29);
            auto const& th = scenery::theme();

            // night: stars all over the sky
            if (th.stars) {
                int stars = static_cast<int>(Hc / 6.f);
                for (int i = 0; i < stars; i++) {
                    auto star = CCSprite::create("fx_glow.png"_spr);
                    if (!star) break;
                    star->setPosition({W * noise(i, 301), m_baseY + 20.f + (Hc - m_baseY - 20.f) * noise(i, 302)});
                    star->setScale(0.05f + 0.09f * noise(i, 303));
                    star->setColor({220, 232, 255});
                    star->setOpacity(210);
                    star->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
                    m_world->addChild(star, -28);
                    if (flag("ambient-effects")) {
                        float t = 0.8f + noise(i, 304) * 1.4f;
                        star->runAction(CCRepeatForever::create(CCSequence::create(
                            CCDelayTime::create(noise(i, 305) * 2.f), CCFadeTo::create(t, 60), CCFadeTo::create(t, 220), nullptr)));
                    }
                }
            }

            // the ground far below the island (sea, lava, dunes or cream) and the sky art of the theme
            themeart::ground(m_world, W, m_baseY, flag("ambient-effects"));
            themeart::sky(m_world, W, Hc, m_baseY, flag("ambient-effects"));

            // far away: little islands floating about (behind the mountain, so they stay small and out of the way)
            int count = 3 + static_cast<int>(Hc / 420.f);
            for (int i = 0; i < count; i++) {
                float t = (static_cast<float>(i) + 0.3f + 0.4f * noise(i, 5)) / static_cast<float>(count);
                float y = m_baseY + 90.f + (m_peak.y - m_baseY) * t;
                bool left = i % 2 == 0;
                float x = left ? W * (0.06f + 0.12f * noise(i, 6)) : W * (0.82f + 0.12f * noise(i, 7));
                auto islet = scenery::islet(0.55f + 0.35f * noise(i, 8), i + 3, true);
                islet->setPosition({x, y});
                m_world->addChild(islet, -20);
            }
        }

        void paintMountain() {
            float W = m_W, cx = W / 2.f;
            float peakY = m_peak.y;
            float baseY = m_baseY;
            float baseHalf = m_baseHalf;
            float ry = 26.f;
            float rx = baseHalf + 64.f;
            float h = peakY - baseY;

            // the island itself: rock, soil and grass (the grass lip goes in front of the mountain's foot)
            scenery::island(m_world, cx, baseY, rx, ry, 150.f, -14, -9);

            // two smaller peaks behind the main one
            auto back = CCDrawNode::create();
            m_world->addChild(back, -11);
            scenery::sidePeak(back, ccp(cx - baseHalf * 0.8f, baseY + h * 0.33f), baseHalf * 0.46f, baseY, 0.32f);
            scenery::sidePeak(back, ccp(cx + baseHalf * 0.84f, baseY + h * 0.26f), baseHalf * 0.42f, baseY, 0.3f);
            // a few pines on the grass beside the foot, partly hidden by the mountain
            for (int i = 0; i < 6; i++) {
                bool left = i % 2 == 0;
                float u = baseHalf * 0.78f + (rx - 14.f - baseHalf * 0.78f) * noise(i, 71);
                float x = cx + (left ? -u : u);
                float v = 0.15f + 0.5f * noise(i, 72);
                float y = baseY + ry * v * std::sqrt(std::max(0.05f, 1.f - (u / rx) * (u / rx)));
                pine(back, x, y, 0.8f + 0.35f * noise(i, 73), true);
            }

            auto art = CCDrawNode::create();
            m_world->addChild(art, -10);

            auto tri = [&](CCPoint a, CCPoint b, CCPoint c, ccColor4F color) { poly(art, {a, b, c}, color); };
            auto lerp = [](CCPoint a, CCPoint b, float t) { return ccp(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t); };

            int M = static_cast<int>(m_left.size()) - 1;
            for (int k = 0; k < M; k++) {
                float f = (static_cast<float>(k) + 0.5f) / static_cast<float>(M);
                float shift = (k % 2 == 0) ? 0.f : 0.04f;
                auto lit = scenery::rockColor(f, true);
                auto shade = scenery::rockColor(f, false);
                // lit face (left)
                tri(m_left[k], m_left[k + 1], m_ridge[k + 1], col3(lit, shift));
                tri(m_left[k], m_ridge[k + 1], m_ridge[k], col3(lit, shift - 0.03f));
                // shadow face (right)
                tri(m_right[k], m_right[k + 1], m_ridge[k + 1], col3(shade, -shift));
                tri(m_right[k], m_ridge[k + 1], m_ridge[k], col3(shade, -shift - 0.03f));
                // a brighter facet on the lit side, a darker one in the shade
                CCPoint mid = lerp(m_left[k], m_ridge[k + 1], 0.5f);
                tri(m_left[k], mid, m_left[k + 1], col3(lit, 0.10f, 0.6f));
                tri(m_right[k + 1], lerp(m_right[k], m_ridge[k], 0.5f), m_right[k], col3(shade, -0.12f, 0.6f));
                // a few darker cracks in the rock
                for (int j = 0; j < 2; j++) {
                    float u = 0.25f + 0.6f * noise(k, j + 11);
                    CCPoint a = lerp(m_ridge[k], m_left[k], u);
                    CCPoint b = lerp(m_ridge[k + 1], m_left[k + 1], std::clamp(u + 0.25f * (noise(k, j + 5) - 0.5f), 0.f, 1.f));
                    strokeLine(art, {lerp(a, b, 0.15f), lerp(a, b, 0.85f)}, 0.6f, col(10, 20, 70, 60), false);
                }
            }

            // a darker line down the ridge
            strokeLine(art, m_ridge, 0.9f, col(20, 30, 90, 110), false);

            // the bold outline
            Pts outline = m_left;
            for (int k = M - 1; k >= 0; k--) outline.push_back(m_right[k]);
            outline.push_back(m_left[0]);
            strokeLine(art, outline, 2.0f, col(0, 0, 0));

            auto const& theme = scenery::theme();
            // snow on the top, with a ragged lower edge (the other themes have their own tops)
            float snowY = peakY - h * 0.22f;
            if (theme.cap == 0) {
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
                tri(m_peak, snow[i - 1], snow[i], shadowSide ? col3(scenery::theme().snowShade) : col3(scenery::theme().snowLit));
            }
            strokeLine(art, snow, 1.0f, col(30, 44, 110, 220), false);
            // the outline once more over the snow, so the top edge stays bold
            strokeLine(art, {ccp(sl, snowY), m_peak, ccp(sr, snowY)}, 2.0f, col(0, 0, 0));
            }
            themeart::mountain(m_world, m_left, m_right, m_peak, baseY, static_cast<int>(m_trail.levels.size()));

            // trees on the lower slopes: the furthest first, so the nearest overlap them
            auto decor = CCDrawNode::create();
            m_world->addChild(decor, -8);
            struct Tree { float x, y, s; };
            std::vector<Tree> trees;
            int treeCount = 10 + static_cast<int>(m_trail.levels.size()) / 2;
            float forestTop = std::max(110.f, h * 0.3f);
            for (int i = 0; i < treeCount; i++) {
                float y = baseY + 12.f + noise(i, 1) * (forestTop - 12.f);
                float xl = edgeX(m_left, y) + 12.f, xr = edgeX(m_right, y) - 12.f;
                if (xr - xl < 30.f) continue;
                float x = xl + noise(i, 2) * (xr - xl);
                float s = (0.5f + 0.35f * noise(i, 3)) * (1.f - 0.45f * (y - baseY) / forestTop);
                trees.push_back({x, y, s});
            }
            std::sort(trees.begin(), trees.end(), [](Tree const& a, Tree const& b) { return a.y > b.y; });
            for (auto const& t : trees) pine(decor, t.x, t.y, t.s, true);

            // rocks and snow patches higher up
            int rocks = 4 + static_cast<int>(m_trail.levels.size()) / 2;
            for (int i = 0; i < rocks; i++) {
                float y = baseY + h * (0.36f + 0.4f * noise(i, 41));
                float xl = edgeX(m_left, y) + 10.f, xr = edgeX(m_right, y) - 10.f;
                if (xr - xl < 24.f) continue;
                float x = xl + noise(i, 42) * (xr - xl);
                float s = 0.7f + 0.8f * noise(i, 43);
                Pts rock = {ccp(x - 6.f * s, y), ccp(x - 3.f * s, y + 5.f * s), ccp(x + 2.f * s, y + 6.f * s), ccp(x + 6.f * s, y + 1.f * s), ccp(x + 4.f * s, y - 2.f * s)};
                poly(decor, rock, col3(theme.islandShade, 0.12f));
                poly(decor, {rock[0], rock[1], rock[2], ccp(x, y + 1.f * s)}, col3(theme.islandLit, 0.12f));
                strokeLoop(decor, rock, 0.6f, col(0, 0, 0, 200));
            }
            for (int i = 0; theme.cap == 0 && i < 5 + static_cast<int>(m_trail.levels.size()) / 3; i++) {
                float y = baseY + h * (0.6f + 0.2f * noise(i, 51));
                float xl = edgeX(m_left, y) + 8.f, xr = edgeX(m_right, y) - 8.f;
                if (xr - xl < 20.f) continue;
                blob(decor, ccp(xl + noise(i, 52) * (xr - xl), y), 6.f + 6.f * noise(i, 53), 2.4f, col(255, 255, 255, 170), 14);
            }

            // pines on the front of the grass, either side of where the trail starts
            for (int i = 0; i < 8; i++) {
                bool left = i % 2 == 0;
                float u = 70.f + (rx - 82.f) * noise(i, 61);
                float x = cx + (left ? -u : u);
                float y = baseY - ry * (0.2f + 0.45f * noise(i, 62)) * std::sqrt(std::max(0.05f, 1.f - (u / rx) * (u / rx)));
                pine(decor, x, y, 0.8f + 0.5f * noise(i, 63), true);
            }

            // a wooden sign where the trail begins
            auto signNode = CCDrawNode::create();
            CCPoint sp = {cx + 42.f, baseY - 17.f};
            poly(signNode, {ccp(sp.x - 1.5f, sp.y - 8.f), ccp(sp.x + 1.5f, sp.y - 8.f), ccp(sp.x + 1.5f, sp.y + 4.f), ccp(sp.x - 1.5f, sp.y + 4.f)}, col(96, 66, 42));
            Pts plank = {ccp(sp.x - 19.f, sp.y), ccp(sp.x + 17.f, sp.y), ccp(sp.x + 22.f, sp.y + 6.5f), ccp(sp.x + 17.f, sp.y + 13.f), ccp(sp.x - 19.f, sp.y + 13.f)};
            poly(signNode, plank, col(176, 130, 84));
            poly(signNode, {ccp(sp.x - 19.f, sp.y + 7.f), ccp(sp.x + 19.f, sp.y + 7.f), ccp(sp.x + 17.f, sp.y + 13.f), ccp(sp.x - 19.f, sp.y + 13.f)}, col(196, 152, 104));
            strokeLoop(signNode, plank, 0.9f, col(0, 0, 0));
            m_world->addChild(signNode, -1);
            auto signText = CCLabelBMFont::create("START", "goldFont.fnt");
            signText->setScale(0.3f);
            signText->setPosition({sp.x, sp.y + 6.5f});
            m_world->addChild(signText, 0);
        }

        // a soft cloud sprite, for the clouds that drift in front of the mountain
        void makeSoftCloud(float y, float scale, GLubyte opacity, int z, float speed, float startX) {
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
                spr->setColor(scenery::theme().cloudWhite);
                spr->setOpacity(opacity);
                spr->setBlendFunc({GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA});
                cloud->addChild(spr);
            }
            m_world->addChild(cloud, z);
            this->drift(cloud, y, speed, startX, 110.f);
        }

        void paintAmbient() {
            float W = m_W, Hc = m_Hc, cx = W / 2.f;
            float skyBottom = m_baseY + 60.f;

            bool amb = flag("ambient-effects");

            // cartoon clouds far behind the mountain
            for (int i = 0; amb && i < 4; i++) {
                float y = skyBottom + (Hc - skyBottom - 100.f) * (static_cast<float>(i) + CCRANDOM_0_1() * 0.7f) / 4.f;
                auto cloud = scenery::cloud(0.9f + CCRANDOM_0_1() * 0.7f, 0.35f);
                m_world->addChild(cloud, -19);
                this->drift(cloud, y, 4.f + CCRANDOM_0_1() * 4.f, CCRANDOM_0_1() * W, 90.f);
            }
            // a few lower clouds that pass by the island, behind it
            for (int i = 0; amb && i < 2; i++) {
                auto cloud = scenery::cloud(1.1f + CCRANDOM_0_1() * 0.5f, 0.1f);
                m_world->addChild(cloud, -16);
                this->drift(cloud, m_baseY - 30.f - 60.f * static_cast<float>(i), 7.f + CCRANDOM_0_1() * 4.f, CCRANDOM_0_1() * W, 100.f);
            }
            // thin clouds drifting in front of the mountain, but behind the stops
            int nearClouds = std::max(3, static_cast<int>(Hc / 260.f));
            for (int i = 0; amb && i < nearClouds; i++) {
                float y = skyBottom + 80.f + (Hc - skyBottom - 200.f) * (static_cast<float>(i) + CCRANDOM_0_1() * 0.6f) / static_cast<float>(nearClouds);
                this->makeSoftCloud(y, 0.9f + CCRANDOM_0_1() * 0.7f, 95, 3, 6.f + CCRANDOM_0_1() * 7.f, CCRANDOM_0_1() * W);
            }

            // a few birds
            for (int i = 0; amb && !scenery::theme().stars && i < 3; i++) {
                auto bird = CCDrawNode::create();
                strokeLine(bird, {ccp(-6.f, 2.f), ccp(0.f, -1.5f), ccp(6.f, 2.f)}, 0.8f, col(40, 44, 80), false);
                float y = skyBottom + 40.f + CCRANDOM_0_1() * std::min(Hc * 0.5f, 520.f);
                float x0 = CCRANDOM_0_1() * W;
                float speed = 16.f + CCRANDOM_0_1() * 10.f;
                bird->setScale(0.8f + CCRANDOM_0_1() * 0.5f);
                m_world->addChild(bird, 4);
                bird->runAction(CCRepeatForever::create(CCSequence::create(
                    CCScaleTo::create(0.22f, bird->getScaleX(), bird->getScaleY() * 0.35f),
                    CCScaleTo::create(0.22f, bird->getScaleX(), bird->getScaleY()), nullptr)));
                this->drift(bird, y, speed, x0, 40.f);
            }

            // golden sparkles floating up the mountain
            for (int i = 0; amb && i < 24; i++) {
                float x = CCRANDOM_0_1() * W;
                float y = m_baseY + CCRANDOM_0_1() * std::min(m_Hc * 0.75f, m_peak.y - m_baseY);
                auto fly = fx("fx_glow.png"_spr, {x, y}, 0.16f + CCRANDOM_0_1() * 0.16f, scenery::theme().sparkle, 220, 8);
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
            for (int i = 0; amb && scenery::theme().snowfall && i < 22; i++) {
                float x = cx - 130.f + CCRANDOM_0_1() * 260.f;
                float top = m_peak.y + 24.f;
                float y = top - CCRANDOM_0_1() * 150.f;
                auto flake = fx("fx_glow.png"_spr, {x, y}, 0.07f + CCRANDOM_0_1() * 0.08f, scenery::theme().snowLit, 230, 9);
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

            themeart::ambient(m_world, W, Hc, m_baseY, m_peak, m_baseHalf);

            // a glow around the summit
            if (auto aura = fx("fx_glow.png"_spr, {m_peak.x, m_peak.y + kCastleLift}, 2.6f, scenery::theme().sunGlow, 80, -6)) {
                aura->runAction(CCRepeatForever::create(CCSequence::create(
                    CCEaseSineInOut::create(CCScaleTo::create(2.2f, 2.6f)),
                    CCEaseSineInOut::create(CCScaleTo::create(2.2f, 2.0f)), nullptr)));
            }

            // a rocky ledge for the castle to stand on
            auto ledge = CCDrawNode::create();
            float ly = m_peak.y;
            auto const& th = scenery::theme();
            poly(ledge, {ccp(m_peak.x - 36.f, ly - 3.f), ccp(m_peak.x + 36.f, ly - 3.f), ccp(m_peak.x + 48.f, ly - 18.f), ccp(m_peak.x - 48.f, ly - 18.f)}, col(0, 0, 0));
            poly(ledge, {ccp(m_peak.x - 34.5f, ly - 4.3f), ccp(m_peak.x + 34.5f, ly - 4.3f), ccp(m_peak.x + 46.f, ly - 16.7f), ccp(m_peak.x - 46.f, ly - 16.7f)}, col3(th.islandLit, 0.05f));
            poly(ledge, {ccp(m_peak.x + 8.f, ly - 4.3f), ccp(m_peak.x + 34.5f, ly - 4.3f), ccp(m_peak.x + 46.f, ly - 16.7f), ccp(m_peak.x + 16.f, ly - 16.7f)}, col3(th.islandShade));
            poly(ledge, {ccp(m_peak.x - 34.5f, ly - 4.3f), ccp(m_peak.x + 34.5f, ly - 4.3f), ccp(m_peak.x + 35.f, ly - 7.f), ccp(m_peak.x - 35.f, ly - 7.f)}, col3(th.grass, -0.1f));
            m_world->addChild(ledge, 4);

            // the flag on the summit
            if (!flag("castle-flag")) return;
            auto pole = CCDrawNode::create();
            float apex = m_peak.y + kCastleLift + kCastleH / 2.f - 3.f; // the tip of the middle roof
            seg(pole, {m_peak.x, apex - 2.f}, {m_peak.x, apex + 15.f}, 1.4f, col(0, 0, 0));
            seg(pole, {m_peak.x, apex - 2.f}, {m_peak.x, apex + 15.f}, 0.7f, col(236, 236, 240));
            m_world->addChild(pole, 12);
            auto cloth = CCDrawNode::create();
            Pts outer = {ccp(-1.f, 1.f), ccp(22.f, -6.f), ccp(-1.f, -14.f)};
            poly(cloth, outer, col(0, 0, 0));
            poly(cloth, {ccp(0.5f, -0.2f), ccp(19.f, -6.f), ccp(0.5f, -12.8f)}, col(236, 52, 52));
            cloth->setScale(0.7f);
            cloth->setPosition({m_peak.x + 1.f, apex + 15.f});
            m_world->addChild(cloth, 12);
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
            ccColor4F light, shade;
            ccColor3B spark;
            progressColors(light, shade, spark);
            drawRoute(m_gold, upToRoute, 0.f, 3.1f, light, shade, false);
        }

        // ---------------------------------------------------------------- stops

        // the last level of every trail: a castle on the peak
        CCNode* makeCastle(ccColor3B stone, ccColor3B roof, ccColor3B window, bool lock, bool done) {
            auto group = CCNode::create();
            group->setContentSize({kCastleW, kCastleH});
            group->setAnchorPoint({0.5f, 0.5f});
            group->setPosition({kCastleW / 2.f, kCastleH / 2.f});
            auto inner = CCNode::create();
            inner->setScale(kCastleScale);
            group->addChild(inner);
            auto art = CCDrawNode::create();
            inner->addChild(art);

            struct Part { Pts pts; ccColor4F color; };
            std::vector<Part> parts;
            auto rect = [&](float x0, float y0, float x1, float y1, ccColor4F c) {
                parts.push_back({{ccp(x0, y0), ccp(x1, y0), ccp(x1, y1), ccp(x0, y1)}, c});
            };
            auto tri = [&](CCPoint a, CCPoint b, CCPoint c3, ccColor4F c) { parts.push_back({{a, b, c3}, c}); };

            auto body = col3(stone);
            auto shade = col3(stone, -0.17f);
            auto lit = col3(stone, 0.08f);
            auto roofC = col3(roof);
            auto roofShade = col3(roof, -0.2f);
            auto glass = col3(window);
            auto dark = col(44, 32, 44);

            // walls and the gate
            rect(24.f, 8.f, 60.f, 34.f, body);
            rect(51.f, 8.f, 60.f, 34.f, shade);
            for (float x : {25.f, 31.f, 51.f, 56.f}) rect(x, 34.f, x + 4.f, 39.f, body);
            // side towers with pointed roofs
            for (float x0 : {6.f, 60.f}) {
                rect(x0, 8.f, x0 + 18.f, 40.f, body);
                rect(x0 + 12.f, 8.f, x0 + 18.f, 40.f, shade);
                rect(x0 + 6.f, 22.f, x0 + 10.f, 31.f, glass);
                tri(ccp(x0 - 3.f, 40.f), ccp(x0 + 21.f, 40.f), ccp(x0 + 9.f, 58.f), roofC);
                tri(ccp(x0 + 9.f, 40.f), ccp(x0 + 21.f, 40.f), ccp(x0 + 9.f, 58.f), roofShade);
            }
            // the tall middle tower
            rect(34.f, 34.f, 50.f, 66.f, lit);
            rect(44.f, 34.f, 50.f, 66.f, shade);
            rect(39.f, 46.f, 43.f, 57.f, glass);
            tri(ccp(31.f, 66.f), ccp(53.f, 66.f), ccp(42.f, 86.f), roofC);
            tri(ccp(42.f, 66.f), ccp(53.f, 66.f), ccp(42.f, 86.f), roofShade);
            // the gate: a door with a round top
            rect(36.f, 8.f, 48.f, 22.f, dark);
            Pts arch;
            for (int k = 0; k <= 10; k++) {
                float a = 3.1415927f * static_cast<float>(k) / 10.f;
                arch.push_back(ccp(42.f + std::cos(a) * 6.f, 22.f + std::sin(a) * 6.f));
            }
            parts.push_back({arch, dark});

            // a ground shadow, then black outlines under everything, then the colours
            blob(art, ccp(kRawW / 2.f, 6.f), 40.f, 5.f, col(0, 0, 0, 90), 24);
            for (auto const& p : parts) {
                CCPoint c(0.f, 0.f);
                for (auto const& q : p.pts) { c.x += q.x; c.y += q.y; }
                c.x /= static_cast<float>(p.pts.size());
                c.y /= static_cast<float>(p.pts.size());
                Pts out;
                for (auto const& q : p.pts) {
                    float dx = q.x - c.x, dy = q.y - c.y;
                    float len = std::max(0.001f, std::sqrt(dx * dx + dy * dy));
                    out.push_back(ccp(q.x + dx / len * 1.7f, q.y + dy / len * 1.7f));
                }
                poly(art, out, col(0, 0, 0));
            }
            for (auto const& p : parts) poly(art, p.pts, p.color);

            if (lock) {
                if (auto spr = CCSprite::createWithSpriteFrameName("GJ_lock_001.png")) {
                    spr->setScale(0.85f);
                    spr->setPosition({42.f, 17.f});
                    inner->addChild(spr, 2);
                }
            }
            if (done) {
                if (auto tick = CCSprite::createWithSpriteFrameName("GJ_completesIcon_001.png")) {
                    tick->setScale(0.9f);
                    tick->setPosition({kRawW - 8.f, kRawH - 34.f});
                    inner->addChild(tick, 3);
                }
            }
            return group;
        }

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
                if (flag("show-stop-numbers")) {
                    auto num = CCLabelBMFont::create(std::to_string(number).c_str(), "bigFont.fnt");
                    num->setScale(number >= 10 ? 0.38f : 0.48f);
                    num->setPosition({c, c});
                    group->addChild(num, 2);
                }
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
            if (i <= m_current || m_unlockAll) return Vis::Open;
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

        // there is no figure on the mountain any more; this empty node is only what the camera follows
        void makeMarker() {
            m_marker = CCNode::create();
            m_world->addChild(m_marker, 15);
        }

        // ---------------------------------------------------------------- build

        bool init(Trail trail) {
            if (!CCLayer::init()) return false;
            m_trail = std::move(trail);
            scenery::applyTheme(Mod::get()->getSettingValue<std::string>("theme"));
            this->setKeypadEnabled(true);
#ifdef GEODE_IS_DESKTOP
            this->setMouseEnabled(true);
            m_mouseHandle = MouseInputEvent().listen([this](MouseInputData& data) {
                if (data.button == MouseInputData::Button::Right && data.action == MouseInputData::Action::Press) this->onRightClick();
                return ListenerResult::Propagate;
            });
#endif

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
            m_unlockAll = Mod::get()->getSettingValue<bool>("unlock-all");
            int beatenCount = static_cast<int>(std::count(m_beaten.begin(), m_beaten.end(), true));

            // the shape of the mountain: it stands on a floating island, with sky below it
            float stepY = 36.f;
            float baseY = 215.f;
            float yLow = baseY + 64.f;
            // the last level is the castle on top, so the others stop short of the peak
            float yHigh = yLow + stepY * static_cast<float>(std::max(0, n - 2));
            float peakY = yHigh + 78.f;
            m_Hc = std::max(m_H, peakY + 140.f);
            m_baseY = baseY;
            float baseHalf = std::min(m_W * 0.36f, 175.f + peakY * 0.05f);
            m_baseHalf = baseHalf;
            int M = std::clamp(static_cast<int>(static_cast<float>(n) * 0.8f) + 2, 9, 26);
            m_peak = CCPoint(cx + 6.f, peakY);
            for (int k = 0; k <= M; k++) {
                float f = static_cast<float>(k) / static_cast<float>(M);
                float y = baseY + (peakY - baseY) * f;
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
                if (i == n - 1) {
                    stopPos.push_back({m_peak.x, m_peak.y + kCastleLift});
                    break;
                }
                float y = yLow + stepY * static_cast<float>(i);
                float xl = edgeX(m_left, y) + 28.f;
                float xr = edgeX(m_right, y) - 28.f;
                float side = 0.5f + ((i % 2 == 0) ? -0.34f : 0.34f) + 0.05f * std::sin(i * 1.9f);
                float x = xr - xl < 12.f ? (xl + xr) / 2.f : xl + (xr - xl) * side;
                stopPos.push_back({x, y});
            }

            // the winding path: start of the trail, every stop, then the summit
            std::vector<CCPoint> key;
            key.push_back({cx - 6.f, baseY - 17.f});
            for (auto const& p : stopPos) key.push_back(p);
            key.push_back(key.back()); // the path ends at the castle gate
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
            drawRoute(pathDrawn, m_route.size() - 1, 6.3f, 4.5f, col3(scenery::theme().path), col3(scenery::theme().path, -0.24f), true);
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
                bool castle = i == n - 1;
                auto holder = CCNode::create();
                holder->setContentSize(castle ? CCSize(kCastleW, kCastleH) : CCSize(kStopSize, kStopSize));
                holder->setAnchorPoint({0.5f, 0.5f});
                if (castle) {
                    s.lockGroup = makeCastle({104, 108, 124}, {86, 90, 108}, {56, 58, 72}, true, false);
                    s.openGroup = makeCastle(scenery::theme().castle, tierColor(lvl.rating), {255, 226, 120}, false, false);
                    s.doneGroup = makeCastle({255, 226, 150}, {236, 62, 62}, {255, 255, 205}, false, true);
                    if (s.glow) s.glow->setScale(1.6f);
                } else {
                    s.lockGroup = makeGroup({104, 108, 124}, true, false, i + 1);
                    s.openGroup = makeGroup(tierColor(lvl.rating), false, false, i + 1);
                    s.doneGroup = makeGroup({255, 208, 64}, false, true, i + 1);
                }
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
                if (climb && i >= shownCurrent) v = (i == shownCurrent) ? Vis::Open : (m_beaten[i] && i > m_current ? Vis::Beaten : (m_unlockAll ? Vis::Open : Vis::Locked));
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
            if (g_focusNext >= 0) {
                this->scrollTo(m_stops[std::min<size_t>(static_cast<size_t>(g_focusNext), m_stops.size() - 1)].pos.y);
                g_focusNext = -1;
            }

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
                        this->burst({m_peak.x + a, m_peak.y + 70.f + b}, 14, palette[rand() % 4], 46.f);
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
            ccColor4F l, sh;
            ccColor3B sparkColor;
            progressColors(l, sh, sparkColor);
            auto spark = fx("fx_glow.png"_spr, m_route[0], 0.5f, sparkColor, 255, 7);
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
            this->chime();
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
                burst({m_peak.x, m_peak.y + 60.f}, 36, {255, 214, 70}, 90.f);
                auto text = CCLabelBMFont::create("TRAIL COMPLETE!", "goldFont.fnt");
                text->setScale(0.1f);
                text->setPosition({m_peak.x, m_peak.y - 22.f});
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

            // a deep-blue fade along the top, so the title stays readable over the sky
            auto fade = CCLayerGradient::create(ccc4(6, 18, 64, 215), ccc4(6, 18, 64, 0));
            fade->setContentSize({W, 84.f});
            fade->setPosition({0.f, H - 84.f});
            this->addChild(fade, 8);

            // the trail's name, and how far along it you are
            float rightEdge = W - 44.f - 52.f * 3.f; // room for the buttons on the right
            auto title = ui::fitLabel(m_trail.title, "bigFont.fnt", 0.62f, std::max(120.f, rightEdge - 54.f));
            title->setAnchorPoint({0.f, 0.5f});
            title->setPosition({54.f, H - 19.f});
            this->addChild(title, 9);

            if (n > 0) {
                m_bar = ui::makeBar(110.f, {120, 255, 0});
                m_bar.node->setPosition({54.f, H - 46.f});
                ui::setBar(m_bar, static_cast<float>(beatenCount) / static_cast<float>(n));
                this->addChild(m_bar.node, 9);
                auto sub = CCLabelBMFont::create(
                    fmt::format("{} / {} beaten   {} to {}", beatenCount, n,
                        ui::tierShort(m_trail.levels.front().rating), ui::tierShort(m_trail.levels.back().rating)).c_str(), "goldFont.fnt");
                sub->setAnchorPoint({0.f, 0.5f});
                sub->setScale(0.4f);
                sub->setPosition({54.f + 118.f, H - 45.f});
                this->addChild(sub, 9);
                m_sub = sub;
            }

            // the back arrow sits above the dark fade
            if (auto back = ui::addBackButton(this, menu_selector(MapLayer::onBack))) back->setZOrder(20);

            // buttons along the top right, the settings gear last
            auto side = CCMenu::create();
            side->setPosition({0.f, 0.f});
            auto gear = ui::settingsButton(this, menu_selector(MapLayer::onSettings), 0.55f);
            gear->setPosition({W - 26.f, H - 24.f});
            side->addChild(gear);
            // pill buttons of an exact size, laid out from the right, so they never overlap
            CCSize pill{46.f, 22.f};
            float gap = 6.f;
            float nextX = W - 26.f - 18.f - pill.width / 2.f;
            auto listBtn = ui::pillButton("List", pill, {150, 150, 150}, this, menu_selector(MapLayer::onList), 0.5f);
            listBtn->setPosition({nextX, H - 24.f});
            side->addChild(listBtn);
            nextX -= pill.width + gap;
            if (!saved::contains(m_trail)) {
                auto saveBtn = ui::pillButton("Save", pill, {110, 220, 50}, this, menu_selector(MapLayer::onSave), 0.5f);
                saveBtn->setPosition({nextX, H - 24.f});
                side->addChild(saveBtn);
                m_saveBtn = saveBtn;
                m_saveX = nextX;
                nextX -= pill.width + gap;
            }
            if (m_trail.title == "Your Trail") {
                auto newBtn = ui::pillButton("New", pill, {150, 150, 150}, this, menu_selector(MapLayer::onRebuild), 0.5f);
                newBtn->setPosition({nextX, H - 24.f});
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
            if (locked && index > 0) {
                detail = fmt::format("Beat {} to unlock", m_trail.levels[index - 1].name);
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

        void update(float dt) override {
            m_clock += dt;
            this->pollHold(dt);
            if (m_options) {
                m_optionsAge += dt;
                if (std::abs(m_scroll->m_contentLayer->getPositionY() - m_optionsScroll) > 10.f || m_optionsAge > 12.f) this->clearOptions();
            }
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
                if (i == static_cast<int>(m_stops.size()) - 1) d *= 0.25f; // the castle is bigger
                if (d < bestDist) {
                    bestDist = d;
                    best = i;
                }
            }
            if (best != m_hover) this->setHover(best);
#endif
        }


        // ---------------------------------------------------------------- changing a level

        void clearOptions() {
            if (m_options) {
                m_options->removeFromParent();
                m_options = nullptr;
            }
            m_optionsFor = -1;
        }

        // a small menu that pops up just above the level: reroll it, make it easier or harder, or skip it
        void openOptions(int index) {
            int n = static_cast<int>(m_trail.levels.size());
            if (index < 0 || index >= n || m_busyChange) return;
            if (m_optionsFor == index) {
                this->clearOptions();
                return;
            }
            if (index == n - 1) {
                Notification::create("The castle is the goal of the trail, so it can't be changed.", NotificationIcon::Info)->show();
                return;
            }
            if (m_beaten[index]) {
                Notification::create("You already beat this level.", NotificationIcon::Info)->show();
                return;
            }
            this->clearOptions();
            this->clearTip();
            m_selected = -1;

            struct Item { char const* text; int action; char const* sprite; };
            std::vector<Item> items = {{"Reroll", 0, "GJ_button_01.png"}, {"Easier", 1, "GJ_button_04.png"}, {"Harder", 2, "GJ_button_06.png"}};
            if (n > 3) items.push_back({"Skip", 3, "GJ_button_02.png"});

            float bw = 56.f, bh = 22.f, gap = 6.f;
            float inner = bw * static_cast<float>(items.size()) + gap * static_cast<float>(items.size() - 1);
            float w = std::max(inner + 20.f, 170.f), h = 62.f;

            auto bubble = CCNode::create();
            auto edge = CCScale9Sprite::create("square02b_001.png");
            edge->setContentSize({w + 3.f, h + 3.f});
            edge->setColor({255, 255, 255});
            edge->setOpacity(230);
            bubble->addChild(edge, 0);
            auto back = CCScale9Sprite::create("square02b_001.png");
            back->setContentSize({w, h});
            back->setColor({12, 26, 76});
            back->setOpacity(245);
            bubble->addChild(back, 1);

            auto const& lvl = m_trail.levels[index];
            auto name = ui::fitLabel(fmt::format("{}. {}", index + 1, lvl.name), "bigFont.fnt", 0.36f, w - 16.f);
            name->setPosition({0.f, h / 2.f - 11.f});
            bubble->addChild(name, 2);

            auto menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            bubble->addChild(menu, 3);
            float x = -inner / 2.f + bw / 2.f;
            ccColor3B faces[4] = {{110, 220, 50}, {150, 150, 150}, {230, 70, 70}, {40, 220, 230}};
            for (auto const& it : items) {
                auto btn = ui::pillButton(it.text, {bw, bh}, faces[it.action], this, menu_selector(MapLayer::onOptionPick), 0.45f);
                btn->setTag(it.action);
                btn->setPosition({x, -h / 2.f + 19.f});
                menu->addChild(btn);
                x += bw + gap;
            }

            // a little pointer towards the level
            auto tail = CCDrawNode::create();
            poly(tail, {ccp(-9.f, -h / 2.f - 1.5f), ccp(9.f, -h / 2.f - 1.5f), ccp(0.f, -h / 2.f - 11.f)}, col(255, 255, 255, 230));
            poly(tail, {ccp(-7.f, -h / 2.f + 1.f), ccp(7.f, -h / 2.f + 1.f), ccp(0.f, -h / 2.f - 8.8f)}, col(12, 26, 76, 245));
            bubble->addChild(tail, 2);

            auto const& p = m_stops[index].pos;
            float bx = std::clamp(p.x, w / 2.f + 6.f, m_W - w / 2.f - 6.f);
            tail->setPositionX(p.x - bx);
            float by = p.y + 28.f + 11.f + h / 2.f;
            if (by + h / 2.f > m_Hc - 4.f) {
                by = p.y - 28.f - 11.f - h / 2.f;
                tail->setScaleY(-1.f);
            }
            bubble->setPosition({bx, by});
            bubble->setScale(0.6f);
            bubble->runAction(CCEaseBackOut::create(CCScaleTo::create(0.14f, 1.f)));
            m_world->addChild(bubble, 70);
            m_options = bubble;
            m_optionsFor = index;
            m_optionsScroll = m_scroll->m_contentLayer->getPositionY();
            m_optionsAge = 0.f;
        }

        void onOptionPick(CCObject* sender) {
            int action = static_cast<CCNode*>(sender)->getTag();
            int index = m_optionsFor;
            this->clearOptions();
            if (index >= 0) this->applyOption(index, action);
        }

        void changeTo(Trail updated, int focus) {
            saved::replace(m_trail, updated);
            g_focusNext = focus;
            screens::showMap(std::move(updated), true);
        }

        void applyOption(int index, int action) {
            int n = static_cast<int>(m_trail.levels.size());
            if (index < 0 || index >= n - 1) return;

            if (action == 3) {
                Trail updated = m_trail;
                updated.levels.erase(updated.levels.begin() + index);
                this->changeTo(std::move(updated), index);
                return;
            }

            // how much easier or harder: about two stops' worth on the climb
            double cur = m_trail.levels[index].rating;
            double z = levelscale::stretch(cur);
            double step = static_cast<double>(std::clamp<int64_t>(Mod::get()->getSettingValue<int64_t>("change-step"), 1, 5));
            double lo, hi;
            if (action == 1) {
                lo = levelscale::unstretch(z - step);
                hi = levelscale::unstretch(z - 0.2);
            } else if (action == 2) {
                lo = levelscale::unstretch(z + 0.2);
                hi = levelscale::unstretch(z + step);
            } else {
                lo = levelscale::unstretch(z - 0.8);
                hi = levelscale::unstretch(z + 0.8);
            }
            lo = std::max(lo, levelscale::kLowest);
            if (action == 1 && cur <= levelscale::kLowest + 0.01) {
                Notification::create("This is already as easy as a trail goes.", NotificationIcon::Info)->show();
                return;
            }
            double want = std::clamp((lo + hi) / 2.0, levelscale::kLowest, levelscale::kHighest);

            std::vector<int> avoid;
            for (auto const& l : m_trail.levels) avoid.push_back(l.id);
            builder::avoidNext(std::move(avoid));
            builder::limitNext(lo, hi);

            m_busyChange = true;
            Ref<LoadingCircle> circle = ui::busy(this);
            Ref<MapLayer> self = this;
            builder::ladder(want, want, 1, std::nullopt, m_trail.title,
                [self, circle, index, action](bool ok, Trail result, std::string) {
                    circle->fadeAndRemove();
                    self->m_busyChange = false;
                    if (!self->getParent()) return;
                    if (!ok || result.levels.empty()) {
                        char const* what = action == 1 ? "an easier" : (action == 2 ? "a harder" : "another");
                        Notification::create(fmt::format("Couldn't find {} level right now. Try again.", what), NotificationIcon::Warning)->show();
                        return;
                    }
                    Trail updated = self->m_trail;
                    updated.levels[index] = result.levels.front();
                    self->changeTo(std::move(updated), index);
                });
        }

        // holding a stop down (or right-clicking it on a computer) opens the menu
        void pollHold(float dt) {
            if (!flag("hold-to-change")) return;
            int held = -1;
            for (int i = 0; i < static_cast<int>(m_stops.size()); i++) {
                if (m_stops[i].item && m_stops[i].item->isSelected()) { held = i; break; }
            }
            if (held >= 0) {
                if (held != m_holdIndex) {
                    m_holdIndex = held;
                    m_holdTime = 0.f;
                    m_holdFired = false;
                }
                m_holdTime += dt;
                if (!m_holdFired && m_holdTime >= 0.6f && m_ready) {
                    m_holdFired = true;
                    m_suppress = held;
                    this->openOptions(held);
                }
                m_suppressClear = -1.f;
            } else {
                m_holdIndex = -1;
                if (m_suppress >= 0) {
                    if (m_suppressClear < 0.f) m_suppressClear = 0.4f;
                    m_suppressClear -= dt;
                    if (m_suppressClear <= 0.f) {
                        m_suppress = -1;
                        m_suppressClear = -1.f;
                    }
                }
            }
        }

#ifdef GEODE_IS_DESKTOP
        // right-clicking a level opens its menu; right-clicking anywhere else closes it
        void onRightClick() {
            if (!this->isRunning() || !m_ready) return;
            if (m_clock - m_lastRight < 0.25f) return; // both of the mouse hooks can report the same click
            m_lastRight = m_clock;
            if (m_hover >= 0) this->openOptions(m_hover);
            else this->clearOptions();
        }

        void rightKeyDown() override { this->onRightClick(); }
#endif

        void onStop(CCObject* sender) {
            int index = static_cast<CCNode*>(sender)->getTag();
            if (index < 0 || index >= static_cast<int>(m_stops.size())) return;
            if (m_suppress == index) return; // that was the end of a hold, not a tap
            this->clearOptions();
            auto& s = m_stops[index];
            if (s.vis == Vis::Locked) {
                // a little shake, and what it takes to open it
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
            if (m_bar.node) ui::setBar(m_bar, static_cast<float>(beatenCount) / static_cast<float>(std::max(1, n)));
            if (m_sub) {
                m_sub->setString(fmt::format("{} / {} beaten   {} to {}", beatenCount, n,
                    ui::tierShort(m_trail.levels.front().rating), ui::tierShort(m_trail.levels.back().rating)).c_str());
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
            label->setPosition({m_saveX, m_H - 24.f});
            this->addChild(label, 10);
        }

        void onRebuild(CCObject*) {
            Ref<MapLayer> self = this;
            createQuickPopup("New trail", "Build a brand new <cy>Your Trail</c>?\n<cr>Every level in this trail will be replaced.</c> Levels you beat in GD stay beaten.",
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
        void onSettings(CCObject*) { ui::openSettings(); }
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
