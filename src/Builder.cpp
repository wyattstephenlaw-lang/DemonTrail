#include "Builder.hpp"
#include "Gddl.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <set>

using namespace geode::prelude;

namespace {
    struct BuildState {
        int remaining = 0;
        bool failed = false;
        std::string error;
        std::map<int, std::vector<TrailLevel>> byTier;
        std::vector<double> wanted;
        std::optional<TrailLevel> target;
        std::string title;
        builder::TrailCallback callback;
    };

    int tierOf(double rating) {
        int t = static_cast<int>(std::lround(rating));
        return std::clamp(t, 1, 39);
    }

    void assemble(std::shared_ptr<BuildState> st) {
        auto stats = GameStatsManager::sharedState();
        std::set<int> used;
        if (st->target) used.insert(st->target->id);

        Trail trail;
        trail.title = st->title;

        for (double want : st->wanted) {
            // look at the wanted tier and its neighbours, so a thin tier still gives something
            std::vector<TrailLevel const*> pool;
            int centre = tierOf(want);
            for (int t = centre - 1; t <= centre + 1; t++) {
                auto it = st->byTier.find(t);
                if (it == st->byTier.end()) continue;
                for (auto const& lvl : it->second) pool.push_back(&lvl);
            }

            // prefer unbeaten demons, but fall back to beaten ones if that is all there is
            TrailLevel const* best = nullptr;
            for (int pass = 0; pass < 2 && !best; pass++) {
                for (auto const* lvl : pool) {
                    if (used.contains(lvl->id)) continue;
                    if (pass == 0 && stats->hasCompletedOnlineLevel(lvl->id)) continue;
                    if (!best || std::abs(lvl->rating - want) < std::abs(best->rating - want)) {
                        best = lvl;
                    }
                }
            }
            if (best) {
                used.insert(best->id);
                trail.levels.push_back(*best);
            }
        }

        std::stable_sort(trail.levels.begin(), trail.levels.end(), [](TrailLevel const& a, TrailLevel const& b) {
            return a.rating < b.rating;
        });
        if (st->target) trail.levels.push_back(*st->target);

        if (trail.levels.empty()) {
            st->callback(false, {}, "Couldn't find any demons for this trail.");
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

    std::set<int> tiers;
    for (double w : st->wanted) tiers.insert(tierOf(w));

    if (tiers.empty()) {
        assemble(st);
        return;
    }

    // Long and XL levels are the classic ones. This leaves platformer demons out.
    constexpr int kLengths[2] = {3, 4};
    st->remaining = static_cast<int>(tiers.size()) * 2;
    for (int tier : tiers) {
        for (int length : kLengths) {
            gddl::Query q;
            q.minRating = tier;
            q.maxRating = tier;
            q.length = length;
            q.sort = "popularity";
            q.dir = "desc";
            q.limit = 25;
            gddl::search(q, [st, tier](bool ok, std::vector<TrailLevel> levels, std::string error) {
                if (!ok && !st->failed) {
                    st->failed = true;
                    st->error = error;
                }
                if (ok) {
                    auto& pool = st->byTier[tier];
                    pool.insert(pool.end(), levels.begin(), levels.end());
                }
                st->remaining--;
                if (st->remaining == 0) {
                    if (st->failed) st->callback(false, {}, st->error);
                    else assemble(st);
                }
            });
        }
    }
}
