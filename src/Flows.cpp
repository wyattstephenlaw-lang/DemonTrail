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
    // Raise this number to make every player's Your Trail rebuild once (their progress starts over).
    constexpr int kYoursVersion = 2;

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
        // trails made by an older version of the mod are replaced once
        if (Mod::get()->getSavedValue<int>("yours.version", 0) != kYoursVersion) return false;
        auto gsm = GameStatsManager::sharedState();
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
        Mod::get()->setSavedValue<int>("yours.version", kYoursVersion);
        flows::Outcome out;
        out.ok = true;
        out.trail = std::move(trail);
        done(std::move(out));
    }

    // The tier a level at this Demon List position usually has: the middle one of the levels around it.
    double tierAround(sheet::Table const& table, demonlist::Table const& list, int pos) {
        std::vector<double> tiers;
        for (auto const& [id, p] : list) {
            if (std::abs(p - pos) > 8) continue;
            auto it = table.find(id);
            if (it != table.end()) tiers.push_back(it->second.tier);
        }
        if (tiers.empty()) return std::clamp(36.0 - 0.045 * pos, 21.0, 36.0);
        std::sort(tiers.begin(), tiers.end());
        return tiers[tiers.size() / 2];
    }

    // Where the Extreme Demons start on the Demon List (about tier 21): near #300 in most years.
    int extremesBegin(sheet::Table const& table, demonlist::Table const& list) {
        for (int pos = 500; pos >= 200; pos -= 10) {
            if (tierAround(table, list, pos) >= 21.0 && tierAround(table, list, pos - 20) >= 21.0) return pos;
        }
        return 300;
    }

    // Everything Your Trail needs, from `start` up to (not including) the castle:
    //  - new players: 3 or more levels of each star difficulty (Easy, Normal, Hard, Harder, Insane)
    //  - about 10 levels of each demon type (Easy, Medium, Hard, Insane)
    //  - Extreme Demons by their place on the Demon List: 4 for every 100 places down to #100,
    //    then one every 4 places down to #50, and one every 3 places to the top
    // Parts below `start` are left out.
    std::vector<builder::Slot> yourSlots(double start, sheet::Table const& table, demonlist::Table const* list) {
        std::vector<builder::Slot> slots;

        if (start < levelscale::kDemonBase) {
            static constexpr double kStars[] = {2, 2, 2, 3, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9};
            for (double r : kStars) {
                if (r >= start - 0.01) slots.push_back({r, 0});
            }
        }

        double startTier = start >= levelscale::kDemonBase ? levelscale::tierOf(start) : 0.0;
        struct Kind { double lo, hi; };
        for (Kind k : {Kind{1.0, 5.0}, Kind{6.0, 10.0}, Kind{11.0, 15.0}, Kind{16.0, 20.5}}) {
            if (k.hi < startTier) continue;
            double lo = std::max(k.lo, startTier);
            double share = (k.hi - lo) / (k.hi - k.lo);
            int count = share >= 0.5 ? 10 : 5;
            for (int i = 0; i < count; i++) {
                double tier = lo + (k.hi - lo) * i / (count - 1);
                slots.push_back({levelscale::demonRating(tier), 0});
            }
        }

        auto addPos = [&](int pos) {
            double rating = levelscale::demonRating(tierAround(table, *list, pos));
            if (rating < start - 0.01) return;
            slots.push_back({rating, pos});
        };
        if (list) {
            int from = extremesBegin(table, *list);
            for (int hi = from; hi > 100; hi -= 100) {
                int lo = std::max(100, hi - 100);
                int width = hi - lo;
                int count = width >= 60 ? 4 : 2;
                for (int k = 0; k < count; k++) addPos(hi - width * (2 * k + 1) / (2 * count));
            }
            for (int pos = 100; pos >= 52; pos -= 4) addPos(pos);
            for (int pos = 50; pos >= 5; pos -= 3) addPos(pos);
            addPos(3);
        } else {
            // no Demon List to ask: the Extreme Demons are spread over the hardest tiers
            for (int i = 0; i < 30; i++) {
                double rating = levelscale::demonRating(21.0 + 17.0 * i / 29.0);
                if (rating >= start - 0.01) slots.push_back({rating, 0});
            }
        }
        return slots;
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

    // asking for a new trail replaces the old one completely: none of its levels come back
    // (a trail from an older version of the mod is just rebuilt, and may reuse its levels)
    std::set<int> avoidIds;
    if (fresh && Mod::get()->getSavedValue<int>("yours.version", 0) == kYoursVersion) {
        if (auto old = saved::loadYours()) {
            for (auto const& l : old->levels) avoidIds.insert(l.id);
        }
    }

    // new players begin at the bottom (2 stars); everyone else a rank below their own
    double from = startFor(s);

    sheet::load([from, avoidIds, done = std::move(done)](sheet::Result result) mutable {
        if (!result.table) {
            done(failure(result.error));
            return;
        }
        auto table = result.table;
        demonlist::load([from, table, avoidIds, done = std::move(done)](std::shared_ptr<demonlist::Table> list) mutable {
            // the castle is the very top of the Demon List (or the hardest rated demon when the list can't be loaded);
            // a few are asked about, in case the first one is a 2-player level or has been removed
            std::vector<std::pair<double, int>> order; // sorting key, id
            if (list) {
                for (auto const& [id, pos] : *list) {
                    if (pos > 8 || !table->contains(id) || avoidIds.contains(id)) continue;
                    order.push_back({static_cast<double>(pos), id});
                }
            } else {
                for (auto const& [id, row] : *table) {
                    if (row.tier < 30.0 || avoidIds.contains(id)) continue;
                    order.push_back({-row.tier, id});
                }
            }
            std::sort(order.begin(), order.end());
            if (order.size() > 6) order.resize(6);
            if (order.empty()) {
                done(failure("Couldn't work out a goal for Your Trail. Try again in a moment."));
                return;
            }
            std::vector<int> ids;
            for (auto const& o : order) ids.push_back(o.second);

            gdfetch::run(ids, [from, ids, table, list, avoidIds, done = std::move(done)](bool ok, gdfetch::Result info) mutable {
                if (!ok) {
                    done(failure("Geometry Dash's servers didn't answer. Try again in a moment."));
                    return;
                }
                std::optional<TrailLevel> summit;
                for (int id : ids) { // best first: the closest to #1 that is a classic, single-player demon
                    auto it = info.find(id);
                    if (it == info.end()) continue;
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
                if (!summit) {
                    done(failure("Couldn't work out a goal for Your Trail. Try again in a moment."));
                    return;
                }
                auto slots = yourSlots(from, *table, list.get());
                builder::avoidNext(std::vector<int>(avoidIds.begin(), avoidIds.end()));
                // a long trail: the levels are filled in as quickly as the game's servers allow
                builder::compose(std::move(slots), list, summit, "Your Trail",
                    [done = std::move(done)](bool ok, Trail trail, std::string error) mutable {
                        if (!ok) {
                            done(failure(error));
                            return;
                        }
                        finishYours(std::move(trail), std::move(done));
                    });
            });
        });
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
