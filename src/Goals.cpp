#include "Goals.hpp"
#include "Draw.hpp"
#include "Scan.hpp"
#include "Types.hpp"
#include "Ui.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <set>
#include <sstream>
#include <vector>

using namespace geode::prelude;
using namespace draw;

namespace {

    enum Kind { kTitle = 0, kMedal = 1, kMarker = 2 };

    char const* const kTitles[] = {"Rookie", "Climber", "Riser", "Veteran", "Soulbound", "Dedicated", "Eternal"};
    char const* const kMedals[] = {"Classic", "Gem", "Star", "Flame"};
    char const* const kMarkers[] = {"None", "Arrow", "Star", "Flame", "Crown", "Rocket"};
    constexpr int kTitleCount = static_cast<int>(std::size(kTitles));
    constexpr int kMedalCount = static_cast<int>(std::size(kMedals));
    constexpr int kMarkerCount = static_cast<int>(std::size(kMarkers));

    struct Achievement { char const* id; char const* name; char const* text; Kind kind; int reward; };
    Achievement const kAch[] = {
        {"first_clear", "First Steps", "Beat your first rated level", kTitle, 0},
        {"ten", "Getting Warm", "Beat 10 rated levels", kMarker, 1},
        {"fifty", "Climber", "Beat 50 rated levels", kTitle, 1},
        {"hundred", "Centurion", "Beat 100 rated levels", kMedal, 1},
        {"two_hundred", "Veteran", "Beat 200 rated levels", kTitle, 3},
        {"first_demon", "Demon Hunter", "Beat a demon", kMarker, 3},
        {"first_tierup", "Rising", "Climb to a higher rank", kTitle, 2},
        {"rank_earth", "Down to Earth", "Reach the Earth rank", kMedal, 2},
        {"rank_light", "Seeing the Light", "Reach the Light rank", kMarker, 4},
        {"rank_soul", "Soulbound", "Reach the Soul rank", kTitle, 4},
        {"rank_top", "Eternity", "Reach the top rank", kTitle, 6},
        {"daily_1", "Daily Habit", "Finish a daily goal", kMarker, 2},
        {"daily_7", "Dedicated", "Finish 7 daily goals", kTitle, 5},
        {"weekly_1", "Weekly Warrior", "Finish a weekly goal", kMedal, 3},
        {"summit", "Summit", "Beat the castle of Your Trail", kMarker, 5},
    };
    constexpr int kAchCount = static_cast<int>(std::size(kAch));

    // ---------------------------------------------------------------- saved state

    std::set<std::string> unlockedSet() {
        std::set<std::string> out;
        std::istringstream in(Mod::get()->getSavedValue<std::string>("ach.unlocked", ""));
        std::string part;
        while (std::getline(in, part, ',')) if (!part.empty()) out.insert(part);
        return out;
    }

    void saveUnlocked(std::set<std::string> const& ids) {
        std::string text;
        for (auto const& id : ids) text += id + ",";
        Mod::get()->setSavedValue<std::string>("ach.unlocked", text);
    }

    bool rewardOwned(Kind kind, int index) {
        if (index < 0) return kind == kTitle;          // "no title"
        if (index == 0 && kind != kTitle) return true; // the plain medal and the plain marker
        auto have = unlockedSet();
        for (auto const& a : kAch) {
            if (a.kind == kind && a.reward == index && have.contains(a.id)) return true;
        }
        return false;
    }

    // date keys, in the player's own time zone
    tm localTime() {
        time_t t = std::time(nullptr);
        tm lt{};
#ifdef GEODE_IS_WINDOWS
        localtime_s(&lt, &t);
#else
        localtime_r(&t, &lt);
#endif
        return lt;
    }
    std::string todayKey() {
        auto lt = localTime();
        return fmt::format("{}-{}", lt.tm_year, lt.tm_yday);
    }
    std::string weekKey() {
        auto lt = localTime();
        int wd = (lt.tm_wday + 6) % 7; // Monday = 0
        return fmt::format("{}-{}", lt.tm_year, (lt.tm_yday - wd + 7) / 7);
    }

    constexpr int kWeeklyTarget = 5;

