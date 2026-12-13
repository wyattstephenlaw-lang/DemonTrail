#pragma once
#include "Types.hpp"
#include <functional>
#include <string>

// The ways a trail can be put together. Each one finishes with an Outcome.
namespace flows {

struct Outcome {
    bool ok = false;
    Trail trail;
    std::string error;
    bool custom = false; // made with Custom Trail: it gets saved automatically
};

using Done = std::function<void(Outcome)>;

// A long climb from your level up to the hardest demon on the list. It is kept between visits
// (so it doesn't shift while you climb it); `fresh` throws the old one away and builds a new one.
void yourTrail(Done done, bool fresh = false);

// A path of `length` demons that ends at the demon with the level ID in `text`.
void customFromText(std::string text, int length, Done done);

// A path that ends at a specific demon.
void customFor(TrailLevel target, int length, Done done);

// How many levels the Custom Trail will have by default.
int savedLength();
void saveLength(int length);

}
