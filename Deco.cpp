#include "Deco.hpp"
#include <map>

namespace {
    std::map<int, deco::Entry> s_entries;
    bool s_shown = false;
    bool s_pick = false;
    int s_token = 0;
    std::function<void(TrailLevel)> s_onPick;
}

int deco::claim(std::vector<TrailLevel> const& levels, bool pickMode, std::function<void(TrailLevel)> onPick) {
    s_entries.clear();
    int index = 0;
    for (auto const& lvl : levels) {
        index++;
        s_entries[lvl.id] = {index, lvl};
    }
    s_pick = pickMode;
    s_onPick = std::move(onPick);
    s_shown = false;
    return ++s_token;
}

void deco::release(int token) {
    if (token != s_token) return; // a newer list took over
    s_entries.clear();
    s_shown = false;
    s_pick = false;
    s_onPick = nullptr;
}

void deco::setShown(int token, bool shown) {
    if (token != s_token) return;
    s_shown = shown;
}

bool deco::active() { return s_shown && !s_entries.empty(); }
bool deco::pickMode() { return s_pick; }

deco::Entry const* deco::find(int levelId) {
    auto it = s_entries.find(levelId);
    return it == s_entries.end() ? nullptr : &it->second;
}

void deco::pick(int levelId) {
    auto it = s_entries.find(levelId);
    if (it == s_entries.end() || !s_onPick) return;
    auto cb = s_onPick;
    auto level = it->second.level;
    cb(std::move(level));
}
