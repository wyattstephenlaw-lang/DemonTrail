#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

// Asks Geometry Dash's own servers about levels (10 per request): names, creators, and whether
// each one is a platformer or a 2-player level. No other website is involved.
namespace gdfetch {

struct Info {
    int id = 0;
    std::string name;
    std::string creator;
    bool demon = false;
    bool platformer = false;
    bool twoPlayer = false;
    int songId = 0;      // custom song id, 0 when the level uses one of the game's own tracks
    int audioTrack = 0;  // the game's own track number (used when songId is 0)
    int stars = 0;       // 0 when the level isn't rated
    int likes = 0;
    bool autoLevel = false;
};

using Result = std::map<int, Info>;

// `ok` is false when the game's servers never answered. Levels that don't exist any more
// are simply missing from the result.
void run(std::vector<int> ids, std::function<void(bool ok, Result result)> done);

// A normal level search by name (first two pages, so up to about 20 levels). Used to find
// startpos copies. `ok` is false when the game's servers never answered.
void search(std::string query, std::function<void(bool ok, std::vector<Info> levels)> done);


// Star-rated levels that are not demons, the most liked ones first within each difficulty. Only
// classic, single-player, non-auto levels. The answer is kept for a few days, so this is usually
// instant. `ok` is false when the game's servers never answered.
void rated(std::function<void(bool ok, std::vector<Info> levels)> done);

}
