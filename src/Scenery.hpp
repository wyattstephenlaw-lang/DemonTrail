#pragma once
#include <Geode/Geode.hpp>
#include <string>

// The sky, clouds and floating island that the trail map and the main trail page share.
// All of it is flat cartoon art with bold outlines, drawn from polygons.
namespace scenery {

// The colours of one look for the trail map (Mountain, Volcano, Desert, Night, Ocean, Candy, Space).
struct Theme {
    cocos2d::ccColor3B sky[5];                      // from the horizon up
    cocos2d::ccColor3B sunCore, sunRim, sunGlow;
    bool moon = false, stars = false;
    int sea = 0;         // the ground below the island: 0 none, 1 water, 2 lava, 3 dunes, 4 cream
    cocos2d::ccColor3B litA, litB, litC, shA, shB, shC; // the mountain: lit and shaded side, low to high
    cocos2d::ccColor3B snowLit, snowShade;
    cocos2d::ccColor3B grass, grassHi, lipLit, lipShade, lipHi;
    cocos2d::ccColor3B islandLit, islandShade, soilLit, soilShade;
    cocos2d::ccColor3B pineA, pineB, pineC, trunk;
    cocos2d::ccColor3B cloudWhite, cloudShade, cloudHaze;
    cocos2d::ccColor3B sparkle;                     // the floating lights
    cocos2d::ccColor3B path;                        // the dirt path up the mountain
    cocos2d::ccColor3B castle;                      // the castle walls once its level is open
    std::string name = "Mountain";
    int plant = 0;      // 0 pine, 1 cactus, 2 palm, 3 lollipop, 4 crystal, 5 burnt tree
    int cap = 0;        // the top of the mountain: 0 snow, 1 lava, 2 bare, 3 frosting
    bool strata = false;      // bands of sandstone across the mountain
    bool waterfalls = false;  // streams running down the rock
    bool sprinkles = false;   // candy sprinkles on the mountain
    bool crystals = false;    // glowing crystals on the slopes
    bool smoke = false;       // a plume rising from the summit
    bool snowfall = true;     // flakes blowing around the summit
};

// Picks the theme by name (anything unknown is Mountain) and sets the tree colours to match.
void applyTheme(std::string const& name);
Theme const& theme();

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
