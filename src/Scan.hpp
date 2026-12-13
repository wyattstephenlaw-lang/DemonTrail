#pragma once
#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// Finds the rated levels you have beaten: reads every level your save says you completed,
// asks the game for its stars, and checks demons on GDDL for their tier. Answers are remembered, so only new levels need checking later.
namespace scan {

struct Beaten {
    int id = 0;
    double rating = 0.0;      // see Types.hpp for the scale
    std::string name;
};

struct Progress {
    float fraction = 0.f;     // 0 to 1, for the progress bar
    std::string status;       // e.g. "Checking levels 81-120 of 436"
    std::string section;      // e.g. "Section 3 of 11"
    std::string note;         // small extra line, e.g. the latest demon or a "please wait"
    int demonsFound = 0;
    int total = 0;            // completed levels in your save
};

using ProgressCallback = std::function<void(Progress const&)>;
using DoneCallback = std::function<void(bool ok, std::string error)>;

// Number of levels that still need to be looked up.
int pending();

// Look up everything that is still unknown. `cancelled` can be set to true to stop early.
void run(ProgressCallback onProgress, DoneCallback onDone, std::shared_ptr<bool> cancelled);

// Forget everything that was looked up, so the next run checks every level again.
void clearCache();

// Remember a level you just beat (its rating on the scale in Types.hpp), so your tier updates right away.
void learn(int id, double rating, std::string name);

// Every rated classic level in your save that is already known (stars, or 10 + GDDL tier).
std::vector<Beaten> beatenLevels();

}

struct Skill {
    double rating = 0.0;          // estimated level on the scale in Types.hpp (0 = nothing beaten yet)
    int beaten = 0;
    std::array<int, 8> perBand{}; // beaten levels per band, see skill::kBandLo / kBandHi
    double hardestRating = 0.0;
    std::string hardestName;
};

namespace skill {
    constexpr int kBands = 8;
    // 2-3 stars, 4-5, 6-7, 8-9, then demon tiers 1-10, 11-20, 21-30, 31-39
    constexpr int kBandLo[kBands] = {2, 4, 6, 8, 11, 21, 31, 41};
    constexpr int kBandHi[kBands] = {3, 5, 7, 9, 20, 30, 40, 49};

    Skill compute(std::vector<scan::Beaten> const& beaten);

    double manualRating(); // always 0: your level can't be set by hand any more

    // The rating the mod should actually use.
    double effective(Skill const& skill);
}
