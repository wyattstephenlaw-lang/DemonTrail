#include "Saved.hpp"
#include "Screens.hpp"
#include "Ui.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <algorithm>
#include <cmath>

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

    // green (easy) -> yellow -> orange -> red -> purple (extreme)
    ccColor3B tierColor(double rating) {
        struct Stop { double at; int r, g, b; };
        static Stop const stops[] = {
            {1.0, 110, 230, 60}, {9.0, 255, 224, 50}, {17.0, 255, 140, 40},
            {25.0, 238, 60, 52}, {33.0, 190, 60, 220}, {39.0, 120, 70, 255},
        };
        if (rating <= stops[0].at) return {110, 230, 60};
        for (size_t i = 1; i < std::size(stops); i++) {
            if (rating <= stops[i].at) {
                double t = (rating - stops[i - 1].at) / (stops[i].at - stops[i - 1].at);
                auto mix = [&](int a, int b) { return static_cast<GLubyte>(a + (b - a) * t); };
                return {mix(stops[i - 1].r, stops[i].r), mix(stops[i - 1].g, stops[i].g), mix(stops[i - 1].b, stops[i].b)};
            }
        }
        return {120, 70, 255};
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
        CCDrawNode* m_gold = nullptr;
        CCNode* m_marker = nullptr;
        CCNode* m_tip = nullptr;
        CCMenuItemSpriteExtra* m_saveBtn = nullptr;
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

        void paintScene() {
            float W = m_W, Hc = m_Hc, cx = W / 2.f;
            float peakY = m_peak.y;

            auto sky = CCLayerGradient::create(ccc4(10, 16, 58, 255), ccc4(255, 150, 90, 255));
            sky->setContentSize({W, Hc});
            m_world->addChild(sky, -20);

            auto art = CCDrawNode::create();
            m_world->addChild(art, -10);

            // distant ranges
            auto tri = [&](CCPoint a, CCPoint b, CCPoint c, ccColor4F color) {
                CCPoint t[3] = {a, b, c};
                art->drawPolygon(t, 3, color, 0.f, col(0, 0, 0, 0));
            };
            tri({cx - 330.f, 12.f}, {cx - 215.f, 150.f}, {cx - 100.f, 12.f}, col(118, 94, 150));
            tri({cx - 250.f, 12.f}, {cx - 160.f, 112.f}, {cx - 70.f, 12.f}, col(136, 104, 156));
            tri({cx + 90.f, 12.f}, {cx + 210.f, 168.f}, {cx + 340.f, 12.f}, col(128, 98, 148));
            tri({cx + 150.f, 12.f}, {cx + 250.f, 106.f}, {cx + 350.f, 12.f}, col(142, 108, 158));

            // the mountain: two faces split by a ridge, drawn as strips of triangles
            int M = static_cast<int>(m_left.size()) - 1;
            for (int k = 0; k < M; k++) {
                float shade = (k % 2 == 0) ? 0.f : 0.045f;
                // left face (lit)
                auto lc = col3({122, 146, 200}, shade);
                tri(m_left[k], m_left[k + 1], m_ridge[k + 1], lc);
                tri(m_left[k], m_ridge[k + 1], m_ridge[k], col3({112, 136, 190}, shade));
                // right face (shadow)
                auto rc = col3({64, 78, 138}, -shade);
                tri(m_right[k], m_right[k + 1], m_ridge[k + 1], rc);
                tri(m_right[k], m_ridge[k + 1], m_ridge[k], col3({56, 68, 126}, -shade));
                // a lighter facet on the lit side for depth
                CCPoint mid = {(m_left[k].x + m_ridge[k].x) / 2.f, (m_left[k].y + m_ridge[k + 1].y) / 2.f};
                tri(m_left[k], mid, m_left[k + 1], col(158, 182, 230, 110));
                tri(m_right[k + 1], {(m_right[k].x + m_ridge[k].x) / 2.f, mid.y}, m_right[k], col(30, 38, 92, 120));
            }
            auto stroke = [&](std::vector<CCPoint> const& pts, float r, ccColor4F color) {
                for (size_t i = 1; i < pts.size(); i++) art->drawSegment(pts[i - 1], pts[i], r, color);
            };
            std::vector<CCPoint> outline = m_left;
            for (int k = M - 1; k >= 0; k--) outline.push_back(m_right[k]);
            outline.push_back(m_left[0]);
            stroke(outline, 1.5f, col(0, 0, 0));
            stroke(m_ridge, 0.9f, col(24, 34, 84, 210));

            // snow on the top
            float snowY = peakY - (peakY - 12.f) * 0.2f;
            float sl = edgeX(m_left, snowY), sr = edgeX(m_right, snowY);
            std::vector<CCPoint> snow;
            int teeth = 7;
            for (int i = 0; i <= teeth; i++) {
                float t = static_cast<float>(i) / static_cast<float>(teeth);
                float dip = (i % 2 == 0) ? 0.f : -15.f - 4.f * std::sin(i * 1.7f);
                snow.push_back({sl + (sr - sl) * t, snowY + dip});
            }
            for (size_t i = 1; i < snow.size(); i++) {
                bool shadowSide = snow[i].x > m_peak.x;
                tri(m_peak, snow[i - 1], snow[i], shadowSide ? col(190, 208, 242) : col(248, 250, 255));
            }
            stroke(snow, 0.9f, col(40, 52, 110));

            // ground and pines at the bottom
            art->drawSegment({0.f, 6.f}, {W, 6.f}, 10.f, col(24, 58, 40));
            for (int i = 0; i < 16; i++) {
                float x = 12.f + i * (W - 24.f) / 15.f;
                float s = 0.8f + 0.5f * std::fmod(i * 0.37f, 1.f);
                float y = 16.f + std::fmod(i * 7.f, 14.f);
                for (int k = 0; k < 2; k++) {
                    float yy = y + k * 9.f * s;
                    CCPoint t[3] = {{x - 9.f * s + k * 2.f, yy}, {x, yy + 16.f * s}, {x + 9.f * s - k * 2.f, yy}};
                    art->drawPolygon(t, 3, k ? col(70, 160, 80) : col(36, 112, 62), 1.f, col(0, 0, 0));
                }
            }
        }

        void paintAmbient() {
            float W = m_W, Hc = m_Hc, cx = W / 2.f;

            // stars that twinkle
            for (int i = 0; i < 46; i++) {
                float x = CCRANDOM_0_1() * W;
                float y = Hc * (0.3f + 0.7f * CCRANDOM_0_1());
                auto star = fx("fx_glow.png"_spr, {x, y}, 0.1f + CCRANDOM_0_1() * 0.14f, {255, 255, 255}, 230, -9);
                if (!star) break;
                float t = 0.8f + CCRANDOM_0_1();
                star->runAction(CCRepeatForever::create(CCSequence::create(
                    CCDelayTime::create(CCRANDOM_0_1() * 2.f),
                    CCFadeTo::create(t, 50), CCFadeTo::create(t, 240), nullptr)));
            }

            // clouds drifting across
            for (int i = 0; i < 6; i++) {
                float y = 80.f + (Hc - 160.f) * (static_cast<float>(i) + CCRANDOM_0_1() * 0.6f) / 6.f;
                float s = 0.9f + CCRANDOM_0_1() * 0.7f;
                auto cloud = CCDrawNode::create();
                auto c = col(255, 236, 230, i % 2 ? 190 : 225);
                cloud->drawDot({0.f, 0.f}, 9.f * s, c);
                cloud->drawDot({10.f * s, 4.f * s}, 11.f * s, c);
                cloud->drawDot({22.f * s, 0.f}, 9.f * s, c);
                cloud->drawSegment({0.f, -5.f * s}, {22.f * s, -5.f * s}, 5.f * s, c);
                float x0 = CCRANDOM_0_1() * W;
                float speed = 5.f + CCRANDOM_0_1() * 7.f;
                cloud->setPosition({x0, y});
                m_world->addChild(cloud, -8);
                float full = (W + 160.f) / speed;
                cloud->runAction(CCSequence::create(
                    CCMoveTo::create((W + 80.f - x0) / speed, ccp(W + 80.f, y)),
                    CCPlace::create(ccp(-80.f, y)),
                    CCRepeatForever::create(CCSequence::create(
                        CCMoveTo::create(full, ccp(W + 80.f, y)),
                        CCPlace::create(ccp(-80.f, y)),
                        nullptr)),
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
            pole->drawSegment({m_peak.x, m_peak.y - 6.f}, {m_peak.x, m_peak.y + 28.f}, 1.8f, col(0, 0, 0));
            pole->drawSegment({m_peak.x, m_peak.y - 6.f}, {m_peak.x, m_peak.y + 28.f}, 0.9f, col(255, 255, 255));
            m_world->addChild(pole, 6);
            auto cloth = CCDrawNode::create();
            CCPoint c[3] = {{0.f, 0.f}, {20.f, -6.f}, {0.f, -13.f}};
            cloth->drawPolygon(c, 3, col(236, 52, 52), 1.3f, col(0, 0, 0));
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
            if (outline) {
                for (size_t i = 1; i <= last; i++) node->drawSegment(m_route[i - 1], m_route[i], outer, col(0, 0, 0));
                for (size_t i = 0; i <= last; i++) node->drawDot(m_route[i], outer, col(0, 0, 0));
            }
            for (size_t i = 1; i <= last; i++) {
                node->drawSegment({m_route[i - 1].x, m_route[i - 1].y - 0.8f}, {m_route[i].x, m_route[i].y - 0.8f}, inner, shade);
            }
            for (size_t i = 1; i <= last; i++) node->drawSegment(m_route[i - 1], m_route[i], inner, color);
            for (size_t i = 0; i <= last; i++) node->drawDot(m_route[i], inner, color);
        }

        void drawGold(size_t upToRoute) {
            m_gold->clear();
            drawRoute(m_gold, upToRoute, 5.2f, 3.4f, col(255, 214, 70), col(190, 130, 20), false);
        }

        // ---------------------------------------------------------------- stops

        CCNode* makeGroup(ccColor3B color, bool lock, bool done, int number) {
            auto group = CCNode::create();
            group->setContentSize({kStopSize, kStopSize});
            group->setAnchorPoint({0.5f, 0.5f});
            group->setPosition({kStopSize / 2.f, kStopSize / 2.f});
            auto dots = CCDrawNode::create();
            float c = kStopSize / 2.f;
            dots->drawDot({c, c - 1.f}, 17.f, col(0, 0, 0, 90));        // soft shadow
            dots->drawDot({c, c}, 16.4f, col(0, 0, 0));                  // outline
            dots->drawDot({c, c}, 13.6f, col3(color));
            dots->drawDot({c, c - 3.f}, 10.4f, col(0, 0, 0, 55));        // lower shading
            dots->drawDot({c, c + 1.f}, 10.f, col3(color, 0.17f));
            dots->drawDot({c - 4.f, c + 6.f}, 3.6f, col(255, 255, 255, 125)); // shine
            group->addChild(dots);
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
            return i <= m_current ? Vis::Open : Vis::Locked;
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
            shadow->drawDot({0.f, -17.f}, 9.f, col(0, 0, 0, 70));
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
            int beatenCount = static_cast<int>(std::count(m_beaten.begin(), m_beaten.end(), true));

            // the shape of the mountain
            float stepY = 36.f;
            float yLow = 76.f;
            float yHigh = yLow + stepY * static_cast<float>(std::max(0, n - 1));
            float peakY = yHigh + 74.f;
            m_Hc = std::max(m_H, peakY + 44.f);
            float baseHalf = std::min(m_W * 0.46f, 205.f + peakY * 0.05f);
            int M = 9;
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

            this->paintScene();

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
            drawRoute(pathDrawn, m_route.size() - 1, 5.4f, 3.4f, col(150, 128, 96), col(96, 78, 56), true);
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

            auto bar = CCScale9Sprite::create("square02b_001.png");
            bar->setContentSize({W + 20.f, 48.f});
            bar->setColor({0, 0, 0});
            bar->setOpacity(105);
            bar->setPosition({W / 2.f, H - 20.f});
            this->addChild(bar, 8);

            auto title = ui::fitLabel(m_trail.title, "bigFont.fnt", 0.6f, W - 190.f);
            title->setAnchorPoint({0.f, 0.5f});
            title->setPosition({54.f, H - 14.f});
            this->addChild(title, 9);

            if (n > 0) {
                auto sub = CCLabelBMFont::create(
                    fmt::format("{} / {} beaten   -   Tier {:.1f} to {:.1f}", beatenCount, n,
                        m_trail.levels.front().rating, m_trail.levels.back().rating).c_str(), "goldFont.fnt");
                sub->setAnchorPoint({0.f, 0.5f});
                sub->setScale(0.42f);
                sub->setPosition({54.f, H - 34.f});
                this->addChild(sub, 9);
            }

            ui::addBackButton(this, menu_selector(MapLayer::onBack));

            auto side = CCMenu::create();
            side->setPosition({0.f, 0.f});
            auto listBtn = ui::textButton("List", 44, this, menu_selector(MapLayer::onList), "GJ_button_04.png", 0.6f, 24.f);
            listBtn->setPosition({W - 34.f, H - 18.f});
            side->addChild(listBtn);
            if (!saved::contains(m_trail)) {
                auto saveBtn = ui::textButton("Save", 44, this, menu_selector(MapLayer::onSave), "GJ_button_01.png", 0.6f, 24.f);
                saveBtn->setPosition({W - 82.f, H - 18.f});
                side->addChild(saveBtn);
                m_saveBtn = saveBtn;
            }
            this->addChild(side, 10);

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
            std::string detail = locked && index > 0
                ? fmt::format("Beat {} to unlock", m_trail.levels[index - 1].name)
                : fmt::format("by {}   {}", lvl.creator, ui::tierText(lvl.rating));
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
                // not yet: a little shake and the reason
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
            label->setPosition({m_W - 82.f, m_H - 18.f});
            this->addChild(label, 10);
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
