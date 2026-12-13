#include "Flows.hpp"
#include "Builder.hpp"
#include "DemonList.hpp"
#include "GdFetch.hpp"
#include "Scan.hpp"
#include "Saved.hpp"
#include "Sheet.hpp"
#include "Types.hpp"
#include "Ui.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <memory>
#include <set>

using namespace geode::prelude;

namespace {
    double currentSkill() {
        auto sk = skill::compute(scan::beatenLevels());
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
    int v = Mod::get()->getSavedValue<int>("trail.custom-length", 0);
    return v <= 0 ? 0 : std::clamp(v, 3, 25);
}

double flows::savedStart() {
    double v = Mod::get()->getSavedValue<double>("trail.custom-start", 0.0);
    return v < levelscale::kLowest ? 0.0 : v;
}

void flows::saveStart(double rating) {
    Mod::get()->setSavedValue<double>("trail.custom-start", rating < levelscale::kLowest ? 0.0 : rating);
}

void flows::saveLength(int length) {
    Mod::get()->setSavedValue<int>("trail.custom-length", length <= 0 ? 0 : std::clamp(length, 3, 25));
}

namespace {

    // Your Trail warms up first: it starts in the middle of the rank below yours
    // (a Medium Demon starts on an Easy Demon).
    double startFor(double skillNow) {
        if (skillNow <= 0.0) return levelscale::kLowest;
        auto where = Mod::get()->getSettingValue<std::string>("your-trail-start");
        if (where == "At your level") return std::max(levelscale::kLowest, skillNow);
        if (where == "From the bottom") return levelscale::kLowest;
        int rank = ui::rankIndex(skillNow);
        if (rank <= 0) return levelscale::kLowest;
        double lo = ui::rankFrom(rank - 1), hi = ui::rankFrom(rank);
        return std::max(levelscale::kLowest, lo + 0.3 * (hi - lo));
    }

    // Is a kept "Your Trail" still worth climbing?
    bool stillGood(Trail const& t, double skillNow) {
        if (t.levels.size() < 5) return false;
        auto gsm = GameStatsManager::sharedState();
        // a trail built for a different length than the setting asks for is replaced (older trails have no mark at all)
        int wanted = static_cast<int>(std::clamp<int64_t>(Mod::get()->getSettingValue<int64_t>("your-trail-length"), 30, 150));
        if (Mod::get()->getSavedValue<int>("yours.builtLength", 0) != wanted) return false;
        for (size_t i = 0; i < t.levels.size(); i++) {
            auto const& l = t.levels[i];
            bool done = (gsm && gsm->hasCompletedOnlineLevel(l.id)) || saved::isSkipped(l.id);
            if (done) continue;
            // the first level you haven't beaten: is it still a sensible next step?
            double z = levelscale::stretch(l.rating);
            if (z < levelscale::stretch(startFor(skillNow)) - 2.0) return false;
            // a trail you haven't started that opens far above your level gets replaced
            if (i == 0 && z > levelscale::stretch(std::max(skillNow, levelscale::kLowest)) + 1.0) return false;
            return true;
        }
        return false; // everything is beaten: time for a new one
    }