    bool dailyDone() { return Mod::get()->getSavedValue<std::string>("goal.dailyDate", "") == todayKey(); }
    int weeklyCount() {
        if (Mod::get()->getSavedValue<std::string>("goal.weekKey", "") != weekKey()) return 0;
        return static_cast<int>(Mod::get()->getSavedValue<int64_t>("goal.weekCount", 0));
    }
    bool weeklyDone() {
        return Mod::get()->getSavedValue<std::string>("goal.weekDoneKey", "") == weekKey();
    }

    // ---------------------------------------------------------------- medals

    void ringPoly(CCDrawNode* d, CCPoint c, int sides, float r, float rot, ccColor4F color) {
        Pts pts;
        for (int i = 0; i < sides; i++) {
            float a = rot + 6.2831853f * static_cast<float>(i) / static_cast<float>(sides);
            pts.push_back(ccp(c.x + std::cos(a) * r, c.y + std::sin(a) * r));
        }
        poly(d, pts, color);
    }

    void starPoly(CCDrawNode* d, CCPoint c, float outer, float inner, ccColor4F color) {
        Pts ring;
        for (int i = 0; i < 10; i++) {
            float a = 1.5707963f + 6.2831853f * static_cast<float>(i) / 10.f;
            float r = (i % 2 == 0) ? outer : inner;
            ring.push_back(ccp(c.x + std::cos(a) * r, c.y + std::sin(a) * r));
        }
        ring.push_back(ring.front());
        fanFill(d, c, ring, color);
    }
}

int goals::equippedTitle() {
    int t = static_cast<int>(Mod::get()->getSavedValue<int64_t>("equip.title", -1));
    return (t >= 0 && t < kTitleCount && rewardOwned(kTitle, t)) ? t : -1;
}
int goals::equippedMedal() {
    int t = static_cast<int>(Mod::get()->getSavedValue<int64_t>("equip.medal", 0));
    return (t >= 0 && t < kMedalCount && rewardOwned(kMedal, t)) ? t : 0;
}
int goals::equippedMarker() {
    int t = static_cast<int>(Mod::get()->getSavedValue<int64_t>("equip.marker", 0));
    return (t >= 0 && t < kMarkerCount && rewardOwned(kMarker, t)) ? t : 0;
}
std::string goals::titleName(int index) {
    return (index >= 0 && index < kTitleCount) ? kTitles[index] : "";
}

