#pragma once
#include <Geode/Geode.hpp>

// The scenery behind the trail map: a sky that changes as you climb (sunny at the foot, sunset in the
// middle, night with stars, a moon and an aurora at the summit), a sea of clouds under the island and
// hazy mountain ranges in the distance.
namespace themeart {

// `peakY` is the height of the summit; `baseY` is where the island's grass is.
void climbSky(cocos2d::CCNode* world, float W, float Hc, float baseY, float peakY, bool animate);

}
