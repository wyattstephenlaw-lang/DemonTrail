#pragma once
#include <Geode/Geode.hpp>
#include <functional>

namespace popups {

// Choose a demon (name or ID) and how many levels the trail has.
void openCustom(cocos2d::CCNode* host);

// Pick a band of tiers.
void openTiers(cocos2d::CCNode* host);

// Your level and how many demons you have in each band.
void openStats(std::function<void()> onChanged);

}