void goals::drawMedal(CCDrawNode* d, CCPoint c, ccColor3B tint, int style, float radius, bool burst, int rank) {
    float k = radius / 35.f;
    auto P = [&](float x, float y) { return ccp(c.x + x * k, c.y + y * k); };
    if (burst) {
        int spikes = 6 + rank / 2;
        for (int i = 0; i < spikes; i++) {
            float a0 = 6.2831853f * (static_cast<float>(i) - 0.28f) / static_cast<float>(spikes);
            float a1 = 6.2831853f * static_cast<float>(i) / static_cast<float>(spikes);
            float a2 = 6.2831853f * (static_cast<float>(i) + 0.28f) / static_cast<float>(spikes);
            poly(d, {P(std::cos(a0) * 34.f, std::sin(a0) * 34.f), P(std::cos(a1) * 50.f, std::sin(a1) * 50.f),
                     P(std::cos(a2) * 34.f, std::sin(a2) * 34.f)}, col3(tint, -0.1f));
        }
    }
    if (style == 1) {
        // a cut gem
        ringPoly(d, c, 6, 38.f * k, 0.5236f, col(0, 0, 0, 100));
        ringPoly(d, c, 6, 36.f * k, 0.5236f, col(0, 0, 0));
        ringPoly(d, c, 6, 33.f * k, 0.5236f, col3(tint, -0.25f));
        ringPoly(d, c, 6, 30.f * k, 0.5236f, col3(tint));
        for (int i = 0; i < 6; i++) {
            float a0 = 0.5236f + 6.2831853f * static_cast<float>(i) / 6.f;
            float a1 = a0 + 6.2831853f / 6.f;
            float rr = 24.f;
            poly(d, {c, P(std::cos(a0) * rr, std::sin(a0) * rr), P(std::cos(a1) * rr, std::sin(a1) * rr)},
                 col3(tint, i % 2 == 0 ? 0.22f : -0.06f));
        }
        ringPoly(d, c, 6, 9.f * k, 0.f, col3(tint, 0.35f));
    } else if (style == 2) {
        // a star
        starPoly(d, ccp(c.x, c.y - 1.f * k), 40.f * k, 19.f * k, col(0, 0, 0));
        starPoly(d, ccp(c.x, c.y - 1.f * k), 36.f * k, 16.5f * k, col3(tint, -0.25f));
        starPoly(d, ccp(c.x, c.y - 1.f * k), 32.f * k, 14.5f * k, col3(tint));
        starPoly(d, ccp(c.x, c.y - 1.f * k), 21.f * k, 9.5f * k, col3(tint, 0.22f));
    } else if (style == 3) {
        // a ring of flames
        int tongues = 11;
        for (int i = 0; i < tongues; i++) {
            float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(tongues);
            float len = 46.f + 6.f * std::sin(static_cast<float>(i) * 2.3f);
            float w = 0.34f;
            poly(d, {P(std::cos(a - w) * 30.f, std::sin(a - w) * 30.f), P(std::cos(a) * (len + 3.f), std::sin(a) * (len + 3.f)),
                     P(std::cos(a + w) * 30.f, std::sin(a + w) * 30.f)}, col(0, 0, 0));
        }
        for (int i = 0; i < tongues; i++) {
            float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(tongues);
            float len = 46.f + 6.f * std::sin(static_cast<float>(i) * 2.3f);
            float w = 0.28f;
            poly(d, {P(std::cos(a - w) * 30.f, std::sin(a - w) * 30.f), P(std::cos(a) * len, std::sin(a) * len),
                     P(std::cos(a + w) * 30.f, std::sin(a + w) * 30.f)}, col(255, 150, 40));
            poly(d, {P(std::cos(a - w * 0.5f) * 30.f, std::sin(a - w * 0.5f) * 30.f), P(std::cos(a) * (len - 9.f), std::sin(a) * (len - 9.f)),
                     P(std::cos(a + w * 0.5f) * 30.f, std::sin(a + w * 0.5f) * 30.f)}, col(255, 224, 90));
        }
        disc(d, c, 33.f * k, col(0, 0, 0), 40);
        disc(d, c, 30.5f * k, col3(tint, -0.25f), 40);
        disc(d, c, 27.5f * k, col3(tint), 40);
        disc(d, c, 21.f * k, col3(tint, 0.16f), 40);
    } else {
        disc(d, c, 37.f * k, col(0, 0, 0, 100), 44);
        disc(d, c, 35.f * k, col(0, 0, 0), 44);
        disc(d, c, 32.5f * k, col3(tint, -0.25f), 44);
        disc(d, c, 29.5f * k, col3(tint), 44);
        disc(d, c, 23.f * k, col3(tint, 0.16f), 44);
        disc(d, c, 21.5f * k, col3(tint, -0.03f), 44);
    }
    blob(d, P(-8.f, 14.f), 10.f * k, 4.f * k, col(255, 255, 255, 90), 14);
}

// ---------------------------------------------------------------- map marker figures

