#include "Builder.hpp"
#include "GdFetch.hpp"
#include "Sheet.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <cmath>
#include <memory>
#include <set>

using namespace geode::prelude;

namespace {
    struct BuildState {
        std::shared_ptr<sheet::Table> table;
        std::vector<double> wanted;
        std::vector<std::vector<int>> candidates; // best first, one list per slot
        std::optional<TrailLevel> target;
        std::string title;
        builder::TrailCallback callback;
    };

    // The best few levels near one wanted tier. Levels people enjoyed come first, and levels
    // you have not beaten yet come before ones you already have.
    std::vector<int> pickCandidates(sheet::Table const& table, double want, std::set<int> const& skip, size_t kWanted) {
        auto stats = GameStatsManager::sharedState();

        std::vector<std::pair<double, int>> scored;
        for (double radius : {0.7, 1.6, 3.5}) {
            scored.clear();
            for (auto const& [id, row] : table) {
                double gap = std::abs(row.tier - want);
                if (gap > radius || skip.contains(id)) continue;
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

    void assemble(std::shared_ptr<BuildState> st, gdfetch::Result const& info) {
        std::set<int> used;
        if (st->target) used.insert(st->target->id);

        Trail trail;
        trail.title = st->title;

        for (size_t slot = 0; slot < st->wanted.size(); slot++) {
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
                lvl.rating = st->table->at(id).tier;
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
            st->callback(false, {}, "Couldn't find enough demons for this trail. Try again.");
            return;
        }
        st->callback(true, std::move(trail), "");
    }
}

void builder::ladder(double from, double to, int count, std::optional<TrailLevel> target,
                     std::string title, TrailCallback callback) {
    auto st = std::make_shared<BuildState>();
    st->target = target;
    st->title = std::move(title);
    st->callback = std::move(callback);

    if (from > to) std::swap(from, to);
    from = std::max(from, 1.0);
    count = std::max(count, 1);

    int steps = target ? count - 1 : count;
    for (int i = 0; i < steps; i++) {
        double t;
        if (target) {
            // steps start at `from` and climb to just below the target
            t = steps <= 1 ? from : from + (to - from) * i / steps;
        } else {
            t = steps <= 1 ? from : from + (to - from) * i / (steps - 1);
        }
        st->wanted.push_back(t);
    }

    sheet::load([st](sheet::Result result) {
        if (!result.table) {
            st->callback(false, {}, result.error);
            return;
        }
        st->table = result.table;

        std::set<int> skip;
        if (st->target) skip.insert(st->target->id);
        std::vector<int> ask;
        // long trails look at fewer candidates per slot, so loading stays quick
        size_t perSlot = st->wanted.size() > 16 ? 3 : (st->wanted.size() > 10 ? 4 : 6);
        for (double want : st->wanted) {
            auto list = pickCandidates(*st->table, want, skip, perSlot);
            // each slot gets its own levels, so neighbouring slots never fight over one
            for (int id : list) {
                ask.push_back(id);
                skip.insert(id);
            }
            st->candidates.push_back(std::move(list));
        }
        if (ask.empty()) {
            st->callback(false, {}, "Couldn't find any demons for this trail.");
            return;
        }

        gdfetch::run(std::move(ask), [st](bool ok, gdfetch::Result info) {
            if (!ok) {
                st->callback(false, {}, "Geometry Dash's servers didn't answer. Try again in a moment.");
                return;
            }
            assemble(st, info);
        });
    });
}
