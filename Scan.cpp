#include "Scan.hpp"
#include "Gddl.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <functional>
#include <cctype>
#include <cmath>
#include <map>
#include <set>
#include <sstream>

using namespace geode::prelude;

namespace {
    constexpr int kSectionSize = 40;
    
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

    // Waits a moment, then runs a function.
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

    // Asks GD's own servers about up to 10 levels at once.
    class BatchLoader : public CCObject, public LevelManagerDelegate {
    public:
        std::function<void(bool, CCArray*)> m_cb;

        ~BatchLoader() override {
            auto glm = GameLevelManager::sharedState();
            if (glm && glm->m_levelManagerDelegate == this) glm->m_levelManagerDelegate = nullptr;
        }

        void request(std::vector<int> const& ids, std::function<void(bool, CCArray*)> cb) {
            m_cb = std::move(cb);
            std::vector<std::string> strs;
            for (int id : ids) strs.push_back(std::to_string(id));
            auto glm = GameLevelManager::sharedState();
            glm->m_levelManagerDelegate = this;
            auto search = GJSearchObject::create(SearchType::Type19, string::join(strs, ","));
            auto stored = glm->getStoredOnlineLevels(search->getKey());
            if (stored) this->loadLevelsFinished(stored, "");
            else glm->getOnlineLevels(search);
        }

        void fire(bool ok, CCArray* levels) {
            auto cb = std::move(m_cb);
            m_cb = nullptr;
            if (cb) cb(ok, levels);
        }

        void loadLevelsFinished(CCArray* levels, char const*) override { this->fire(true, levels); }
        void loadLevelsFailed(char const*) override { this->fire(false, nullptr); }
        void loadLevelsFinished(CCArray* levels, char const* key, int) override { this->loadLevelsFinished(levels, key); }
        void loadLevelsFailed(char const* key, int) override { this->loadLevelsFailed(key); }
    };

    struct RunState {
        std::vector<int> todo;            // levels nobody has looked at yet
        size_t aNext = 0;                 // next batch start in `todo`
        int aDone = 0;                    // levels GD has told us about
        std::vector<int> candidates;      // demons (or unknown) that GDDL must rate
        size_t bNext = 0;
        int bDone = 0;
        bool inB = false;
        std::map<int, int> tries;
        int batchTries = 0;
        int serial = 0;                   // guards against a late answer from an old request
        Ref<BatchLoader> loader;
        float gap = 0.35f;                // pause between GDDL requests, grows when it says "slow down"
        int alreadyKnown = 0;
        int knownDemons = 0;
        int confirmed = 0;
        int total = 0;
        int failures = 0;
        int skipped = 0;
        std::string lastDemon;
        std::string note;
        bool stopped = false;
        std::string error;
        scan::ProgressCallback onProgress;
        scan::DoneCallback onDone;
        std::shared_ptr<bool> cancelled;
    };

    bool isCancelled(std::shared_ptr<RunState> const& st) {
        return st->cancelled && *st->cancelled;
    }