void goals::addMarkerFigure(CCNode* parent) {
    int style = goals::equippedMarker();
    if (style <= 0 || !parent) return;
    auto fig = CCNode::create();
    fig->setPosition({0.f, 16.f});
    auto d = CCDrawNode::create();
    fig->addChild(d, 1);
    ccColor3B gold{255, 214, 70};
    switch (style) {
        case 1: // an arrow pointing down at the level
            poly(d, {ccp(-11.f, 12.f), ccp(11.f, 12.f), ccp(0.f, -7.f)}, col(0, 0, 0));
            poly(d, {ccp(-8.5f, 10.5f), ccp(8.5f, 10.5f), ccp(0.f, -3.5f)}, col3(gold));
            poly(d, {ccp(-8.5f, 10.5f), ccp(0.f, 10.5f), ccp(0.f, -3.5f)}, col3(gold, 0.25f));
            break;
        case 2: { // a star
            Pts outer, inner;
            for (int i = 0; i < 10; i++) {
                float a = 1.5707963f + 6.2831853f * static_cast<float>(i) / 10.f;
                outer.push_back(ccp(std::cos(a) * ((i % 2 == 0) ? 13.f : 6.f), std::sin(a) * ((i % 2 == 0) ? 13.f : 6.f)));
                inner.push_back(ccp(std::cos(a) * ((i % 2 == 0) ? 10.f : 4.6f), std::sin(a) * ((i % 2 == 0) ? 10.f : 4.6f)));
            }
            outer.push_back(outer.front());
            inner.push_back(inner.front());
            fanFill(d, ccp(0.f, 0.f), outer, col(0, 0, 0));
            fanFill(d, ccp(0.f, 0.f), inner, col3(gold));
            break;
        }
        case 3: { // a flame
            poly(d, {ccp(-9.f, -6.f), ccp(0.f, 17.f), ccp(9.f, -6.f), ccp(0.f, -11.f)}, col(0, 0, 0));
            poly(d, {ccp(-7.f, -5.f), ccp(0.f, 14.f), ccp(7.f, -5.f), ccp(0.f, -9.f)}, col(255, 128, 30));
            poly(d, {ccp(-3.8f, -5.f), ccp(0.f, 6.f), ccp(3.8f, -5.f), ccp(0.f, -8.f)}, col(255, 226, 90));
            break;
        }
        case 4: { // a crown
            Pts crown = {ccp(-12.f, -7.f), ccp(-12.f, 7.f), ccp(-6.f, 0.f), ccp(0.f, 10.f), ccp(6.f, 0.f), ccp(12.f, 7.f), ccp(12.f, -7.f)};
            poly(d, {ccp(-13.f, -8.f), ccp(-13.f, 8.f), ccp(-6.f, 1.f), ccp(0.f, 12.f), ccp(6.f, 1.f), ccp(13.f, 8.f), ccp(13.f, -8.f)}, col(0, 0, 0));
            // drawn as convex pieces
            poly(d, {ccp(-12.f, -7.f), ccp(-12.f, 7.f), ccp(-6.f, 0.f), ccp(-6.f, -7.f)}, col3(gold));
            poly(d, {ccp(-6.f, -7.f), ccp(-6.f, 0.f), ccp(0.f, 10.f), ccp(6.f, 0.f), ccp(6.f, -7.f)}, col3(gold, 0.15f));
            poly(d, {ccp(6.f, -7.f), ccp(6.f, 0.f), ccp(12.f, 7.f), ccp(12.f, -7.f)}, col3(gold));
            disc(d, ccp(0.f, -2.f), 2.4f, col(230, 60, 80), 12);
            disc(d, ccp(-8.f, -2.f), 1.8f, col(80, 200, 255), 12);
            disc(d, ccp(8.f, -2.f), 1.8f, col(120, 230, 120), 12);
            (void)crown;
            break;
        }
        default: { // a rocket pointing down at the level
            poly(d, {ccp(-5.f, 10.f), ccp(5.f, 10.f), ccp(5.f, -4.f), ccp(0.f, -11.f), ccp(-5.f, -4.f)}, col(0, 0, 0));
            poly(d, {ccp(-3.6f, 9.f), ccp(3.6f, 9.f), ccp(3.6f, -3.6f), ccp(0.f, -8.8f), ccp(-3.6f, -3.6f)}, col(240, 244, 255));
            poly(d, {ccp(0.f, 9.f), ccp(3.6f, 9.f), ccp(3.6f, -3.6f), ccp(0.f, -8.8f)}, col(196, 206, 232));
            poly(d, {ccp(-5.f, 6.f), ccp(-10.f, 12.f), ccp(-5.f, 0.f)}, col(230, 60, 70));
            poly(d, {ccp(5.f, 6.f), ccp(10.f, 12.f), ccp(5.f, 0.f)}, col(230, 60, 70));
            disc(d, ccp(0.f, 1.f), 2.4f, col(90, 200, 255), 12);
            // the exhaust
            if (auto flame = CCSprite::create("fx_glow.png"_spr)) {
                flame->setColor({255, 170, 60});
                flame->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
                flame->setScale(0.35f);
                flame->setPosition({0.f, 14.f});
                fig->addChild(flame, 0);
                flame->runAction(CCRepeatForever::create(CCSequence::create(CCScaleTo::create(0.12f, 0.5f), CCScaleTo::create(0.12f, 0.3f), nullptr)));
            }
            break;
        }
    }
    // a soft glow behind it, and a gentle bob
    if (auto aura = CCSprite::create("fx_glow.png"_spr)) {
        aura->setColor(style == 3 ? ccColor3B{255, 140, 50} : gold);
        aura->setOpacity(120);
        aura->setScale(0.8f);
        aura->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
        fig->addChild(aura, 0);
    }
    fig->runAction(CCRepeatForever::create(CCSequence::create(
        CCEaseSineInOut::create(CCMoveBy::create(0.7f, ccp(0.f, 5.f))),
        CCEaseSineInOut::create(CCMoveBy::create(0.7f, ccp(0.f, -5.f))), nullptr)));
    parent->addChild(fig, 5);
}

