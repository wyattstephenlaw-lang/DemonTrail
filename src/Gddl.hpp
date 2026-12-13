#pragma once
#include "Types.hpp"
#include <functional>
#include <string>
#include <vector>

// Small client for https://gdladder.com/api
namespace gddl {

struct Query {
    int minRating = -1;      // GDDL tier (rounded), -1 = no limit
    int maxRating = -1;
    int length = -1;         // GD length: 3 = Long, 4 = XL, 5 = Platformer. -1 = any
    std::string name;        // empty = no name filter
    std::string sort = "popularity"; // rating, popularity, random, name ...
    std::string dir = "desc";
    int limit = 25;          // GDDL allows at most 25
    int page = 0;            // GDDL pages start at 0
    bool noTwoPlayer = true; // leave 2-player levels out
};

using ListCallback = std::function<void(bool ok, std::vector<TrailLevel> levels, std::string error)>;
using LevelCallback = std::function<void(bool ok, TrailLevel level, std::string error)>;

// Search rated demons. The callback runs on the main thread.
void search(Query query, ListCallback callback);

// Look up one level by its GD level ID.
void byId(int levelId, LevelCallback callback);

// Used when reading what you've beaten: is this level a classic demon GDDL knows about?
enum class LookupStatus { Demon, NotADemon, Failed };
struct Lookup {
    LookupStatus status = LookupStatus::Failed;
    TrailLevel level;
    int code = 0;          // HTTP code when it failed (0 = no answer at all)
    std::string message;   // what went wrong, for the error text
    int retryAfter = 0;    // seconds GDDL asked us to wait (429), 0 = not said
};
void lookup(int levelId, std::function<void(Lookup)> callback);

}
