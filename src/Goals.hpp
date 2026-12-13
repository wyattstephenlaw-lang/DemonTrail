#pragma once
#include <Geode/Geode.hpp>
#include <string>

// Achievements, a daily and a weekly goal, and the rewards they unlock: titles, medal styles and
// map marker styles. Rewards are cosmetic and live inside the mod.
namespace goals {

// What is equipped (saved). A title of -1 means none; medal 0 and marker 0 are the plain defaults.
int equippedTitle();
int equippedMedal();
int equippedMarker();
std::string titleName(int index);

// Draws a rank medal of the equipped style around `c` into `node` (clear it first). `radius` is the
// outer size (35 is the usual one). `burst` adds the spiky rays that the rank-up animation uses.
void drawMedal(cocos2d::CCDrawNode* node, cocos2d::CCPoint c, cocos2d::ccColor3B tint, int style, float radius, bool burst, int rank);

// The figure that stands over your current level on the trail map (nothing for the plain marker).
void addMarkerFigure(cocos2d::CCNode* parent);

// A rated level was just beaten. `ratingBefore` is your level before it (0 for a new player).
void onBeaten(double rating, double ratingBefore, bool rankedUp);

// The last level (the castle) of Your Trail was beaten.
void markSummit();

// Looks at everything you have done and unlocks what is earned (a small notice appears for each).
void check();

// The Goals screen.
void showScreen();

}
