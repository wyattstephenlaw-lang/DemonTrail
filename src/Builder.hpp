#pragma once
#include "Types.hpp"
#include <functional>
#include <optional>
#include <string>

namespace builder {

using TrailCallback = std::function<void(bool ok, Trail trail, std::string error)>;

// Builds a ladder of demons that rise in GDDL rating from `from` to `to`, using the GDDL
// ratings list for the tiers and Geometry Dash itself for names and for leaving out
// platformers and 2-player levels.
// With a target, the ladder is `count - 1` steps that end with the target.
// Without one, it is `count` steps spread across the whole range.
// Demons you have already beaten are skipped when others are available.
void ladder(double from, double to, int count, std::optional<TrailLevel> target,
            std::string title, TrailCallback callback);

}
