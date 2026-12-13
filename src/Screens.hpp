#pragma once
#include "Flows.hpp"
#include "Types.hpp"
#include <Geode/Geode.hpp>
#include <functional>
#include <vector>

namespace screens {

// The Trail button was pressed on the Create page.
void openFromCreate();

// Check every level again from scratch (used by Stats > Recheck).
void rescan();

// Show a trail as a mountain map with the path winding up it (up to 12 levels).
void showMap(Trail trail, bool replaceCurrent);

// Show a finished trail as a list of real GD level cells.
void showTrail(Trail trail, bool replaceCurrent);

// Several demons matched a typed name: show them and let the player pick one.
// `onPick` also gets the picker screen itself, so it can show a spinner on it.
void showPicker(std::vector<TrailLevel> choices, std::function<void(TrailLevel, cocos2d::CCNode*)> onPick);

// Do the right thing with what a flow produced: show the trail, a picker, or the error.
void handle(flows::Outcome outcome, bool replaceCurrent);

// Start a trail that ends at a specific demon, with a spinner on `host` while it builds.
void startCustomFor(TrailLevel target, int length, bool replaceCurrent, cocos2d::CCNode* host);

}
