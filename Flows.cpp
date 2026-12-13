#include "Flows.hpp"
#include "Builder.hpp"
#include "Gddl.hpp"
#include "Scan.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <memory>
#include <random>

using namespace geode::prelude;

namespace {
    double currentSkill() {
        auto sk = skill::compute(scan::beatenDemons());
        return skill::effective(sk);
    }

    std::string lower(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
        return s;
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

    int randomInt(int lo, int hi) {
        static std::mt19937 rng{std::random_device{}()};
        return std::uniform_int_distribution<int>(lo, hi)(rng);
    }
}

int flows::savedLength() {
    int v = Mod::get()->getSavedValue<int>("trail.length", 10);
    return std::clamp(v, 3, 25);
}

void flows::saveLength(int length) {
    Mod::get()->setSavedValue<int>("trail.length", std::clamp(length, 3, 25));
}

void flows::yourTrail(Done done) {
    double s = currentSkill();
    double from = s > 0.0 ? s + 0.4 : 1.0;
    double span = 6.3;
    if (from + span > 39.0) from = std::max(1.0, 39.0 - span);

    builder::ladder(from, from + span, 10, std::nullopt, "Your Trail",
        [done = std::move(done)](bool ok, Trail trail, std::string error) {
            Outcome out;
            out.ok = ok;
            out.trail = std::move(trail);
            out.error = std::move(error);
            done(std::move(out));
        });
}

void flows::customFor(TrailLevel target, int length, Done done) {
    length = std::clamp(length, 3, 25);
    double s = currentSkill();
    double from;
    if (s > 0.0 && s < target.rating - 1.0) from = s;
    else from = std::max(1.0, target.rating * 0.4);

    std::string title = fmt::format("{} Trail", target.name);
    builder::ladder(from, target.rating, length, target, title,
        [done = std::move(done)](bool ok, Trail trail, std::string error) {
            Outcome out;
            out.ok = ok;
            out.trail = std::move(trail);
            out.error = std::move(error);
            done(std::move(out));
        });
}

void flows::customFromText(std::string text, int length, Done done) {
    text = trim(text);
    if (text.empty()) {
        done(failure("Type a demon's name or its level ID first."));
        return;
    }

    if (allDigits(text)) {
        int id = std::stoi(text);
        gddl::byId(id, [length, done = std::move(done)](bool ok, TrailLevel level, std::string error) mutable {
            if (!ok) {
                done(failure(error));
                return;
            }
            customFor(std::move(level), length, std::move(done));
        });
        return;
    }

    gddl::Query q;
    q.name = text;
    q.sort = "popularity";
    q.dir = "desc";
    q.limit = 25;
    q.page = 0;
    // classic demons only: Long and XL
    auto shared = std::make_shared<std::vector<TrailLevel>>();
    auto left = std::make_shared<int>(2);
    auto failed = std::make_shared<std::string>();
    auto finish = [text, length, shared, left, failed, done = std::move(done)]() mutable {
        if (--(*left) > 0) return;
        if (shared->empty()) {
            done(failure(failed->empty()
                ? fmt::format("No rated demon called \"{}\" was found on GDDL. Try the level ID instead.", text)
                : *failed));
            return;
        }
        auto& all = *shared;
        std::sort(all.begin(), all.end(), [](TrailLevel const& a, TrailLevel const& b) {
            return a.rating > b.rating;
        });
        // one exact name match wins straight away
        std::vector<TrailLevel> exact;
        for (auto const& l : all) {
            if (lower(l.name) == lower(text)) exact.push_back(l);
        }
        if (exact.size() == 1) {
            customFor(exact.front(), length, std::move(done));
            return;
        }
        if (all.size() == 1) {
            customFor(all.front(), length, std::move(done));
            return;
        }
        Outcome out;
        out.choices = exact.size() > 1 ? exact : all;
        if (out.choices.size() > 20) out.choices.resize(20);
        done(std::move(out));
    };
    auto finishPtr = std::make_shared<decltype(finish)>(std::move(finish));

    for (int length4 : {3, 4}) {
        auto query = q;
        query.length = length4;
        gddl::search(query, [shared, failed, finishPtr](bool ok, std::vector<TrailLevel> levels, std::string error) {
            if (ok) {
                for (auto& l : levels) {
                    bool dup = std::any_of(shared->begin(), shared->end(), [&](TrailLevel const& e) { return e.id == l.id; });
                    if (!dup) shared->push_back(std::move(l));
                }
            } else if (failed->empty()) {
                *failed = error;
            }
            (*finishPtr)();
        });
    }
}

void flows::tier(int lo, int hi, Done done) {
    std::string title = lo == hi ? fmt::format("Tier {} Trail", lo) : fmt::format("Tier {}-{} Trail", lo, hi);
    builder::ladder(static_cast<double>(lo), static_cast<double>(hi), 10, std::nullopt, std::move(title),
        [done = std::move(done)](bool ok, Trail trail, std::string error) {
            Outcome out;
            out.ok = ok;
            out.trail = std::move(trail);
            out.error = std::move(error);
            done(std::move(out));
        });
}

void flows::random(Done done) {
    double s = currentSkill();
    int lo = std::clamp(static_cast<int>(std::lround(s)) + 2, 5, 38);

    gddl::Query q;
    q.minRating = lo;
    q.maxRating = std::min(39, lo + 12);
    q.length = randomInt(0, 1) == 0 ? 3 : 4;
    q.sort = "random";
    q.limit = 5;
    q.page = 0;
    gddl::search(q, [done = std::move(done)](bool ok, std::vector<TrailLevel> levels, std::string error) mutable {
        if (!ok) {
            done(failure(error));
            return;
        }
        if (levels.empty()) {
            done(failure("GDDL didn't give a random demon. Try again."));
            return;
        }
        auto pick = levels[randomInt(0, static_cast<int>(levels.size()) - 1)];
        customFor(std::move(pick), savedLength(), std::move(done));
    });
}
