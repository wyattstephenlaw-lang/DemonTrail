#include "GdFetch.hpp"
#include "Timer.hpp"
#include <Geode/Geode.hpp>
#include <algorithm>
#include <memory>
#include <set>

using namespace geode::prelude;

namespace {
    class Fetcher : public CCObject, public LevelManagerDelegate {
    public:
        std::function<void(bool, CCArray*)> m_cb;

        ~Fetcher() override {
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

    struct State {
        std::vector<int> ids;
        size_t next = 0;
        int tries = 0;
        int serial = 0;
        Ref<Fetcher> loader;
        gdfetch::Result result;
        std::function<void(bool, gdfetch::Result)> done;
    };

    void finish(std::shared_ptr<State> const& st, bool ok) {
        if (!st->done) return;
        auto done = std::move(st->done);
        st->done = nullptr;
        done(ok, std::move(st->result));
    }

    void step(std::shared_ptr<State> st) {
        if (!st->done) return;
        if (st->next >= st->ids.size()) {
            finish(st, true);
            return;
        }
        size_t first = st->next;
        size_t last = std::min(st->ids.size(), first + 10);
        std::vector<int> batch(st->ids.begin() + first, st->ids.begin() + last);
        int serial = ++st->serial;

        if (!st->loader) {
            auto created = new Fetcher();
            created->autorelease();
            st->loader = created;
        }

        auto handle = [st, batch, serial, last](bool ok, CCArray* levels) {
            if (serial != st->serial || !st->done) return;
            st->serial++; // this request is finished; ignore anything that arrives late

            // an answer that mentions none of the levels we asked about is not trusted
            bool usable = false;
            if (ok && levels) {
                for (auto lvl : CCArrayExt<GJGameLevel*>(levels)) {
                    if (std::find(batch.begin(), batch.end(), lvl->m_levelID.value()) != batch.end()) {
                        usable = true;
                        break;
                    }
                }
            }
            if (usable) {
                for (auto lvl : CCArrayExt<GJGameLevel*>(levels)) {
                    int id = lvl->m_levelID.value();
                    if (std::find(batch.begin(), batch.end(), id) == batch.end()) continue;
                    gdfetch::Info info;
                    info.id = id;
                    info.name = std::string(lvl->m_levelName);
                    info.creator = std::string(lvl->m_creatorName);
                    info.demon = lvl->m_demon.value() != 0;
                    info.platformer = lvl->isPlatformer();
                    info.twoPlayer = lvl->m_twoPlayerMode;
                    st->result[id] = std::move(info);
                }
                st->next = last;
                st->tries = 0;
                timer::after(0.15f, [st]() { step(st); });
                return;
            }
            // none of this batch exists, or the game did not answer: try again a couple of times
            if (++st->tries < 3) {
                timer::after(1.5f * static_cast<float>(st->tries), [st]() { step(st); });
                return;
            }
            if (ok) {
                // the game answered, those levels just aren't there any more
                st->next = last;
                st->tries = 0;
                timer::after(0.15f, [st]() { step(st); });
                return;
            }
            finish(st, false);
        };

        st->loader->request(batch, handle);

        // if the game never answers, don't hang forever
        timer::after(15.f, [st, serial, handle]() {
            if (serial == st->serial && st->done) handle(false, nullptr);
        });
    }
}

void gdfetch::run(std::vector<int> ids, std::function<void(bool, Result)> done) {
    auto st = std::make_shared<State>();
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    st->ids = std::move(ids);
    st->done = std::move(done);
    step(st);
}
