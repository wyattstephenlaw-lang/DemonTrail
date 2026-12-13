#pragma once
#include <Geode/Geode.hpp>

// The sky, clouds and floating island that the trail map and the main trail page share.
// All of it is flat cartoon art with bold outlines, drawn from polygons.
namespace scenery {

// A daytime sky from y = 0 up to `height`: pale near the bottom, deeper blue higher up.
void sky(cocos2d::CCNode* parent, float width, float height, int z);

// A sun with a soft glow.
void sun(cocos2d::CCNode* parent, cocos2d::CCPoint at, float scale, int z);

// A puffy cartoon cloud about 120 * scale wide, centred on its own origin. `haze` (0 to 1) fades
// it towards the sky, for clouds that are far away.
cocos2d::CCNode* cloud(float scale, float haze);

// A small floating island, about 90 * scale wide. It bobs up and down slowly when `bob` is set.
cocos2d::CCNode* islet(float scale, int seed, bool bob);

// A little rocky peak with a snow cap, standing on `baseY`.
void sidePeak(cocos2d::CCDrawNode* node, cocos2d::CCPoint apex, float halfBase, float baseY, float snow);

// A mountain colour for the given height fraction (0 = foot, 1 = summit), lit or in shade.
cocos2d::ccColor3B rockColor(float f, bool lit);

struct Island {
    cocos2d::CCDrawNode* back = nullptr;  // rock, soil and the grass top (behind the mountain)
    cocos2d::CCDrawNode* front = nullptr; // the grass lip in front of the mountain's foot
};

// The big island: a grassy ellipse of half-width `rx` and half-height `ry` centred on (cx, baseY),
// with soil and rock hanging down `depth` below it. The two nodes are added to `parent`.
Island island(cocos2d::CCNode* parent, float cx, float baseY, float rx, float ry, float depth, int zBack, int zFront);

}
