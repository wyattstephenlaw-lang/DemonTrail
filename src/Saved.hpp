#pragma once
#include "Types.hpp"
#include <optional>
#include <string>
#include <vector>

// Trails you keep, how far you had got in each one, and the names of the levels in the trails
// you have looked at (so the level page can offer a Startpos button for them).
namespace saved {

std::vector<Trail> const& all();

std::string keyOf(Trail const& trail);

bool contains(Trail const& trail);
void add(Trail const& trail);     // newest first; the same trail replaces its older copy
void remove(size_t index);
// A trail you changed (a level swapped or skipped): the saved copy and "Your Trail" follow.
void replace(Trail const& old, Trail const& updated);

// "Your Trail" is kept between visits, so it doesn't change while you are climbing it.
std::optional<Trail> loadYours();
void storeYours(Trail const& trail);
void clearYours();

// A trail as a short piece of text you can send to a friend, and the way back.
std::string shareCode(Trail const& trail);
std::optional<Trail> parseCode(std::string const& text);

// How many levels of this trail had been beaten in a row the last time its map was opened.
// -1 = never opened.
int lastSeen(Trail const& trail);
void setLastSeen(Trail const& trail, int count);

// Levels you chose to skip on a trail map: they count as passed, so the next level opens.
bool isSkipped(int levelId);
void skip(int levelId);

// Remember a trail that was just opened, so its levels get the Startpos button on their page.
void remember(Trail const& trail);

// The name of a level that belongs to a saved or recently opened trail.
std::optional<std::string> nameFor(int levelId);

}