    void finishYours(Trail trail, flows::Done done) {
        trail.title = "Your Trail";
        saved::storeYours(trail);
        Mod::get()->setSavedValue<int>("yours.builtLength",
            static_cast<int>(std::clamp<int64_t>(Mod::get()->getSettingValue<int64_t>("your-trail-length"), 30, 150)));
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

    std::set<int> avoidIds;
    // a new trail replaces the old one completely: none of its levels come back,
    
    if (auto old = saved::loadYours()) {
        std::vector<int> ids;
        for (auto const& l : old->levels) ids.push_back(l.id);
        avoidIds.insert(ids.begin(), ids.end());
        builder::avoidNext(std::move(ids));
    }

    // new players begin at the bottom (2 stars); everyone else a rank below their own
    double from = startFor(s);

    sheet::load([from, s, avoidIds, done = std::move(done)](sheet::Result result) mutable {
        if (!result.table) {
            done(failure(result.error));
            return;
        }
        auto table = result.table;
        // the summit is a Demon List level near the bottom of the list (#90 to #150), never harder, picked to be a good
        // step above where you are now
        demonlist::load([from, s, table, avoidIds, done = std::move(done)](std::shared_ptr<demonlist::Table> list) mutable {
        std::vector<std::pair<double, int>> pool; // tier, id
        for (auto const& [id, row] : *table) {
            if (avoidIds.contains(id) || row.tier < 8.0) continue;
            if (list) {
                auto it = list->find(id);
                if (it == list->end() || it->second < 90 || it->second > 150) continue;
            } else if (row.tier > 24.0) {
                continue; // no list to ask: stay at a comparable difficulty
            }
            pool.push_back({row.tier, id});
        }
        if (pool.empty()) {
            done(failure("Couldn't work out a goal for Your Trail. Try again in a moment."));
            return;
        }
        double skillTier = s > levelscale::kDemonBase ? levelscale::tierOf(s) : 0.0;
        double lowest = 1e9, highest = 0.0;
        for (auto const& p : pool) { lowest = std::min(lowest, p.first); highest = std::max(highest, p.first); }
        double wantTier = std::clamp(skillTier + 6.0, lowest, highest);
        auto stats = GameStatsManager::sharedState();
        std::vector<std::pair<double, int>> scored;
        for (auto const& p : pool) {
            double score = std::abs(p.first - wantTier);
            if (stats && stats->hasCompletedOnlineLevel(p.second)) score += 4.0;
            scored.push_back({score, p.second});
        }
        size_t keep = std::min<size_t>(scored.size(), 10);
        std::partial_sort(scored.begin(), scored.begin() + static_cast<std::ptrdiff_t>(keep), scored.end());
        std::vector<int> ids;
        for (size_t i = 0; i < keep; i++) ids.push_back(scored[i].second);

        gdfetch::run(ids, [from, ids, table, avoidIds, done = std::move(done)](bool ok, gdfetch::Result info) mutable {
            std::optional<TrailLevel> summit;
            if (ok) {
                // best first: the closest match that is a classic, single-player demon
                for (int id : ids) {
                    auto it = info.find(id);
                    if (it == info.end() || avoidIds.contains(id)) continue;
                    auto const& g = it->second;
                    if (!g.demon || g.platformer || g.twoPlayer) continue;
                    TrailLevel t;
                    t.id = id;
                    t.name = g.name.empty() ? fmt::format("Level {}", id) : g.name;
                    t.creator = g.creator.empty() ? std::string("-") : g.creator;
                    t.rating = levelscale::demonRating(table->at(id).tier);
                    summit = std::move(t);
                    break;
                }
            }
            double to = summit ? summit->rating : levelscale::demonRating(20.0);
            double start = std::max(levelscale::kLowest, std::min(from, to - 3.0));

            int length = static_cast<int>(std::clamp<int64_t>(Mod::get()->getSettingValue<int64_t>("your-trail-length"), 30, 150));
            // a long trail: the extra levels are filled in as quickly as the game's servers allow
            builder::ladder(start, to, length, summit, "Your Trail",
                [done = std::move(done)](bool ok, Trail trail, std::string error) mutable {
                    if (!ok) {
                        done(failure(error));
                        return;
                    }
                    finishYours(std::move(trail), std::move(done));
                });
        });
        }); // demonlist::load
    });
}

void flows::customFor(TrailLevel target, int length, Done done) {
    double s = currentSkill();
    if (length <= 0) {
        // automatic: the further the goal is above your level, the more levels of preparation
        double base = flows::savedStart() > 0.0 ? flows::savedStart() : s;
        double gap = levelscale::stretch(target.rating) - (base > 0.0 ? levelscale::stretch(base) : levelscale::stretch(levelscale::kLowest));
        length = 3 + static_cast<int>(std::lround(std::max(0.0, gap) * 1.1));
    }
    length = std::clamp(length, 3, 25);
    // work on the stretched scale, so the star levels and the demons are measured the same way
    double zMin = levelscale::stretch(levelscale::kLowest);
    double zTarget = levelscale::stretch(target.rating);
    double zSkill = s > 0.0 ? levelscale::stretch(s) : zMin;
    double zFrom;
    double chosen = flows::savedStart();
    if (chosen > 0.0) {
        // you picked how hard the first level is: the trail climbs steadily from there to the goal
        zFrom = levelscale::stretch(chosen);
        zFrom = std::max(zMin, std::min(zFrom, zTarget - 0.5));
    } else {
        // begin a little below your level, so the first level is an easy warm-up and never a stretch
        if (zSkill < zTarget - 1.0) zFrom = zSkill - 0.8;
        else zFrom = zTarget - std::max(2.0, (zTarget - zMin) * 0.5);
        zFrom = std::max(zMin, std::min(zFrom, zTarget - 1.0));
    }
    double from = levelscale::unstretch(zFrom);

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
        done(failure("Type the level ID first (numbers only)."));
        return;
    }
    int id = std::stoi(text);

    sheet::load([id, length, done = std::move(done)](sheet::Result result) mutable {
        if (!result.table) {
            done(failure(result.error));
            return;
        }
        auto it = result.table->find(id);
        bool onSheet = it != result.table->end();
        double tier = onSheet ? it->second.tier : 0.0;

        gdfetch::run({id}, [id, tier, onSheet, length, done = std::move(done)](bool ok, gdfetch::Result info) mutable {
            if (!ok) {
                done(failure("Geometry Dash's servers didn't answer. Try again in a moment."));
                return;
            }
            auto found = info.find(id);
            if (found == info.end()) {
                done(failure("Geometry Dash couldn't find that level. Is the ID right?"));
                return;
            }
            auto const& g = found->second;
            if (g.platformer) {
                done(failure("That's a platformer. Trails only use classic levels."));
                return;
            }
            if (g.twoPlayer) {
                done(failure("That's a 2-player level. Trails only use 1-player levels."));
                return;
            }
            double rating;
            if (g.demon) {
                if (!onSheet) {
                    done(failure("That demon isn't on the GDDL list yet, so I can't tell how hard it is. Try another one."));
                    return;
                }
                rating = levelscale::demonRating(tier);
            } else if (g.autoLevel) {
                done(failure("That's an auto level. Trails only use levels with 2 or more stars."));
                return;
            } else if (g.stars >= 2 && g.stars <= 9) {
                rating = static_cast<double>(g.stars);
            } else {
                done(failure("That level isn't rated (it has no stars), so it can't be on a trail."));
                return;
            }
            TrailLevel target;
            target.id = id;
            target.name = g.name.empty() ? fmt::format("Level {}", id) : g.name;
            target.creator = g.creator.empty() ? std::string("-") : g.creator;
            target.rating = rating;
            customFor(std::move(target), length, std::move(done));
        });
    });
}
