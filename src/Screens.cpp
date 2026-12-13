#include "Screens.hpp"
#include "Deco.hpp"
#include "Draw.hpp"
#include "Popups.hpp"
#include "Saved.hpp"
#include "Scan.hpp"
#include "Scenery.hpp"
#include "Timer.hpp"
#include "Ui.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <map>
#include <Geode/ui/Popup.hpp>

using namespace geode::prelude;

namespace {
    void openHub(bool replaceCurrent);

    // how many levels were still unknown after the last scan that finished (they can't be looked up)
    int s_leftover = 0;

    // ================================================================ scanning screen

    class ScanLayer : public CCLayer {
    protected:
        std::shared_ptr<bool> m_cancel = std::make_shared<bool>(false);
        CCLabelBMFont* m_status = nullptr;
        CCLabelBMFont* m_section = nullptr;
        CCLabelBMFont* m_found = nullptr;
        CCLabelBMFont* m_latest = nullptr;
        CCLabelBMFont* m_percent = nullptr;
        CCLabelBMFont* m_error = nullptr;
        CCMenu* m_retryMenu = nullptr;
        ui::Bar m_bar;
        bool m_running = false;
        bool m_started = false;
        float m_stalled = 0.f;

        bool init() override {
            if (!CCLayer::init()) return false;
            this->setKeypadEnabled(true);
            auto size = CCDirector::get()->getWinSize();
            ui::addFrame(this);
            ui::addBackButton(this, menu_selector(ScanLayer::onBack));

            auto title = CCLabelBMFont::create("Reading your levels", "bigFont.fnt");
            title->setScale(0.8f);
            title->setPosition({size.width / 2.f, size.height - 45.f});
            this->addChild(title);

            auto hint = CCLabelBMFont::create("This could take a minute", "goldFont.fnt");
            hint->setScale(0.6f);
            hint->setPosition({size.width / 2.f, size.height - 76.f});
            this->addChild(hint);

            if (auto spinner = CCSprite::create("loadingCircle.png")) {
                spinner->setScale(0.7f);
                spinner->setPosition({size.width / 2.f, size.height / 2.f + 36.f});
                spinner->runAction(CCRepeatForever::create(CCRotateBy::create(1.f, 360.f)));
                this->addChild(spinner);
            }

            m_bar = ui::makeBar(300.f, {120, 255, 0});
            m_bar.node->setPosition({size.width / 2.f - 150.f, size.height / 2.f - 12.f});
            this->addChild(m_bar.node);

            m_percent = CCLabelBMFont::create("0%", "bigFont.fnt");
            m_percent->setScale(0.4f);
            m_percent->setPosition({size.width / 2.f, size.height / 2.f - 12.f + m_bar.node->getContentSize().height / 2.f});
            this->addChild(m_percent, 3);

            m_status = CCLabelBMFont::create("Getting ready...", "bigFont.fnt");
            m_status->setScale(0.5f);
            m_status->setPosition({size.width / 2.f, size.height / 2.f - 42.f});
            this->addChild(m_status);

            m_section = CCLabelBMFont::create("", "goldFont.fnt");
            m_section->setScale(0.55f);
            m_section->setPosition({size.width / 2.f, size.height / 2.f - 66.f});
            this->addChild(m_section);

            m_found = CCLabelBMFont::create("", "chatFont.fnt");
            m_found->setScale(0.9f);
            m_found->setPosition({size.width / 2.f, size.height / 2.f - 88.f});
            this->addChild(m_found);

            m_latest = CCLabelBMFont::create("", "chatFont.fnt");
            m_latest->setScale(0.75f);
            m_latest->setColor({200, 200, 200});
            m_latest->setPosition({size.width / 2.f, size.height / 2.f - 106.f});
            this->addChild(m_latest);

            m_error = CCLabelBMFont::create("", "bigFont.fnt");
            m_error->setScale(0.4f);
            m_error->setColor({255, 120, 120});
            m_error->setPosition({size.width / 2.f, size.height / 2.f - 50.f});
            m_error->setVisible(false);
            this->addChild(m_error);

            m_retryMenu = CCMenu::create();
            m_retryMenu->setPosition({size.width / 2.f, size.height / 2.f - 92.f});
            m_retryMenu->addChild(ui::textButton("Try again", 100, this, menu_selector(ScanLayer::onRetry)));
            m_retryMenu->addChild(ui::textButton("Continue", 100, this, menu_selector(ScanLayer::onContinue), "GJ_button_04.png"));
            m_retryMenu->alignItemsHorizontallyWithPadding(10.f);
            m_retryMenu->setVisible(false);
            this->addChild(m_retryMenu);

            this->schedule(schedule_selector(ScanLayer::checkStall), 1.f);
            return true;
        }

        // start only once the screen is really showing, so progress can be drawn from the first moment
        void onEnter() override {
            CCLayer::onEnter();
            if (!m_started) {
                m_started = true;
                this->start();
            }
        }

        // if nothing moves for a long time, say so instead of sitting there forever
        void checkStall(float dt) {
            if (!m_running) return;
            m_stalled += dt;
            if (m_stalled > 45.f) {
                *m_cancel = true;
                m_running = false;
                this->fail("Nothing answered for a while. Try again, or continue with what is saved.");
            }
        }

        void start() {
            *m_cancel = true;                       // stop any older run for good
            m_cancel = std::make_shared<bool>(false);
            m_stalled = 0.f;
            m_running = true;
            m_error->setVisible(false);
            m_retryMenu->setVisible(false);
            m_status->setVisible(true);

            Ref<ScanLayer> self = this;
            scan::run(
                [self](scan::Progress const& p) {
                    if (self->getParent()) self->showProgress(p);
                },
                [self](bool ok, std::string error) {
                    if (!self->getParent()) return;
                    self->m_running = false;
                    if (ok) {
                        s_leftover = scan::pending();
                        openHub(true);
                    } else {
                        self->fail(error);
                    }
                },
                m_cancel
            );
        }

        void showProgress(scan::Progress const& p) {
            m_stalled = 0.f;
            ui::setBar(m_bar, p.fraction);
            m_percent->setString(fmt::format("{}%", static_cast<int>(p.fraction * 100.f)).c_str());
            m_status->setString(p.status.c_str());
            m_section->setString(p.section.c_str());
            m_found->setString(fmt::format("Rated levels found: {}", p.demonsFound).c_str());
            m_latest->setString(p.note.c_str());
        }

        void fail(std::string const& error) {
            m_status->setVisible(false);
            m_section->setString("");
            m_error->setString(error.c_str());
            m_error->setVisible(true);
            m_retryMenu->setVisible(true);
        }

