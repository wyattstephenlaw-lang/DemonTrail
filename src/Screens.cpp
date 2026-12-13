#include "Screens.hpp"
#include "Deco.hpp"
#include "Draw.hpp"
#include "Goals.hpp"
#include "Popups.hpp"
#include "RankUp.hpp"
#include "Saved.hpp"
#include "Scan.hpp"
#include "Scenery.hpp"
#include "Builder.hpp"
#include "Choose.hpp"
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

    // The main trail page: GD's dark background with simple blue mountains.
    void paintHubScene(CCLayer* layer, CCSize size) {
        float W = size.width;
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
    }

    CCScale9Sprite* panel(CCSize size, GLubyte opacity);

    class HubLayer : public CCLayer {
    protected:
        CCLabelBMFont* m_tag = nullptr;
        CCLabelBMFont* m_rankName = nullptr;
        CCLabelBMFont* m_medalNumber = nullptr;
        CCLabelBMFont* m_levelLine = nullptr;
        CCLabelBMFont* m_nextLine = nullptr;
        CCLabelBMFont* m_hardName = nullptr;
        CCLabelBMFont* m_hardTier = nullptr;
        CCDrawNode* m_medal = nullptr;
        CCDrawNode* m_hardDot = nullptr;
        CCPoint m_medalAt;
        CCPoint m_hardAt;
        ui::Bar m_rankBar;
        float m_hardW = 120.f;
        bool m_busy = false;

        bool init() override {
            if (!CCLayer::init()) return false;
            this->setKeypadEnabled(true);
            auto size = CCDirector::get()->getWinSize();
            paintHubScene(this, size);
            ui::addBackButton(this, menu_selector(HubLayer::onBack));

            // the settings gear, top right
            auto topMenu = CCMenu::create();
            topMenu->setPosition({0.f, 0.f});
            topMenu->setZOrder(5);
            auto gear = ui::settingsButton(this, menu_selector(HubLayer::onSettings), 0.62f);
            gear->setPosition({size.width - 26.f, size.height - 25.f});
            topMenu->addChild(gear);
            auto goalsBtn = ui::pillButton("Goals", {64.f, 24.f}, {230, 170, 40}, this, menu_selector(HubLayer::onGoals), 0.55f);
            goalsBtn->setPosition({size.width - 26.f - 20.f - 32.f, size.height - 25.f});
            topMenu->addChild(goalsBtn);
            this->addChild(topMenu);

            auto title = CCLabelBMFont::create("Level Trails", "bigFont.fnt");
            title->setScale(0.75f);
            title->setPosition({size.width / 2.f, size.height - 24.f});
            this->addChild(title, 2);

            // your tier is the point of it all: a big medal, the name of your rank, and how far you are from the next one
            float cardW = std::min(480.f, size.width - 50.f), cardH = 92.f;
            float cardY = size.height - 88.f;
            float left = size.width / 2.f - cardW / 2.f;
            auto card = panel({cardW, cardH}, 150);
            card->setPosition({size.width / 2.f, cardY});
            this->addChild(card, 1);

            m_medal = CCDrawNode::create();
            this->addChild(m_medal, 2);
            m_medalAt = ccp(left + 50.f, cardY);
            m_medalNumber = CCLabelBMFont::create("", "bigFont.fnt");
            m_medalNumber->setPosition(m_medalAt);
            this->addChild(m_medalNumber, 3);

            float textX = left + 100.f;
            auto tag = CCLabelBMFont::create("YOUR TIER", "goldFont.fnt");
            m_tag = tag;
            tag->setAnchorPoint({0.f, 0.5f});
            tag->setScale(0.36f);
            tag->setPosition({textX, cardY + 33.f});
            this->addChild(tag, 2);

            m_rankName = CCLabelBMFont::create("", "bigFont.fnt");
            m_rankName->setAnchorPoint({0.f, 0.5f});
            m_rankName->setPosition({textX, cardY + 15.f});
            this->addChild(m_rankName, 2);

            m_levelLine = CCLabelBMFont::create("", "chatFont.fnt");
            m_levelLine->setAnchorPoint({0.f, 0.5f});
            m_levelLine->setScale(0.7f);
            m_levelLine->setColor({225, 232, 245});
            m_levelLine->setPosition({textX, cardY - 5.f});
            this->addChild(m_levelLine, 2);

            float barW = std::min(150.f, cardW - 100.f - 170.f);
            m_rankBar = ui::makeBar(barW, {255, 200, 60});
            m_rankBar.node->setPosition({textX, cardY - 24.f});
            this->addChild(m_rankBar.node, 2);

            m_nextLine = CCLabelBMFont::create("", "goldFont.fnt");
            m_nextLine->setAnchorPoint({0.f, 0.5f});
            m_nextLine->setScale(0.38f);
            m_nextLine->setPosition({textX, cardY - 38.f});
            this->addChild(m_nextLine, 2);

            // the hardest level you have beaten, on the right of the card
            float hardX = left + cardW - 150.f;
            m_hardW = 136.f;
            auto divider = CCDrawNode::create();
            draw::poly(divider, {ccp(hardX - 12.f, cardY - 34.f), ccp(hardX - 11.f, cardY - 34.f), ccp(hardX - 11.f, cardY + 34.f), ccp(hardX - 12.f, cardY + 34.f)}, draw::col(255, 255, 255, 60));
            this->addChild(divider, 2);
            auto hardTag = CCLabelBMFont::create("HARDEST CLEAR", "goldFont.fnt");
            hardTag->setAnchorPoint({0.f, 0.5f});
            hardTag->setScale(0.36f);
            hardTag->setPosition({hardX, cardY + 33.f});
            this->addChild(hardTag, 2);
            m_hardAt = ccp(hardX + 9.f, cardY - 8.f);
            m_hardDot = CCDrawNode::create();
            this->addChild(m_hardDot, 2);
            m_hardName = CCLabelBMFont::create("", "bigFont.fnt");
            m_hardName->setAnchorPoint({0.f, 0.5f});
            m_hardName->setPosition({hardX, cardY + 13.f});
            this->addChild(m_hardName, 2);
            m_hardTier = CCLabelBMFont::create("", "goldFont.fnt");
            m_hardTier->setAnchorPoint({0.f, 0.5f});
            m_hardTier->setScale(0.42f);
            m_hardTier->setPosition({hardX + 24.f, cardY - 8.f});
            this->addChild(m_hardTier, 2);

            // five tiles in a row, each with a line saying what it does
            float gap = 8.f;
            CCSize tile = {std::min(98.f, (size.width - 28.f - 4.f * gap) / 5.f), 94.f};
            auto menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            this->addChild(menu, 3);

            struct Def { char const* name; char const* icon; char const* hint; SEL_MenuHandler handler; };
            Def defs[5] = {
                {"Your Trail", "icon_trail.png", "Climb to your next rank", menu_selector(HubLayer::onYour)},
                {"Custom Trail", "icon_custom.png", "Pick the goal level", menu_selector(HubLayer::onCustom)},
                {"Saved Trails", "icon_saved.png", "Keep and share trails", menu_selector(HubLayer::onSaved)},
                {"Stats", "icon_stats.png", "Your levels and scan", menu_selector(HubLayer::onStats)},
                {"Rank", "icon_ranks.png", "Your rank and next goal", menu_selector(HubLayer::onRanks)},
            };
            float total = 5.f * tile.width + 4.f * gap;
            float x0 = size.width / 2.f - total / 2.f + tile.width / 2.f;
            float y = size.height / 2.f - 58.f;
            for (int i = 0; i < 5; i++) {
                float x = x0 + static_cast<float>(i) * (tile.width + gap);
                auto node = ui::greenButton(defs[i].name, defs[i].icon, tile);
                auto item = CCMenuItemSpriteExtra::create(node, this, defs[i].handler);
                item->setPosition({x, y});
                menu->addChild(item);
                auto hint = ui::fitLabel(defs[i].hint, "chatFont.fnt", 0.62f, tile.width + gap - 4.f);
                hint->setColor({190, 206, 236});
                hint->setPosition({x, y - tile.height / 2.f - 13.f});
                this->addChild(hint, 2);
            }

            auto version = CCLabelBMFont::create(
                "Level Trails 1.1.0 TEST", "chatFont.fnt");
            version->setScale(0.55f);
            version->setOpacity(150);
            version->setPosition({size.width / 2.f, 10.f});
            this->addChild(version, 2);

            this->refresh();
            return true;
        }

        void paintMedal(ccColor3B tint, bool earned) {
            m_medal->clear();
            goals::drawMedal(m_medal, m_medalAt, tint, earned ? goals::equippedMedal() : 0, 35.f, false, 0);
        }

        void refresh() {
            auto beaten = scan::beatenLevels();
            auto sk = skill::compute(beaten);
            double level = skill::effective(sk);
            int ranks = ui::rankCount();
            bool earned = sk.beaten > 0 || level > 0.0;

            auto fit = [](CCLabelBMFont* label, std::string const& text, float base, float maxW) {
                label->setString(text.c_str());
                float w = std::max(1.f, label->getContentSize().width);
                label->setScale(w * base > maxW ? maxW / w : base);
            };

            int idx = earned ? ui::rankIndex(level) : 0;
            auto tint = earned ? ui::rankColorFor(idx) : ccColor3B{150, 156, 170};

            // the first time you have a tier, the rank animation shows it off once
            if (earned && !Mod::get()->getSavedValue<bool>("welcome.rankShown", false)) {
                Mod::get()->setSavedValue<bool>("welcome.rankShown", true);
                Ref<HubLayer> self = this;
                timer::after(0.8f, [self, idx]() {
                    if (self->getParent()) rankup::show(idx, "", true);
                });
            }
            this->paintMedal(tint, earned);
            if (m_tag) {
                int title = goals::equippedTitle();
                m_tag->setString(title >= 0 ? fmt::format("YOUR TIER  -  {}", goals::titleName(title)).c_str() : "YOUR TIER");
            }
            fit(m_medalNumber, std::to_string(idx + 1), 0.8f, 40.f);
            fit(m_rankName, ui::rankName(idx), 0.62f, 190.f);

            if (!earned) {
                m_levelLine->setString("No rated levels found yet. Beat one and your tier begins.");
                ui::setBar(m_rankBar, 0.f);
                m_nextLine->setString(fmt::format("NEXT: {}", ui::rankName(1)).c_str());
            } else {
                m_levelLine->setString(fmt::format("{}   {} rated levels beaten", ui::tierText(level), sk.beaten).c_str());
                if (idx + 1 < ranks) {
                    double from = ui::rankFrom(idx), to = ui::rankFrom(idx + 1);
                    float frac = static_cast<float>(std::clamp((level - from) / std::max(0.01, to - from), 0.0, 1.0));
                    ui::setBar(m_rankBar, frac);
                    m_nextLine->setString(fmt::format("{}% TO {}", static_cast<int>(frac * 100.f), ui::rankName(idx + 1)).c_str());
                } else {
                    ui::setBar(m_rankBar, 1.f);
                    m_nextLine->setString("TOP TIER!");
                }
            }

            // the hardest level you have beaten
            m_hardDot->clear();
            if (sk.beaten > 0 && sk.hardestRating > 0.0) {
                auto hc = ui::tierColor(sk.hardestRating);
                draw::disc(m_hardDot, m_hardAt, 10.f, draw::col(0, 0, 0), 22);
                draw::disc(m_hardDot, m_hardAt, 8.4f, draw::col3(hc, -0.12f), 22);
                draw::disc(m_hardDot, m_hardAt, 6.4f, draw::col3(hc, 0.1f), 22);
                fit(m_hardName, sk.hardestName.empty() ? std::string("-") : sk.hardestName, 0.4f, m_hardW);
                m_hardTier->setString(ui::tierText(sk.hardestRating).c_str());
                m_hardTier->setColor(hc);
            } else {
                m_hardName->setString("-");
                m_hardName->setScale(0.4f);
                m_hardTier->setString("none yet");
                m_hardTier->setColor({170, 176, 190});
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
        void onSettings(CCObject*) { ui::openSettings(); }
        void onGoals(CCObject*) { goals::showScreen(); }

        void onEnter() override {
            CCLayer::onEnter();
            goals::check();
            if (m_rankName) this->refresh(); // your level may have changed on the Stats screen

            // back from GD's search with a level chosen for a Custom Trail
            int chosen = choose::take();
            if (chosen > 0) {
                Ref<HubLayer> self = this;
                timer::after(0.15f, [self, chosen]() {
                    if (!self->getParent()) return;
                    self->begin([chosen](flows::Done done) {
                        flows::customFromText(std::to_string(chosen), flows::savedLength(), std::move(done));
                    });
                });
            }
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

            auto importMenu = CCMenu::create();
            importMenu->setPosition({0.f, 0.f});
            importMenu->setZOrder(4);
            auto importBtn = ui::textButton("Import", 64, this, menu_selector(SavedLayer::onImport), "GJ_button_01.png", 0.65f, 28.f);
            importBtn->setPosition({size.width - 62.f, 30.f});
            importMenu->addChild(importBtn);
            this->addChild(importMenu);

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
                auto hint = CCLabelBMFont::create("Custom trails are saved here by themselves.\nYour Trail has a Save button on its map.\nA friend sent you a code? Press Import.", "chatFont.fnt");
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

                // a little picture of the trail: a mountain with a castle on top, lit when you have finished it
                {
                    auto pic = CCDrawNode::create();
                    float px = left + 38.f;
                    auto at = [&](float dx, float dy) { return ccp(px + dx, y + dy); };
                    auto castleColor = complete ? ccColor3B{255, 214, 70} : accent;
                    draw::poly(pic, {at(-30.f, -25.f), at(30.f, -25.f), at(30.f, 25.f), at(-30.f, 25.f)}, draw::col(0, 0, 0));
                    draw::poly(pic, {at(-28.5f, -23.5f), at(28.5f, -23.5f), at(28.5f, 23.5f), at(-28.5f, 23.5f)}, draw::col(14, 30, 74));
                    draw::poly(pic, {at(-28.5f, -23.5f), at(-3.f, -23.5f), at(-16.f, 4.f)}, draw::col(32, 62, 140));
                    draw::poly(pic, {at(-12.f, -23.5f), at(28.5f, -23.5f), at(8.f, 10.f)}, draw::col(48, 90, 176));
                    draw::poly(pic, {at(8.f, -23.5f), at(28.5f, -23.5f), at(8.f, 10.f)}, draw::col(36, 70, 146));
                    draw::poly(pic, {at(4.f, 4.f), at(12.f, 4.f), at(8.f, 10.f)}, draw::col(245, 250, 255));
                    // the castle
                    draw::poly(pic, {at(3.f, 10.f), at(13.f, 10.f), at(13.f, 16.f), at(3.f, 16.f)}, draw::col3(castleColor, -0.1f));
                    draw::poly(pic, {at(2.f, 16.f), at(14.f, 16.f), at(8.f, 23.f)}, draw::col3(castleColor));
                    m_rows->addChild(pic, 2);
                    if (complete) {
                        if (auto tick = CCSprite::createWithSpriteFrameName("GJ_completesIcon_001.png")) {
                            tick->setScale(0.5f);
                            tick->setPosition({left + 64.f, y + 22.f});
                            m_rows->addChild(tick, 3);
                        }
                    }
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

                auto open = ui::pillButton("Open", {46.f, 22.f}, {110, 220, 50}, this, menu_selector(SavedLayer::onOpen), 0.5f);
                open->setTag(index);
                open->setPosition({left + cardW - 109.f, y});
                menu->addChild(open);

                auto share = ui::pillButton("Share", {46.f, 22.f}, {40, 220, 230}, this, menu_selector(SavedLayer::onShare), 0.5f);
                share->setTag(index);
                share->setPosition({left + cardW - 57.f, y});
                menu->addChild(share);

                auto trash = CCSprite::createWithSpriteFrameName("GJ_deleteBtn_001.png");
                trash->setScale(0.7f);
                auto del = CCMenuItemSpriteExtra::create(trash, this, menu_selector(SavedLayer::onDelete));
                del->setTag(index);
                del->setPosition({left + cardW - 20.f, y});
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

        void onShare(CCObject* sender) {
            int index = static_cast<CCNode*>(sender)->getTag();
            auto const& all = saved::all();
            if (index < 0 || index >= static_cast<int>(all.size())) return;
            bool ok = utils::clipboard::write(saved::shareCode(all[index]));
            FLAlertLayer::create("Trail copied",
                ok ? fmt::format("The code for <cy>{}</c> is copied.\nPaste it to a friend. They press <cg>Import</c> on this screen.", all[index].title)
                   : std::string("Couldn't copy to the clipboard on this device."),
                "OK")->show();
        }

        void onImport(CCObject*) {
            auto trail = saved::parseCode(utils::clipboard::read());
            if (!trail) {
                FLAlertLayer::create("Import a trail",
                    "Copy a trail code first (a friend presses <cg>Share</c> on one of their saved trails), then press Import.\n\nNo trail code was found on your clipboard.",
                    "OK")->show();
                return;
            }
            bool had = saved::contains(*trail);
            saved::add(*trail);
            m_page = 0;
            this->rebuild();
            FLAlertLayer::create("Trail imported",
                fmt::format("<cy>{}</c> is in your saved trails{}.", trail->title, had ? " (you already had it, so it moved to the top)" : ""),
                "OK")->show();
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

            auto note = CCLabelBMFont::create("worked out from your levels", "chatFont.fnt");
            note->setScale(0.7f);
            note->setColor({200, 200, 200});
            note->setPosition({lx, cy - 31.f});
            m_dynamic->addChild(note, 2);

            auto menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            m_dynamic->addChild(menu, 3);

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

        void onRecheck(CCObject*) { screens::rescan(); }
        void onBack(CCObject*) { this->keyBackClicked(); }
        void keyBackClicked() override { ui::popLayer(); }
    };

    // ================================================================ rank

    class RanksLayer : public CCLayer {
    protected:
        CCNode* m_next = nullptr;
        float m_top = 0.f, m_rx = 0.f, m_rightW = 0.f;
        double m_aim = 2.0;
        std::vector<int> m_beatenIds, m_shown;
        int m_current = 0;
        int m_ticket = 0;

        bool init() override {
            if (!CCLayer::init()) return false;
            this->setKeypadEnabled(true);
            auto size = CCDirector::get()->getWinSize();
            ui::addFrame(this);
            ui::addBackButton(this, menu_selector(RanksLayer::onBack));

            auto title = CCLabelBMFont::create("Your Rank", "bigFont.fnt");
            title->setScale(0.85f);
            title->setPosition({size.width / 2.f, size.height - 26.f});
            this->addChild(title, 3);

            this->build();
            return true;
        }

        // how many more levels, each at `rating`, you would need to reach `goal` (0 if it can't be told)
        static int levelsNeeded(std::vector<scan::Beaten> beaten, double rating, double goal) {
            for (int extra = 1; extra <= 12; extra++) {
                scan::Beaten fake;
                fake.id = -extra;
                fake.rating = rating;
                beaten.push_back(fake);
                if (skill::compute(beaten).rating >= goal) return extra;
            }
            return 0;
        }

        void build() {
            auto size = CCDirector::get()->getWinSize();
            auto beaten = scan::beatenLevels();
            auto sk = skill::compute(beaten);
            double level = skill::effective(sk);
            int mine = level > 0.0 ? ui::rankIndex(level) : 0;
            int count = ui::rankCount();

            float panelH = 232.f, cy = size.height / 2.f - 22.f;
            float leftW = 188.f, rightW = 290.f, gap = 8.f;
            float x0 = (size.width - (leftW + gap + rightW)) / 2.f;
            float lx = x0 + leftW / 2.f, rx = x0 + leftW + gap + rightW / 2.f;

            auto left = panel({leftW, panelH});
            left->setPosition({lx, cy});
            this->addChild(left, 0);
            auto right = panel({rightW, panelH});
            right->setPosition({rx, cy});
            this->addChild(right, 0);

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
                        draw::col(255, 214, 70, 80));
                    this->addChild(band, 1);
                }
                auto chip = CCDrawNode::create();
                draw::disc(chip, ccp(lx - leftW / 2.f + 16.f, y), 4.2f, draw::col(0, 0, 0), 14);
                draw::disc(chip, ccp(lx - leftW / 2.f + 16.f, y), 3.1f, draw::col3(tint), 14);
                this->addChild(chip, 2);
                auto name = CCLabelBMFont::create(ui::rankName(rank).c_str(), here ? "bigFont.fnt" : "goldFont.fnt");
                name->setScale(here ? 0.3f : 0.34f);
                name->setAnchorPoint({0.f, 0.5f});
                name->setPosition({lx - leftW / 2.f + 26.f, y});
                if (!here && rank > mine) name->setOpacity(130);
                this->addChild(name, 2);
                if (here) {
                    auto you = CCLabelBMFont::create("YOU", "bigFont.fnt");
                    you->setScale(0.28f);
                    you->setColor({255, 232, 90});
                    you->setAnchorPoint({1.f, 0.5f});
                    you->setPosition({lx + leftW / 2.f - 10.f, y});
                    this->addChild(you, 2);
                }
            }

            // your rank
            float top = cy + panelH / 2.f;
            std::string rankText = level > 0.0 ? ui::rankName(mine) : ui::rankName(0);
            auto head = ui::fitLabel(rankText, "bigFont.fnt", 0.6f, rightW - 24.f);
            if (level > 0.0) head->setColor(ui::tierColor(level));
            head->setPosition({rx, top - 20.f});
            this->addChild(head, 2);
            if (level > 0.0) {
                auto sub = ui::fitLabel(fmt::format("Your level: {}", ui::tierText(level)), "chatFont.fnt", 0.8f, rightW - 24.f);
                sub->setColor({210, 210, 210});
                sub->setPosition({rx, top - 40.f});
                this->addChild(sub, 2);
            }

            // ways to improve
            auto how = CCLabelBMFont::create("HOW TO RANK UP", "goldFont.fnt");
            how->setScale(0.45f);
            how->setPosition({rx, top - 60.f});
            this->addChild(how, 2);

            std::vector<std::string> tips;
            if (level <= 0.0) {
                tips.push_back("Beat any rated level in GD to get your first rank.");
                tips.push_back("Press Your Trail to get a path of levels to climb.");
            } else if (mine + 1 >= count) {
                tips.push_back("You are at the very top. Eternity!");
            } else {
                double goal = ui::rankFrom(mine + 1);
                double aim = goal + 1.0;
                int need = levelsNeeded(beaten, aim, goal);
                tips.push_back(fmt::format("Next rank: {} (reach {}).", ui::rankName(mine + 1), ui::tierShort(goal)));
                if (need > 0) {
                    tips.push_back(fmt::format("Beat about {} level{} around {} to get there.", need, need == 1 ? "" : "s", ui::tierShort(aim)));
                } else {
                    tips.push_back(fmt::format("Beat some harder levels, around {} and up.", ui::tierShort(aim)));
                }
            }
            float y = top - 78.f;
            for (auto const& line : tips) {
                auto label = ui::fitLabel(line, "chatFont.fnt", 0.8f, rightW - 28.f);
                label->setPosition({rx, y});
                this->addChild(label, 2);
                y -= 17.f;
            }

            // a level to beat next
            m_top = top;
            m_rx = rx;
            m_rightW = rightW;
            auto feel = Mod::get()->getSettingValue<std::string>("recommendation-difficulty");
            double extra = feel == "Gentle" ? 0.8 : (feel == "Tough" ? 3.0 : 1.5);
            m_aim = level > 0.0 ? level + extra : levelscale::kLowest;
            m_aim = std::clamp(m_aim, levelscale::kLowest, levelscale::kHighest);
            m_beatenIds.clear();
            for (auto const& b : beaten) if (b.id > 0) m_beatenIds.push_back(b.id);
            this->findNext();
        }

        // ---- the recommended level

        void clearNext() {
            if (m_next) m_next->removeFromParent();
            m_next = CCNode::create();
            this->addChild(m_next, 3);
        }

        void findNext() {
            this->clearNext();
            auto head = CCLabelBMFont::create("NEXT LEVEL TO BEAT", "goldFont.fnt");
            head->setScale(0.45f);
            head->setPosition({m_rx, m_top - 126.f});
            m_next->addChild(head);
            auto wait = CCLabelBMFont::create("Finding one for you...", "chatFont.fnt");
            wait->setScale(0.8f);
            wait->setPosition({m_rx, m_top - 150.f});
            m_next->addChild(wait);

            // never one you have beaten, and not one that was just shown
            std::vector<int> avoid = m_beatenIds;
            avoid.insert(avoid.end(), m_shown.begin(), m_shown.end());
            builder::avoidNext(std::move(avoid));
            Ref<RanksLayer> self = this;
            int ticket = ++m_ticket;
            builder::ladder(m_aim, m_aim, 1, std::nullopt, "Next level",
                [self, ticket](bool ok, Trail trail, std::string) {
                    if (!self->getParent() || ticket != self->m_ticket) return;
                    self->showNext(ok && !trail.levels.empty() ? &trail.levels.front() : nullptr);
                });
        }

        void showNext(TrailLevel const* lvl) {
            this->clearNext();
            auto head = CCLabelBMFont::create("NEXT LEVEL TO BEAT", "goldFont.fnt");
            head->setScale(0.45f);
            head->setPosition({m_rx, m_top - 126.f});
            m_next->addChild(head);

            auto menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            m_next->addChild(menu);

            if (!lvl) {
                auto fail = ui::fitLabel("Couldn't find one right now. Check your internet and try again.", "chatFont.fnt", 0.8f, m_rightW - 30.f);
                fail->setPosition({m_rx, m_top - 150.f});
                m_next->addChild(fail);
                auto again = ui::textButton("Try again", 90, this, menu_selector(RanksLayer::onAnother), "GJ_button_01.png", 0.55f, 24.f);
                again->setPosition({m_rx, m_top - 186.f});
                menu->addChild(again);
                return;
            }
            m_current = lvl->id;
            m_shown.push_back(lvl->id);

            auto name = ui::fitLabel(lvl->name, "bigFont.fnt", 0.5f, m_rightW - 30.f);
            name->setPosition({m_rx, m_top - 148.f});
            m_next->addChild(name);
            auto info = ui::fitLabel(fmt::format("by {}  -  {}", lvl->creator, ui::tierText(lvl->rating)), "chatFont.fnt", 0.8f, m_rightW - 30.f);
            info->setColor(ui::tierColor(lvl->rating));
            info->setPosition({m_rx, m_top - 166.f});
            m_next->addChild(info);

            auto open = ui::textButton("Open level", 110, this, menu_selector(RanksLayer::onOpenNext), "GJ_button_01.png", 0.6f, 26.f);
            open->setPosition({m_rx - 62.f, m_top - 200.f});
            menu->addChild(open);
            auto another = ui::textButton("Another", 90, this, menu_selector(RanksLayer::onAnother), "GJ_button_04.png", 0.6f, 26.f);
            another->setPosition({m_rx + 66.f, m_top - 200.f});
            menu->addChild(another);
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

        void onOpenNext(CCObject*) {
            if (m_current > 0) ui::openLevelSearch(std::to_string(m_current));
        }
        void onAnother(CCObject*) { this->findNext(); }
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
