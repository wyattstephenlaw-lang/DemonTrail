#include "Deco.hpp"
#include <map>

namespace {
    std::map<int, deco::Entry> s_entries;
    bool s_shown = false;
    int s_token = 0;
}

int deco::claim(std::vector<TrailLevel> const& levels) {
    s_entries.clear();
    int index = 0;
    for (auto const& lvl : levels) {
        index++;
        s_entries[lvl.id] = {index, lvl};
    }
    s_shown = false;
    return ++s_token;
}

void deco::release(int token) {
    if (token != s_token) return; // a newer list took over
    s_entries.clear();
    s_shown = false;
}

void deco::setShown(int token, bool shown) {
    if (token != s_token) return;
    s_shown = shown;
}

bool deco::active() { return s_shown && !s_entries.empty(); }

deco::Entry const* deco::find(int levelId) {
    auto it = s_entries.find(levelId);
    return it == s_entries.end() ? nullptr : &it->second;
}