// ---------------------------------------------------------------- goals and achievements

void goals::onBeaten(double rating, double ratingBefore, bool rankedUp) {
    // "near your tier": anything within two steps below your level, or harder
    double base = std::max(ratingBefore, levelscale::kLowest);
    bool counts = levelscale::stretch(rating) >= levelscale::stretch(base) - 2.0;
    auto mod = Mod::get();
    if (counts && !dailyDone()) {
        mod->setSavedValue<std::string>("goal.dailyDate", todayKey());
        mod->setSavedValue<int64_t>("goal.dailyTotal", mod->getSavedValue<int64_t>("goal.dailyTotal", 0) + 1);
        Notification::create("Daily goal complete!", NotificationIcon::Success)->show();
    }
    if (mod->getSavedValue<std::string>("goal.weekKey", "") != weekKey()) {
        mod->setSavedValue<std::string>("goal.weekKey", weekKey());
        mod->setSavedValue<int64_t>("goal.weekCount", 0);
    }
    if (counts) mod->setSavedValue<int64_t>("goal.weekCount", mod->getSavedValue<int64_t>("goal.weekCount", 0) + 1);
    if (rankedUp) mod->setSavedValue<int64_t>("goal.tierups", mod->getSavedValue<int64_t>("goal.tierups", 0) + 1);
    if (!weeklyDone() && (weeklyCount() >= kWeeklyTarget || rankedUp)) {
        mod->setSavedValue<std::string>("goal.weekDoneKey", weekKey());
        mod->setSavedValue<int64_t>("goal.weeklyTotal", mod->getSavedValue<int64_t>("goal.weeklyTotal", 0) + 1);
        Notification::create("Weekly goal complete!", NotificationIcon::Success)->show();
    }
    goals::check();
}

void goals::markSummit() {
    if (!Mod::get()->getSavedValue<bool>("goal.summit", false)) {
        Mod::get()->setSavedValue<bool>("goal.summit", true);
        goals::check();
    }
}

void goals::check() {
    auto mod = Mod::get();
    auto beaten = scan::beatenLevels();
    int n = static_cast<int>(beaten.size());
    bool demon = false;
    for (auto const& b : beaten) if (levelscale::isDemon(b.rating)) { demon = true; break; }
    int rank = n > 0 ? ui::rankIndex(skill::effective(skill::compute(beaten))) : -1;

    auto have = unlockedSet();
    bool changed = false;
    std::vector<std::string> notes;
    auto earn = [&](char const* id, bool ok) {
        if (!ok || have.contains(id)) return;
        have.insert(id);
        changed = true;
        for (auto const& a : kAch) {
            if (std::string(a.id) != id) continue;
            char const* kind = a.kind == kTitle ? "title" : (a.kind == kMedal ? "medal style" : "marker");
            std::string reward = a.kind == kTitle ? kTitles[a.reward] : (a.kind == kMedal ? kMedals[a.reward] : kMarkers[a.reward]);
            notes.push_back(fmt::format("Achievement: {}! New {}: {}", a.name, kind, reward));
        }
    };
    earn("first_clear", n >= 1);
    earn("ten", n >= 10);
    earn("fifty", n >= 50);
    earn("hundred", n >= 100);
    earn("two_hundred", n >= 200);
    earn("first_demon", demon);
    earn("first_tierup", mod->getSavedValue<int64_t>("goal.tierups", 0) > 0);
    earn("rank_earth", rank >= 5);
    earn("rank_light", rank >= 8);
    earn("rank_soul", rank >= 9);
    earn("rank_top", rank >= ui::rankCount() - 1);
    earn("daily_1", mod->getSavedValue<int64_t>("goal.dailyTotal", 0) >= 1);
    earn("daily_7", mod->getSavedValue<int64_t>("goal.dailyTotal", 0) >= 7);
    earn("weekly_1", mod->getSavedValue<int64_t>("goal.weeklyTotal", 0) >= 1);
    earn("summit", mod->getSavedValue<bool>("goal.summit", false));
    if (changed) saveUnlocked(have);
    if (notes.size() > 3) {
        Notification::create(fmt::format("{} achievements unlocked! See them under Goals.", notes.size()), NotificationIcon::Success)->show();
    } else {
        for (auto const& n : notes) Notification::create(n, NotificationIcon::Success)->show();
    }
}

