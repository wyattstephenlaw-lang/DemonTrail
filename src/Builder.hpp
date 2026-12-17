#pragma once
#include "DemonList.hpp"
#include "Types.hpp"
#include <memory>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace builder {

using TrailCallback = std::function<void(bool ok, Trail trail, std::string error)>;

// Builds a ladder of levels that rise in difficulty from `from` to `to` (the scale in Types.hpp:
// stars for ordinary rated levels, 10 + GDDL tier for demons). Star levels come from Geometry
// Dash's own "most liked" search, demons from the GDDL ratings list; platformers, 2-player
// levels and auto levels are always left out.
// With a target, the ladder is `count - 1` steps that end with the target.
// Without one, it is `count` steps spread across the whole range.
// Levels you have already beaten are skipped when others are available.
// Level ids the NEXT ladder() call must not use (it forgets them after that call).
void avoidNext(std::vector<int> ids);

// Only levels with a difficulty between `lo` and `hi` can be used by the NEXT ladder() call.
void limitNext(double lo, double hi);

void ladder(double from, double to, int count, std::optional<TrailLevel> target,
            std::string title, TrailCallback callback);

// One wanted level of a trail. `rating` is the difficulty wanted (the scale in Types.hpp). When
// `listPos` is above 0, the level is picked by its place on the Demon List instead (a level
// close to that position), and `rating` is only used to order and filter.
struct Slot {
    double rating = 0.0;
    int listPos = 0;
};

// Builds a trail from exactly the slots given. Levels come out ordered by difficulty. `list` is
// needed only when some slot has a `listPos`. With a target, the target ends the trail.
void compose(std::vector<Slot> slots, std::shared_ptr<demonlist::Table> list, std::optional<TrailLevel> target,
             std::string title, TrailCallback callback);

}