    public:
        static ScanLayer* create() {
            auto ret = new ScanLayer();
            if (ret->init()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        void onBack(CCObject*) { this->keyBackClicked(); }
        void onRetry(CCObject*) { if (!m_running) this->start(); }
        void onContinue(CCObject*) { *m_cancel = true; openHub(true); }

        void keyBackClicked() override {
            *m_cancel = true;
            ui::popLayer();
        }
    };

    // ================================================================ main menu of the mod

    // The main trail page: GD's dark background, with a mountain in the dark and a glowing trail
    // winding up it to a flag.
    void paintHubScene(CCLayer* layer, CCSize size) {
        float W = size.width, cx = W / 2.f;
        ui::addFrame(layer);

        // a few twinkling stars
        for (int i = 0; i < 30; i++) {
            float x = W * draw::noise(i, 201);
            float y = 110.f + (size.height - 120.f) * draw::noise(i, 202);
            auto star = CCSprite::create("fx_glow.png"_spr);
            if (!star) break;
            star->setPosition({x, y});
            star->setScale(0.06f + 0.1f * draw::noise(i, 203));
            star->setColor({200, 225, 255});
            star->setOpacity(200);
            star->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
            layer->addChild(star, -9);
            float t = 0.9f + draw::noise(i, 204);
            star->runAction(CCRepeatForever::create(CCSequence::create(
                CCDelayTime::create(draw::noise(i, 205) * 2.f),
                CCFadeTo::create(t, 50), CCFadeTo::create(t, 220), nullptr)));
        }

        // mountain ranges as columns, so every piece of the shape is a simple four-sided polygon
        struct Peak { float at, h; };
        auto height = [](std::vector<Peak> const& peaks, float W, float x, float slope) {
            float best = 18.f;
            for (auto const& p : peaks) best = std::max(best, p.h - slope * std::abs(x - p.at * W));
            return best + 2.5f * std::sin(x * 0.21f);
        };
        float peakY = 206.f;
        std::vector<Peak> farPeaks = {{0.06f, 118.f}, {0.27f, 152.f}, {0.5f, peakY}, {0.74f, 150.f}, {0.94f, 120.f}};
        std::vector<Peak> nearPeaks = {{0.17f, 92.f}, {0.4f, 78.f}, {0.62f, 88.f}, {0.85f, 98.f}};
        auto fill = [&](std::vector<Peak> const& peaks, float slope, ccColor4F body, ccColor4F edge, int z) {
            auto node = CCDrawNode::create();
            layer->addChild(node, z);
            draw::Pts top;
            for (float x = -6.f; x < W + 12.f; x += 6.f) {
                float x1 = x + 6.f;
                float y0 = height(peaks, W, x, slope), y1 = height(peaks, W, x1, slope);
                draw::poly(node, {ccp(x, 0.f), ccp(x, y0), ccp(x1, y1), ccp(x1, 0.f)}, body);
                top.push_back(ccp(x, y0));
            }
            draw::strokeLine(node, top, 1.0f, edge, false);
        };
        fill(farPeaks, 1.1f, draw::col(22, 46, 104), draw::col(86, 136, 226, 170), -8);
        fill(nearPeaks, 1.0f, draw::col(12, 28, 70), draw::col(52, 96, 190, 150), -7);

        // the trail: switchbacks climbing the tall middle mountain
        std::vector<CCPoint> way;
        int steps = 13;
        for (int i = 0; i <= steps; i++) {
            float t = static_cast<float>(i) / static_cast<float>(steps);
            float y = 36.f + (peakY - 42.f) * t;
            float half = std::max(0.f, (peakY - y) / 1.1f) * 0.6f;
            float x = i == steps ? cx : cx + ((i % 2 == 0) ? -half : half);
            way.push_back(ccp(x, i == steps ? peakY - 4.f : y));
        }
        auto path = CCDrawNode::create();
        layer->addChild(path, -6);
        draw::strokeLine(path, way, 2.6f, draw::col(0, 0, 0, 200), true);
        draw::strokeLine(path, way, 1.5f, draw::col(255, 208, 70), true);
        // a soft glow along it
        for (size_t i = 1; i < way.size(); i++) {
            for (int k = 0; k < 3; k++) {
                float u = static_cast<float>(k) / 3.f;
                CCPoint p = ccp(way[i - 1].x + (way[i].x - way[i - 1].x) * u, way[i - 1].y + (way[i].y - way[i - 1].y) * u);
                auto glow = CCSprite::create("fx_glow.png"_spr);
                if (!glow) continue;
                glow->setPosition(p);
                glow->setScale(0.34f);
                glow->setColor({255, 200, 80});
                glow->setOpacity(70);
                glow->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
                layer->addChild(glow, -6);
            }
        }
        // a stop for every other turn, coloured from easy (blue) up to demon (purple)
        auto dots = CCDrawNode::create();
        layer->addChild(dots, -5);
        for (int i = 1; i < steps; i += 2) {
            float t = static_cast<float>(i) / static_cast<float>(steps);
            auto c = ui::tierColor(2.0 + 47.0 * t);
            draw::disc(dots, way[i], 6.2f, draw::col(0, 0, 0), 20);
            draw::disc(dots, way[i], 4.6f, draw::col3(c), 20);
            draw::blob(dots, ccp(way[i].x - 1.4f, way[i].y + 2.f), 1.8f, 0.9f, draw::col(255, 255, 255, 140), 10);
        }
        // a light that keeps climbing the trail
        if (auto runner = CCSprite::create("fx_glow.png"_spr)) {
            runner->setScale(0.5f);
            runner->setColor({255, 244, 170});
            runner->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
            runner->setPosition(way.front());
            layer->addChild(runner, -4);
            auto moves = CCArray::create();
            for (size_t i = 1; i < way.size(); i++) moves->addObject(CCMoveTo::create(0.5f, way[i]));
            moves->addObject(CCFadeTo::create(0.3f, 0));
            moves->addObject(CCPlace::create(way.front()));
            moves->addObject(CCFadeTo::create(0.f, 255));
            moves->addObject(CCDelayTime::create(1.2f));
            runner->runAction(CCRepeatForever::create(CCSequence::create(moves)));
        }
        // the flag on top
        auto flag = CCDrawNode::create();
        draw::seg(flag, ccp(cx, peakY - 4.f), ccp(cx, peakY + 26.f), 1.6f, draw::col(0, 0, 0));
        draw::seg(flag, ccp(cx, peakY - 4.f), ccp(cx, peakY + 26.f), 0.8f, draw::col(255, 255, 255));
        draw::poly(flag, {ccp(cx - 1.f, peakY + 25.5f), ccp(cx + 20.f, peakY + 19.f), ccp(cx - 1.f, peakY + 12.f)}, draw::col(0, 0, 0));
        draw::poly(flag, {ccp(cx + 0.5f, peakY + 24.5f), ccp(cx + 17.f, peakY + 19.f), ccp(cx + 0.5f, peakY + 13.5f)}, draw::col(236, 52, 52));
        layer->addChild(flag, -4);
        if (auto glow = CCSprite::create("fx_glow.png"_spr)) {
            glow->setPosition({cx, peakY + 6.f});
            glow->setScale(1.6f);
            glow->setColor({255, 220, 130});
            glow->setOpacity(60);
            glow->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
            layer->addChild(glow, -5);
        }
    }

    class HubLayer : public CCLayer {
    protected:
        CCLabelBMFont* m_info = nullptr;
        CCLabelBMFont* m_info2 = nullptr;
        bool m_busy = false;

        bool init() override {
            if (!CCLayer::init()) return false;
            this->setKeypadEnabled(true);
            auto size = CCDirector::get()->getWinSize();
            paintHubScene(this, size);
            ui::addBackButton(this, menu_selector(HubLayer::onBack));

            auto title = CCLabelBMFont::create("Level Trails", "bigFont.fnt");
            title->setScale(0.9f);
            title->setPosition({size.width / 2.f, size.height - 32.f});
            this->addChild(title);

            m_info = CCLabelBMFont::create("", "goldFont.fnt");
            m_info->setScale(0.6f);
            m_info->setPosition({size.width / 2.f, size.height - 60.f});
            this->addChild(m_info);

            m_info2 = CCLabelBMFont::create("", "chatFont.fnt");
            m_info2->setScale(0.8f);
            m_info2->setPosition({size.width / 2.f, size.height - 76.f});
            this->addChild(m_info2);

            // five tiles in a row
            float gap = 7.f;
            CCSize tile = {std::min(96.f, (size.width - 28.f - 4.f * gap) / 5.f), 92.f};
            auto menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            this->addChild(menu);

            struct Def { char const* name; char const* icon; SEL_MenuHandler handler; };
            Def defs[5] = {
                {"Your Trail", "icon_trail.png", menu_selector(HubLayer::onYour)},
                {"Custom Trail", "icon_custom.png", menu_selector(HubLayer::onCustom)},
                {"Saved Trails", "icon_saved.png", menu_selector(HubLayer::onSaved)},
                {"Stats", "icon_stats.png", menu_selector(HubLayer::onStats)},
                {"Ranks", "icon_ranks.png", menu_selector(HubLayer::onRanks)},
            };
            float total = 5.f * tile.width + 4.f * gap;
            float x0 = size.width / 2.f - total / 2.f + tile.width / 2.f;
            float y = size.height / 2.f - 14.f;
            for (int i = 0; i < 5; i++) {
                auto node = ui::greenButton(defs[i].name, defs[i].icon, tile);
                auto item = CCMenuItemSpriteExtra::create(node, this, defs[i].handler);
                item->setPosition({x0 + i * (tile.width + gap), y});
                menu->addChild(item);
            }

            auto version = CCLabelBMFont::create(
                fmt::format("Level Trails v{}", Mod::get()->getVersion().toVString()).c_str(), "chatFont.fnt");
            version->setScale(0.55f);
            version->setOpacity(170);
            version->setPosition({size.width / 2.f, 10.f});
            this->addChild(version);

            this->refresh();
            return true;
        }

        void refresh() {
            auto beaten = scan::beatenLevels();
            auto sk = skill::compute(beaten);
            double level = skill::effective(sk);
            if (sk.beaten == 0 && level <= 0.0) {
                m_info->setString("No rated levels found yet");
                m_info2->setString("Your trails will start from the very beginning.");
            } else {
                bool manual = skill::manualRating() > 0.0;
                m_info->setString(fmt::format("Your level: {}{}", ui::tierText(level), manual ? " (set by you)" : "").c_str());
                m_info2->setString(fmt::format("{} rated levels beaten. Hardest: {}",
                    sk.beaten, sk.hardestName.empty() ? std::string("-") : sk.hardestName).c_str());
            }
        }

        void begin(std::function<void(flows::Done)> start, bool asMap = false) {
            if (m_busy) return;
            m_busy = true;
            auto circle = ui::busy(this);
            Ref<LoadingCircle> keepCircle = circle;
            Ref<HubLayer> self = this;
            start([keepCircle, self, asMap](flows::Outcome out) {
                keepCircle->fadeAndRemove();
                self->m_busy = false;
                if (asMap && out.ok) screens::showMap(std::move(out.trail), false);
                else screens::handle(std::move(out), false);
            });
        }

    public:
        static HubLayer* create() {
            auto ret = new HubLayer();
            if (ret->init()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        void onBack(CCObject*) { this->keyBackClicked(); }
        void keyBackClicked() override { ui::popLayer(); }

        void onYour(CCObject*) {
            this->begin([](flows::Done done) { flows::yourTrail(std::move(done)); }, true);
        }
        void onCustom(CCObject*) { popups::openCustom(this); }
        void onSaved(CCObject*) { screens::showSaved(); }
        void onStats(CCObject*) { screens::showStats(); }
        void onRanks(CCObject*) { screens::showRanks(); }

        void onEnter() override {
            CCLayer::onEnter();
            if (m_info) this->refresh(); // your level may have changed on the Stats screen
        }
    };

    void openHub(bool replaceCurrent) {
        auto hub = HubLayer::create();
        if (!hub) return;
        if (replaceCurrent) ui::replaceLayer(hub);
        else ui::pushLayer(hub);
    }

    // ================================================================ the list of levels

    class TrailListLayer : public CCLayer, public LevelManagerDelegate {
    protected:
        Trail m_trail;
        int m_token = 0;
        int m_page = 0;
        bool m_cancelled = false;
        GJListLayer* m_list = nullptr;
        LoadingCircle* m_circle = nullptr;
        CCMenuItemSpriteExtra* m_left = nullptr;
        CCMenuItemSpriteExtra* m_right = nullptr;
        CCLabelBMFont* m_pageLabel = nullptr;
        CCLabelBMFont* m_error = nullptr;
        CCLabelBMFont* m_barLabel = nullptr;
        ui::Bar m_bar;

        int pageCount() const {
            return std::max(1, (static_cast<int>(m_trail.levels.size()) + 9) / 10);
        }

        bool init(Trail trail) {
            if (!CCLayer::init()) return false;
            m_trail = std::move(trail);
            this->setKeypadEnabled(true);

            auto size = CCDirector::get()->getWinSize();
            ui::addFrame(this);
            ui::addBackButton(this, menu_selector(TrailListLayer::onBack));

            m_token = deco::claim(m_trail.levels);
            saved::remember(m_trail);

            m_error = CCLabelBMFont::create("", "bigFont.fnt");
            m_error->setScale(0.5f);
            m_error->setPosition({size.width / 2.f, size.height / 2.f});
            m_error->setZOrder(100);
            m_error->setVisible(false);
            this->addChild(m_error);

            auto pages = CCMenu::create();
            pages->setPosition({0.f, 0.f});
            pages->setZOrder(3);
            m_left = CCMenuItemSpriteExtra::create(
                CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png"), this, menu_selector(TrailListLayer::onLeft));
            m_left->setPosition({24.f, size.height / 2.f});
            pages->addChild(m_left);
            auto rightSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
            rightSpr->setFlipX(true);
            m_right = CCMenuItemSpriteExtra::create(rightSpr, this, menu_selector(TrailListLayer::onRight));
            m_right->setPosition({size.width - 24.f, size.height / 2.f});
            pages->addChild(m_right);
            this->addChild(pages);

            m_pageLabel = CCLabelBMFont::create("", "goldFont.fnt");
            m_pageLabel->setScale(0.5f);
            m_pageLabel->setPosition({size.width - 50.f, 28.f});
            this->addChild(m_pageLabel, 3);

            m_bar = ui::makeBar(220.f, {120, 255, 0});
            m_bar.node->setPosition({size.width / 2.f - 110.f, 22.f});
            this->addChild(m_bar.node, 3);
            m_barLabel = CCLabelBMFont::create("", "bigFont.fnt");
            m_barLabel->setScale(0.35f);
            m_barLabel->setPosition({size.width / 2.f, 22.f + m_bar.node->getContentSize().height / 2.f});
            this->addChild(m_barLabel, 4);

            m_list = GJListLayer::create(
                CustomListView::create(CCArray::create(), BoomListType::Level, 220.f, 358.f),
                m_trail.title.c_str(), {194, 114, 62, 255}, 358.f, 220.f, 0);
            m_list->setZOrder(2);
            m_list->setPosition(size / 2.f - m_list->getContentSize() / 2.f);
            this->addChild(m_list);

            this->refreshBar();
            this->loadPage(0);
            return true;
        }

        void refreshBar() {
            if (!m_barLabel) return;
            int beaten = 0;
            auto gsm = GameStatsManager::sharedState();
            for (auto const& lvl : m_trail.levels) {
                if (gsm->hasCompletedOnlineLevel(lvl.id)) beaten++;
            }
            int total = static_cast<int>(m_trail.levels.size());
            ui::setBar(m_bar, total > 0 ? static_cast<float>(beaten) / static_cast<float>(total) : 0.f);
            m_barLabel->setString(fmt::format("{} / {} beaten", beaten, total).c_str());
        }

        void updateArrows() {
            m_left->setVisible(m_page > 0);
            m_right->setVisible(m_page < pageCount() - 1);
            m_pageLabel->setString(pageCount() > 1 ? fmt::format("Page {}/{}", m_page + 1, pageCount()).c_str() : "");
        }

        void loadPage(int page) {
            m_page = page;
            m_error->setVisible(false);
            this->updateArrows();

            size_t first = static_cast<size_t>(page) * 10;
            size_t last = std::min(m_trail.levels.size(), first + 10);
            if (first >= last) {
                m_error->setString("This trail is empty.");
                m_error->setVisible(true);
                return;
            }
            std::vector<std::string> ids;
            for (size_t i = first; i < last; i++) ids.push_back(std::to_string(m_trail.levels[i].id));

            if (m_circle) {
                m_circle->fadeAndRemove();
                m_circle = nullptr;
            }
            m_circle = LoadingCircle::create();
            m_circle->m_parentLayer = this;
            m_circle->show();

            auto glm = GameLevelManager::sharedState();
            glm->m_levelManagerDelegate = this;
            auto search = GJSearchObject::create(SearchType::Type19, string::join(ids, ","));
            auto stored = glm->getStoredOnlineLevels(search->getKey());
            if (stored) this->loadLevelsFinished(stored, "");
            else glm->getOnlineLevels(search);
        }

        void stopCircle() {
            if (m_circle) {
                m_circle->fadeAndRemove();
                m_circle = nullptr;
            }
        }

    public:
        static TrailListLayer* create(Trail trail) {
            auto ret = new TrailListLayer();
            if (ret->init(std::move(trail))) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        ~TrailListLayer() override {
            deco::release(m_token);
            auto glm = GameLevelManager::sharedState();
            if (glm->m_levelManagerDelegate == this) glm->m_levelManagerDelegate = nullptr;
        }

        void onEnter() override {
            CCLayer::onEnter();
            deco::setShown(m_token, true);
            this->refreshBar();
        }

        void onExit() override {
            deco::setShown(m_token, false);
            CCLayer::onExit();
        }

        void onBack(CCObject*) { this->keyBackClicked(); }
        void keyBackClicked() override {
            m_cancelled = true;
            ui::popLayer();
        }

        void onLeft(CCObject*) { if (m_page > 0) this->loadPage(m_page - 1); }
        void onRight(CCObject*) { if (m_page < pageCount() - 1) this->loadPage(m_page + 1); }

        void loadLevelsFinished(CCArray* levels, char const*) override {
            if (m_cancelled) return;
            this->stopCircle();

            std::map<int, GJGameLevel*> byId;
            if (levels) {
                for (auto lvl : CCArrayExt<GJGameLevel*>(levels)) {
                    byId[lvl->m_levelID.value()] = lvl;
                }
            }
            // put them back in trail order
            auto ordered = CCArray::create();
            size_t first = static_cast<size_t>(m_page) * 10;
            size_t last = std::min(m_trail.levels.size(), first + 10);
            for (size_t i = first; i < last; i++) {
                auto it = byId.find(m_trail.levels[i].id);
                if (it != byId.end()) ordered->addObject(it->second);
            }

            if (m_list) m_list->removeFromParent();
            auto size = CCDirector::get()->getWinSize();
            m_list = GJListLayer::create(
                CustomListView::create(ordered, BoomListType::Level, 220.f, 358.f),
                m_trail.title.c_str(), {194, 114, 62, 255}, 358.f, 220.f, 0);
            m_list->setZOrder(2);
            m_list->setPosition(size / 2.f - m_list->getContentSize() / 2.f);
            this->addChild(m_list);

            if (ordered->count() == 0) {
                m_error->setString("Those levels couldn't be loaded.");
                m_error->setVisible(true);
            }
        }

        void loadLevelsFailed(char const*) override {
            if (m_cancelled) return;
            this->stopCircle();
            m_error->setString("Couldn't load the levels.\nCheck your connection.");
            m_error->setVisible(true);
        }

        void loadLevelsFinished(CCArray* levels, char const* key, int) override {
            this->loadLevelsFinished(levels, key);
        }
        void loadLevelsFailed(char const* key, int) override {
            this->loadLevelsFailed(key);
        }
    };

    // ================================================================ saved trails

    // ================================================================ saved trails

    // a small panel that sits behind a screen's contents
    CCScale9Sprite* panel(CCSize size, GLubyte opacity = 110) {
        auto back = CCScale9Sprite::create("square02b_001.png");
        back->setContentSize(size);
        back->setColor({0, 0, 0});
        back->setOpacity(opacity);
        return back;
    }

    class SavedLayer : public CCLayer {
    protected:
        int m_page = 0;
        CCNode* m_rows = nullptr;
        CCMenuItemSpriteExtra* m_left = nullptr;
        CCMenuItemSpriteExtra* m_right = nullptr;
        CCLabelBMFont* m_pageLabel = nullptr;
        CCLabelBMFont* m_count = nullptr;
        static constexpr int kPerPage = 3;

        static int beatenIn(Trail const& t) {
            auto gsm = GameStatsManager::sharedState();
            int n = 0;
            for (auto const& l : t.levels) {
                if (gsm && gsm->hasCompletedOnlineLevel(l.id)) n++;
            }
            return n;
        }

        int pageCount() const {
            int n = static_cast<int>(saved::all().size());
            return std::max(1, (n + kPerPage - 1) / kPerPage);
        }

        bool init() override {
            if (!CCLayer::init()) return false;
            this->setKeypadEnabled(true);
            auto size = CCDirector::get()->getWinSize();
            ui::addFrame(this);
            ui::addBackButton(this, menu_selector(SavedLayer::onBack));

            auto title = CCLabelBMFont::create("Saved Trails", "bigFont.fnt");
            title->setScale(0.85f);
            title->setPosition({size.width / 2.f, size.height - 26.f});
            this->addChild(title, 3);

            m_count = CCLabelBMFont::create("", "goldFont.fnt");
            m_count->setScale(0.5f);
            m_count->setPosition({size.width / 2.f, size.height - 50.f});
            this->addChild(m_count, 3);

            auto arrows = CCMenu::create();
            arrows->setPosition({0.f, 0.f});
            arrows->setZOrder(3);
            m_left = CCMenuItemSpriteExtra::create(
                CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png"), this, menu_selector(SavedLayer::onLeft));
            m_left->setPosition({26.f, size.height / 2.f - 10.f});
            arrows->addChild(m_left);
            auto rightSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
            rightSpr->setFlipX(true);
            m_right = CCMenuItemSpriteExtra::create(rightSpr, this, menu_selector(SavedLayer::onRight));
            m_right->setPosition({size.width - 26.f, size.height / 2.f - 10.f});
            arrows->addChild(m_right);
            this->addChild(arrows);

            m_pageLabel = CCLabelBMFont::create("", "goldFont.fnt");
            m_pageLabel->setScale(0.45f);
            m_pageLabel->setPosition({size.width / 2.f, 16.f});
            this->addChild(m_pageLabel, 3);

            this->rebuild();
            return true;
        }

        void rebuild() {
            if (m_rows) m_rows->removeFromParent();
            m_rows = CCNode::create();
            m_rows->setZOrder(2);
            this->addChild(m_rows);

            auto size = CCDirector::get()->getWinSize();
            auto const& all = saved::all();
            int total = static_cast<int>(all.size());
            m_page = std::clamp(m_page, 0, this->pageCount() - 1);
            m_left->setVisible(m_page > 0);
            m_right->setVisible(m_page < this->pageCount() - 1);
            m_pageLabel->setString(this->pageCount() > 1 ? fmt::format("Page {} of {}", m_page + 1, this->pageCount()).c_str() : "");
            m_count->setString(total == 0 ? "" : fmt::format("{} {}", total, total == 1 ? "trail" : "trails").c_str());

            float cx = size.width / 2.f;
            if (total == 0) {
                if (auto icon = CCSprite::create("icon_saved.png"_spr)) {
                    icon->setScale(0.6f);
                    icon->setOpacity(190);
                    icon->setPosition({cx, size.height / 2.f + 26.f});
                    m_rows->addChild(icon);
                }
                auto msg = CCLabelBMFont::create("Nothing saved yet", "bigFont.fnt");
                msg->setScale(0.6f);
                msg->setPosition({cx, size.height / 2.f - 30.f});
                m_rows->addChild(msg);
                auto hint = CCLabelBMFont::create("Custom trails are saved here by themselves.\nYour Trail has a Save button on its map.", "chatFont.fnt");
                hint->setScale(0.85f);
                hint->setAlignment(kCCTextAlignmentCenter);
                hint->setColor({235, 235, 235});
                hint->setPosition({cx, size.height / 2.f - 62.f});
                m_rows->addChild(hint);
                return;
            }

            auto menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            m_rows->addChild(menu, 3);

            float cardW = 410.f, cardH = 62.f, pitch = 72.f;
            float top = size.height - 100.f;
            for (int r = 0; r < kPerPage; r++) {
                int index = m_page * kPerPage + r;
                if (index >= total) break;
                auto const& t = all[index];
                float y = top - r * pitch;
                int beaten = beatenIn(t);
                int count = static_cast<int>(t.levels.size());
                bool complete = count > 0 && beaten >= count;
                auto accent = ui::tierColor(t.levels.back().rating);
                float left = cx - cardW / 2.f;

                if (complete) {
                    auto glow = CCScale9Sprite::create("square02b_001.png");
                    glow->setContentSize({cardW + 6.f, cardH + 6.f});
                    glow->setColor({255, 214, 70});
                    glow->setOpacity(210);
                    glow->setPosition({cx, y});
                    m_rows->addChild(glow, 0);
                }
                auto card = panel({cardW, cardH}, 135);
                card->setPosition({cx, y});
                m_rows->addChild(card, 1);

                // a stripe in the colour of the hardest level
                auto stripe = CCScale9Sprite::create("square02b_001.png");
                stripe->setContentSize({7.f, cardH - 10.f});
                stripe->setColor(accent);
                stripe->setPosition({left + 8.f, y});
                m_rows->addChild(stripe, 2);

                if (auto icon = CCSprite::create("icon_trail.png"_spr)) {
                    icon->setScale(44.f / icon->getContentSize().height);
                    icon->setPosition({left + 40.f, y});
                    m_rows->addChild(icon, 2);
                }

                auto name = ui::fitLabel(t.title, "bigFont.fnt", 0.5f, 190.f);
                name->setAnchorPoint({0.f, 0.5f});
                name->setPosition({left + 68.f, y + 15.f});
                m_rows->addChild(name, 2);

                auto info = ui::fitLabel(
                    fmt::format("{} levels   {} to {}", count, ui::tierShort(t.levels.front().rating), ui::tierShort(t.levels.back().rating)),
                    "chatFont.fnt", 0.7f, 190.f);
                info->setAnchorPoint({0.f, 0.5f});
                info->setColor({214, 214, 214});
                info->setPosition({left + 68.f, y});
                m_rows->addChild(info, 2);

                auto bar = ui::makeBar(130.f, complete ? ccColor3B{255, 214, 70} : ccColor3B{120, 255, 0});
                ui::setBar(bar, static_cast<float>(beaten) / static_cast<float>(std::max(1, count)));
                bar.node->setPosition({left + 68.f, y - 19.f});
                m_rows->addChild(bar.node, 2);
                auto frac = CCLabelBMFont::create(
                    complete ? "COMPLETE" : fmt::format("{}/{}", beaten, count).c_str(), "goldFont.fnt");
                frac->setScale(0.4f);
                frac->setAnchorPoint({0.f, 0.5f});
                frac->setPosition({left + 204.f, y - 14.f});
                m_rows->addChild(frac, 2);

                auto open = ui::textButton("Open", 50, this, menu_selector(SavedLayer::onOpen), "GJ_button_01.png", 0.6f, 26.f);
                open->setTag(index);
                open->setPosition({left + cardW - 76.f, y});
                menu->addChild(open);

                auto trash = CCSprite::createWithSpriteFrameName("GJ_deleteBtn_001.png");
                trash->setScale(0.7f);
                auto del = CCMenuItemSpriteExtra::create(trash, this, menu_selector(SavedLayer::onDelete));
                del->setTag(index);
                del->setPosition({left + cardW - 24.f, y});
                menu->addChild(del);
            }
        }

    public:
        static SavedLayer* create() {
            auto ret = new SavedLayer();
            if (ret->init()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        void onEnter() override {
            CCLayer::onEnter();
            this->rebuild(); // progress may have changed while you were away
        }

        void onOpen(CCObject* sender) {
            int index = static_cast<CCNode*>(sender)->getTag();
            auto const& all = saved::all();
            if (index < 0 || index >= static_cast<int>(all.size())) return;
            screens::showMap(all[index], false);
        }

        void onDelete(CCObject* sender) {
            int index = static_cast<CCNode*>(sender)->getTag();
            auto const& all = saved::all();
            if (index < 0 || index >= static_cast<int>(all.size())) return;
            Ref<SavedLayer> self = this;
            createQuickPopup("Delete trail", fmt::format("Delete <cy>{}</c>?", all[index].title), "No", "Delete",
                [self, index](FLAlertLayer*, bool yes) {
                    if (!yes) return;
                    saved::remove(static_cast<size_t>(index));
                    if (self->getParent()) self->rebuild();
                });
        }

        void onLeft(CCObject*) { if (m_page > 0) { m_page--; this->rebuild(); } }
        void onRight(CCObject*) { if (m_page < this->pageCount() - 1) { m_page++; this->rebuild(); } }
        void onBack(CCObject*) { this->keyBackClicked(); }
        void keyBackClicked() override { ui::popLayer(); }
    };

    // ================================================================ stats

    class TrailStatsLayer : public CCLayer {
    protected:
        CCNode* m_dynamic = nullptr;

        bool init() override {
            if (!CCLayer::init()) return false;
            this->setKeypadEnabled(true);
            auto size = CCDirector::get()->getWinSize();
            ui::addFrame(this);
            ui::addBackButton(this, menu_selector(TrailStatsLayer::onBack));

            auto title = CCLabelBMFont::create("Your Stats", "bigFont.fnt");
            title->setScale(0.85f);
            title->setPosition({size.width / 2.f, size.height - 26.f});
            this->addChild(title, 3);

            this->rebuild();
            return true;
        }

        void rebuild() {
            if (m_dynamic) m_dynamic->removeFromParent();
            m_dynamic = CCNode::create();
            m_dynamic->setZOrder(2);
            this->addChild(m_dynamic);

            auto size = CCDirector::get()->getWinSize();
            auto beaten = scan::beatenLevels();
            auto sk = skill::compute(beaten);
            double level = skill::effective(sk);
            bool manual = skill::manualRating() > 0.0;

            // trail levels you have beaten, across every saved trail
            int trailBeaten = 0, trailTotal = 0;
            if (auto gsm = GameStatsManager::sharedState()) {
                for (auto const& t : saved::all()) {
                    for (auto const& l : t.levels) {
                        trailTotal++;
                        if (gsm->hasCompletedOnlineLevel(l.id)) trailBeaten++;
                    }
                }
            }

            float leftW = 170.f, rightW = 290.f, gap = 8.f, panelH = 204.f;
            float x0 = (size.width - (leftW + gap + rightW)) / 2.f;
            float cy = size.height / 2.f - 8.f;
            float lx = x0 + leftW / 2.f;
            float rx = x0 + leftW + gap + rightW / 2.f;

            auto leftPanel = panel({leftW, panelH});
            leftPanel->setPosition({lx, cy});
            m_dynamic->addChild(leftPanel, 0);
            auto rightPanel = panel({rightW, panelH});
            rightPanel->setPosition({rx, cy});
            m_dynamic->addChild(rightPanel, 0);

            // ---- the level badge
            auto head = CCLabelBMFont::create("YOUR LEVEL", "goldFont.fnt");
            head->setScale(0.5f);
            head->setPosition({lx, cy + 88.f});
            m_dynamic->addChild(head, 2);

            auto tint = level > 0.0 ? ui::tierColor(level) : ccColor3B{150, 150, 160};
            auto badge = CCDrawNode::create();
            CCPoint bc = {lx, cy + 36.f};
            auto ring = [&](float r, ccColor4F c) {
                std::vector<CCPoint> p;
                for (int i = 0; i < 36; i++) {
                    float a = 6.2831853f * static_cast<float>(i) / 36.f;
                    p.push_back(ccp(bc.x + std::cos(a) * r, bc.y + std::sin(a) * r));
                }
                badge->drawPolygon(p.data(), 36, c, 0.f, ccColor4F{0.f, 0.f, 0.f, 0.f});
            };
            auto c4 = [](ccColor3B c, float lift, float a) {
                auto up = [&](GLubyte v) { return std::clamp(v / 255.f + lift, 0.f, 1.f); };
                return ccColor4F{up(c.r), up(c.g), up(c.b), a};
            };
            ring(41.f, ccColor4F{0.f, 0.f, 0.f, 0.35f});
            ring(39.f, ccColor4F{0.f, 0.f, 0.f, 1.f});
            ring(36.f, c4(tint, -0.15f, 1.f));
            ring(32.5f, c4(tint, 0.f, 1.f));
            ring(26.f, c4(tint, 0.14f, 1.f));
            m_dynamic->addChild(badge, 1);

            auto number = ui::fitLabel(level > 0.0 ? ui::tierShort(level) : std::string("-"), "bigFont.fnt", 0.6f, 56.f);
            number->setPosition(bc);
            m_dynamic->addChild(number, 2);

            auto tname = CCLabelBMFont::create(ui::tierName(level).c_str(), "goldFont.fnt");
            tname->setScale(0.6f);
            tname->setPosition({lx, cy - 16.f});
            m_dynamic->addChild(tname, 2);

            auto note = CCLabelBMFont::create(manual ? "set by you" : "worked out for you", "chatFont.fnt");
            note->setScale(0.7f);
            note->setColor({200, 200, 200});
            note->setPosition({lx, cy - 31.f});
            m_dynamic->addChild(note, 2);

            auto menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            m_dynamic->addChild(menu, 3);
            auto lower = ui::textButton("-1", 30, this, menu_selector(TrailStatsLayer::onLower), "GJ_button_04.png", 0.6f, 24.f);
            auto autoBtn = ui::textButton("Auto", 42, this, menu_selector(TrailStatsLayer::onAuto), "GJ_button_04.png", 0.6f, 24.f);
            auto higher = ui::textButton("+1", 30, this, menu_selector(TrailStatsLayer::onHigher), "GJ_button_04.png", 0.6f, 24.f);
            lower->setPosition({lx - 52.f, cy - 58.f});
            autoBtn->setPosition({lx, cy - 58.f});
            higher->setPosition({lx + 52.f, cy - 58.f});
            menu->addChild(lower);
            menu->addChild(autoBtn);
            menu->addChild(higher);
            auto adj = CCLabelBMFont::create("change your level", "chatFont.fnt");
            adj->setScale(0.6f);
            adj->setColor({170, 170, 170});
            adj->setPosition({lx, cy - 80.f});
            m_dynamic->addChild(adj, 2);

            // ---- the chart
            auto chartTitle = CCLabelBMFont::create("LEVELS BEATEN BY DIFFICULTY", "goldFont.fnt");
            chartTitle->setScale(0.5f);
            chartTitle->setPosition({rx, cy + 88.f});
            m_dynamic->addChild(chartTitle, 2);

            int most = 1;
            for (int n : sk.perBand) most = std::max(most, n);
            float rowTop = cy + 62.f;
            for (int i = 0; i < skill::kBands; i++) {
                float y = rowTop - static_cast<float>(i) * 17.5f;
                float lo = static_cast<float>(skill::kBandLo[i]), hi = static_cast<float>(skill::kBandHi[i]);
                auto bandColor = ui::tierColor((lo + hi) / 2.f);

                static char const* const bandNames[skill::kBands] = {
                    "2-3 stars", "4-5 stars", "6-7 stars", "8-9 stars",
                    "Tier 1-10", "Tier 11-20", "Tier 21-30", "Tier 31-39"};
                auto name = CCLabelBMFont::create(bandNames[i], "goldFont.fnt");
                name->setScale(0.36f);
                name->setAnchorPoint({1.f, 0.5f});
                name->setPosition({rx - rightW / 2.f + 46.f, y});
                m_dynamic->addChild(name, 2);

                auto bar = ui::makeBar(170.f, bandColor);
                bar.node->setPosition({rx - rightW / 2.f + 54.f, y - bar.node->getContentSize().height / 2.f});
                ui::setBar(bar, static_cast<float>(sk.perBand[i]) / static_cast<float>(most));
                m_dynamic->addChild(bar.node, 2);

                auto count = CCLabelBMFont::create(std::to_string(sk.perBand[i]).c_str(), "bigFont.fnt");
                count->setScale(0.34f);
                count->setAnchorPoint({0.f, 0.5f});
                count->setPosition({rx - rightW / 2.f + 232.f, y});
                m_dynamic->addChild(count, 2);
            }

            // ---- the numbers underneath
            std::string hardest = sk.beaten > 0
                ? fmt::format("Hardest: {}  ({})", sk.hardestName.empty() ? std::string("-") : sk.hardestName, ui::tierText(sk.hardestRating))
                : std::string("No rated levels found yet");
            auto hardLabel = ui::fitLabel(hardest, "chatFont.fnt", 0.8f, rightW - 20.f);
            hardLabel->setPosition({rx, cy - 74.f});
            m_dynamic->addChild(hardLabel, 2);
            auto totals = ui::fitLabel(
                fmt::format("{} rated levels   -   {} of {} trail levels beaten", sk.beaten, trailBeaten, trailTotal),
                "chatFont.fnt", 0.72f, rightW - 20.f);
            totals->setColor({205, 205, 205});
            totals->setPosition({rx, cy - 90.f});
            m_dynamic->addChild(totals, 2);

            auto recheck = ui::textButton("Recheck my levels", 130, this, menu_selector(TrailStatsLayer::onRecheck), "GJ_button_01.png", 0.55f, 24.f);
            recheck->setPosition({size.width / 2.f, 22.f});
            menu->addChild(recheck);
        }

        double current() {
            auto sk = skill::compute(scan::beatenLevels());
            return skill::effective(sk);
        }

    public:
        static TrailStatsLayer* create() {
            auto ret = new TrailStatsLayer();
            if (ret->init()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        void onLower(CCObject*) {
            double now = this->current();
            double next = now <= 2.0 ? 2.0 : (now <= 11.0 && now > 9.0 ? 9.0 : now - 1.0);
            skill::setManualRating(next);
            this->rebuild();
        }
        void onHigher(CCObject*) {
            double now = this->current();
            double next = now <= 0.0 ? 2.0 : (now >= 9.0 && now < 11.0 ? 11.0 : now + 1.0);
            skill::setManualRating(std::min(49.0, next));
            this->rebuild();
        }
        void onAuto(CCObject*) {
            skill::setManualRating(0.0);
            this->rebuild();
        }
        void onRecheck(CCObject*) { screens::rescan(); }
        void onBack(CCObject*) { this->keyBackClicked(); }
        void keyBackClicked() override { ui::popLayer(); }
    };

    // ================================================================ ranks and leaderboards

    struct BoardRow {
        std::string name;
        int demons = 0;
        int stars = 0;
        bool me = false;
    };

    // Asks GD's own servers for a leaderboard (friends, or the top players), ranked by demons.
    class BoardLoader : public CCObject, public LeaderboardManagerDelegate {
    public:
        std::function<void(bool, std::vector<BoardRow>)> m_cb;
        LeaderboardManagerDelegate* m_previous = nullptr;
        bool m_attached = false;

        ~BoardLoader() override { this->detach(); }

        void detach() {
            if (!m_attached) return;
            m_attached = false;
            auto glm = GameLevelManager::sharedState();
            if (glm && glm->m_leaderboardManagerDelegate == this) glm->m_leaderboardManagerDelegate = m_previous;
        }

        void load(LeaderboardType type, std::function<void(bool, std::vector<BoardRow>)> cb) {
            m_cb = std::move(cb);
            auto glm = GameLevelManager::sharedState();
            if (!m_attached) {
                m_previous = glm->m_leaderboardManagerDelegate;
                m_attached = true;
            }
            glm->m_leaderboardManagerDelegate = this;
            glm->getLeaderboardScores(type, LeaderboardStat::Demons);
        }

        void fire(bool ok, std::vector<BoardRow> rows) {
            this->detach();
            auto cb = std::move(m_cb);
            m_cb = nullptr;
            if (cb) cb(ok, std::move(rows));
        }

        void loadLeaderboardFinished(CCArray* scores, char const*) override {
            std::vector<BoardRow> rows;
            if (scores) {
                for (auto score : CCArrayExt<GJUserScore*>(scores)) {
                    BoardRow row;
                    row.name = std::string(score->m_userName);
                    row.demons = score->m_demons;
                    row.stars = score->m_stars;
                    row.me = score->isCurrentUser();
                    rows.push_back(std::move(row));
                }
            }
            this->fire(true, std::move(rows));
        }
        void loadLeaderboardFailed(char const*) override { this->fire(false, {}); }
    };

    class RanksLayer : public CCLayer {
    protected:
        int m_tab = 0;
        int m_page = 0;
        CCNode* m_tabs = nullptr;
        CCNode* m_content = nullptr;
        Ref<BoardLoader> m_loader;
        std::vector<BoardRow> m_rows[2];
        int m_state[2] = {0, 0}; // 0 not asked yet, 1 loading, 2 loaded, 3 failed
        static constexpr int kPerPage = 8;

        bool init() override {
            if (!CCLayer::init()) return false;
            this->setKeypadEnabled(true);
            auto size = CCDirector::get()->getWinSize();
            ui::addFrame(this);
            ui::addBackButton(this, menu_selector(RanksLayer::onBack));

            auto title = CCLabelBMFont::create("Ranks", "bigFont.fnt");
            title->setScale(0.85f);
            title->setPosition({size.width / 2.f, size.height - 26.f});
            this->addChild(title, 3);

            this->rebuild();
            return true;
        }

        static std::string myRankText() {
            auto sk = skill::compute(scan::beatenLevels());
            double level = skill::effective(sk);
            if (level <= 0.0) return "Beginner";
            return fmt::format("{} ({})", ui::tierName(level), ui::tierText(level));
        }

        void rebuild() {
            if (m_tabs) m_tabs->removeFromParent();
            if (m_content) m_content->removeFromParent();
            auto size = CCDirector::get()->getWinSize();

            m_tabs = CCMenu::create();
            m_tabs->setPosition({0.f, 0.f});
            this->addChild(m_tabs, 4);
            char const* names[3] = {"My Rank", "Friends", "Top Demons"};
            for (int i = 0; i < 3; i++) {
                auto btn = ui::textButton(names[i], 100, this, menu_selector(RanksLayer::onTab),
                    i == m_tab ? "GJ_button_01.png" : "GJ_button_04.png", 0.55f, 24.f);
                btn->setTag(i);
                btn->setPosition({size.width / 2.f + (i - 1) * 108.f, size.height - 54.f});
                m_tabs->addChild(btn);
            }

            m_content = CCNode::create();
            this->addChild(m_content, 2);
            if (m_tab == 0) this->buildMine();
            else this->buildBoard(m_tab - 1);
        }

        void buildMine() {
            auto size = CCDirector::get()->getWinSize();
            auto sk = skill::compute(scan::beatenLevels());
            double level = skill::effective(sk);
            int mine = level > 0.0 ? ui::rankIndex(level) : 0;
            int count = ui::rankCount();

            float panelH = 214.f, cy = size.height / 2.f - 30.f;
            float leftW = 188.f, rightW = 290.f, gap = 8.f;
            float x0 = (size.width - (leftW + gap + rightW)) / 2.f;
            float lx = x0 + leftW / 2.f, rx = x0 + leftW + gap + rightW / 2.f;

            auto left = panel({leftW, panelH});
            left->setPosition({lx, cy});
            m_content->addChild(left, 0);
            auto right = panel({rightW, panelH});
            right->setPosition({rx, cy});
            m_content->addChild(right, 0);

            // the ladder, with the top rank at the top
            float rowH = (panelH - 12.f) / static_cast<float>(count);
            for (int i = 0; i < count; i++) {
                int rank = count - 1 - i;
                float y = cy + panelH / 2.f - 6.f - rowH * (static_cast<float>(i) + 0.5f);
                auto tint = ui::tierColor(std::max(2.0, ui::rankFrom(rank)) + 0.5);
                bool here = rank == mine;
                if (here) {
                    auto band = CCDrawNode::create();
                    draw::poly(band, {ccp(lx - leftW / 2.f + 5.f, y - rowH / 2.f + 0.5f), ccp(lx + leftW / 2.f - 5.f, y - rowH / 2.f + 0.5f),
                        ccp(lx + leftW / 2.f - 5.f, y + rowH / 2.f - 0.5f), ccp(lx - leftW / 2.f + 5.f, y + rowH / 2.f - 0.5f)},
                        draw::col3(tint, 0.f, 0.35f));
                    m_content->addChild(band, 1);
                }
                auto chip = CCDrawNode::create();
                draw::disc(chip, ccp(lx - leftW / 2.f + 16.f, y), 4.2f, draw::col(0, 0, 0), 14);
                draw::disc(chip, ccp(lx - leftW / 2.f + 16.f, y), 3.1f, draw::col3(tint), 14);
                m_content->addChild(chip, 2);
                auto name = CCLabelBMFont::create(ui::rankName(rank).c_str(), here ? "bigFont.fnt" : "goldFont.fnt");
                name->setScale(here ? 0.3f : 0.34f);
                name->setAnchorPoint({0.f, 0.5f});
                name->setPosition({lx - leftW / 2.f + 26.f, y});
                if (!here && rank > mine) name->setOpacity(130);
                m_content->addChild(name, 2);
                if (here) {
                    auto you = CCLabelBMFont::create("YOU", "bigFont.fnt");
                    you->setScale(0.28f);
                    you->setColor({255, 232, 90});
                    you->setAnchorPoint({1.f, 0.5f});
                    you->setPosition({lx + leftW / 2.f - 10.f, y});
                    m_content->addChild(you, 2);
                }
            }

            // your rank and what is next
            auto head = ui::fitLabel(myRankText(), "bigFont.fnt", 0.5f, rightW - 24.f);
            head->setPosition({rx, cy + panelH / 2.f - 20.f});
            m_content->addChild(head, 2);
            std::string next;
            if (level <= 0.0) next = "Beat a rated level to get your first rank";
            else if (mine + 1 < count) next = fmt::format("Next: {} (reach {})", ui::rankName(mine + 1), ui::tierShort(ui::rankFrom(mine + 1)));
            else next = "You are at the very top. Legend!";
            auto nextLabel = ui::fitLabel(next, "chatFont.fnt", 0.8f, rightW - 24.f);
            nextLabel->setColor({210, 210, 210});
            nextLabel->setPosition({rx, cy + panelH / 2.f - 40.f});
            m_content->addChild(nextLabel, 2);

            auto board = CCLabelBMFont::create("YOUR HARDEST LEVELS", "goldFont.fnt");
            board->setScale(0.45f);
            board->setPosition({rx, cy + panelH / 2.f - 60.f});
            m_content->addChild(board, 2);

            auto beaten = scan::beatenLevels();
            std::sort(beaten.begin(), beaten.end(), [](scan::Beaten const& a, scan::Beaten const& b) { return a.rating > b.rating; });
            int shown = static_cast<int>(std::min<size_t>(beaten.size(), 8));
            for (int i = 0; i < shown; i++) {
                float y = cy + panelH / 2.f - 78.f - static_cast<float>(i) * 16.f;
                auto num = CCLabelBMFont::create(fmt::format("{}.", i + 1).c_str(), "goldFont.fnt");
                num->setScale(0.34f);
                num->setAnchorPoint({1.f, 0.5f});
                num->setPosition({rx - rightW / 2.f + 26.f, y});
                m_content->addChild(num, 2);
                auto name = ui::fitLabel(beaten[i].name.empty() ? fmt::format("Level {}", beaten[i].id) : beaten[i].name,
                    "bigFont.fnt", 0.3f, 150.f);
                name->setAnchorPoint({0.f, 0.5f});
                name->setPosition({rx - rightW / 2.f + 32.f, y});
                m_content->addChild(name, 2);
                auto rate = CCLabelBMFont::create(ui::tierShort(beaten[i].rating).c_str(), "goldFont.fnt");
                rate->setScale(0.34f);
                rate->setColor(ui::tierColor(beaten[i].rating));
                rate->setAnchorPoint({1.f, 0.5f});
                rate->setPosition({rx + rightW / 2.f - 12.f, y});
                m_content->addChild(rate, 2);
            }
            if (shown == 0) {
                auto none = ui::fitLabel("No rated levels found yet", "chatFont.fnt", 0.8f, rightW - 24.f);
                none->setPosition({rx, cy - 10.f});
                m_content->addChild(none, 2);
            }
        }

        void buildBoard(int which) {
            auto size = CCDirector::get()->getWinSize();
            float panelH = 214.f, panelW = std::min(size.width - 40.f, 470.f), cy = size.height / 2.f - 30.f, cx = size.width / 2.f;
            auto back = panel({panelW, panelH});
            back->setPosition({cx, cy});
            m_content->addChild(back, 0);

            auto sub = ui::fitLabel(which == 0 ? "Your GD friends, ranked by demons beaten" : "GD's top players, ranked by demons beaten",
                "chatFont.fnt", 0.8f, panelW - 20.f);
            sub->setColor({210, 210, 210});
            sub->setPosition({cx, cy + panelH / 2.f - 14.f});
            m_content->addChild(sub, 2);

            if (m_state[which] == 0) {
                m_state[which] = 1;
                this->loadBoard(which);
            }
            if (m_state[which] == 1 || m_state[which] == 3 || m_rows[which].empty()) {
                std::string msg = m_state[which] == 1 ? "Loading..."
                    : (m_state[which] == 3 ? "Couldn't load it. Are you logged in to a GD account?"
                        : (which == 0 ? "No friends to show yet. Add friends in GD and they will appear here." : "Nothing to show."));
                auto label = ui::fitLabel(msg, "bigFont.fnt", 0.4f, panelW - 40.f);
                label->setPosition({cx, cy});
                m_content->addChild(label, 2);
                if (m_state[which] == 3) {
                    auto menu = CCMenu::create();
                    menu->setPosition({0.f, 0.f});
                    auto retry = ui::textButton("Try again", 90, this, menu_selector(RanksLayer::onRetry), "GJ_button_01.png", 0.55f, 24.f);
                    retry->setPosition({cx, cy - 34.f});
                    menu->addChild(retry);
                    m_content->addChild(menu, 3);
                }
                return;
            }

            auto& rows = m_rows[which];
            int pages = std::max(1, (static_cast<int>(rows.size()) + kPerPage - 1) / kPerPage);
            m_page = std::clamp(m_page, 0, pages - 1);
            int first = m_page * kPerPage;
            float left = cx - panelW / 2.f;
            for (int i = 0; i < kPerPage && first + i < static_cast<int>(rows.size()); i++) {
                auto const& row = rows[first + i];
                float y = cy + panelH / 2.f - 34.f - static_cast<float>(i) * 20.f;
                if (row.me) {
                    auto band = CCDrawNode::create();
                    draw::poly(band, {ccp(left + 6.f, y - 9.f), ccp(left + panelW - 6.f, y - 9.f), ccp(left + panelW - 6.f, y + 9.f), ccp(left + 6.f, y + 9.f)},
                        draw::col(255, 214, 70, 70));
                    m_content->addChild(band, 1);
                }
                auto rank = CCLabelBMFont::create(fmt::format("#{}", first + i + 1).c_str(), "goldFont.fnt");
                rank->setScale(0.42f);
                rank->setAnchorPoint({1.f, 0.5f});
                rank->setPosition({left + 40.f, y});
                m_content->addChild(rank, 2);
                auto name = ui::fitLabel(row.name, "bigFont.fnt", 0.4f, 190.f);
                name->setAnchorPoint({0.f, 0.5f});
                name->setPosition({left + 50.f, y});
                if (row.me) name->setColor({255, 232, 90});
                m_content->addChild(name, 2);
                auto demons = CCLabelBMFont::create(fmt::format("{} demons", row.demons).c_str(), "goldFont.fnt");
                demons->setScale(0.4f);
                demons->setAnchorPoint({1.f, 0.5f});
                demons->setPosition({left + panelW - 100.f, y});
                m_content->addChild(demons, 2);
                auto stars = CCLabelBMFont::create(fmt::format("{} stars", row.stars).c_str(), "chatFont.fnt");
                stars->setScale(0.85f);
                stars->setAnchorPoint({1.f, 0.5f});
                stars->setPosition({left + panelW - 14.f, y});
                stars->setColor({230, 230, 230});
                m_content->addChild(stars, 2);
            }
            if (pages > 1) {
                auto menu = CCMenu::create();
                menu->setPosition({0.f, 0.f});
                auto prevSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
                auto nextSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
                nextSpr->setFlipX(true);
                auto prev = CCMenuItemSpriteExtra::create(prevSpr, this, menu_selector(RanksLayer::onPrev));
                auto next = CCMenuItemSpriteExtra::create(nextSpr, this, menu_selector(RanksLayer::onNext));
                prev->setPosition({left - 18.f, cy});
                next->setPosition({left + panelW + 18.f, cy});
                menu->addChild(prev);
                menu->addChild(next);
                m_content->addChild(menu, 3);
                auto pageLabel = CCLabelBMFont::create(fmt::format("Page {} of {}", m_page + 1, pages).c_str(), "goldFont.fnt");
                pageLabel->setScale(0.4f);
                pageLabel->setPosition({cx, cy - panelH / 2.f + 10.f});
                m_content->addChild(pageLabel, 2);
            }
        }

        void loadBoard(int which) {
            if (!m_loader) {
                auto created = new BoardLoader();
                created->autorelease();
                m_loader = created;
            }
            Ref<RanksLayer> self = this;
            m_loader->load(which == 0 ? LeaderboardType::Friends : LeaderboardType::Top100,
                [self, which](bool ok, std::vector<BoardRow> rows) {
                    if (!self->getParent()) return;
                    if (ok) {
                        self->m_rows[which] = std::move(rows);
                        self->m_state[which] = 2;
                    } else {
                        self->m_state[which] = 3;
                    }
                    if (self->m_tab == which + 1) self->rebuild();
                });
            // if GD never answers, don't leave "Loading..." up for ever
            timer::after(20.f, [self, which]() {
                if (self->getParent() && self->m_state[which] == 1) {
                    self->m_state[which] = 3;
                    if (self->m_tab == which + 1) self->rebuild();
                }
            });
        }

    public:
        static RanksLayer* create() {
            auto ret = new RanksLayer();
            if (ret->init()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        void onTab(CCObject* sender) {
            int tab = static_cast<CCNode*>(sender)->getTag();
            if (tab == m_tab) return;
            m_tab = tab;
            m_page = 0;
            this->rebuild();
        }
        void onRetry(CCObject*) {
            int which = m_tab - 1;
            if (which < 0 || which > 1) return;
            m_state[which] = 0;
            this->rebuild();
        }
        void onPrev(CCObject*) { m_page--; this->rebuild(); }
        void onNext(CCObject*) { m_page++; this->rebuild(); }
        void onBack(CCObject*) { this->keyBackClicked(); }
        void keyBackClicked() override { ui::popLayer(); }
    };
}

// ==================================================================== public

void screens::openFromCreate() {
    // levels that GD never answered about stay unknown, so only scan again when there is more than last time
    if (scan::pending() > s_leftover) {
        auto layer = ScanLayer::create();
        if (layer) ui::pushLayer(layer);
    } else {
        openHub(false);
    }
}

void screens::rescan() {
    s_leftover = 0;
    scan::clearCache();
    auto layer = ScanLayer::create();
    if (layer) ui::replaceLayer(layer);
}

void screens::showTrail(Trail trail, bool replaceCurrent) {
    auto layer = TrailListLayer::create(std::move(trail));
    if (!layer) return;
    if (replaceCurrent) ui::replaceLayer(layer);
    else ui::pushLayer(layer);
}

void screens::handle(flows::Outcome out, bool replaceCurrent) {
    if (!out.ok) {
        ui::showError(out.error.empty() ? "Something went wrong." : out.error);
        return;
    }
    if (out.custom) saved::add(out.trail); // custom trails are kept for you automatically
    screens::showMap(std::move(out.trail), replaceCurrent);
}

void screens::showSaved() {
    auto layer = SavedLayer::create();
    if (layer) ui::pushLayer(layer);
}

void screens::showRanks() {
    auto layer = RanksLayer::create();
    if (layer) ui::pushLayer(layer);
}

void screens::showStats() {
    auto layer = TrailStatsLayer::create();
    if (layer) ui::pushLayer(layer);
}
