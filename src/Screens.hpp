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

// Show a trail as a mountain map you scroll up. Levels open one after another.
void showMap(Trail trail, bool replaceCurrent);

// Show a finished trail as a list of real GD level cells.
void showTrail(Trail trail, bool replaceCurrent);

// The trails you have saved.
void showSaved();

// Your level and how many levels you have beaten at each difficulty.
void showStats();

// The rank ladder, your hardest levels, and the friends and top-player boards.
void showRanks();

// The "Choose your goal level" screen of Custom Trail (search or browse, then press Choose).
void showPicker();

// Do the right thing with what a flow produced: show the trail map, or the error.
void handle(flows::Outcome outcome, bool replaceCurrent);

}
