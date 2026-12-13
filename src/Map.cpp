#include "Screens.hpp"
#include "Ui.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

// "Your Trail" as a mountain map: the path winds up the mountain and every level is a stop on it.

namespace {
    ccColor4F col(int r, int g, int b, int a = 255) {
        return ccColor4F{r / 255.f, g / 255.f, b / 255.f, a / 255.f};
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

    class MapLayer : public CCLayer {
    protected:
        Trail m_trail;
        std::vector<CCMenuItemSpriteExtra*> m_items;
        CCNode* m_card = nullptr;
        int m_selected = -1;
        CCPoint m_peak;
        std::vector<CCPoint> m_left;   // left edge of the mountain, bottom to top
        std::vector<CCPoint> m_right;  // right edge of the mountain, bottom to top

        static float edgeX(std::vector<CCPoint> const& edge, float y) {
            for (size_t i = 1; i < edge.size(); i++) {
                if (y <= edge[i].y) {
                    float t = (y - edge[i - 1].y) / std::max(0.001f, edge[i].y - edge[i - 1].y);
                    return edge[i - 1].x + (edge[i].x - edge[i - 1].x) * t;
                }
            }
            return edge.back().x;
        }

        void paintScene(CCSize size) {
            float W = size.width, H = size.height, cx = W / 2.f;

            auto sky = CCLayerGradient::create(ccc4(16, 26, 84, 255), ccc4(255, 156, 92, 255));
            sky->setZOrder(-10);
            this->addChild(sky);

            auto art = CCDrawNode::create();
            art->setZOrder(-5);
            this->addChild(art);

            // stars
            for (int i = 0; i < 26; i++) {
                float x = std::fmod(37.f + i * 83.f, W);
                float y = H - 8.f - std::fmod(i * 29.f, H * 0.42f);
                art->drawDot({x, y}, i % 3 == 0 ? 1.4f : 0.9f, col(255, 255, 255, 170));
            }
            // clouds
            auto cloud = [&](float x, float y, float s) {
                art->drawDot({x, y}, 9.f * s, col(255, 236, 230, 215));
                art->drawDot({x + 10.f * s, y + 4.f * s}, 11.f * s, col(255, 236, 230, 215));
                art->drawDot({x + 22.f * s, y}, 9.f * s, col(255, 236, 230, 215));
                art->drawSegment({x, y - 5.f * s}, {x + 22.f * s, y - 5.f * s}, 5.f * s, col(255, 236, 230, 215));
            };
            cloud(cx - 205.f, H - 96.f, 1.2f);
            cloud(cx + 150.f, H - 70.f, 1.4f);
            cloud(cx + 215.f, 190.f, 1.0f);
            cloud(cx - 235.f, 150.f, 0.9f);

            // far mountains
            {
                std::vector<CCPoint> a = {{cx - 290.f, 12.f}, {cx - 190.f, 150.f}, {cx - 90.f, 12.f}};
                art->drawPolygon(a.data(), 3, col(120, 96, 150), 0.f, col(0, 0, 0, 0));
                std::vector<CCPoint> b = {{cx + 80.f, 12.f}, {cx + 195.f, 165.f}, {cx + 300.f, 12.f}};
                art->drawPolygon(b.data(), 3, col(132, 100, 146), 0.f, col(0, 0, 0, 0));
            }

            // the mountain (drawn from triangles so any shape fills correctly)
            auto fan = [&](CCPoint c, std::vector<CCPoint> const& ring, ccColor4F color) {
                for (size_t i = 1; i < ring.size(); i++) {
                    CCPoint t[3] = {c, ring[i - 1], ring[i]};
                    art->drawPolygon(t, 3, color, 0.f, col(0, 0, 0, 0));
                }
            };
            auto tri = [&](CCPoint a, CCPoint b, CCPoint c, ccColor4F color) {
                CCPoint t[3] = {a, b, c};
                art->drawPolygon(t, 3, color, 0.f, col(0, 0, 0, 0));
            };
            auto stroke = [&](std::vector<CCPoint> const& pts, float r, ccColor4F color) {
                for (size_t i = 1; i < pts.size(); i++) art->drawSegment(pts[i - 1], pts[i], r, color);
            };

            m_peak = CCPoint(cx + 6.f, H - 50.f);
            m_left = {{cx - 218.f, 12.f}, {cx - 130.f, 104.f}, {cx - 66.f, 176.f}, m_peak};
            m_right = {{cx + 218.f, 12.f}, {cx + 136.f, 98.f}, {cx + 76.f, 178.f}, m_peak};
            CCPoint mid = {cx - 6.f, 12.f};
            CCPoint inner = {cx - 18.f, 120.f};

            fan(mid, {m_left[0], m_left[1], m_left[2], m_peak, inner}, col(122, 146, 200));
            fan(mid, {inner, m_peak, m_right[2], m_right[1], m_right[0]}, col(64, 78, 138));
            // facets for depth
            tri(m_left[1], m_left[2], {cx - 60.f, 100.f}, col(98, 120, 178, 210));
            tri(m_peak, inner, {cx - 44.f, 176.f}, col(158, 182, 230, 200));
            tri(m_left[0], m_left[1], {cx - 110.f, 40.f}, col(96, 116, 172, 170));
            tri(m_right[2], m_right[1], {cx + 50.f, 100.f}, col(44, 54, 108, 200));
            tri(mid, m_right[0], {cx + 96.f, 50.f}, col(40, 50, 100, 170));
            tri(m_peak, m_right[2], {cx + 24.f, 150.f}, col(80, 96, 160, 170));
            // outline and the ridge down the middle
            stroke({m_left[0], m_left[1], m_left[2], m_peak, m_right[2], m_right[1], m_right[0], m_left[0]}, 1.4f, col(0, 0, 0));
            stroke({m_peak, inner, mid}, 0.9f, col(30, 40, 90, 200));
            // snow cap
            float px = m_peak.x, py = m_peak.y;
            fan(m_peak, {{px - 30.f, py - 46.f}, {px - 19.f, py - 38.f}, {px - 9.f, py - 56.f}, {px + 4.f, py - 40.f},
                         {px + 15.f, py - 54.f}, {px + 27.f, py - 44.f}}, col(248, 250, 255));
            fan(m_peak, {{px + 4.f, py - 40.f}, {px + 15.f, py - 54.f}, {px + 27.f, py - 44.f}}, col(184, 204, 240, 210));
            stroke({{px - 30.f, py - 46.f}, {px - 19.f, py - 38.f}, {px - 9.f, py - 56.f}, {px + 4.f, py - 40.f},
                    {px + 15.f, py - 54.f}, {px + 27.f, py - 44.f}}, 0.8f, col(40, 52, 110));

            // foreground: hills and pine trees
            art->drawSegment({0.f, 6.f}, {W, 6.f}, 10.f, col(24, 58, 40));
            for (int i = 0; i < 14; i++) {
                float x = 14.f + i * (W - 28.f) / 13.f;
                float s = 0.8f + 0.5f * std::fmod(i * 0.37f, 1.f);
                float y = 16.f + std::fmod(i * 7.f, 14.f);
                for (int k = 0; k < 2; k++) {
                    float yy = y + k * 9.f * s;
                    std::vector<CCPoint> t = {{x - 9.f * s + k * 2.f, yy}, {x, yy + 16.f * s}, {x + 9.f * s - k * 2.f, yy}};
                    art->drawPolygon(t.data(), 3, k ? col(70, 160, 80) : col(36, 112, 62), 1.f, col(0, 0, 0));
                }
            }
        }

        void paintPath(CCDrawNode* path, std::vector<CCPoint> const& pts) {
            // black outline first, then the light dirt on top
            for (size_t i = 1; i < pts.size(); i++) path->drawSegment(pts[i - 1], pts[i], 5.2f, col(0, 0, 0));
            for (auto const& p : pts) path->drawDot(p, 5.2f, col(0, 0, 0));
            for (size_t i = 1; i < pts.size(); i++) path->drawSegment({pts[i - 1].x, pts[i - 1].y - 0.8f}, {pts[i].x, pts[i].y - 0.8f}, 3.3f, col(168, 120, 62));
            for (size_t i = 1; i < pts.size(); i++) path->drawSegment(pts[i - 1], pts[i], 3.3f, col(250, 230, 170));
            for (auto const& p : pts) path->drawDot(p, 3.3f, col(250, 230, 170));
        }

        CCNode* makeStop(int index, TrailLevel const& lvl, bool done) {
            auto node = CCNode::create();
            node->setContentSize({30.f, 30.f});
            node->setAnchorPoint({0.5f, 0.5f});
            auto dots = CCDrawNode::create();
            auto c = tierColor(lvl.rating);
            dots->drawDot({15.f, 14.f}, 14.f, col(0, 0, 0, 90));      // soft shadow
            dots->drawDot({15.f, 15.f}, 14.f, col(0, 0, 0));
            dots->drawDot({15.f, 15.f}, 11.6f, ccColor4F{c.r / 255.f, c.g / 255.f, c.b / 255.f, 1.f});
            dots->drawDot({15.f, 12.f}, 9.f, col(0, 0, 0, 55));       // lower shading
            dots->drawDot({15.f, 16.f}, 8.6f, ccColor4F{std::min(1.f, c.r / 255.f + 0.18f), std::min(1.f, c.g / 255.f + 0.18f), std::min(1.f, c.b / 255.f + 0.18f), 1.f});
            dots->drawDot({11.f, 20.f}, 3.4f, col(255, 255, 255, 120)); // shine
            node->addChild(dots);
            auto num = CCLabelBMFont::create(std::to_string(index + 1).c_str(), "bigFont.fnt");
            num->setScale(index >= 9 ? 0.36f : 0.45f);
            num->setPosition({15.f, 15.f});
            node->addChild(num, 2);
            if (done) {
                if (auto tick = CCSprite::createWithSpriteFrameName("GJ_completesIcon_001.png")) {
                    tick->setScale(0.45f);
                    tick->setPosition({25.f, 25.f});
                    node->addChild(tick, 3);
                }
            }
            return node;
        }

        bool init(Trail trail) {
            if (!CCLayer::init()) return false;
            m_trail = std::move(trail);
            this->setKeypadEnabled(true);
            auto size = CCDirector::get()->getWinSize();
            float W = size.width, H = size.height;
            this->paintScene(size);

            int n = static_cast<int>(m_trail.levels.size());

            // work out where each stop sits on the mountain
            float yLow = 78.f, yHigh = m_peak.y - 62.f;
            std::vector<CCPoint> stops;
            for (int i = 0; i < n; i++) {
                float t = n <= 1 ? 0.f : static_cast<float>(i) / static_cast<float>(n - 1);
                float y = yLow + (yHigh - yLow) * t;
                float xl = edgeX(m_left, y) + 26.f;
                float xr = edgeX(m_right, y) - 26.f;
                float side = (i % 2 == 0) ? 0.18f : 0.82f;
                stops.push_back({xl + (xr - xl) * side, y});
            }
            std::vector<CCPoint> route;
            route.push_back({W / 2.f - 6.f, 14.f});
            for (auto const& s : stops) route.push_back(s);
            route.push_back({m_peak.x, m_peak.y - 8.f});

            auto path = CCDrawNode::create();
            path->setZOrder(-4);
            this->addChild(path);
            this->paintPath(path, route);

            // flag on the summit
            auto flag = CCDrawNode::create();
            flag->setZOrder(-3);
            flag->drawSegment({m_peak.x, m_peak.y - 6.f}, {m_peak.x, m_peak.y + 26.f}, 1.7f, col(0, 0, 0));
            flag->drawSegment({m_peak.x, m_peak.y - 6.f}, {m_peak.x, m_peak.y + 26.f}, 0.9f, col(255, 255, 255));
            std::vector<CCPoint> cloth = {{m_peak.x + 1.f, m_peak.y + 26.f}, {m_peak.x + 20.f, m_peak.y + 20.f}, {m_peak.x + 1.f, m_peak.y + 13.f}};
            flag->drawPolygon(cloth.data(), 3, col(236, 52, 52), 1.3f, col(0, 0, 0));
            this->addChild(flag);

            // the stops
            auto stopMenu = CCMenu::create();
            stopMenu->setPosition({0.f, 0.f});
            stopMenu->setZOrder(3);
            this->addChild(stopMenu);
            auto gsm = GameStatsManager::sharedState();
            for (int i = 0; i < n; i++) {
                bool done = gsm && gsm->hasCompletedOnlineLevel(m_trail.levels[i].id);
                auto spr = this->makeStop(i, m_trail.levels[i], done);
                auto item = CCMenuItemSpriteExtra::create(spr, this, menu_selector(MapLayer::onStop));
                item->setTag(i);
                item->setPosition(stops[i]);
                stopMenu->addChild(item);
                m_items.push_back(item);
            }

            // heading
            auto title = CCLabelBMFont::create(m_trail.title.c_str(), "bigFont.fnt");
            title->setAnchorPoint({0.f, 0.5f});
            title->setScale(0.6f);
            title->setPosition({58.f, H - 20.f});
            title->setZOrder(4);
            this->addChild(title);

            int beaten = 0;
            for (auto const& l : m_trail.levels) {
                if (gsm && gsm->hasCompletedOnlineLevel(l.id)) beaten++;
            }
            if (n > 0) {
                auto sub = CCLabelBMFont::create(
                    fmt::format("{} / {} beaten  -  Tier {:.1f} to {:.1f}", beaten, n,
                        m_trail.levels.front().rating, m_trail.levels.back().rating).c_str(), "goldFont.fnt");
                sub->setAnchorPoint({0.f, 0.5f});
                sub->setScale(0.45f);
                sub->setPosition({58.f, H - 40.f});
                sub->setZOrder(4);
                this->addChild(sub);
            }

            ui::addBackButton(this, menu_selector(MapLayer::onBack));

            auto side = CCMenu::create();
            side->setPosition({0.f, 0.f});
            side->setZOrder(5);
            auto listBtn = ui::textButton("List", 50, this, menu_selector(MapLayer::onList), "GJ_button_04.png", 0.6f, 24.f);
            listBtn->setPosition({W - 40.f, H - 24.f});
            side->addChild(listBtn);
            this->addChild(side);

            this->showHint();
            return true;
        }

        void clearCard() {
            if (m_card) {
                m_card->removeFromParent();
                m_card = nullptr;
            }
        }

        void showHint() {
            this->clearCard();
            auto size = CCDirector::get()->getWinSize();
            m_card = CCNode::create();
            m_card->setZOrder(6);
            auto back = CCScale9Sprite::create("square02b_001.png");
            back->setContentSize({250.f, 26.f});
            back->setColor({0, 0, 0});
            back->setOpacity(140);
            back->setPosition({size.width / 2.f, 20.f});
            m_card->addChild(back);
            auto text = CCLabelBMFont::create("Tap a stop to see the level", "goldFont.fnt");
            text->setScale(0.45f);
            text->setPosition({size.width / 2.f, 20.f});
            m_card->addChild(text);
            this->addChild(m_card);
        }

        void showCard(int index) {
            this->clearCard();
            auto const& lvl = m_trail.levels[index];
            auto size = CCDirector::get()->getWinSize();
            float cx = size.width / 2.f;

            m_card = CCNode::create();
            m_card->setZOrder(6);
            auto back = CCScale9Sprite::create("square02b_001.png");
            back->setContentSize({370.f, 56.f});
            back->setColor({0, 0, 0});
            back->setOpacity(165);
            back->setPosition({cx, 34.f});
            m_card->addChild(back);

            auto name = ui::fitLabel(fmt::format("{}. {}", index + 1, lvl.name), "bigFont.fnt", 0.5f, 200.f);
            name->setAnchorPoint({0.f, 0.5f});
            name->setPosition({cx - 178.f, 46.f});
            m_card->addChild(name);

            auto info = ui::fitLabel(fmt::format("by {}   {}   {}", lvl.creator, ui::tierText(lvl.rating), lvl.difficulty),
                "chatFont.fnt", 0.8f, 200.f);
            info->setAnchorPoint({0.f, 0.5f});
            info->setColor({220, 220, 220});
            info->setPosition({cx - 178.f, 24.f});
            m_card->addChild(info);

            auto menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            auto open = ui::textButton("Open", 56, this, menu_selector(MapLayer::onOpen), "GJ_button_01.png", 0.6f, 24.f);
            open->setPosition({cx + 108.f, 44.f});
            menu->addChild(open);
            auto st = ui::textButton("Startpos", 56, this, menu_selector(MapLayer::onStartpos), "GJ_button_04.png", 0.6f, 24.f);
            st->setPosition({cx + 108.f, 22.f});
            menu->addChild(st);
            m_card->addChild(menu);
            this->addChild(m_card);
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

        void onStop(CCObject* sender) {
            int index = static_cast<CCNode*>(sender)->getTag();
            if (index < 0 || index >= static_cast<int>(m_trail.levels.size())) return;
            m_selected = index;
            for (int i = 0; i < static_cast<int>(m_items.size()); i++) {
                float k = i == index ? 1.3f : 1.f;
                m_items[i]->setScale(k);
                m_items[i]->m_baseScale = k;
            }
            this->showCard(index);
        }

        void onOpen(CCObject*) {
            if (m_selected < 0) return;
            ui::openLevelSearch(std::to_string(m_trail.levels[m_selected].id));
        }

        void onStartpos(CCObject*) {
            if (m_selected < 0) return;
            ui::openLevelSearch(m_trail.levels[m_selected].name + " st");
        }

        void onList(CCObject*) { screens::showTrail(m_trail, false); }
        void onBack(CCObject*) { this->keyBackClicked(); }
        void keyBackClicked() override { ui::popLayer(); }
    };
}

void screens::showMap(Trail trail, bool replaceCurrent) {
    if (trail.levels.empty() || trail.levels.size() > 12) {
        screens::showTrail(std::move(trail), replaceCurrent);
        return;
    }
    auto layer = MapLayer::create(std::move(trail));
    if (!layer) return;
    if (replaceCurrent) ui::replaceLayer(layer);
    else ui::pushLayer(layer);
}
