#pragma once
#include "Types.hpp"
#include <vector>

// Tells the level cell hook which levels belong to the trail list that is on screen,
// so those cells can get their extra buttons.
namespace deco {

struct Entry {
    int index = 0;
    TrailLevel level;
};

// Returns a token; hand it back to release() when the list goes away.
int claim(std::vector<TrailLevel> const& levels);
void release(int token);

// A list only decorates its cells while it is the screen you are looking at.
void setShown(int token, bool shown);

bool active();
Entry const* find(int levelId);

}
