#pragma once
#include <Geode/Geode.hpp>

// The rank medal. Its shape grows with the rank: a plain disc for the lowest rank, then a diamond,
// pentagon, hexagon, octagon, a shield, and finally star-shaped medals with more and more points.
namespace medal {

// Draws the medal for `rank` (0 = lowest) centred on `at`, about `radius` across from the middle to the tip.
// `tint` is the rank colour.
void paint(cocos2d::CCDrawNode* node, cocos2d::CCPoint at, cocos2d::ccColor3B tint, float radius, int rank);

}
