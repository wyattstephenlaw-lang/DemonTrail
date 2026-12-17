#include "Choose.hpp"
#include "Draw.hpp"
#include "Screens.hpp"
#include "Sheet.hpp"
#include "Types.hpp"
#include "Ui.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/ui/TextInput.hpp>
#include <algorithm>
#include <map>

using namespace geode::prelude;

// The "Choose your goal level" screen for Custom Trail: search by name or ID, or browse by stars
// or by demon tier, and press Choose on the level you want to train for.
namespace {

    struct Row {
        int id = 0;
        std::string name, creator;
        int stars = 0;
        bool demon = false, platformer = false, autoLevel = false;
        double rating = -1.0; // on the scale in Types.hpp, -1 when unknown
    };

    struct TierRange { char const* label; double lo, hi; };
    constexpr TierRange kTiers[] = {
        {"T1-5", 1, 6}, {"T6-10", 6, 11}, {"T11-15", 11, 16}, {"T16-20", 16, 21},
        {"T21-25", 21, 26}, {"T26-30", 26, 31}, {"T31+", 31, 100},
    };
    constexpr int kTierCount = static_cast<int>(std::size(kTiers));

    struct StarChip { char const* label; char const* diff; double color; };
    constexpr StarChip kStars[] = {
        {"Easy", "1", 2.0}, {"Normal", "2", 3.0}, {"Hard", "3", 4.5}, {"Harder", "4", 6.5},
        {"Insane", "5", 8.5}, {"Demon", "-2", 20.0},
    };
    constexpr int kStarCount = static_cast<int>(std::size(kStars));

    // the five kinds of demon in the game (GD's demon filter 1 to 5)
    struct DemonChip { char const* label; double color; };
    constexpr DemonChip kDemons[] = {
        {"Easy Demon", 12.0}, {"Medium Demon", 16.0}, {"Hard Demon", 21.0}, {"Insane Demon", 28.0}, {"Extreme Demon", 38.0},
    };
    constexpr int kDemonCount = static_cast<int>(std::size(kDemons));

    class PickerLayer : public CCLayer, public LevelManagerDelegate {
    protected:
        TextInput* m_input = nullptr;
        CCMenu* m_chipMenu = nullptr;
        CCNode* m_listHolder = nullptr;
        CCLabelBMFont* m_note = nullptr;
        CCLabelBMFont* m_pageLabel = nullptr;
        CCMenuItemSpriteExtra* m_left = nullptr;
        CCMenuItemSpriteExtra* m_right = nullptr;
        LoadingCircle* m_circle = nullptr;
        std::shared_ptr<sheet::Table> m_table;
        std::vector<Row> m_rows;
        std::vector<int> m_tierIds; // for tier browsing: every demon in the range, best first
        int m_mode = 0;             // 0 nothing yet, 1 text, 2 stars, 3 demon tier, 4 kind of demon
        int m_choice = -1;          // which chip (stars or tier) is selected
        std::string m_query;
        int m_page = 0;
        bool m_more = false;
        size_t m_slice = 0;      // which four of the ten levels are on screen
        bool m_wantLast = false; // after going back a page, show its last four
        bool m_cancelled = false;
        bool m_waiting = false;
        float m_W = 0.f, m_H = 0.f;

