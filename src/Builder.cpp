#include "Builder.hpp"
#include "DemonList.hpp"
#include "GdFetch.hpp"
#include "Sheet.hpp"
#include "Types.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <cmath>
#include <memory>
#include <set>

using namespace geode::prelude;

namespace {
    struct BuildState {
        std::shared_ptr<sheet::Table> table;
        std::vector<gdfetch::Info> pool;          // star-rated levels, most liked first within each difficulty
        std::vector<double> wanted;               // the difficulty wanted for each slot
        std::vector<std::vector<int>> candidates; // demon slots only (empty for star slots), best first
        std::vector<int> starPick;                // star slots only: index into `pool`, or -1
        std::vector<int> listPos;                 // slots picked by Demon List position (0 = by difficulty)
        std::shared_ptr<demonlist::Table> list;
        std::optional<TrailLevel> target;
        std::set<int> avoid;                      // levels this trail must not use
        double lo = -1e9, hi = 1e9;               // only levels inside this difficulty window
        std::string title;
        builder::TrailCallback callback;
    };

    // The best few demons near one wanted tier. Demons people enjoyed come first, and demons
    // you have not beaten yet come before ones you already have.
    std::vector<int> pickCandidates(sheet::Table const& table, double want, std::set<int> const& skip, size_t kWanted, double lo, double hi) {
        auto stats = GameStatsManager::sharedState();

        std::vector<std::pair<double, int>> scored;
        for (double radius : {0.7, 1.6, 3.5}) {
            scored.clear();
            for (auto const& [id, row] : table) {
                double gap = std::abs(row.tier - want);
                if (gap > radius || skip.contains(id)) continue;
                double rating = levelscale::demonRating(row.tier);
                if (rating < lo || rating > hi) continue;
                double enjoy = row.enjoyment >= 0.0 ? std::clamp(row.enjoyment, 0.0, 10.0) : 4.0;
                double score = gap - 0.10 * enjoy;
                if (stats && stats->hasCompletedOnlineLevel(id)) score += 2.0;
                scored.push_back({score, id});
            }
            if (scored.size() >= kWanted) break;
        }
        size_t keep = std::min(kWanted, scored.size());
        std::partial_sort(scored.begin(), scored.begin() + static_cast<std::ptrdiff_t>(keep), scored.end());
        std::vector<int> out;
        for (size_t i = 0; i < keep; i++) out.push_back(scored[i].second);
        return out;
    }

    // The best few demons near one place on the Demon List. Liked demons come first, and demons you
    // have not beaten yet come before ones you already have.
    std::vector<int> pickByPosition(sheet::Table const& table, demonlist::Table const& list, int want,
                                    std::set<int> const& skip, size_t kWanted) {
        auto stats = GameStatsManager::sharedState();
        std::vector<std::pair<double, int>> scored;
        for (int radius : {3, 8, 20}) {
            scored.clear();
            for (auto const& [id, pos] : list) {
                int gap = std::abs(pos - want);
                if (gap > radius || skip.contains(id)) continue;
                auto row = table.find(id);
                if (row == table.end()) continue; // no GDDL tier, so no way to order it
                double enjoy = row->second.enjoyment >= 0.0 ? std::clamp(row->second.enjoyment, 0.0, 10.0) : 4.0;
                double score = static_cast<double>(gap) - 0.3 * enjoy;
                if (stats && stats->hasCompletedOnlineLevel(id)) score += 4.0;
                scored.push_back({score, id});
            }
            if (scored.size() >= kWanted) break;
        }
        size_t keep = std::min(kWanted, scored.size());
        std::partial_sort(scored.begin(), scored.begin() + static_cast<std::ptrdiff_t>(keep), scored.end());
        std::vector<int> out;
        for (size_t i = 0; i < keep; i++) out.push_back(scored[i].second);
        return out;
    }

