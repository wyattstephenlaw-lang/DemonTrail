#include "Flows.hpp"
#include "Builder.hpp"
#include "GdFetch.hpp"
#include "Scan.hpp"
#include "Saved.hpp"
#include "Sheet.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <memory>

using namespace geode::prelude;

namespace {
    double currentSkill() {
        auto sk = skill::compute(scan::beatenDemons());
        return skill::effective(sk);
    }

    bool allDigits(std::string const& s) {
        return !s.empty() && s.size() <= 9 &&
            std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
    }

    std::string trim(std::string const& s) {
        auto b = s.find_first_not_of(" \t\r\n");
        if (b == std::string::npos) return "";
        auto e = s.find_last_not_of(" \t\r\n");
        return s.substr(b, e - b + 1);
    }

    flows::Outcome failure(std::string message) {
        flows::Outcome out;
        out.error = std::move(message);
        return out;
    }

}

int flows::savedLength() {
    int v = Mod::get()->getSavedValue<int>("trail.length", 10);
    return std::clamp(v, 3, 25);
}

void flows::saveLength(int length) {
    Mod::get()->setSavedValue<int>("trail.length", std::clamp(length, 3, 25));
}

namespace {
    constexpr int kYourLength = 30;

    // Is a kept "Your Trail" still worth climbing?
    bool stillGood(Trail const& t, double skillNow) {
        if (t.levels.size() < 5) return false;
        auto gsm = GameStatsManager::sharedState();
        for (auto const& l : t.levels) {
            bool done = gsm && gsm->hasCompletedOnlineLevel(l.id);
            if (done) continue;
            // the first level you haven't beaten: is it still a sensible next step?
            return l.rating >= skillNow - 4.0;
        }
        return false; // everything is beaten: time for a new one
    }

    void finishYours(Trail trail, flows::Done done) {
        trail.title = "Your Trail";
        saved::storeYours(trail);
        flows::Outcome out;
        out.ok = true;
        out.trail = std::move(trail);
        done(std::move(out));
    }
}

void flows::yourTrail(Done done, bool fresh) {
    double s = currentSkill();
    if (!fresh) {
        if (auto kept = saved::loadYours(); kept && stillGood(*kept, s)) {
            Outcome out;
            out.ok = true;
            out.trail = std::move(*kept);
            done(std::move(out));
            return;
        }
    }

    double from = s > 0.0 ? s : 1.0;

    sheet::load([from, done = std::move(done)](sheet::Result result) mutable {
        if (!result.table) {
            done(failure(result.error));
            return;
        }
        // the summit is the hardest demon on the list that is a normal classic level
        std::vector<std::pair<double, int>> top;
        for (auto const& [id, row] : *result.table) top.push_back({row.tier, id});
        size_t keep = std::min<size_t>(top.size(), 8);
        std::partial_sort(top.begin(), top.begin() + static_cast<std::ptrdiff_t>(keep), top.end(),
            [](auto const& a, auto const& b) { return a.first > b.first; });
        std::vector<int> ids;
        for (size_t i = 0; i < keep; i++) ids.push_back(top[i].second);
        auto table = result.table;

        gdfetch::run(ids, [from, ids, table, done = std::move(done)](bool ok, gdfetch::Result info) mutable {
            std::optional<TrailLevel> summit;
            if (ok) {
                // best first: the hardest one that is a classic, single-player demon
                std::vector<int> byTier = ids;
                std::stable_sort(byTier.begin(), byTier.end(), [&](int a, int b) {
                    return table->at(a).tier > table->at(b).tier;
                });
                for (int id : byTier) {
                    auto it = info.find(id);
                    if (it == info.end()) continue;
                    auto const& g = it->second;
                    if (!g.demon || g.platformer || g.twoPlayer) continue;
                    TrailLevel t;
                    t.id = id;
                    t.name = g.name.empty() ? fmt::format("Level {}", id) : g.name;
                    t.creator = g.creator.empty() ? std::string("-") : g.creator;
                    t.rating = table->at(id).tier;
                    summit = std::move(t);
                    break;
                }
            }
            double to = summit ? summit->rating : 39.0;
            double start = std::min(from, to - 3.0);

            builder::ladder(start, to, kYourLength, summit, "Your Trail",
                [done = std::move(done)](bool ok, Trail trail, std::string error) mutable {
                    if (!ok) {
                        done(failure(error));
                        return;
                    }
                    finishYours(std::move(trail), std::move(done));
                });
        });
    });
}

void flows::customFor(TrailLevel target, int length, Done done) {
    length = std::clamp(length, 3, 25);
    double s = currentSkill();
    double from;
    // begin a little below your level, so the first level is an easy warm-up and never a stretch
    if (s > 0.0 && s < target.rating - 1.0) from = std::max(1.0, s - 0.8);
    else if (s > 0.0) from = std::max(1.0, std::min(s, target.rating * 0.5) - 0.8);
    else from = 1.0;
    from = std::min(from, std::max(1.0, target.rating - 1.5));

    std::string title = fmt::format("{} Trail", target.name);
    builder::ladder(from, target.rating, length, target, title,
        [done = std::move(done)](bool ok, Trail trail, std::string error) {
            Outcome out;
            out.ok = ok;
            out.custom = true;
            out.trail = std::move(trail);
            out.error = std::move(error);
            done(std::move(out));
        });
}

void flows::customFromText(std::string text, int length, Done done) {
    text = trim(text);
    if (!allDigits(text)) {
        done(failure("Type the level ID of the demon first (numbers only)."));
        return;
    }
    int id = std::stoi(text);

    sheet::load([id, length, done = std::move(done)](sheet::Result result) mutable {
        if (!result.table) {
            done(failure(result.error));
            return;
        }
        auto it = result.table->find(id);
        if (it == result.table->end()) {
            done(failure("That level isn't on the GDDL list. It has to be a rated classic demon, so check the ID."));
            return;
        }
        double tier = it->second.tier;

        gdfetch::run({id}, [id, tier, length, done = std::move(done)](bool ok, gdfetch::Result info) mutable {
            if (!ok) {
                done(failure("Geometry Dash's servers didn't answer. Try again in a moment."));
                return;
            }
            auto found = info.find(id);
            if (found == info.end()) {
                done(failure("Geometry Dash couldn't find that level. Is the ID right?"));
                return;
            }
            if (found->second.platformer) {
                done(failure("That's a platformer demon. Trails only use classic demons."));
                return;
            }
            TrailLevel target;
            target.id = id;
            target.name = found->second.name.empty() ? fmt::format("Level {}", id) : found->second.name;
            target.creator = found->second.creator.empty() ? std::string("-") : found->second.creator;
            target.rating = tier;
            customFor(std::move(target), length, std::move(done));
        });
    });
}
