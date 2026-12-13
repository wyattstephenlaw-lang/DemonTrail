#include "Saved.hpp"
#include <Geode/Geode.hpp>
#include <Geode/utils/base64.hpp>
#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

using namespace geode::prelude;

namespace {
    constexpr size_t kMaxSaved = 40;

    std::string clean(std::string s) {
        for (auto& c : s) {
            if (c == '|' || c == '\n' || c == '\r') c = ' ';
        }
        return s;
    }

    std::string savedFile() { return Mod::get()->getSaveDir().string() + "/saved-trails.txt"; }
    std::string progressFile() { return Mod::get()->getSaveDir().string() + "/trail-progress.txt"; }

    std::string yoursFile() { return Mod::get()->getSaveDir().string() + "/your-trail.txt"; }

    std::vector<Trail> readTrails(std::string const& path) {
        std::vector<Trail> s_trails;
        {
            std::ifstream in(path);
            std::string line;
            while (std::getline(in, line)) {
                if (line.size() > 2 && line[0] == 'T' && line[1] == '|') {
                    Trail t;
                    t.title = line.substr(2);
                    s_trails.push_back(std::move(t));
                } else if (line.size() > 2 && line[0] == 'L' && line[1] == '|' && !s_trails.empty()) {
                    // L|id|rating|name|creator
                    std::vector<std::string> parts;
                    std::stringstream ss(line.substr(2));
                    std::string part;
                    while (std::getline(ss, part, '|')) parts.push_back(part);
                    if (parts.size() < 3) continue;
                    try {
                        TrailLevel l;
                        l.id = std::stoi(parts[0]);
                        l.rating = std::stod(parts[1]);
                        l.name = parts[2];
                        l.creator = parts.size() > 3 ? parts[3] : std::string("-");
                        s_trails.back().levels.push_back(std::move(l));
                    } catch (...) {}
                }
            }
            s_trails.erase(std::remove_if(s_trails.begin(), s_trails.end(),
                [](Trail const& t) { return t.levels.empty(); }), s_trails.end());
        }
        return s_trails;
    }

    void writeTrails(std::string const& path, std::vector<Trail> const& trails) {
        std::ofstream out(path, std::ios::trunc);
        if (!out) return;
        for (auto const& t : trails) {
            out << "T|" << clean(t.title) << "\n";
            for (auto const& l : t.levels) {
                out << "L|" << l.id << "|" << l.rating << "|" << clean(l.name) << "|" << clean(l.creator) << "\n";
            }
        }
    }

    std::vector<Trail>& store() {
        static std::vector<Trail> s_trails;
        static bool s_loaded = false;
        if (!s_loaded) {
            s_loaded = true;
            s_trails = readTrails(savedFile());
        }
        return s_trails;
    }

    void writeStore() { writeTrails(savedFile(), store()); }

    std::map<std::string, int>& progress() {
        static std::map<std::string, int> s_progress;
        static bool s_loaded = false;
        if (!s_loaded) {
            s_loaded = true;
            std::ifstream in(progressFile());
            std::string line;
            while (std::getline(in, line)) {
                auto bar = line.rfind('|');
                if (bar == std::string::npos) continue;
                try { s_progress[line.substr(0, bar)] = std::stoi(line.substr(bar + 1)); } catch (...) {}
            }
        }
        return s_progress;
    }

    void writeProgress() {
        std::ofstream out(progressFile(), std::ios::trunc);
        if (!out) return;
        for (auto const& [key, count] : progress()) out << key << "|" << count << "\n";
    }

    std::map<int, std::string>& recent() {
        static std::map<int, std::string> s_recent;
        return s_recent;
    }
}

std::vector<Trail> const& saved::all() { return store(); }

std::string saved::keyOf(Trail const& trail) {
    int last = trail.levels.empty() ? 0 : trail.levels.back().id;
    return fmt::format("{}#{}#{}", clean(trail.title), last, trail.levels.size());
}

bool saved::contains(Trail const& trail) {
    auto key = keyOf(trail);
    for (auto const& t : store()) {
        if (keyOf(t) == key) return true;
    }
    return false;
}

void saved::add(Trail const& trail) {
    if (trail.levels.empty()) return;
    auto& list = store();
    auto key = keyOf(trail);
    list.erase(std::remove_if(list.begin(), list.end(), [&](Trail const& t) { return keyOf(t) == key; }), list.end());
    list.insert(list.begin(), trail);
    if (list.size() > kMaxSaved) list.resize(kMaxSaved);
    writeStore();
    saved::remember(trail);
}

