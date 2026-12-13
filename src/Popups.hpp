#pragma once
#include <Geode/Geode.hpp>
#include <functional>

namespace popups {

// Type the level ID of a demon and choose how many levels the trail has.
void openCustom(cocos2d::CCNode* host);

// Your level and how many demons you have in each band.
void openStats(std::function<void()> onChanged);

}