    // The best liked star level near a wanted number of stars that isn't used yet.
    int pickStar(std::vector<gdfetch::Info> const& pool, double want, std::set<int> const& used, double lo, double hi) {
        auto stats = GameStatsManager::sharedState();
        // look close to the wanted difficulty first, and only widen the search when nothing is there,
        // so the climb stays gradual
        for (double radius : {0.6, 1.3, 2.5}) {
            int best = -1;
            double bestScore = 1e9;
            for (size_t i = 0; i < pool.size(); i++) {
                auto const& g = pool[i];
                if (used.contains(g.id)) continue;
                double gap = std::abs(static_cast<double>(g.stars) - want);
                if (gap > radius) continue;
                if (static_cast<double>(g.stars) < lo || static_cast<double>(g.stars) > hi) continue;
                double score = gap - 0.45 * std::log10(static_cast<double>(std::max(g.likes, 10)));
                if (stats && stats->hasCompletedOnlineLevel(g.id)) score += 2.0;
                if (score < bestScore) {
                    bestScore = score;
                    best = static_cast<int>(i);
                }
            }
            if (best >= 0) return best;
        }
        return -1;
    }

    void assemble(std::shared_ptr<BuildState> st, gdfetch::Result const& info) {
        std::set<int> used = st->avoid;
        if (st->target) used.insert(st->target->id);

        Trail trail;
        trail.title = st->title;

        for (size_t slot = 0; slot < st->wanted.size(); slot++) {
            if (!levelscale::isDemon(st->wanted[slot])) {
                if (st->starPick[slot] < 0) continue;
                auto const& g = st->pool[static_cast<size_t>(st->starPick[slot])];
                TrailLevel lvl;
                lvl.id = g.id;
                lvl.name = g.name.empty() ? fmt::format("Level {}", g.id) : g.name;
                lvl.creator = g.creator.empty() ? std::string("-") : g.creator;
                lvl.rating = static_cast<double>(g.stars);
                used.insert(g.id);
                trail.levels.push_back(std::move(lvl));
                continue;
            }
            for (int id : st->candidates[slot]) {
                if (used.contains(id)) continue;
                auto it = info.find(id);
                if (it == info.end()) continue;
                auto const& g = it->second;
                // classic demons only, and no 2-player levels
                if (!g.demon || g.platformer || g.twoPlayer) continue;
                TrailLevel lvl;
                lvl.id = id;
                lvl.name = g.name.empty() ? fmt::format("Level {}", id) : g.name;
                lvl.creator = g.creator.empty() ? std::string("-") : g.creator;
                lvl.rating = levelscale::demonRating(st->table->at(id).tier);
                used.insert(id);
                trail.levels.push_back(std::move(lvl));
                break;
            }
        }

        std::stable_sort(trail.levels.begin(), trail.levels.end(), [](TrailLevel const& a, TrailLevel const& b) {
            return a.rating < b.rating;
        });
        if (st->target) trail.levels.push_back(*st->target);

        if (trail.levels.empty() || (trail.levels.size() < 2 && st->wanted.size() > 1)) {
            st->callback(false, {}, "Couldn't find enough levels for this trail. Try again.");
            return;
        }
        st->callback(true, std::move(trail), "");
    }

    // last step: pick the demons (asking GD about them) and put the trail together
    void finishWithDemons(std::shared_ptr<BuildState> st) {
        std::set<int> skip = st->avoid;
        if (st->target) skip.insert(st->target->id);
        std::vector<int> ask;
        // long trails look at fewer candidates per slot, so loading stays quick
        size_t perSlot = st->wanted.size() > 60 ? 2 : st->wanted.size() > 16 ? 3 : (st->wanted.size() > 10 ? 4 : 6);
        for (size_t slot = 0; slot < st->wanted.size(); slot++) {
            if (st->starPick[slot] >= 0 || !levelscale::isDemon(st->wanted[slot])) {
                st->candidates.emplace_back();
                continue;
            }
            std::vector<int> list;
            if (slot < st->listPos.size() && st->listPos[slot] > 0 && st->list) {
                list = pickByPosition(*st->table, *st->list, st->listPos[slot], skip, perSlot);
            } else {
                double wantTier = std::max(1.0, levelscale::tierOf(st->wanted[slot]));
                list = pickCandidates(*st->table, wantTier, skip, perSlot, st->lo, st->hi);
            }
            // each slot gets its own demons, so neighbouring slots never fight over one
            for (int id : list) {
                ask.push_back(id);
                skip.insert(id);
            }
            st->candidates.push_back(std::move(list));
        }
        if (ask.empty()) {
            assemble(st, {});
            return;
        }

        gdfetch::run(std::move(ask), [st](bool ok, gdfetch::Result info) {
            if (!ok) {
                st->callback(false, {}, "Geometry Dash's servers didn't answer. Try again in a moment.");
                return;
            }
            assemble(st, info);
        });
    }

