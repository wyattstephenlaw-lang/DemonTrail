#pragma once
#include <Geode/Geode.hpp>

// "Choose a level" mode for Custom Trail: GD's search is opened, its level buttons say "Choose",
// and the one you press becomes the goal of the trail.
namespace choose {

inline bool g_on = false;
inline int g_level = 0;    // how many screens were open when it started (the Trail page is the top one)
inline int g_picked = 0;   // the level ID that was chosen, waiting for the Trail page to pick it up

inline void begin() {
    g_on = true;
    g_picked = 0;
    g_level = cocos2d::CCDirector::get()->sceneCount();
}

// true only while GD's search screens are open on top of the Trail page
inline bool active() {
    if (!g_on) return false;
    if (cocos2d::CCDirector::get()->sceneCount() <= g_level) {
        g_on = false;
        return false;
    }
    return true;
}

// goes back to the Trail page, which then builds the trail
inline void pick(int levelId) {
    g_picked = levelId;
    g_on = false;
    cocos2d::CCDirector::get()->popToSceneStackLevel(g_level);
}

inline int take() {
    int id = g_picked;
    g_picked = 0;
    return id;
}

}
