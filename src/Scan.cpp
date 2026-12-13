#include "Scan.hpp"
#include "Gddl.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <functional>
#include <cctype>
#include <cmath>
#include <map>
#include <sstream>

using namespace geode::prelude;

namespace {
    constexpr int kSectionSize = 40;
    constexpr int kParallel = 3;

    // id -> (rating, name). rating < 0 means "not a classic demon".
    struct Known {
        double rating = -1.0;
        std::string name;
    };

    std::map<int, Known>& cache() {
        static std::map<int, Known> s_cache;
        static bool s_loaded = false;
        if (!s_loaded) {
            s_loaded = true;
            std::istringstream in(Mod::get()->getSavedValue<std::string>("scan.cache"));
            std::string line;
            while (std::getline(in, line)) {
                auto a = line.find('|');
                if (a == std::string::npos) continue;
                auto b = line.find('|', a + 1);
                if (b == std::string::npos) continue;
                try {
                    int id = std::stoi(line.substr(0, a));
                    Known k;
                    k.rating = std::stod(line.substr(a + 1, b - a - 1));
                    k.name = line.substr(b + 1);
                    s_cache[id] = std::move(k);
                } catch (...) {}
            }
        }
        return s_cache;
    }

    void saveCache() {
        std::string out;
        for (auto const& [id, k] : cache()) {
            out += fmt::format("{}|{:.4f}|{}\n", id, k.rating, k.name);
        }
        Mod::get()->setSavedValue<std::string>("scan.cache", out);
    }

    // Level IDs your save says you completed. The key format comes from the game itself,
    // so this keeps working even if the format isn't what I expect.
    std::vector<int> completedIds() {
        std::vector<int> ids;
        auto gsm = GameStatsManager::sharedState();
        if (!gsm || !gsm->m_completedLevels) return ids;

        std::string sample = gsm->getLevelKey(1234567, true, false, false, false);
        std::string prefix;
        if (sample.size() >= 7 && sample.substr(sample.size() - 7) == "1234567") {
            prefix = sample.substr(0, sample.size() - 7);
        }

        for (auto [keyView, value] : CCDictionaryExt<std::string_view>(gsm->m_completedLevels)) {
            (void)value;
            std::string key(keyView);
            if (key.size() <= prefix.size() || key.compare(0, prefix.size(), prefix) != 0) continue;
            std::string rest = key.substr(prefix.size());
            if (rest.empty() || rest.size() > 9) continue;
            if (!std::all_of(rest.begin(), rest.end(), [](unsigned char c) { return std::isdigit(c) != 0; })) continue;
            int id = std::stoi(rest);
            if (id > 0) ids.push_back(id);
        }
        std::sort(ids.begin(), ids.end());
        ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
        return ids;
    }

    // Waits a moment, then runs a function. Used to retry a lookup GDDL turned away.
    class RetryTimer : public CCNode {
    public:
        std::function<void()> m_fn;
        static void run(float delay, std::function<void()> fn) {
            auto scene = CCDirector::get()->getRunningScene();
            if (!scene) {
                fn();
                return;
            }
            auto timer = new RetryTimer();
            timer->init();
            timer->autorelease();
            timer->m_fn = std::move(fn);
            scene->addChild(timer);
            timer->scheduleOnce(schedule_selector(RetryTimer::fire), delay);
        }
        void fire(float) {
            auto fn = std::move(m_fn);
            this->removeFromParent();
            if (fn) fn();
        }
    };

    struct RunState {
        std::vector<int> todo;
        std::map<int, int> tries;
        size_t next = 0;
        int inFlight = 0;      // requests on the wire or waiting to be retried
        int finished = 0;
        int alreadyKnown = 0;
        int total = 0;
        int demonsFound = 0;
        std::string lastDemon;
        int failures = 0;      // levels in a row that GDDL would not answer for
        bool stopped = false;
        std::string error;
        scan::ProgressCallback onProgress;
        scan::DoneCallback onDone;
        std::shared_ptr<bool> cancelled;
    };

    void report(std::shared_ptr<RunState> const& st) {
        if (!st->onProgress) return;
        scan::Progress p;
        p.total = st->total;
        p.checked = st->alreadyKnown + st->finished;
        p.sections = std::max(1, static_cast<int>((st->todo.size() + kSectionSize - 1) / kSectionSize));
        int position = std::min(st->finished, static_cast<int>(st->todo.size()) - 1);
        if (position < 0) position = 0;
        p.section = std::min(p.sections, position / kSectionSize + 1);
        p.firstInSection = st->alreadyKnown + (p.section - 1) * kSectionSize + 1;
        p.lastInSection = std::min(st->alreadyKnown + static_cast<int>(st->todo.size()), st->alreadyKnown + p.section * kSectionSize);
        p.demonsFound = st->demonsFound;
        p.lastDemon = st->lastDemon;
        st->onProgress(p);
    }

    void finishRun(std::shared_ptr<RunState> const& st) {
        saveCache();
        if (st->onDone) {
            auto done = std::move(st->onDone);
            st->onDone = nullptr;
            done(st->error.empty(), st->error);
        }
    }

    bool isCancelled(std::shared_ptr<RunState> const& st) {
        return st->cancelled && *st->cancelled;
    }

