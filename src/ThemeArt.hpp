#pragma once
#include <Geode/Geode.hpp>

// The sky behind the trail map: a calm gradient that goes from bright to deeper blue as you climb,
// with a bank of clouds under the island.
namespace themeart {

// `peakY` is the height of the summit; `baseY` is where the island's grass is.
void climbSky(cocos2d::CCNode* world, float W, float Hc, float baseY, float peakY, bool animate);

}
