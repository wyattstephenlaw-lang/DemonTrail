#include "Similar.hpp"
#include "Sheet.hpp"
#include "Ui.hpp"
#include <Geode/Geode.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace {

    // GDDL's "skillset" tags, numbered the way the site numbers them
    constexpr char const* kTagNames[] = {
        "Any", "Cube", "Ship", "Ball", "UFO", "Wave", "Robot", "Spider", "Nerve Control", "Memory", "Learny", "Duals",
        "Chokepoints", "High CPS", "Timings", "Flow", "Overall", "Gimmicky", "Fast-Paced", "Slow-Paced", "Swing",
    };
    constexpr int kTagCount = static_cast<int>(std::size(kTagNames));

    std::string tagName(int id) { return id > 0 && id < kTagCount ? kTagNames[id] : "Mixed"; }

    void openIds(std::vector<int> const& ids) {
        std::vector<std::string> strs;
        for (size_t i = 0; i < ids.size() && i < 10; i++) strs.push_back(std::to_string(ids[i]));
        auto search = GJSearchObject::create(SearchType::Type19, string::join(strs, ","));
        CCDirector::get()->pushScene(CCTransitionFade::create(0.5f, LevelBrowserLayer::scene(search)));
    }

    bool sceneBusy() { return typeinfo_cast<CCTransitionScene*>(CCDirector::get()->getRunningScene()) != nullptr; }

    // The fallback: the game's own search, same difficulty and same length, the best liked first.
    void openByDifficulty(int stars, bool demon, int length, int tier) {
        std::string diff = "-";
        int demonFilter = 0;
        if (demon) {
            diff = "-2";
            demonFilter = tier <= 5 ? 1 : tier <= 10 ? 2 : tier <= 15 ? 3 : tier <= 20 ? 4 : 5;
        } else if (stars <= 2) diff = "1";
        else if (stars == 3) diff = "2";
        else if (stars <= 5) diff = "3";
        else if (stars <= 7) diff = "4";
        else diff = "5";
        std::string len = (length >= 0 && length <= 4) ? std::to_string(length) : "-";
        auto search = GJSearchObject::create(
            SearchType::MostLiked, "", diff, len, 0, !demon, false, false, 0, false, false, false, false, false, false,
            false, false, false, false, demonFilter, 0, 0);
        CCDirector::get()->pushScene(CCTransitionFade::create(0.5f, LevelBrowserLayer::scene(search)));
    }

    void getJson(std::string url, std::function<void(bool ok, matjson::Value data)> done) {
        web::WebRequest req;
        req.userAgent("LevelTrails/1.0 (Geode mod)");
        req.timeout(asp::Duration::fromSecs(15));
        async::spawn(req.get(url), [done = std::move(done)](web::WebResponse res) {
            if (!res.ok()) { done(false, matjson::Value()); return; }
            auto parsed = matjson::parse(res.string().unwrapOr(std::string()));
            if (!parsed.isOk()) { done(false, matjson::Value()); return; }
            done(true, parsed.unwrap());
        });
    }

    struct State {
        int id = 0, stars = 0, length = -1;
        bool demon = false;
        double tier = 10.0;
        std::vector<int> tags;      // this level's strongest tags, best first
        std::vector<int> found;     // similar levels so far
        Ref<LoadingCircle> circle;
    };

    void finish(std::shared_ptr<State> st) {
        st->circle->fadeAndRemove();
        if (sceneBusy()) return;
        if (st->found.empty()) {
            Notification::create("No close match found, showing levels of the same difficulty and length", NotificationIcon::Warning)->show();
            openByDifficulty(st->stars, st->demon, st->length, static_cast<int>(std::lround(st->tier)));
            return;
        }
        std::string what;
        for (size_t i = 0; i < st->tags.size() && i < 2; i++) what += (i ? ", " : "") + tagName(st->tags[i]);
        Notification::create(fmt::format("Similar to this level: {} at about tier {}", what.empty() ? "same difficulty" : what, static_cast<int>(std::lround(st->tier))),
                             NotificationIcon::Success)->show();
        openIds(st->found);
    }

    void addResults(std::shared_ptr<State> st, matjson::Value data, double window) {
        auto list = data["data"].asArray();
        if (!list.isOk()) return;
        for (auto item : list.unwrap()) {
            int id = static_cast<int>(item["id"].asInt().unwrapOr(0));
            double rating = item["rating"].asDouble().unwrapOr(-1.0);
            if (id <= 0 || id == st->id) continue;
            if (rating > 0.0 && std::abs(rating - st->tier) > window) continue;
            if (std::find(st->found.begin(), st->found.end(), id) != st->found.end()) continue;
            st->found.push_back(id);
        }
    }

    // GDDL's search: levels with this skillset, near this tier, the most enjoyed first
    std::string searchUrl(std::shared_ptr<State> st, char const* param, int tag, double window) {
        int lo = std::max(1, static_cast<int>(std::floor(st->tier - window)));
        int hi = static_cast<int>(std::ceil(st->tier + window));
        return fmt::format("https://gdladder.com/api/levels?page=0&limit=25&{}={}&minRating={}&maxRating={}&sort=enjoyment&sortDirection=desc",
                           param, tag, lo, hi);
    }

    void widerSearch(std::shared_ptr<State> st) {
        if (st->found.size() >= 6 || st->tags.empty()) { finish(st); return; }
        getJson(searchUrl(st, "hasSkillset", st->tags[0], 3.0), [st](bool ok, matjson::Value data) {
            if (ok) addResults(st, data, 3.0);
            finish(st);
        });
    }

    void tagSearch(std::shared_ptr<State> st) {
        if (st->tags.empty()) { finish(st); return; }
        getJson(searchUrl(st, "topTagID", st->tags[0], 2.0), [st](bool ok, matjson::Value data) {
            if (ok) addResults(st, data, 2.0);
            widerSearch(st);
        });
    }

    void demonFlow(std::shared_ptr<State> st) {
        getJson(fmt::format("https://gdladder.com/api/levels/{}/tags", st->id), [st](bool ok, matjson::Value data) {
            if (ok) {
                auto list = data.asArray();
                if (list.isOk()) {
                    std::vector<std::pair<int, int>> tags; // votes, id
                    for (auto item : list.unwrap()) {
                        int tag = static_cast<int>(item["TagID"].asInt().unwrapOr(0));
                        int votes = static_cast<int>(item["ReactCount"].asInt().unwrapOr(0));
                        if (tag > 0) tags.push_back({votes, tag});
                    }
                    std::sort(tags.begin(), tags.end(), [](auto const& a, auto const& b) { return a.first > b.first; });
                    for (auto const& t : tags) st->tags.push_back(t.second);
                }
            }
            tagSearch(st);
        });
    }

}

void similar::open(GJGameLevel* level) {
    if (!level) return;
    if (level->isPlatformer()) {
        Notification::create("Similar levels works for classic levels.", NotificationIcon::Warning)->show();
        return;
    }
    auto st = std::make_shared<State>();
    st->id = level->m_levelID.value();
    st->stars = level->m_stars.value();
    st->length = level->m_levelLength;
    st->demon = level->m_demon.value() != 0;
    if (!st->demon && st->stars < 2) {
        Notification::create("Similar levels needs a rated level (2 or more stars).", NotificationIcon::Warning)->show();
        return;
    }
    st->circle = ui::busy(nullptr);
    if (!st->demon) {
        // star levels have no skill tags, so: the same difficulty and length, best liked first
        st->circle->fadeAndRemove();
        openByDifficulty(st->stars, false, st->length, 0);
        return;
    }
    sheet::load([st](sheet::Result result) {
        if (result.table) {
            auto it = result.table->find(st->id);
            if (it != result.table->end()) st->tier = it->second.tier;
        }
        demonFlow(st);
    });
}
