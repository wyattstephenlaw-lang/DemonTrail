#pragma once
#include "Types.hpp"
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

}
