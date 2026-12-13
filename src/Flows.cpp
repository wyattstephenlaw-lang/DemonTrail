#include "Flows.hpp"
#include "Builder.hpp"
#include "GdFetch.hpp"
#include "Scan.hpp"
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

    // Where "extreme" starts on the GDDL scale, roughly
    constexpr double kExtremeTier = 21.0;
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
    // the summit is your first extreme demon (or 7 tiers above you, if you are past that already)
    double to = std::clamp(std::max(from + 6.0, kExtremeTier), 3.0, 39.0);
    from = std::min(from, to - 1.0);

    builder::ladder(from, to, 10, std::nullopt, "Your Trail",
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
