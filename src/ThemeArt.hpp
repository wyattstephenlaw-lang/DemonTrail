#pragma once
#include <Geode/Geode.hpp>
#include <vector>

// Scenery that belongs to one map theme only: lava and smoke for Volcano, dunes and balloons for
// Desert, an aurora for Night, a sea with sailboats for Ocean, sweets for Candy, planets and
// crystals for Space. The Mountain theme adds nothing here.
namespace themeart {

// The ground far below the island (sea, lava, dunes or cream). Returns how high it reaches.
void ground(cocos2d::CCNode* world, float W, float baseY, bool animate);

// Extra sky: aurora, planets, nebulae, shooting stars.
void sky(cocos2d::CCNode* world, float W, float Hc, float baseY, bool animate);

// The top of the mountain and what covers its slopes. `left` and `right` are the two edges, bottom
// to top, and meet at `peak`.
void mountain(cocos2d::CCNode* world, std::vector<cocos2d::CCPoint> const& left, std::vector<cocos2d::CCPoint> const& right,
              cocos2d::CCPoint peak, float baseY, int levels);

// Things that move around the scene: boats, balloons, candies, embers, asteroids, smoke.
void ambient(cocos2d::CCNode* world, float W, float Hc, float baseY, cocos2d::CCPoint peak, float baseHalf);

}