// ---------------------------------------------------------------- the screen

namespace {

    class GoalsLayer : public CCLayer {
    protected:
        float m_W = 0.f, m_H = 0.f;
        CCLabelBMFont* m_values[3] = {nullptr, nullptr, nullptr};
        CCDrawNode* m_preview = nullptr;
        CCPoint m_previewAt;

        std::vector<int> options(Kind kind) {
            std::vector<int> out;
            if (kind == kTitle) out.push_back(-1);
            int count = kind == kTitle ? kTitleCount : (kind == kMedal ? kMedalCount : kMarkerCount);
            for (int i = 0; i < count; i++) {
                if (kind == kTitle ? rewardOwned(kTitle, i) : rewardOwned(kind, i)) out.push_back(i);
            }
            return out;
        }

        // titles are owned when an achievement gives them
        int current(Kind kind) {
            return kind == kTitle ? goals::equippedTitle() : (kind == kMedal ? goals::equippedMedal() : goals::equippedMarker());
        }

        std::string nameOf(Kind kind, int index) {
            if (kind == kTitle) return index < 0 ? "None" : kTitles[index];
            return kind == kMedal ? kMedals[index] : kMarkers[index];
        }

        void refreshValues() {
            for (int k = 0; k < 3; k++) {
                auto kind = static_cast<Kind>(k);
                std::string text = nameOf(kind, current(kind));
                m_values[k]->setString(text.c_str());
                float w = std::max(1.f, m_values[k]->getContentSize().width);
                m_values[k]->setScale(std::min(0.5f, 78.f / w));
            }
            m_preview->clear();
            int rank = std::clamp(ui::rankIndex(skill::effective(skill::compute(scan::beatenLevels()))), 0, ui::rankCount() - 1);
            goals::drawMedal(m_preview, m_previewAt, ui::rankColorFor(rank), goals::equippedMedal(), 22.f, false, rank);
        }