void saved::replace(Trail const& old, Trail const& updated) {
    auto oldKey = keyOf(old);
    auto& list = store();
    for (auto& t : list) {
        if (keyOf(t) == oldKey) {
            t = updated;
            writeStore();
            break;
        }
    }
    auto& prog = progress();
    auto it = prog.find(oldKey);
    if (it != prog.end()) {
        int value = it->second;
        prog.erase(it);
        prog[keyOf(updated)] = value;
        writeProgress();
    }
    if (auto yours = saved::loadYours(); yours && keyOf(*yours) == oldKey) saved::storeYours(updated);
    saved::remember(updated);
}

void saved::remove(size_t index) {
    auto& list = store();
    if (index >= list.size()) return;
    progress().erase(keyOf(list[index]));
    list.erase(list.begin() + static_cast<std::ptrdiff_t>(index));
    writeStore();
    writeProgress();
}

int saved::lastSeen(Trail const& trail) {
    auto& map = progress();
    auto it = map.find(keyOf(trail));
    return it == map.end() ? -1 : it->second;
}

void saved::setLastSeen(Trail const& trail, int count) {
    progress()[keyOf(trail)] = count;
    writeProgress();
}

void saved::remember(Trail const& trail) {
    for (auto const& l : trail.levels) recent()[l.id] = l.name;
}

std::optional<std::string> saved::nameFor(int levelId) {
    auto it = recent().find(levelId);
    if (it != recent().end()) return it->second;
    for (auto const& t : store()) {
        for (auto const& l : t.levels) {
            if (l.id == levelId) return l.name;
        }
    }
    return std::nullopt;
}

std::optional<Trail> saved::loadYours() {
    auto list = readTrails(yoursFile());
    if (list.empty()) return std::nullopt;
    return list.front();
}

void saved::storeYours(Trail const& trail) {
    writeTrails(yoursFile(), {trail});
    saved::remember(trail);
}

void saved::clearYours() {
    writeTrails(yoursFile(), {});
}


namespace {
    constexpr char const* kCodeStart = "LevelTrail:";
}

std::string saved::shareCode(Trail const& trail) {
    std::string body = clean(trail.title) + "\n";
    for (auto const& l : trail.levels) {
        body += fmt::format("{}|{}|{}|{}\n", l.id, l.rating, clean(l.name), clean(l.creator));
    }
    return kCodeStart + geode::utils::base64::encode(std::string_view(body), geode::utils::base64::Base64Variant::Url);
}

std::optional<Trail> saved::parseCode(std::string const& text) {
    auto at = text.find(kCodeStart);
    if (at == std::string::npos) return std::nullopt;
    size_t begin = at + std::string(kCodeStart).size();
    size_t end = begin;
    while (end < text.size()) {
        char c = text[end];
        bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '=';
        if (!ok) break;
        end++;
    }
    auto decoded = geode::utils::base64::decodeString(std::string_view(text).substr(begin, end - begin), geode::utils::base64::Base64Variant::Url);
    if (!decoded) return std::nullopt;

    Trail trail;
    std::stringstream in(decoded.unwrap());
    std::string line;
    if (!std::getline(in, trail.title) || trail.title.empty()) return std::nullopt;
    while (std::getline(in, line)) {
        std::vector<std::string> parts;
        std::stringstream ss(line);
        std::string part;
        while (std::getline(ss, part, '|')) parts.push_back(part);
        if (parts.size() < 3) continue;
        try {
            TrailLevel l;
            l.id = std::stoi(parts[0]);
            l.rating = std::stod(parts[1]);
            l.name = parts[2];
            l.creator = parts.size() > 3 ? parts[3] : std::string("-");
            if (l.id <= 0 || l.rating < levelscale::kLowest - 0.01 || l.rating > levelscale::kHighest + 0.01) continue;
            trail.levels.push_back(std::move(l));
        } catch (...) {}
    }
    if (trail.levels.size() < 2 || trail.levels.size() > 160) return std::nullopt;
    return trail;
}

namespace {
    std::set<int> loadSkipped() {
        std::set<int> out;
        std::istringstream in(Mod::get()->getSavedValue<std::string>("skipped.ids", ""));
        std::string part;
        while (std::getline(in, part, ',')) {
            try { out.insert(std::stoi(part)); } catch (...) {}
        }
        return out;
    }
}

bool saved::isSkipped(int levelId) {
    return loadSkipped().contains(levelId);
}

void saved::skip(int levelId) {
    auto ids = loadSkipped();
    ids.insert(levelId);
    std::string text;
    for (int id : ids) text += std::to_string(id) + ",";
    Mod::get()->setSavedValue<std::string>("skipped.ids", text);
}