    void report(std::shared_ptr<RunState> const& st) {
        if (!st->onProgress) return;
        scan::Progress p;
        p.total = st->total;
        int todoCount = static_cast<int>(st->todo.size());
        if (!st->inB) {
            float a = todoCount > 0 ? static_cast<float>(st->aDone) / static_cast<float>(todoCount) : 1.f;
            p.fraction = 0.7f * a;
            int sections = std::max(1, (todoCount + kSectionSize - 1) / kSectionSize);
            int pos = std::min(st->aDone, std::max(0, todoCount - 1));
            int section = std::min(sections, pos / kSectionSize + 1);
            int first = st->alreadyKnown + (section - 1) * kSectionSize + 1;
            int last = std::min(st->alreadyKnown + todoCount, st->alreadyKnown + section * kSectionSize);
            p.status = fmt::format("Checking levels {}-{} of {}", first, last, st->total);
            p.section = fmt::format("Section {} of {}", section, sections);
            p.demonsFound = st->knownDemons + static_cast<int>(st->candidates.size());
        } else {
            int cands = static_cast<int>(st->candidates.size());
            float b = cands > 0 ? static_cast<float>(st->bDone) / static_cast<float>(cands) : 1.f;
            p.fraction = 0.7f + 0.3f * b;
            p.status = fmt::format("Rating your demons: {} of {}", std::min(st->bDone + 1, cands), cands);
            p.section = "Last step";
            p.demonsFound = st->knownDemons + st->confirmed;
        }
        p.note = !st->note.empty() ? st->note
            : (st->lastDemon.empty() ? std::string() : fmt::format("Latest: {}", st->lastDemon));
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

    void stepA(std::shared_ptr<RunState> st);
    void stepB(std::shared_ptr<RunState> st);

    void markNotDemon(std::shared_ptr<RunState> const& st, int id) {
        (void)st;
        cache()[id] = Known{};
    }

    // ---- phase A: ask GD which of your levels are classic demons (10 levels per request)
    void stepA(std::shared_ptr<RunState> st) {
        if (isCancelled(st)) { saveCache(); return; }
        if (st->aNext >= st->todo.size()) {
            st->inB = true;
            st->note.clear();
            report(st);
            stepB(st);
            return;
        }

        size_t first = st->aNext;
        size_t last = std::min(st->todo.size(), first + 10);
        std::vector<int> batch(st->todo.begin() + first, st->todo.begin() + last);
        int serial = ++st->serial;

        if (!st->loader) {
            auto created = new BatchLoader();
            created->autorelease();
            st->loader = created;
        }

        auto handle = [st, batch, serial, last](bool ok, CCArray* levels) {
            if (serial != st->serial || isCancelled(st)) return;
            st->serial++; // this request is finished; ignore anything that arrives late

            std::set<int> seen;
            if (ok && levels) {
                for (auto lvl : CCArrayExt<GJGameLevel*>(levels)) seen.insert(lvl->m_levelID.value());
            }
            // an answer that mentions none of the levels we asked about is not trusted
            bool usable = false;
            for (int id : batch) {
                if (seen.contains(id)) { usable = true; break; }
            }

            if (ok && usable) {
                for (auto lvl : CCArrayExt<GJGameLevel*>(levels)) {
                    int id = lvl->m_levelID.value();
                    if (std::find(batch.begin(), batch.end(), id) == batch.end()) continue;
                    bool demon = lvl->m_demon.value() != 0 && !lvl->isPlatformer();
                    if (demon) st->candidates.push_back(id);
                    else markNotDemon(st, id);
                }
                for (int id : batch) {
                    if (!seen.contains(id)) markNotDemon(st, id); // deleted levels
                }
                st->aDone += static_cast<int>(batch.size());
                st->aNext = last;
                st->batchTries = 0;
                st->note.clear();
                report(st);
                if ((st->aNext / 10) % 5 == 0) saveCache();
                RetryTimer::run(0.25f, [st]() { stepA(st); });
                return;
            }

            if (++st->batchTries < 3) {
                st->note = "Waiting for Geometry Dash's servers...";
                report(st);
                RetryTimer::run(2.f * st->batchTries, [st]() { stepA(st); });
                return;
            }
            // GD wouldn't answer: let GDDL sort this batch out itself
            for (int id : batch) st->candidates.push_back(id);
            st->aDone += static_cast<int>(batch.size());
            st->aNext = last;
            st->batchTries = 0;
            report(st);
            RetryTimer::run(0.25f, [st]() { stepA(st); });
        };

        st->loader->request(batch, handle);

        // if GD never answers, don't hang forever
        RetryTimer::run(20.f, [st, serial, handle]() {
            if (serial == st->serial && !isCancelled(st)) {
                handle(false, nullptr);
            }
        });
    }

    // ---- phase B: ask GDDL for each demon's rating, one at a time, politely
    void lookupB(std::shared_ptr<RunState> st, int id) {
        gddl::lookup(id, [st, id](gddl::Lookup result) {
            if (isCancelled(st)) { saveCache(); return; }

            if (result.status == gddl::LookupStatus::Failed) {
                int tries = ++st->tries[id];
                bool limited = result.code == 429;
                int maxTries = limited ? 12 : 4;
                if (tries < maxTries) {
                    float wait = limited
                        ? std::max(static_cast<float>(result.retryAfter), 2.f * static_cast<float>(std::min(tries, 5)))
                        : 1.5f * static_cast<float>(tries);
                    if (limited) {
                        st->gap = std::min(2.f, st->gap * 1.5f);
                        st->note = fmt::format("GDDL asked us to slow down. Waiting {} seconds...", static_cast<int>(std::ceil(wait)));
                        report(st);
                    }
                    RetryTimer::run(wait, [st, id]() {
                        if (isCancelled(st)) { saveCache(); return; }
                        lookupB(st, id);
                    });
                    return;
                }
                // give up on this one level for now (it is not saved, so it is tried again next time)
                st->skipped++;
                st->failures++;
                st->bDone++;
                if (st->failures >= 5 && st->error.empty()) {
                    std::string why = result.code > 0
                        ? fmt::format("GDDL answered with error {}.", result.code)
                        : std::string("Couldn't connect to GDDL.");
                    st->error = fmt::format("{} Try again in a minute.", why);
                    st->stopped = true;
                }
            } else {
                st->failures = 0;
                st->note.clear();
                st->gap = std::max(0.3f, st->gap * 0.95f);
                Known k;
                if (result.status == gddl::LookupStatus::Demon) {
                    k.rating = result.level.rating;
                    k.name = result.level.name;
                    std::replace(k.name.begin(), k.name.end(), '|', ' ');
                    std::replace(k.name.begin(), k.name.end(), '\n', ' ');
                    st->confirmed++;
                    st->lastDemon = k.name;
                }
                cache()[id] = std::move(k);
                st->bDone++;
                if (st->bDone % 10 == 0) saveCache();
            }
            report(st);
            RetryTimer::run(st->gap, [st]() { stepB(st); });
        });
    }

    void stepB(std::shared_ptr<RunState> st) {
        if (isCancelled(st)) { saveCache(); return; }
        if (st->stopped || st->bNext >= st->candidates.size()) {
            finishRun(st);
            return;
        }
        int id = st->candidates[st->bNext++];
        lookupB(st, id);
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
            if (known[id].rating > 0.0) st->knownDemons++;
        } else {
            st->todo.push_back(id);
        }
    }
    st->onProgress = std::move(onProgress);
    st->onDone = std::move(onDone);
    st->cancelled = std::move(cancelled);

    report(st);
    stepA(st);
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
