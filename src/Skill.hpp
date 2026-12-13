#pragma once
#include <array>
#include <functional>
#include <string>

namespace skill {
    // Tier bands that are checked: 1-5, 6-10, 11-15, 16-20, 21-25, 26-30, 31-35, 36-39.
    constexpr int kBands = 8;
    constexpr int kBandLo[kBands] = {1, 6, 11, 16, 21, 26, 31, 36};
    constexpr int kBandHi[kBands] = {5, 10, 15, 20, 25, 30, 35, 39};
}

struct Skill {
    bool ok = false;
    std::string error;
    double rating = 0.0;          // estimated level on the GDDL scale (0 = nothing found)
    int beaten = 0;               // demons found in the popular-demon sample that you have beaten
    int sampled = 0;              // size of that sample
    std::array<int, skill::kBands> perBand{}; // beaten demons in each tier band
    double hardestRating = 0.0;   // your single hardest beaten demon (for info only)
    std::string hardestName;
};

namespace skill {

// Estimates your level from how many demons you've beaten at each difficulty,
// using GDDL ratings and your in-game completions. Cached for a few minutes unless forced.
void estimate(bool force, std::function<void(Skill)> callback);

// Manual override (0 = automatic).
double manualRating();
void setManualRating(double rating);

// The rating the mod should actually use.
double effective(Skill const& skill);

}
