#pragma once

// "TIER UP!" popup, shown on the level screen right after you leave a demon (or star level) you just beat,
// but only when beating it moved you into a higher tier.
namespace tierup {

// Called when a level is opened: remembers whether it was already beaten and what your tier was.
void begin(class GJGameLevel* level);

// Called when the level is left: if it was just beaten and that raised your tier, the popup is shown shortly afterwards.
void finish(class GJGameLevel* level);

}
