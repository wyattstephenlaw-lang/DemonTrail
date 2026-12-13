#include "Skill.hpp"
#include "Gddl.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <chrono>
#include <memory>
#include <vector>

using namespace geode::prelude;

namespace {
    struct SampleState {
        int remaining = skill::kBands;
        bool failed = false;
        std::string error;
        // every beaten demon found: (rating, name)
        std::vector<std::pair<double, std::string>> beaten;
        Skill result;
        std::function<void(Skill)> callback;
    };

    bool s_hasCache = false;
    Skill s_cache;
    std::chrono::steady_clock::time_point s_cacheTime;

    // How much of the top of your list counts. One lucky hard demon among lots of easy
    // ones shouldn't make you a "hard demon player", so the estimate is the rating of
    // your k-th hardest demon, where k grows with how many demons you've beaten.
    double levelFrom(std::vector<double> ratings) {
        if (ratings.empty()) return 0.0;
        std::sort(ratings.begin(), ratings.end(), std::greater<double>());
        size_t n = ratings.size();
        if (n < 3) {
            double sum = 0.0;
            for (double r : ratings) sum += r;
            return sum / n;
        }
        size_t k = std::clamp<size_t>(n / 5, 3, 8);
        return ratings[k - 1];
    }

    void finish(std::shared_ptr<SampleState> st) {
        if (st->failed) {
            Skill s;
            s.ok = false;
            s.error = st->error;
            if (st->callback) st->callback(s);
            return;
        }
        Skill& out = st->result;
        std::vector<double> ratings;
        for (auto const& [rating, name] : st->beaten) {
            ratings.push_back(rating);
            if (rating > out.hardestRating) {
                out.hardestRating = rating;
                out.hardestName = name;
            }
        }
        out.beaten = static_cast<int>(ratings.size());
        out.rating = levelFrom(std::move(ratings));
        out.ok = true;

        s_cache = out;
        s_cacheTime = std::chrono::steady_clock::now();
        s_hasCache = true;
        if (st->callback) st->callback(out);
    }
}

void skill::estimate(bool force, std::function<void(Skill)> callback) {
    if (!force && s_hasCache) {
        auto age = std::chrono::steady_clock::now() - s_cacheTime;
        if (age < std::chrono::minutes(5)) {
            callback(s_cache);
            return;
        }
    }

    auto st = std::make_shared<SampleState>();
    st->callback = std::move(callback);

    // One request per tier band: the 25 most popular demons in it.
    for (int band = 0; band < kBands; band++) {
        gddl::Query q;
        q.minRating = kBandLo[band];
        q.maxRating = kBandHi[band];
        q.sort = "popularity";
        q.dir = "desc";
        q.limit = 25;

        gddl::search(q, [st, band](bool ok, std::vector<TrailLevel> levels, std::string error) {
            if (!ok) {
                if (!st->failed) {
                    st->failed = true;
                    st->error = error;
                }
            } else {
                auto stats = GameStatsManager::sharedState();
                st->result.sampled += static_cast<int>(levels.size());
                for (auto const& lvl : levels) {
                    if (stats->hasCompletedOnlineLevel(lvl.id)) {
                        st->result.perBand[band]++;
                        st->beaten.emplace_back(lvl.rating, lvl.name);
                    }
                }
            }
            st->remaining--;
            if (st->remaining == 0) finish(st);
        });
    }
}

double skill::manualRating() {
    return Mod::get()->getSavedValue<double>("skill.manual");
}

void skill::setManualRating(double rating) {
    if (rating < 0.0) rating = 0.0;
    if (rating > 39.0) rating = 39.0;
    Mod::get()->setSavedValue<double>("skill.manual", rating);
}

double skill::effective(Skill const& s) {
    double manual = manualRating();
    return manual > 0.0 ? manual : s.rating;
}
