#pragma once
#include <algorithm>
#include <string>
#include <vector>

// One level on a trail.
//
// Every level has a difficulty number on ONE scale, so easy and hard levels can share a trail:
//   2 to 9     star-rated levels that are not demons (2 = Easy, 3 = Normal, 4-5 = Hard,
//              6-7 = Harder, 8-9 = Insane), the number is simply the level's stars
//   11 to 49   classic demons: 10 plus the demon's GDDL tier (tier 1 = 11 ... tier 39 = 49)
struct TrailLevel {
    int id = 0;
    std::string name;
    std::string creator;
    std::string difficulty;
    double rating = 0.0; // the number described above
};

struct Trail {
    std::string title;
    std::vector<TrailLevel> levels;
};

namespace levelscale {
    constexpr double kLowest = 2.0;     // the easiest level a trail uses (2 stars, "Easy")
    constexpr double kHighest = 49.0;   // GDDL tier 39
    constexpr double kDemonBase = 10.0;

    inline bool isDemon(double d) { return d >= kDemonBase; }
    inline double demonRating(double tier) { return kDemonBase + tier; }
    inline double tierOf(double d) { return d - kDemonBase; }

    // Spacing used when a trail is spread out: the star levels take up a fair share of the climb
    // even though there are far fewer of them than demon tiers.
    inline double stretch(double d) { return d < kDemonBase ? d : kDemonBase + (d - kDemonBase) * 0.5; }
    inline double unstretch(double z) { return z < kDemonBase ? z : kDemonBase + (z - kDemonBase) * 2.0; }
}