        bool init() {
            if (!CCLayer::init()) return false;
            this->setKeypadEnabled(true);
            auto size = CCDirector::get()->getWinSize();
            m_W = size.width;
            m_H = size.height;
            ui::addFrame(this);
            ui::addBackButton(this, menu_selector(PickerLayer::onBack));

            auto title = CCLabelBMFont::create("Choose your goal level", "bigFont.fnt");
            title->setScale(0.55f);
            title->setPosition({m_W / 2.f, m_H - 22.f});
            this->addChild(title, 3);

            // search row
            m_input = TextInput::create(250.f, "Level name or ID", "bigFont.fnt");
            m_input->setPosition({m_W / 2.f - 50.f, m_H - 54.f});
            this->addChild(m_input, 3);
            auto menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            menu->setZOrder(4);
            auto go = ui::pillButton("Search", {70.f, 26.f}, {110, 220, 50}, this, menu_selector(PickerLayer::onSearch), 0.6f);
            go->setPosition({m_W / 2.f + 120.f, m_H - 54.f});
            menu->addChild(go);
            this->addChild(menu);

            m_chipMenu = CCMenu::create();
            m_chipMenu->setPosition({0.f, 0.f});
            m_chipMenu->setZOrder(4);
            this->addChild(m_chipMenu);
            this->buildChips();

            // the list sits on a dark panel
            float listTop = m_H - 146.f, listBottom = 44.f;
            auto back = ui::roundPanel({400.f, listTop - listBottom}, {0, 0, 0}, 110, 10.f);
            back->setPosition({m_W / 2.f, (listTop + listBottom) / 2.f});
            this->addChild(back, 1);

            m_listHolder = CCNode::create();
            this->addChild(m_listHolder, 2);

            m_note = CCLabelBMFont::create("Type a name or ID and press Search,\nor pick a difficulty or demon type above.", "chatFont.fnt");
            m_note->setScale(0.8f);
            m_note->setColor({220, 226, 240});
            m_note->setPosition({m_W / 2.f, (listTop + listBottom) / 2.f});
            this->addChild(m_note, 3);

            // page arrows
            auto arrows = CCMenu::create();
            arrows->setPosition({0.f, 0.f});
            arrows->setZOrder(4);
            m_left = CCMenuItemSpriteExtra::create(
                CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png"), this, menu_selector(PickerLayer::onLeft));
            m_left->setScale(0.7f);
            m_left->setPosition({m_W / 2.f - 70.f, 26.f});
            arrows->addChild(m_left);
            auto rightSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
            rightSpr->setFlipX(true);
            m_right = CCMenuItemSpriteExtra::create(rightSpr, this, menu_selector(PickerLayer::onRight));
            m_right->setScale(0.7f);
            m_right->setPosition({m_W / 2.f + 70.f, 26.f});
            arrows->addChild(m_right);
            this->addChild(arrows);
            m_left->setVisible(false);
            m_right->setVisible(false);
            m_pageLabel = CCLabelBMFont::create("", "goldFont.fnt");
            m_pageLabel->setScale(0.5f);
            m_pageLabel->setPosition({m_W / 2.f, 26.f});
            this->addChild(m_pageLabel, 3);

            Ref<PickerLayer> self = this;
            sheet::load([self](sheet::Result result) {
                if (!self->getParent()) return;
                self->m_table = result.table;
                if (self->m_waiting) {
                    self->m_waiting = false;
                    self->reload();
                }
            });
            return true;
        }

        void buildChips() {
            m_chipMenu->removeAllChildrenWithCleanup(true);
            // stars and demon
            float w = 64.f, gap = 6.f;
            std::vector<CCNode*> row;
            for (int i = 0; i < kStarCount; i++) {
                bool on = m_mode == 2 && m_choice == i;
                auto face = on ? ui::tierColor(kStars[i].color) : ccColor3B{92, 100, 120};
                auto chip = ui::pillButton(kStars[i].label, {w, 22.f}, face, this, menu_selector(PickerLayer::onStarChip), 0.45f);
                chip->setTag(i);
                m_chipMenu->addChild(chip);
                row.push_back(chip);
            }
            ui::rowOf(row, m_W / 2.f, m_H - 82.f, gap);

            std::vector<CCNode*> kinds;
            for (int i = 0; i < kDemonCount; i++) {
                bool on = m_mode == 4 && m_choice == i;
                auto face = on ? ui::tierColor(levelscale::demonRating(kDemons[i].color)) : ccColor3B{92, 100, 120};
                auto chip = ui::pillButton(kDemons[i].label, {86.f, 20.f}, face, this, menu_selector(PickerLayer::onKindChip), 0.42f);
                chip->setTag(i);
                m_chipMenu->addChild(chip);
                kinds.push_back(chip);
            }
            ui::rowOf(kinds, m_W / 2.f, m_H - 106.f, gap);

            std::vector<CCNode*> tiers;
            for (int i = 0; i < kTierCount; i++) {
                bool on = m_mode == 3 && m_choice == i;
                auto face = on ? ui::tierColor(levelscale::demonRating((kTiers[i].lo + std::min(kTiers[i].hi, 40.0)) / 2.0))
                               : ccColor3B{92, 100, 120};
                auto chip = ui::pillButton(kTiers[i].label, {54.f, 20.f}, face, this, menu_selector(PickerLayer::onTierChip), 0.42f);
                chip->setTag(i);
                m_chipMenu->addChild(chip);
                tiers.push_back(chip);
            }
            ui::rowOf(tiers, m_W / 2.f, m_H - 130.f, gap);
        }

        void stopCircle() {
            if (m_circle) {
                m_circle->fadeAndRemove();
                m_circle = nullptr;
            }
        }

        void startCircle() {
            this->stopCircle();
            m_circle = LoadingCircle::create();
            m_circle->m_parentLayer = this;
            m_circle->show();
        }

        void request(GJSearchObject* search) {
            m_note->setString("");
            this->startCircle();
            auto glm = GameLevelManager::sharedState();
            glm->m_levelManagerDelegate = this;
            auto stored = glm->getStoredOnlineLevels(search->getKey());
            if (stored) this->loadLevelsFinished(stored, "");
            else glm->getOnlineLevels(search);
        }

        void reload() {
            if (m_mode == 1) {
                bool numeric = !m_query.empty() && std::all_of(m_query.begin(), m_query.end(), [](char c) { return c >= '0' && c <= '9'; });
                if (numeric) {
                    this->request(GJSearchObject::create(SearchType::Search, m_query));
                } else {
                    this->request(GJSearchObject::create(
                        SearchType::Search, m_query, "-", "-", m_page, false, false, false, 0, false, false, false, false,
                        false, false, false, false, false, false, 0, 0, 0));
                }
            } else if (m_mode == 2) {
                this->request(GJSearchObject::create(
                    SearchType::MostLiked, "", kStars[m_choice].diff, "-", m_page, true, false, false, 0, false, false, false,
                    false, false, false, false, false, false, false, 0, 0, 0));
            } else if (m_mode == 4) {
                this->request(GJSearchObject::create(
                    SearchType::MostLiked, "", "-2", "-", m_page, true, false, false, 0, false, false, false,
                    false, false, false, false, false, false, false, m_choice + 1, 0, 0));
            } else if (m_mode == 3) {
                if (!m_table) {
                    m_waiting = true;
                    m_note->setString("Loading the demon ratings...");
                    return;
                }
                if (m_page == 0) {
                    // every demon in this tier range, the best-liked first
                    std::vector<std::pair<double, int>> found;
                    for (auto const& [id, row] : *m_table) {
                        if (row.tier >= kTiers[m_choice].lo && row.tier < kTiers[m_choice].hi) {
                            found.push_back({-(row.enjoyment >= 0.0 ? row.enjoyment : 0.0), id});
                        }
                    }
                    std::sort(found.begin(), found.end());
                    m_tierIds.clear();
                    for (auto const& f : found) m_tierIds.push_back(f.second);
                }
                size_t first = static_cast<size_t>(m_page) * 10;
                if (first >= m_tierIds.size()) {
                    m_note->setString("No demons found in that range.");
                    this->showRows({}, false);
                    return;
                }
                std::vector<std::string> ids;
                for (size_t i = first; i < std::min(m_tierIds.size(), first + 10); i++) ids.push_back(std::to_string(m_tierIds[i]));
                m_more = first + 10 < m_tierIds.size();
                this->request(GJSearchObject::create(SearchType::Type19, string::join(ids, ",")));
            }
        }

        Row rowFor(GJGameLevel* lvl) {
            Row r;
            r.id = lvl->m_levelID.value();
            r.name = std::string(lvl->m_levelName);
            r.creator = std::string(lvl->m_creatorName);
            r.stars = lvl->m_stars.value();
            r.demon = lvl->m_demon.value() != 0;
            r.platformer = lvl->isPlatformer();
            r.autoLevel = lvl->m_autoLevel;
            if (r.demon) {
                if (m_table) {
                    auto it = m_table->find(r.id);
                    if (it != m_table->end()) r.rating = levelscale::demonRating(it->second.tier);
                }
            } else if (r.stars >= 2 && r.stars <= 9) {
                r.rating = static_cast<double>(r.stars);
            }
            return r;
        }

        // a page from the game holds 10 levels; four are shown at a time, so there is no scrolling list to go wrong
        static constexpr size_t kPerSlice = 4;

        void showRows(std::vector<Row> rows, bool more) {
            m_rows = std::move(rows);
            m_more = more;
            size_t slices = std::max<size_t>(1, (m_rows.size() + kPerSlice - 1) / kPerSlice);
            m_slice = m_wantLast ? slices - 1 : 0;
            m_wantLast = false;
            this->drawSlice();
            if (m_rows.empty()) m_note->setString("No levels found.");
        }

        void drawSlice() {
            m_listHolder->removeAllChildrenWithCleanup(true);
            float listTop = m_H - 146.f, listBottom = 44.f;
            float rowH = 31.f, rowW = 388.f;
            float x0 = m_W / 2.f - rowW / 2.f;

            auto box = CCNode::create();
            box->setPosition({x0, 0.f});
            m_listHolder->addChild(box);
            auto menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            box->addChild(menu, 2);

            size_t first = m_slice * kPerSlice;
            for (size_t k = 0; k < kPerSlice && first + k < m_rows.size(); k++) {
                size_t i = first + k;
                auto const& r = m_rows[i];
                float y = listTop - 4.f - rowH * (static_cast<float>(k) + 0.5f);
                bool ok = !r.platformer && !r.autoLevel && (r.demon || (r.stars >= 2 && r.stars <= 9));

                auto strip = ui::roundPanel({rowW - 4.f, rowH - 4.f}, {20, 36, 90}, 150, 7.f);
                strip->setPosition({rowW / 2.f, y});
                box->addChild(strip, 1);

                auto dot = CCDrawNode::create();
                auto tint = r.rating > 0.0 ? ui::tierColor(r.rating) : ccColor3B{150, 156, 170};
                draw::disc(dot, ccp(18.f, y), 9.f, draw::col(0, 0, 0), 20);
                draw::disc(dot, ccp(18.f, y), 7.4f, draw::col3(tint), 20);
                box->addChild(dot, 1);

                auto name = ui::fitLabel(r.name, "bigFont.fnt", 0.42f, 190.f);
                name->setAnchorPoint({0.f, 0.5f});
                name->setPosition({34.f, y + 6.f});
                box->addChild(name, 1);
                auto by = ui::fitLabel("by " + r.creator, "chatFont.fnt", 0.6f, 190.f);
                by->setAnchorPoint({0.f, 0.5f});
                by->setColor({200, 208, 228});
                by->setPosition({34.f, y - 8.f});
                box->addChild(by, 1);

                std::string what = r.platformer ? "Platformer" : r.autoLevel ? "Auto" : r.rating > 0.0 ? ui::tierShort(r.rating)
                                 : r.demon ? "Demon" : "Unrated";
                auto diff = ui::fitLabel(what, "goldFont.fnt", 0.42f, 84.f);
                diff->setPosition({262.f, y});
                if (r.rating > 0.0) diff->setColor(tint);
                box->addChild(diff, 1);

                auto pick = ui::pillButton("Choose", {62.f, 22.f}, ok ? ccColor3B{110, 220, 50} : ccColor3B{110, 110, 110},
                    this, menu_selector(PickerLayer::onPick), 0.5f);
                pick->setTag(static_cast<int>(i));
                pick->setPosition({rowW - 40.f, y});
                menu->addChild(pick);
            }
            (void)listBottom;

            bool lastSlice = (m_slice + 1) * kPerSlice >= m_rows.size();
            bool canBack = m_slice > 0 || m_page > 0;
            bool canNext = !lastSlice || m_more;
            m_left->setVisible(canBack);
            m_right->setVisible(canNext);
            m_pageLabel->setString((canBack || canNext) ? fmt::format("Page {}", m_page * 3 + static_cast<int>(m_slice) + 1).c_str() : "");
        }

    public:
        static PickerLayer* create() {
            auto ret = new PickerLayer();
            if (ret->init()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        ~PickerLayer() override {
            auto glm = GameLevelManager::sharedState();
            if (glm->m_levelManagerDelegate == this) glm->m_levelManagerDelegate = nullptr;
        }

        void onBack(CCObject*) { this->keyBackClicked(); }
        void keyBackClicked() override {
            m_cancelled = true;
            ui::popLayer();
        }

        void onSearch(CCObject*) {
            auto text = m_input->getString();
            while (!text.empty() && text.front() == ' ') text.erase(text.begin());
            while (!text.empty() && text.back() == ' ') text.pop_back();
            if (text.empty()) {
                Notification::create("Type a level name or ID first.", NotificationIcon::Warning)->show();
                return;
            }
            m_mode = 1;
            m_choice = -1;
            m_query = text;
            m_page = 0;
            this->buildChips();
            this->reload();
        }

        void onStarChip(CCObject* sender) {
            m_mode = 2;
            m_choice = static_cast<CCNode*>(sender)->getTag();
            m_page = 0;
            this->buildChips();
            this->reload();
        }

        void onKindChip(CCObject* sender) {
            m_mode = 4;
            m_choice = static_cast<CCNode*>(sender)->getTag();
            m_page = 0;
            this->buildChips();
            this->reload();
        }

        void onTierChip(CCObject* sender) {
            m_mode = 3;
            m_choice = static_cast<CCNode*>(sender)->getTag();
            m_page = 0;
            this->buildChips();
            this->reload();
        }

        void onLeft(CCObject*) {
            if (m_slice > 0) {
                m_slice--;
                this->drawSlice();
            } else if (m_page > 0) {
                m_page--;
                m_wantLast = true;
                this->reload();
            }
        }
        void onRight(CCObject*) {
            if ((m_slice + 1) * kPerSlice < m_rows.size()) {
                m_slice++;
                this->drawSlice();
            } else if (m_more) {
                m_page++;
                this->reload();
            }
        }

        void onPick(CCObject* sender) {
            int index = static_cast<CCNode*>(sender)->getTag();
            if (index < 0 || index >= static_cast<int>(m_rows.size())) return;
            auto const& r = m_rows[index];
            if (r.platformer) {
                Notification::create("That's a platformer. Pick a classic level.", NotificationIcon::Warning)->show();
                return;
            }
            if (r.autoLevel || (!r.demon && (r.stars < 2 || r.stars > 9))) {
                Notification::create("Pick a rated level (2 or more stars).", NotificationIcon::Warning)->show();
                return;
            }
            choose::g_picked = r.id;
            m_cancelled = true;
            ui::popLayer();
        }

        void loadLevelsFinished(CCArray* levels, char const*) override {
            if (m_cancelled) return;
            this->stopCircle();
            std::vector<Row> rows;
            std::map<int, Row> byId;
            if (levels) {
                for (auto lvl : CCArrayExt<GJGameLevel*>(levels)) {
                    auto r = this->rowFor(lvl);
                    byId[r.id] = r;
                    rows.push_back(std::move(r));
                }
            }
            bool more = false;
            if (m_mode == 3) {
                // keep the order the tier list gave (best liked first)
                std::vector<Row> ordered;
                size_t first = static_cast<size_t>(m_page) * 10;
                for (size_t i = first; i < std::min(m_tierIds.size(), first + 10); i++) {
                    auto it = byId.find(m_tierIds[i]);
                    if (it != byId.end()) ordered.push_back(it->second);
                }
                rows = std::move(ordered);
                more = first + 10 < m_tierIds.size();
            } else if (m_mode == 1) {
                more = rows.size() >= 10 && !(m_query.find_first_not_of("0123456789") == std::string::npos);
            } else {
                more = rows.size() >= 10;
            }
            this->showRows(std::move(rows), more);
        }

        void loadLevelsFailed(char const*) override {
            if (m_cancelled) return;
            this->stopCircle();
            m_note->setString("Couldn't load levels.\nCheck your connection.");
        }

        void loadLevelsFinished(CCArray* levels, char const* key, int) override { this->loadLevelsFinished(levels, key); }
        void loadLevelsFailed(char const* key, int) override { this->loadLevelsFailed(key); }
    };

}

void screens::showPicker() {
    if (auto layer = PickerLayer::create()) ui::pushLayer(layer);
}