    void pump(std::shared_ptr<RunState> st);

    void lookupOne(std::shared_ptr<RunState> st, int id) {
        gddl::lookup(id, [st, id](gddl::Lookup result) {
            if (isCancelled(st)) {
                st->inFlight--;
                saveCache();
                return;
            }

            if (result.status == gddl::LookupStatus::Failed) {
                int tries = ++st->tries[id];
                if (tries < 4) {
                    // GDDL may just be busy: wait a little longer each time, then ask again
                    RetryTimer::run(1.5f * tries, [st, id]() {
                        if (isCancelled(st)) {
                            st->inFlight--;
                            saveCache();
                            return;
                        }
                        lookupOne(st, id);
                    });
                    return;
                }
                st->inFlight--;
                st->failures++;
                if (st->failures >= 5 && st->error.empty()) {
                    std::string why = result.code > 0
                        ? fmt::format("GDDL answered with error {}.", result.code)
                        : std::string("Couldn't connect to GDDL.");
                    st->error = fmt::format("{} Try again in a minute.", why);
                    st->stopped = true;
                }
            } else {
                st->inFlight--;
                st->failures = 0;
                Known k;
                if (result.status == gddl::LookupStatus::Demon) {
                    k.rating = result.level.rating;
                    k.name = result.level.name;
                    // keep the saved text on one line
                    std::replace(k.name.begin(), k.name.end(), '|', ' ');
                    std::replace(k.name.begin(), k.name.end(), '\n', ' ');
                    st->demonsFound++;
                    st->lastDemon = k.name;
                }
                cache()[id] = std::move(k);
                st->finished++;
                if (st->finished % 25 == 0) saveCache();
                report(st);
            }
            pump(st);
        });
    }

    void pump(std::shared_ptr<RunState> st) {
        if (isCancelled(st)) st->stopped = true;
        while (!st->stopped && st->inFlight < kParallel && st->next < st->todo.size()) {
            int id = st->todo[st->next++];
            st->inFlight++;
            lookupOne(st, id);
        }
        if (st->inFlight == 0 && (st->stopped || st->next >= st->todo.size())) {
            if (!isCancelled(st)) finishRun(st);
            else saveCache();
        }
    }
}

int scan::pending() {
    int count = 0;
    auto& known = cache();
    for (int id : completedIds()) {
        if (!known.contains(id)) count++;
    }
    return count;
}

void scan::run(ProgressCallback onProgress, DoneCallback onDone, std::shared_ptr<bool> cancelled) {
    auto st = std::make_shared<RunState>();
    auto ids = completedIds();
    auto& known = cache();
    st->total = static_cast<int>(ids.size());
    for (int id : ids) {
        if (known.contains(id)) {
            st->alreadyKnown++;
            if (known[id].rating > 0.0) st->demonsFound++;
        } else {
            st->todo.push_back(id);
        }
    }
    st->onProgress = std::move(onProgress);
    st->onDone = std::move(onDone);
    st->cancelled = std::move(cancelled);

    // start from the oldest levels so the "section" counter climbs steadily
    report(st);
    pump(st);
}

void scan::clearCache() {
    cache().clear();
    saveCache();
}

std::vector<scan::Beaten> scan::beatenDemons() {
    std::vector<Beaten> out;
    auto& known = cache();
    for (int id : completedIds()) {
        auto it = known.find(id);
        if (it == known.end() || it->second.rating <= 0.0) continue;
        out.push_back({id, it->second.rating, it->second.name});
    }
    return out;
}

Skill skill::compute(std::vector<scan::Beaten> const& beaten) {
    Skill s;
    s.beaten = static_cast<int>(beaten.size());
    std::vector<double> ratings;
    for (auto const& b : beaten) {
        ratings.push_back(b.rating);
        if (b.rating > s.hardestRating) {
            s.hardestRating = b.rating;
            s.hardestName = b.name;
        }
        int tier = static_cast<int>(std::lround(b.rating));
        for (int i = 0; i < kBands; i++) {
            if (tier >= kBandLo[i] && tier <= kBandHi[i]) {
                s.perBand[i]++;
                break;
            }
        }
    }
    if (ratings.empty()) return s;

    // The k-th hardest demon you've beaten, so one or two lucky hard ones among lots of
    // easy ones don't make you a hard demon player. k grows as you beat more demons.
    std::sort(ratings.begin(), ratings.end(), std::greater<double>());
    size_t n = ratings.size();
    if (n < 3) {
        double sum = 0.0;
        for (double r : ratings) sum += r;
        s.rating = sum / n;
    } else {
        size_t k = std::clamp<size_t>(n / 8, 3, 6);
        s.rating = ratings[k - 1];
    }
    return s;
}

double skill::manualRating() {
    return Mod::get()->getSavedValue<double>("skill.manual");
}

void skill::setManualRating(double rating) {
    if (rating < 0.0) rating = 0.0;
    if (rating > 39.0) rating = 39.0;
    Mod::get()->setSavedValue<double>("skill.manual", rating);
}

double skill::effective(Skill const& s) {
    double manual = manualRating();
    return manual > 0.0 ? manual : s.rating;
}
