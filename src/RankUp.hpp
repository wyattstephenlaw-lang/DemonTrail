#pragma once
#include <string>

// The big "new rank" animation: light beams, the medal slamming down with a shockwave and confetti,
// and the rank name appearing letter by letter.
namespace rankup {

// `rank` is the rank index (see ui::rankName). `levelName` is the level you just beat, or empty.
// `level` is your difficulty number, shown inside the medal (0 = show the rank number).
// `welcome` is for the very first time the mod shows you your rank.
void show(int rank, std::string const& levelName, bool welcome, double level = 0.0);

}
