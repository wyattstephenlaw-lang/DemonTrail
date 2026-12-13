#pragma once
#include "Types.hpp"
#include <functional>
#include <vector>

// Tells the level cell hook which levels belong to the trail list that is on screen,
// so those cells can get their extra buttons.
namespace deco {

struct Entry {
    int index = 0;
    TrailLevel level;
};

// Returns a token; hand it back to release() when the list goes away.
int claim(std::vector<TrailLevel> const& levels, bool pickMode, std::function<void(TrailLevel)> onPick);
void release(int token);

// A list only decorates its cells while it is the screen you are looking at.
void setShown(int token, bool shown);

bool active();
bool pickMode();
Entry const* find(int levelId);
void pick(int levelId);

}
