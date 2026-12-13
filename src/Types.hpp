#pragma once
#include <string>
#include <vector>

// One demon, as described by GDDL (gdladder.com).
struct TrailLevel {
    int id = 0;
    std::string name;
    std::string creator;
    std::string difficulty;
    double rating = 0.0; // GDDL tier rating, about 1 (easiest) to 39 (hardest)
};

struct Trail {
    std::string title;
    std::vector<TrailLevel> levels;
};
