#include "Scan.hpp"
#include "Sheet.hpp"
#include "Types.hpp"
#include "Timer.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <functional>
#include <cctype>
#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

using namespace geode::prelude;

namespace {
    // id -> (rating, name). The rating is on the scale from Types.hpp (stars, or 10 + GDDL tier).
    // A rating below 0 means "does not count": not rated, an auto level, a platformer, or gone.
    struct Known {
        double rating = -1.0;
        std::string name;
    };

    std::map<int, Known>& cache() {
        static std::map<int, Known> s_cache;
        static bool s_loaded = false;
        if (!s_loaded) {
            s_loaded = true;
            std::string saved;
            {
                // our own file survives a crash; the game's saved values only get written on a clean exit
                std::ifstream file(Mod::get()->getSaveDir().string() + "/scan-cache.txt");
                if (file) {
                    std::stringstream ss;
                    ss << file.rdbuf();
                    saved = ss.str();
                }
            }
            if (saved.empty()) saved = Mod::get()->getSavedValue<std::string>("scan.cache");
            std::istringstream in(saved);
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
        std::ofstream file(Mod::get()->getSaveDir().string() + "/scan-cache.txt", std::ios::trunc);
        if (file) file << out;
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
        std::vector<int> verify;          // levels that are on GDDL: GD double-checks them
        size_t aNext = 0;
        int aDone = 0;
        int stage = 0;                    // 0 download, 1 match, 2 verify with GD
        int batchTries = 0;
        int serial = 0;                   // guards against a late answer from an old request
        Ref<BatchLoader> loader;
        std::shared_ptr<sheet::Table> table;
        int alreadyKnown = 0;
        int knownDemons = 0;
        int confirmed = 0;
        int total = 0;
        std::string lastDemon;
        bool anyAnswer = false;           // GD answered at least one request, so the connection works
        std::vector<int> unanswered;      // levels from batches GD never answered (probably deleted)
        std::vector<int> probeIds;        // levels GD has answered about, used to test the connection
        int rateWaits = 0;                // how many times in a row GD seemed to be limiting requests
        std::string note;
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
        p.demonsFound = st->knownDemons + st->confirmed;
        int n = static_cast<int>(st->verify.size());
        if (st->stage == 0) {
            p.fraction = 0.08f;
            p.status = "Downloading the GDDL ratings list";
            p.section = "Step 1 of 3";
            p.note = "One quick download, no waiting on GDDL's website";
        } else if (st->stage == 1) {
            p.fraction = 0.3f;
            p.status = fmt::format("Matching your {} completed levels", st->total);
            p.section = "Step 2 of 3";
        } else {
            float a = n > 0 ? static_cast<float>(st->aDone) / static_cast<float>(n) : 1.f;
            p.fraction = 0.35f + 0.65f * a;
            int first = std::min(n, st->aDone + 1);
            int last = std::min(n, st->aDone + 10);
            p.status = fmt::format("Checking levels {}-{} of {}", first, last, n);
            p.section = "Step 3 of 3";
            p.note = !st->note.empty() ? st->note
                : (st->lastDemon.empty() ? std::string() : fmt::format("Latest: {}", st->lastDemon));
        }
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

    void markNotDemon(int id) {
        cache()[id] = Known{};
    }

    void rememberLevel(std::shared_ptr<RunState> const& st, int id, std::string name, double rating) {
        std::replace(name.begin(), name.end(), '|', ' ');
        std::replace(name.begin(), name.end(), '\n', ' ');
        if (name.empty()) name = fmt::format("Level {}", id);
        Known k;
        k.rating = rating;
        k.name = name;
        cache()[id] = std::move(k);
        st->confirmed++;
        st->lastDemon = name;
    }

    void stepA(std::shared_ptr<RunState> st);

    // GD stopped answering. Keep the pace gentle and wait it out instead of hammering the servers,
    // and give up (with the progress saved) if it goes on for minutes.
    void rateLimited(std::shared_ptr<RunState> st) {
        if (++st->rateWaits > 4) {
            st->error = "Geometry Dash is limiting how fast levels can be checked. Your progress is saved. "
                        "Wait a few minutes, then press Try again (or Continue to skip).";
            finishRun(st);
            return;
        }
        st->batchTries = 0;
        float wait = 20.f * static_cast<float>(st->rateWaits);
        st->note = fmt::format("Geometry Dash is limiting requests. Waiting {} seconds...", static_cast<int>(wait));
        report(st);
        timer::after(wait, [st]() { stepA(st); });
    }

    // A batch failed twice. Is it these levels (deleted), or is GD not answering at all?
    // Ask about one level that GD answered for earlier to find out.
    void afterFailure(std::shared_ptr<RunState> st, std::vector<int> batch, size_t last) {
        if (st->probeIds.empty()) {
            rateLimited(st);
            return;
        }
        int probe = st->probeIds.back();
        st->probeIds.pop_back();
        int serial = ++st->serial;
        auto handle = [st, batch, last, serial, probe](bool ok, CCArray* levels) {
            if (serial != st->serial || isCancelled(st)) return;
            st->serial++;
            bool alive = false;
            if (ok && levels) {
                for (auto lvl : CCArrayExt<GJGameLevel*>(levels)) {
                    if (lvl->m_levelID.value() == probe) alive = true;
                }
            }
            if (!alive) {
                rateLimited(st);
                return;
            }
            // GD is answering: these levels are simply gone. Sheet demons still count.
            st->rateWaits = 0;
            for (int id : batch) {
                if (st->table->contains(id)) rememberLevel(st, id, "", levelscale::demonRating(st->table->at(id).tier));
                else st->unanswered.push_back(id);
            }
            st->aDone += static_cast<int>(batch.size());
            st->aNext = last;
            st->batchTries = 0;
            report(st);
            saveCache();
            timer::after(0.6f, [st]() { stepA(st); });
        };
        st->loader->request({probe}, handle);
        timer::after(20.f, [st, serial, handle]() {
            if (serial == st->serial && !isCancelled(st)) handle(false, nullptr);
        });
    }

    // ---- step 3: ask GD about the levels that are on GDDL (10 per request), to drop platformers
    //      and to get the proper level name
    void stepA(std::shared_ptr<RunState> st) {
        if (isCancelled(st)) { saveCache(); return; }
        if (st->aNext >= st->verify.size()) {
            // GD refuses a request when none of its ten levels exist any more. If the connection
            // worked for the other levels, those ones are simply gone, so they stop counting
            // (otherwise they would be looked up again every single time).
            if (st->anyAnswer) {
                for (int id : st->unanswered) {
                    if (!cache().contains(id)) markNotDemon(id);
                }
            }
            finishRun(st);
            return;
        }

        size_t first = st->aNext;
        size_t last = std::min(st->verify.size(), first + 10);
        std::vector<int> batch(st->verify.begin() + first, st->verify.begin() + last);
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
                st->anyAnswer = true;
                st->rateWaits = 0;
                for (int id : seen) {
                    if (st->probeIds.size() < 60 && std::find(batch.begin(), batch.end(), id) != batch.end()) st->probeIds.push_back(id);
                }
                for (auto lvl : CCArrayExt<GJGameLevel*>(levels)) {
                    int id = lvl->m_levelID.value();
                    if (std::find(batch.begin(), batch.end(), id) == batch.end()) continue;
                    if (lvl->isPlatformer()) { markNotDemon(id); continue; }
                    bool demon = lvl->m_demon.value() != 0;
                    int stars = lvl->m_stars.value();
                    if (demon) {
                        // demons are rated by GDDL; one that isn't on the list can't be placed
                        if (st->table->contains(id)) {
                            rememberLevel(st, id, std::string(lvl->m_levelName),
                                levelscale::demonRating(st->table->at(id).tier));
                        } else {
                            markNotDemon(id);
                        }
                    } else if (stars >= 2 && stars <= 9 && !lvl->m_autoLevel) {
                        rememberLevel(st, id, std::string(lvl->m_levelName), static_cast<double>(stars));
                    } else {
                        markNotDemon(id); // not rated, or an auto level
                    }
                }
                for (int id : batch) {
                    if (!seen.contains(id)) markNotDemon(id); // deleted levels
                }
                st->aDone += static_cast<int>(batch.size());
                st->aNext = last;
                st->batchTries = 0;
                st->note.clear();
                report(st);
                saveCache();
                timer::after(0.6f, [st]() { stepA(st); });
                return;
            }

            if (ok && !usable) {
                // GD answered, but none of these levels exist any more
                st->anyAnswer = true;
                for (int id : batch) {
                    if (st->table->contains(id)) rememberLevel(st, id, "", levelscale::demonRating(st->table->at(id).tier));
                    else markNotDemon(id);
                }
                st->aDone += static_cast<int>(batch.size());
                st->aNext = last;
                st->batchTries = 0;
                report(st);
                saveCache();
                timer::after(0.6f, [st]() { stepA(st); });
                return;
            }

            if (++st->batchTries < 2) {
                st->note = "Waiting for Geometry Dash's servers...";
                report(st);
                timer::after(3.f, [st]() { stepA(st); });
                return;
            }
            afterFailure(st, batch, last);
        };

        st->loader->request(batch, handle);

        // if GD never answers, don't hang forever
        timer::after(20.f, [st, serial, handle]() {
            if (serial == st->serial && !isCancelled(st)) {
                handle(false, nullptr);
            }
        });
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

    if (st->todo.empty()) {
        st->stage = 2;
        report(st);
        finishRun(st);
        return;
    }

    report(st);
    sheet::load([st](sheet::Result result) {
        if (isCancelled(st)) return;
        if (!result.table) {
            st->error = result.error;
            finishRun(st);
            return;
        }
        st->table = result.table;
        st->stage = 1;
        report(st);
        // every level you completed gets looked up: demons for their GDDL tier, the rest for their stars
        st->verify = st->todo;
        saveCache();
        st->stage = 2;
        report(st);
        timer::after(0.4f, [st]() { stepA(st); });
    });
}

void scan::clearCache() {
    cache().clear();
    saveCache();
}

std::vector<scan::Beaten> scan::beatenLevels() {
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

    // Your level leans on your hardest levels, so a pile of easy ones can't pull it down: the
    // ten hardest levels you've beaten count, each one a bit less than the one above it. With
    // fewer than five levels, the missing ones count as the easiest level there is.
    std::sort(ratings.begin(), ratings.end(), std::greater<double>());
    size_t take = std::min<size_t>(ratings.size(), 10);
    double sum = 0.0, weights = 0.0, w = 1.0;
    for (size_t i = 0; i < take; i++) {
        sum += w * ratings[i];
        weights += w;
        w *= 0.8;
    }
    for (size_t i = take; i < 5; i++) {
        sum += w * levelscale::kLowest;
        weights += w;
        w *= 0.8;
    }
    s.rating = sum / weights;
    // nothing sits between the hardest star level (9) and the easiest demon (tier 1 = 11)
    if (s.rating > 9.0 && s.rating < 11.0) s.rating = s.rating < 10.0 ? 9.0 : 11.0;
    return s;
}

double skill::manualRating() {
    return 0.0; // your level is always worked out from the levels you beat
}

double skill::effective(Skill const& s) {
    return s.rating;
}

void scan::learn(int id, double rating, std::string name) {
    std::replace(name.begin(), name.end(), '|', ' ');
    std::replace(name.begin(), name.end(), '\n', ' ');
    if (name.empty()) name = fmt::format("Level {}", id);
    Known k;
    k.rating = rating;
    k.name = name;
    cache()[id] = std::move(k);
    saveCache();
}
