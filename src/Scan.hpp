#pragma once
#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Finds the classic demons you have beaten: reads every level your save says you completed
// and checks each one on GDDL. Answers are remembered, so only new levels need checking later.
namespace scan {

struct Beaten {
    int id = 0;
    double rating = 0.0;
    std::string name;
};

struct Progress {
    int checked = 0;      // levels checked so far (including remembered ones)
    int total = 0;        // completed levels in your save
    int section = 0;      // which block of levels is being checked (1-based)
    int sections = 0;
    int firstInSection = 0; // 1-based position of the first level of this section
    int lastInSection = 0;
    int demonsFound = 0;
    std::string lastDemon; // the newest demon found, for the loading screen
};

using ProgressCallback = std::function<void(Progress const&)>;
using DoneCallback = std::function<void(bool ok, std::string error)>;

// Number of levels that still need to be looked up.
int pending();

// Look up everything that is still unknown. `cancelled` can be set to true to stop early.
void run(ProgressCallback onProgress, DoneCallback onDone, std::shared_ptr<bool> cancelled);

// Forget everything that was looked up, so the next run checks every level again.
void clearCache();

// Every classic demon in your save that is already known.
std::vector<Beaten> beatenDemons();

}

struct Skill {
    double rating = 0.0;          // estimated level on the GDDL scale (0 = no demons yet)
    int beaten = 0;
    std::array<int, 8> perBand{}; // beaten demons in tiers 1-5, 6-10, ... 36-39
    double hardestRating = 0.0;
    std::string hardestName;
};

namespace skill {
    constexpr int kBands = 8;
    constexpr int kBandLo[kBands] = {1, 6, 11, 16, 21, 26, 31, 36};
    constexpr int kBandHi[kBands] = {5, 10, 15, 20, 25, 30, 35, 39};

    Skill compute(std::vector<scan::Beaten> const& beaten);

    // Manual override (0 = automatic).
    double manualRating();
    void setManualRating(double rating);

    // The rating the mod should actually use.
    double effective(Skill const& skill);
}
