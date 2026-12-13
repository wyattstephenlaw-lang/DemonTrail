#include "Screens.hpp"
#include "Deco.hpp"
#include "Draw.hpp"
#include "Popups.hpp"
#include "Saved.hpp"
#include "Scan.hpp"
#include "Scenery.hpp"
#include "Ui.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <map>
#include <Geode/ui/Popup.hpp>

using namespace geode::prelude;

namespace {
    void openHub(bool replaceCurrent);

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
            hint->setScale(0.65f);
            hint->setPosition({size.width / 2.f, size.height - 78.f});
            this->addChild(hint);

            if (auto spinner = CCSprite::create("loadingCircle.png")) {
                spinner->setScale(0.9f);
                spinner->setPosition({size.width / 2.f, size.height / 2.f + 48.f});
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
                    if (ok) openHub(true);
                    else self->fail(error);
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

    // The sky and floating island behind the main trail page, a small copy of the trail map.
    void paintHubScene(CCLayer* layer, CCSize size) {
        float W = size.width, H = size.height, cx = W / 2.f;
        scenery::sky(layer, W, H, -20);
        scenery::sun(layer, ccp(W * 0.86f, H - 44.f), 0.8f, -19);

        auto drift = [&](CCNode* node, float y, float speed, float startX, float margin) {
            node->setPosition({startX, y});
            float full = (W + margin * 2.f) / speed;
            node->runAction(CCSequence::create(
                CCMoveTo::create(std::max(0.1f, (W + margin - startX) / speed), ccp(W + margin, y)),
                CCPlace::create(ccp(-margin, y)),
                CCRepeatForever::create(CCSequence::create(
                    CCMoveTo::create(full, ccp(W + margin, y)),
                    CCPlace::create(ccp(-margin, y)), nullptr)),
                nullptr));
        };
        float cloudY[] = {H - 58.f, H - 110.f, 168.f, 118.f};
        float cloudX[] = {W * 0.2f, W * 0.62f, W * 0.08f, W * 0.78f};
        for (int i = 0; i < 4; i++) {
            auto cloud = scenery::cloud(0.8f + 0.25f * static_cast<float>(i % 2), i < 2 ? 0.3f : 0.1f);
            layer->addChild(cloud, -17);
            drift(cloud, cloudY[i], 5.f + 2.f * static_cast<float>(i), cloudX[i], 90.f);
        }
        auto leftIslet = scenery::islet(0.8f, 11, true);
        leftIslet->setPosition({52.f, 232.f});
        layer->addChild(leftIslet, -16);
        auto rightIslet = scenery::islet(0.6f, 5, true);
        rightIslet->setPosition({W - 58.f, 212.f});
        layer->addChild(rightIslet, -16);

        float baseY = 72.f, ry = 20.f, rx = 232.f;
        scenery::island(layer, cx, baseY, rx, ry, 56.f, -12, -8);

        auto peaks = CCDrawNode::create();
        layer->addChild(peaks, -11);
        scenery::sidePeak(peaks, ccp(cx - 150.f, baseY + 84.f), 100.f, baseY, 0.3f);
        scenery::sidePeak(peaks, ccp(cx + 156.f, baseY + 70.f), 92.f, baseY, 0.3f);
        scenery::sidePeak(peaks, ccp(cx, baseY + 128.f), 156.f, baseY, 0.3f);
        for (int i = 0; i < 6; i++) {
            bool left = i % 2 == 0;
            float u = 150.f + 60.f * draw::noise(i, 3);
            draw::pine(peaks, cx + (left ? -u : u), baseY + 4.f + 8.f * draw::noise(i, 4), 0.8f + 0.3f * draw::noise(i, 5), true);
        }
        // the flag on top
        auto pole = CCDrawNode::create();
        draw::seg(pole, ccp(cx, baseY + 122.f), ccp(cx, baseY + 154.f), 1.6f, draw::col(0, 0, 0));
        draw::seg(pole, ccp(cx, baseY + 122.f), ccp(cx, baseY + 154.f), 0.8f, draw::col(255, 255, 255));
        draw::poly(pole, {ccp(-1.f + cx, baseY + 153.f), ccp(cx + 20.f, baseY + 147.f), ccp(cx - 1.f, baseY + 140.f)}, draw::col(0, 0, 0));
        draw::poly(pole, {ccp(cx + 0.5f, baseY + 152.f), ccp(cx + 17.f, baseY + 147.f), ccp(cx + 0.5f, baseY + 141.5f)}, draw::col(236, 52, 52));
        layer->addChild(pole, -10);
        // pines on the front of the grass
        auto front = CCDrawNode::create();
        layer->addChild(front, -7);
        for (int i = 0; i < 6; i++) {
            bool left = i % 2 == 0;
            float u = 90.f + 120.f * draw::noise(i, 8);
            draw::pine(front, cx + (left ? -u : u), baseY - 4.f - 9.f * draw::noise(i, 9), 0.75f + 0.3f * draw::noise(i, 10), true);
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

            // four tiles in a row
            CCSize tile = {96.f, 92.f};
            auto menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            this->addChild(menu);

            struct Def { char const* name; char const* icon; SEL_MenuHandler handler; };
            Def defs[4] = {
                {"Your Trail", "icon_trail.png", menu_selector(HubLayer::onYour)},
                {"Custom Trail", "icon_custom.png", menu_selector(HubLayer::onCustom)},
                {"Saved Trails", "icon_saved.png", menu_selector(HubLayer::onSaved)},
                {"Stats", "icon_stats.png", menu_selector(HubLayer::onStats)},
            };
            float gap = 8.f;
            float total = 4.f * tile.width + 3.f * gap;
            float x0 = size.width / 2.f - total / 2.f + tile.width / 2.f;
            float y = size.height / 2.f - 14.f;
            for (int i = 0; i < 4; i++) {
                auto node = ui::greenButton(defs[i].name, defs[i].icon, tile);
                auto item = CCMenuItemSpriteExtra::create(node, this, defs[i].handler);
                item->setPosition({x0 + i * (tile.width + gap), y});
                menu->addChild(item);
            }

            auto version = CCLabelBMFont::create(
                fmt::format("Level Trails v{}", Mod::get()->getVersion().toVString()).c_str(), "chatFont.fnt");
            version->setScale(0.55f);
            version->setOpacity(210);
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
}

// ==================================================================== public

void screens::openFromCreate() {
    if (scan::pending() > 0) {
        auto layer = ScanLayer::create();
        if (layer) ui::pushLayer(layer);
    } else {
        openHub(false);
    }
}

void screens::rescan() {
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

void screens::showStats() {
    auto layer = TrailStatsLayer::create();
    if (layer) ui::pushLayer(layer);
}
