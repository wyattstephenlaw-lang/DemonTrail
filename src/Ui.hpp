#pragma once
#include <Geode/Geode.hpp>
#include <functional>
#include <string>

namespace ui {

// Bitmap label that shrinks to fit `maxWidth`.
cocos2d::CCLabelBMFont* fitLabel(std::string const& text, char const* font, float scale, float maxWidth);

// A normal GD text button (ButtonSprite inside a CCMenuItemSpriteExtra).
CCMenuItemSpriteExtra* textButton(
    char const* text, int width, cocos2d::CCObject* target, cocos2d::SEL_MenuHandler selector,
    char const* texture = "GJ_button_01.png", float scale = 0.7f, float height = 28.f
);

// The green two-tone button used on GD's Create page: icon above, name below.
// `iconFile` is one of this mod's icon images, e.g. "icon_trail.png".
// `fit` shrinks the whole thing a little; `dropFraction` moves it down by that share of its height.
cocos2d::CCNode* greenButton(char const* label, char const* iconFile, cocos2d::CCSize size,
                             float fit = 0.98f, float dropFraction = 0.f);

// GD-style screen frame: coloured background, the two corner pieces.
void addFrame(cocos2d::CCLayer* layer);

// Top-left back arrow. Returns the menu it lives in.
cocos2d::CCMenu* addBackButton(cocos2d::CCLayer* layer, cocos2d::SEL_MenuHandler selector);

// Spinner that sits over `parent` until you call fadeAndRemove() on it.
LoadingCircle* busy(cocos2d::CCNode* parent);

// Opens GD's level search for a query.
void openLevelSearch(std::string const& query);

void showError(std::string const& message);

std::string tierText(double rating);

// A colour for a tier: green (easy) through yellow, orange and red to purple (the hardest).
cocos2d::ccColor3B tierColor(double rating);
// A rough name for a tier, used for labels ("Easy", "Medium", ...).
std::string tierName(double rating);

// Looks for a startpos copy of a level and opens the search results. It searches the level's name
// plus "st", and keeps only the levels that use the same song, so a different level that happens
// to share the name (two different "Burnout"s) is left out.
void openStartpos(int levelId, std::string const& name);

// Pushes a new screen on top of the current one.
void pushLayer(cocos2d::CCLayer* layer);
// Swaps the current screen for another one.
void replaceLayer(cocos2d::CCLayer* layer);
void popLayer();

// The colour of the Create page, so our screens match it.
cocos2d::ccColor3B background();
void setBackground(cocos2d::ccColor3B color);

// GD's progress bar.
struct Bar {
    cocos2d::CCNode* node = nullptr;
    cocos2d::CCSprite* fill = nullptr;
    cocos2d::CCSize texture;
};
Bar makeBar(float width, cocos2d::ccColor3B color);
void setBar(Bar& bar, float fraction);

}
