#include "TierUp.hpp"
#include "Draw.hpp"
#include "Scan.hpp"
#include "Sheet.hpp"
#include "Timer.hpp"
#include "Types.hpp"
#include "Ui.hpp"
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <algorithm>

using namespace geode::prelude;

namespace {
    struct Opened {
        int id = 0;
        bool wasBeaten = true;
        bool valid = false;
        int rankBefore = 0;
        double ratingBefore = 0.0;
    };
    Opened s_opened;

    double currentRating() {
        auto sk = skill::compute(scan::beatenLevels());
        return skill::effective(sk);
    }

    class TierUpPopup : public Popup {
    protected:
        bool init(int rank, double rating, std::string levelName) {
            if (!Popup::init(300.f, 200.f)) return false;
            this->setTitle("TIER UP!");
            auto tint = ui::rankColorFor(rank);

            auto medal = CCDrawNode::create();
            CCPoint c{0.f, 0.f};
            draw::disc(medal, c, 37.f, draw::col(0, 0, 0, 90), 40);
            draw::disc(medal, c, 35.f, draw::col(0, 0, 0), 40);
            draw::disc(medal, c, 32.5f, draw::col3(tint, -0.2f), 40);
            draw::disc(medal, c, 29.5f, draw::col3(tint), 40);
            draw::disc(medal, c, 23.f, draw::col3(tint, 0.14f), 40);
            draw::disc(medal, c, 21.5f, draw::col3(tint, -0.02f), 40);
            draw::blob(medal, ccp(-8.f, 14.f), 10.f, 4.f, draw::col(255, 255, 255, 90), 14);
            m_mainLayer->addChildAtPosition(medal, Anchor::Center, ccp(0, 38));

            auto number = CCLabelBMFont::create(std::to_string(rank + 1).c_str(), "bigFont.fnt");
            number->setScale(0.8f);
            m_mainLayer->addChildAtPosition(number, Anchor::Center, ccp(0, 38));

            auto name = CCLabelBMFont::create(ui::rankName(rank).c_str(), "bigFont.fnt");
            float w = std::max(1.f, name->getContentSize().width);
            name->setScale(std::min(0.8f, 250.f / w));
            name->setColor(tint);
            m_mainLayer->addChildAtPosition(name, Anchor::Center, ccp(0, -18));

            auto beaten = CCLabelBMFont::create(fmt::format("for beating {}", levelName).c_str(), "chatFont.fnt");
            float bw = std::max(1.f, beaten->getContentSize().width);
            beaten->setScale(std::min(0.8f, 260.f / bw));
            m_mainLayer->addChildAtPosition(beaten, Anchor::Center, ccp(0, -40));

            std::string next = rank + 1 < ui::rankCount()
                ? fmt::format("Next: {} (tier {})", ui::rankName(rank + 1), ui::tierText(ui::rankFrom(rank + 1)))
                : std::string("You've reached the top tier!");
            auto nextLabel = CCLabelBMFont::create(next.c_str(), "goldFont.fnt");
            float nw = std::max(1.f, nextLabel->getContentSize().width);
            nextLabel->setScale(std::min(0.45f, 250.f / nw));
            m_mainLayer->addChildAtPosition(nextLabel, Anchor::Center, ccp(0, -60));
            (void)rating;
            return true;
        }

    public:
        static TierUpPopup* create(int rank, double rating, std::string levelName) {
            auto ret = new TierUpPopup();
            if (ret->init(rank, rating, std::move(levelName))) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }
    };

    void announce(int id, std::string name, double rating) {
        scan::learn(id, rating, name);
        double after = currentRating();
        int rankAfter = ui::rankIndex(after);
        if (rankAfter <= s_opened.rankBefore) return;
        int rank = rankAfter;
        std::string shown = name.empty() ? fmt::format("Level {}", id) : name;
        // wait until the game has gone back to the level screen
        timer::after(1.1f, [rank, after, shown]() {
            if (auto popup = TierUpPopup::create(rank, after, shown)) popup->show();
        });
    }
}

void tierup::begin(GJGameLevel* level) {
    s_opened = {};
    if (!level) return;
    int id = level->m_levelID.value();
    if (id <= 0) return;
    auto gsm = GameStatsManager::sharedState();
    if (!gsm) return;
    s_opened.id = id;
    s_opened.wasBeaten = gsm->hasCompletedOnlineLevel(id);
    s_opened.ratingBefore = currentRating();
    s_opened.rankBefore = ui::rankIndex(s_opened.ratingBefore);
    s_opened.valid = true;
}

void tierup::finish(GJGameLevel* level) {
    if (!level || !s_opened.valid) return;
    int id = level->m_levelID.value();
    if (id != s_opened.id || s_opened.wasBeaten) return;
    auto gsm = GameStatsManager::sharedState();
    if (!gsm || !gsm->hasCompletedOnlineLevel(id)) return; // left without finishing it
    s_opened.wasBeaten = true; // only ever once per visit

    // a level that doesn't count towards a tier: platformers, auto levels, anything unrated
    if (level->isPlatformer() || level->m_autoLevel) return;
    std::string name = std::string(level->m_levelName);
    int stars = level->m_stars.value();
    if (level->m_demon.value() != 0) {
        sheet::load([id, name](sheet::Result result) {
            if (!result.table) return;
            auto it = result.table->find(id);
            if (it == result.table->end()) return; // a demon with no tier yet is skipped
            announce(id, name, levelscale::demonRating(it->second.tier));
        });
    } else if (stars >= 2 && stars <= 9) {
        announce(id, name, static_cast<double>(stars));
    }
}

class $modify(TierUpPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        tierup::begin(level);
        return true;
    }

    void onQuit() {
        auto level = m_level;
        tierup::finish(level);
        PlayLayer::onQuit();
    }
};
