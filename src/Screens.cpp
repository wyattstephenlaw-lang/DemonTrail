#include "Screens.hpp"
#include "Deco.hpp"
#include "Popups.hpp"
#include "Saved.hpp"
#include "Scan.hpp"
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

            auto title = CCLabelBMFont::create("Reading your demons", "bigFont.fnt");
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
            m_found->setString(fmt::format("Classic demons found: {}", p.demonsFound).c_str());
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

    class HubLayer : public CCLayer {
    protected:
        CCLabelBMFont* m_info = nullptr;
        CCLabelBMFont* m_info2 = nullptr;
        bool m_busy = false;

        bool init() override {
            if (!CCLayer::init()) return false;
            this->setKeypadEnabled(true);
            auto size = CCDirector::get()->getWinSize();
            ui::addFrame(this);
            ui::addBackButton(this, menu_selector(HubLayer::onBack));

            auto title = CCLabelBMFont::create("Trail", "bigFont.fnt");
            title->setScale(1.0f);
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
                fmt::format("Demon Trails v{}", Mod::get()->getVersion().toVString()).c_str(), "chatFont.fnt");
            version->setScale(0.55f);
            version->setOpacity(150);
            version->setPosition({size.width / 2.f, 10.f});
            this->addChild(version);

            this->refresh();
            return true;
        }

        void refresh() {
            auto beaten = scan::beatenDemons();
            auto sk = skill::compute(beaten);
            double level = skill::effective(sk);
            if (sk.beaten == 0 && level <= 0.0) {
                m_info->setString("No classic demons found yet");
                m_info2->setString("Your trails will start from the very beginning.");
            } else {
                bool manual = skill::manualRating() > 0.0;
                m_info->setString(fmt::format("Your level: {}{}", ui::tierText(level), manual ? " (set by you)" : "").c_str());
                m_info2->setString(fmt::format("{} classic demons beaten. Hardest: {}",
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
        void onStats(CCObject*) {
            Ref<HubLayer> self = this;
            popups::openStats([self]() {
                if (self->getParent()) self->refresh();
            });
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

    class SavedLayer : public CCLayer {
    protected:
        int m_page = 0;
        CCNode* m_rows = nullptr;
        CCMenuItemSpriteExtra* m_left = nullptr;
        CCMenuItemSpriteExtra* m_right = nullptr;
        CCLabelBMFont* m_pageLabel = nullptr;
        static constexpr int kPerPage = 4;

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

            auto list = GJListLayer::create(
                CustomListView::create(CCArray::create(), BoomListType::Level, 220.f, 358.f),
                "Saved Trails", {194, 114, 62, 255}, 358.f, 220.f, 0);
            list->setZOrder(1);
            list->setPosition(size / 2.f - list->getContentSize() / 2.f);
            this->addChild(list);

            auto arrows = CCMenu::create();
            arrows->setPosition({0.f, 0.f});
            arrows->setZOrder(3);
            m_left = CCMenuItemSpriteExtra::create(
                CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png"), this, menu_selector(SavedLayer::onLeft));
            m_left->setPosition({24.f, size.height / 2.f});
            arrows->addChild(m_left);
            auto rightSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
            rightSpr->setFlipX(true);
            m_right = CCMenuItemSpriteExtra::create(rightSpr, this, menu_selector(SavedLayer::onRight));
            m_right->setPosition({size.width - 24.f, size.height / 2.f});
            arrows->addChild(m_right);
            this->addChild(arrows);

            m_pageLabel = CCLabelBMFont::create("", "goldFont.fnt");
            m_pageLabel->setScale(0.5f);
            m_pageLabel->setPosition({size.width - 50.f, 28.f});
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
            m_pageLabel->setString(this->pageCount() > 1 ? fmt::format("Page {}/{}", m_page + 1, this->pageCount()).c_str() : "");

            if (total == 0) {
                auto msg = CCLabelBMFont::create("No saved trails yet.\nCustom trails are saved here\nautomatically.", "bigFont.fnt");
                msg->setScale(0.45f);
                msg->setAlignment(kCCTextAlignmentCenter);
                msg->setPosition({size.width / 2.f, size.height / 2.f - 6.f});
                m_rows->addChild(msg);
                return;
            }

            auto menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            m_rows->addChild(menu, 2);

            float cx = size.width / 2.f;
            float top = size.height / 2.f + 62.f;
            for (int r = 0; r < kPerPage; r++) {
                int index = m_page * kPerPage + r;
                if (index >= total) break;
                auto const& t = all[index];
                float y = top - r * 41.f;

                auto back = CCScale9Sprite::create("square02b_001.png");
                back->setContentSize({324.f, 37.f});
                back->setColor({0, 0, 0});
                back->setOpacity(index % 2 == 0 ? 75 : 55);
                back->setPosition({cx, y});
                m_rows->addChild(back, 1);

                auto name = ui::fitLabel(t.title, "bigFont.fnt", 0.5f, 178.f);
                name->setAnchorPoint({0.f, 0.5f});
                name->setPosition({cx - 152.f, y + 7.f});
                m_rows->addChild(name, 2);

                auto info = CCLabelBMFont::create(
                    fmt::format("{} / {} beaten   Tier {:.1f} to {:.1f}", beatenIn(t), t.levels.size(),
                        t.levels.front().rating, t.levels.back().rating).c_str(), "chatFont.fnt");
                info->setScale(0.7f);
                info->setAnchorPoint({0.f, 0.5f});
                info->setColor({215, 215, 215});
                info->setPosition({cx - 152.f, y - 9.f});
                m_rows->addChild(info, 2);

                auto open = ui::textButton("Open", 50, this, menu_selector(SavedLayer::onOpen), "GJ_button_01.png", 0.6f, 26.f);
                open->setTag(index);
                open->setPosition({cx + 98.f, y});
                menu->addChild(open);

                auto trash = CCSprite::createWithSpriteFrameName("GJ_deleteBtn_001.png");
                trash->setScale(0.7f);
                auto del = CCMenuItemSpriteExtra::create(trash, this, menu_selector(SavedLayer::onDelete));
                del->setTag(index);
                del->setPosition({cx + 142.f, y});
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