        bool init() {
            if (!CCLayer::init()) return false;
            this->setKeypadEnabled(true);
            auto size = CCDirector::get()->getWinSize();
            m_W = size.width;
            m_H = size.height;
            ui::addFrame(this);
            ui::addBackButton(this, menu_selector(GoalsLayer::onBack));

            auto title = CCLabelBMFont::create("Goals and rewards", "bigFont.fnt");
            title->setScale(0.6f);
            title->setPosition({m_W / 2.f, m_H - 22.f});
            this->addChild(title, 3);

            // ---- left column: today, this week, and what you have equipped
            float lw = 262.f, lx = 16.f + lw / 2.f;
            auto panelL = CCScale9Sprite::create("square02b_001.png");
            panelL->setContentSize({lw, m_H - 76.f});
            panelL->setColor({0, 0, 0});
            panelL->setOpacity(110);
            panelL->setPosition({lx, 28.f + (m_H - 76.f) / 2.f});
            this->addChild(panelL, 1);
            float left = 16.f;
            float y = m_H - 62.f;

            auto section = [&](char const* text, float yy) {
                auto l = CCLabelBMFont::create(text, "goldFont.fnt");
                l->setAnchorPoint({0.f, 0.5f});
                l->setScale(0.45f);
                l->setPosition({left + 12.f, yy});
                this->addChild(l, 3);
            };
            auto line = [&](std::string const& text, float yy, ccColor3B color, float scale) {
                auto l = ui::fitLabel(text, "chatFont.fnt", scale, lw - 24.f);
                l->setAnchorPoint({0.f, 0.5f});
                l->setColor(color);
                l->setPosition({left + 12.f, yy});
                this->addChild(l, 3);
            };

            section("TODAY", y);
            bool dd = dailyDone();
            line("Beat 1 rated level near your tier", y - 15.f, {225, 232, 245}, 0.78f);
            line(dd ? "Done! Come back tomorrow." : "Not done yet", y - 30.f, dd ? ccColor3B{130, 255, 110} : ccColor3B{255, 214, 90}, 0.78f);

            y -= 56.f;
            section("THIS WEEK", y);
            int wc = std::min(weeklyCount(), kWeeklyTarget);
            bool wd = weeklyDone();
            line(fmt::format("Beat {} levels near your tier, or climb a rank", kWeeklyTarget), y - 15.f, {225, 232, 245}, 0.78f);
            auto bar = ui::makeBar(150.f, wd ? ccColor3B{130, 255, 110} : ccColor3B{255, 200, 60});
            bar.node->setPosition({left + 12.f, y - 34.f});
            ui::setBar(bar, wd ? 1.f : static_cast<float>(wc) / static_cast<float>(kWeeklyTarget));
            this->addChild(bar.node, 3);
            auto count = CCLabelBMFont::create(wd ? "DONE" : fmt::format("{}/{}", wc, kWeeklyTarget).c_str(), "goldFont.fnt");
            count->setAnchorPoint({0.f, 0.5f});
            count->setScale(0.45f);
            count->setPosition({left + 170.f, y - 32.f});
            this->addChild(count, 3);

            y -= 66.f;
            section("EQUIPPED", y);
            auto menu = CCMenu::create();
            menu->setPosition({0.f, 0.f});
            menu->setZOrder(4);
            char const* labels[3] = {"Title", "Medal", "Marker"};
            for (int k = 0; k < 3; k++) {
                float ry = y - 24.f - 26.f * static_cast<float>(k);
                auto lab = CCLabelBMFont::create(labels[k], "goldFont.fnt");
                lab->setAnchorPoint({0.f, 0.5f});
                lab->setScale(0.4f);
                lab->setPosition({left + 12.f, ry});
                this->addChild(lab, 3);

                auto leftSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
                leftSpr->setScale(0.5f);
                auto lb = CCMenuItemSpriteExtra::create(leftSpr, this, menu_selector(GoalsLayer::onStep));
                lb->setTag(k * 2);
                lb->setPosition({left + 78.f, ry});
                menu->addChild(lb);
                auto rightSpr = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
                rightSpr->setScale(0.5f);
                rightSpr->setFlipX(true);
                auto rb = CCMenuItemSpriteExtra::create(rightSpr, this, menu_selector(GoalsLayer::onStep));
                rb->setTag(k * 2 + 1);
                rb->setPosition({left + 176.f, ry});
                menu->addChild(rb);

                m_values[k] = CCLabelBMFont::create("", "bigFont.fnt");
                m_values[k]->setPosition({left + 127.f, ry});
                this->addChild(m_values[k], 3);
            }
            this->addChild(menu);
            m_previewAt = ccp(left + 224.f, y - 50.f);
            m_preview = CCDrawNode::create();
            this->addChild(m_preview, 3);
            this->refreshValues();

            // ---- right column: the achievements
            auto have = unlockedSet();
            float rx = 16.f + lw + 12.f, rw = m_W - rx - 16.f;
            auto head = CCLabelBMFont::create(fmt::format("ACHIEVEMENTS  {}/{}", have.size(), kAchCount).c_str(), "goldFont.fnt");
            head->setAnchorPoint({0.f, 0.5f});
            head->setScale(0.5f);
            head->setPosition({rx, m_H - 48.f});
            this->addChild(head, 3);

            float listH = m_H - 76.f - 20.f;
            auto panelR = CCScale9Sprite::create("square02b_001.png");
            panelR->setContentSize({rw, listH});
            panelR->setColor({0, 0, 0});
            panelR->setOpacity(110);
            panelR->setPosition({rx + rw / 2.f, 28.f + listH / 2.f});
            this->addChild(panelR, 1);

            float rowH = 34.f;
            auto scroll = ScrollLayer::create(CCSize{rw - 8.f, listH - 8.f});
            scroll->setPosition({rx + 4.f, 32.f});
            float total = std::max(listH - 8.f, rowH * static_cast<float>(kAchCount));
            scroll->m_contentLayer->setContentSize({rw - 8.f, total});
            auto art = CCNode::create();
            scroll->m_contentLayer->addChild(art);
            for (int i = 0; i < kAchCount; i++) {
                auto const& a = kAch[i];
                bool got = have.contains(a.id);
                float ay = total - rowH * (static_cast<float>(i) + 0.5f);
                auto strip = CCScale9Sprite::create("square02b_001.png");
                strip->setContentSize({rw - 14.f, rowH - 4.f});
                strip->setColor(got ? ccColor3B{40, 84, 50} : ccColor3B{24, 34, 78});
                strip->setOpacity(160);
                strip->setPosition({(rw - 8.f) / 2.f, ay});
                art->addChild(strip);

                auto dot = CCDrawNode::create();
                disc(dot, ccp(15.f, ay), 8.f, col(0, 0, 0), 18);
                disc(dot, ccp(15.f, ay), 6.5f, got ? col(255, 214, 70) : col(100, 108, 130), 18);
                art->addChild(dot);

                auto name = ui::fitLabel(a.name, "bigFont.fnt", 0.36f, rw - 120.f);
                name->setAnchorPoint({0.f, 0.5f});
                name->setPosition({30.f, ay + 6.f});
                if (!got) name->setColor({190, 196, 214});
                art->addChild(name);
                auto text = ui::fitLabel(a.text, "chatFont.fnt", 0.55f, rw - 120.f);
                text->setAnchorPoint({0.f, 0.5f});
                text->setColor({205, 212, 232});
                text->setPosition({30.f, ay - 7.f});
                art->addChild(text);

                std::string reward = std::string(a.kind == kTitle ? "Title: " : (a.kind == kMedal ? "Medal: " : "Marker: "))
                    + (a.kind == kTitle ? kTitles[a.reward] : (a.kind == kMedal ? kMedals[a.reward] : kMarkers[a.reward]));
                auto rl = ui::fitLabel(reward, "goldFont.fnt", 0.36f, 84.f);
                rl->setAnchorPoint({1.f, 0.5f});
                rl->setPosition({rw - 18.f, ay});
                if (!got) rl->setOpacity(150);
                art->addChild(rl);
            }
            this->addChild(scroll, 3);
            scroll->scrollToTop();
            return true;
        }

    public:
        static GoalsLayer* create() {
            auto ret = new GoalsLayer();
            if (ret->init()) {
                ret->autorelease();
                return ret;
            }
            delete ret;
            return nullptr;
        }

        void onBack(CCObject*) { this->keyBackClicked(); }
        void keyBackClicked() override { ui::popLayer(); }

        void onStep(CCObject* sender) {
            int tag = static_cast<CCNode*>(sender)->getTag();
            auto kind = static_cast<Kind>(tag / 2);
            int dir = (tag % 2 == 0) ? -1 : 1;
            auto list = this->options(kind);
            if (list.empty()) return;
            int cur = this->current(kind);
            size_t at = 0;
            for (size_t i = 0; i < list.size(); i++) if (list[i] == cur) at = i;
            at = (at + list.size() + static_cast<size_t>(dir + static_cast<int>(list.size()))) % list.size();
            int pick = list[at];
            char const* key = kind == kTitle ? "equip.title" : (kind == kMedal ? "equip.medal" : "equip.marker");
            Mod::get()->setSavedValue<int64_t>(key, pick);
            this->refreshValues();
        }
    };

}

void goals::showScreen() {
    goals::check();
    if (auto layer = GoalsLayer::create()) ui::pushLayer(layer);
}
