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
};

using Result = std::map<int, Info>;

// `ok` is false when the game's servers never answered. Levels that don't exist any more
// are simply missing from the result.
void run(std::vector<int> ids, std::function<void(bool ok, Result result)> done);

}
