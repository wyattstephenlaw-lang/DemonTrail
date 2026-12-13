#pragma once
#include "Types.hpp"
#include <functional>
#include <string>
#include <vector>

// The ways a trail can be put together. Each one finishes with an Outcome.
namespace flows {

struct Outcome {
    bool ok = false;
    Trail trail;
    std::string error;
    std::vector<TrailLevel> choices; // several demons matched a typed name: pick one
};

using Done = std::function<void(Outcome)>;

// Ten demons climbing from your level upward.
void yourTrail(Done done);

// A path of `length` demons that ends at the demon named / numbered in `text`.
void customFromText(std::string text, int length, Done done);

// A path that ends at a specific demon.
void customFor(TrailLevel target, int length, Done done);

// Ten demons climbing through one band of tiers.
void tier(int lo, int hi, Done done);

// A path to a random demon a little above your level.
void random(Done done);

// How many levels the Custom Trail will have by default.
int savedLength();
void saveLength(int length);

}
