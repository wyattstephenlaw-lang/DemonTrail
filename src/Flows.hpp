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

// A long climb from your level up to the hardest demon on the list. New players start at 2 stars. It is kept between visits
// (so it doesn't shift while you climb it); `fresh` throws the old one away and builds a new one.
void yourTrail(Done done, bool fresh = false);

// A path of `length` levels that ends at the rated level with the ID in `text`.
// A length of 0 means automatic: the further the goal is above your level, the longer the trail.
void customFromText(std::string text, int length, Done done);

// A path that ends at a specific level.
void customFor(TrailLevel target, int length, Done done);

// How many levels the Custom Trail will have (0 = automatic).
int savedLength();
void saveLength(int length);

// How hard the first level of a Custom Trail is, as a rating on the scale in Types.hpp (0 = automatic).
double savedStart();
void saveStart(double rating);

}