    // step 2: the demon list, if any slot needs a demon
    void withSheet(std::shared_ptr<BuildState> st) {
        bool anyDemon = false;
        for (size_t i = 0; i < st->wanted.size(); i++) {
            if (levelscale::isDemon(st->wanted[i])) anyDemon = true;
        }
        if (!anyDemon) {
            for (size_t i = 0; i < st->wanted.size(); i++) st->candidates.emplace_back();
            assemble(st, {});
            return;
        }
        sheet::load([st](sheet::Result result) {
            if (!result.table) {
                st->callback(false, {}, result.error);
                return;
            }
            st->table = result.table;
            finishWithDemons(st);
        });
    }
}

namespace {
    std::set<int>& pendingAvoid() {
        static std::set<int> ids;
        return ids;
    }
    double g_pendingLo = -1e9, g_pendingHi = 1e9;
}

void builder::limitNext(double lo, double hi) {
    g_pendingLo = lo;
    g_pendingHi = hi;
}

void builder::avoidNext(std::vector<int> ids) {
    pendingAvoid().clear();
    pendingAvoid().insert(ids.begin(), ids.end());
}

namespace {
    std::shared_ptr<BuildState> newState(std::optional<TrailLevel> target, std::string title, builder::TrailCallback callback) {
        auto st = std::make_shared<BuildState>();
        st->avoid = std::move(pendingAvoid());
        pendingAvoid().clear();
        st->lo = g_pendingLo;
        st->hi = g_pendingHi;
        g_pendingLo = -1e9;
        g_pendingHi = 1e9;
        st->target = std::move(target);
        st->title = std::move(title);
        st->callback = std::move(callback);
        return st;
    }

    // wanted[] (and listPos[]) are filled in: find the star levels first (one request, kept for days),
    // then the demons
    void begin(std::shared_ptr<BuildState> st) {
        st->starPick.assign(st->wanted.size(), -1);
        st->listPos.resize(st->wanted.size(), 0);

        bool anyStar = false;
        for (double w : st->wanted) {
            if (!levelscale::isDemon(w)) anyStar = true;
        }
        if (!anyStar) {
            withSheet(st);
            return;
        }

        gdfetch::rated([st](bool ok, std::vector<gdfetch::Info> pool) {
            if (!ok || pool.empty()) {
                st->callback(false, {}, "Geometry Dash's servers didn't answer. Try again in a moment.");
                return;
            }
            st->pool = std::move(pool);
            std::set<int> used = st->avoid;
            if (st->target) used.insert(st->target->id);
            for (size_t i = 0; i < st->wanted.size(); i++) {
                if (levelscale::isDemon(st->wanted[i])) continue;
                int pick = pickStar(st->pool, st->wanted[i], used, st->lo, st->hi);
                st->starPick[i] = pick;
                if (pick >= 0) used.insert(st->pool[static_cast<size_t>(pick)].id);
            }
            withSheet(st);
        });
    }
}

void builder::ladder(double from, double to, int count, std::optional<TrailLevel> target,
                     std::string title, TrailCallback callback) {
    auto st = newState(target, std::move(title), std::move(callback));

    if (from > to) std::swap(from, to);
    from = std::max(from, levelscale::kLowest);
    to = std::max(to, from);
    count = std::max(count, 1);

    // slots are spread evenly on the stretched scale, so the star levels get a fair share
    double zFrom = levelscale::stretch(from), zTo = levelscale::stretch(to);
    int steps = target ? count - 1 : count;
    for (int i = 0; i < steps; i++) {
        double z;
        if (target) {
            // steps start at `from` and climb to just below the target
            z = steps <= 1 ? zFrom : zFrom + (zTo - zFrom) * i / steps;
        } else {
            z = steps <= 1 ? zFrom : zFrom + (zTo - zFrom) * i / (steps - 1);
        }
        st->wanted.push_back(levelscale::unstretch(z));
    }
    begin(st);
}

void builder::compose(std::vector<Slot> slots, std::shared_ptr<demonlist::Table> list, std::optional<TrailLevel> target,
                      std::string title, TrailCallback callback) {
    auto st = newState(std::move(target), std::move(title), std::move(callback));
    st->list = std::move(list);
    for (auto const& slot : slots) {
        st->wanted.push_back(slot.rating);
        st->listPos.push_back(st->list ? slot.listPos : 0);
    }
    begin(st);
}
