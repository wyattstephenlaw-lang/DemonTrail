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

// Ten demons climbing from your level up to your first extreme.
void yourTrail(Done done);

// A path of `length` demons that ends at the demon with the level ID in `text`.
void customFromText(std::string text, int length, Done done);

// A path that ends at a specific demon.
void customFor(TrailLevel target, int length, Done done);

// How many levels the Custom Trail will have by default.
int savedLength();
void saveLength(int length);

}
