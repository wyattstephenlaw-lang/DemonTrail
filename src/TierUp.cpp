#include "TierUp.hpp"
#include "Draw.hpp"
#include "Goals.hpp"
#include "RankUp.hpp"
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

    void announce(int id, std::string name, double rating) {
        scan::learn(id, rating, name);
        double after = currentRating();
        int rankAfter = ui::rankIndex(after);
        goals::onBeaten(rating, s_opened.ratingBefore, rankAfter > s_opened.rankBefore);
        if (rankAfter <= s_opened.rankBefore) return;
        int rank = rankAfter;
        std::string shown = name.empty() ? fmt::format("Level {}", id) : name;
        // wait until the game has gone back to the level screen
        timer::after(1.1f, [rank, after, shown]() {
            rankup::show(rank, shown, false);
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
