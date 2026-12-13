#include "Gddl.hpp"
#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <algorithm>
#include <deque>

using namespace geode::prelude;

namespace {
    char const* kUserAgent = "DemonTrails/1.0 (Geode mod)";

    // ---- every GDDL request goes through one queue: one at a time, a short pause between them,
    //      and a wait-and-retry whenever GDDL answers "too many requests" (429).
    using Handler = std::function<void(web::WebResponse)>;

    class Later : public CCNode {
    public:
        std::function<void()> m_fn;
        static void run(float delay, std::function<void()> fn) {
            auto scene = CCDirector::get()->getRunningScene();
            if (!scene) { fn(); return; }
            auto node = new Later();
            node->init();
            node->autorelease();
            node->m_fn = std::move(fn);
            scene->addChild(node);
            node->scheduleOnce(schedule_selector(Later::fire), delay);
        }
        void fire(float) {
            auto fn = std::move(m_fn);
            this->removeFromParent();
            if (fn) fn();
        }
    };

    struct Job {
        std::function<void(Handler)> start;
        Handler handle;
        int tries = 0;
    };

    std::deque<std::shared_ptr<Job>>& jobs() { static std::deque<std::shared_ptr<Job>> q; return q; }
    bool& busy() { static bool b = false; return b; }

    void pump();

    void runJob(std::shared_ptr<Job> job) {
        job->start([job](web::WebResponse res) {
            if (res.code() == 429 && job->tries < 8) {
                job->tries++;
                int wait = 0;
                if (auto header = res.header("Retry-After")) {
                    try { wait = std::stoi(std::string(*header)); } catch (...) {}
                }
                float delay = std::max(static_cast<float>(wait), 2.f * static_cast<float>(std::min(job->tries, 5)));
                Later::run(delay, [job]() { runJob(job); });
                return;
            }
            busy() = false;
            job->handle(std::move(res));
            Later::run(0.4f, []() { pump(); });
        });
    }

    void pump() {
        if (busy() || jobs().empty()) return;
        busy() = true;
        auto job = jobs().front();
        jobs().pop_front();
        runJob(job);
    }

    void enqueue(std::function<void(Handler)> start, Handler handle) {
        auto job = std::make_shared<Job>();
        job->start = std::move(start);
        job->handle = std::move(handle);
        jobs().push_back(job);
        pump();
    }

    std::string describeFailure(web::WebResponse const& res) {
        if (res.code() == 404) return "Not found on GDDL.";
        if (res.code() <= 0) return "Couldn't reach GDDL. Check your internet connection.";
        return fmt::format("GDDL answered with error {}.", res.code());
    }

    // Rated demons come with a rating. Newer ones only have a default rating until people vote.
    bool readRating(matjson::Value& root, double& out) {
        if (root.contains("Rating") && !root["Rating"].isNull()) {
            out = root["Rating"].asDouble().unwrapOr(0.0);
            return out > 0.0;
        }
        if (root.contains("DefaultRating") && !root["DefaultRating"].isNull()) {
            out = root["DefaultRating"].asDouble().unwrapOr(0.0);
            return out > 0.0;
        }
        return false;
    }

    // Fills a level from a single-level GDDL answer. Returns false if it isn't a usable demon.
    bool readLevel(matjson::Value& root, TrailLevel& lvl, int& length) {
        lvl.id = static_cast<int>(root["ID"].asInt().unwrapOr(0));
        if (lvl.id <= 0) return false;
        if (!readRating(root, lvl.rating)) return false;
        length = -1;
        if (root.contains("Meta") && root["Meta"].isObject()) {
            auto& meta = root["Meta"];
            lvl.name = meta["Name"].asString().unwrapOr(std::string("Unknown"));
            lvl.difficulty = meta["Difficulty"].asString().unwrapOr(std::string(""));
            length = static_cast<int>(meta["Length"].asInt().unwrapOr(-1));
            if (meta.contains("Publisher") && meta["Publisher"].isObject()) {
                lvl.creator = meta["Publisher"]["name"].asString().unwrapOr(std::string("-"));
            }
        }
        if (lvl.creator.empty()) lvl.creator = "-";
        return true;
    }
}

void gddl::search(Query q, ListCallback cb) {
    enqueue(
        [q](Handler h) {
            web::WebRequest req;
            req.userAgent(kUserAgent);
            req.param("limit", q.limit);
            req.param("page", q.page);
            req.param("sort", q.sort);
            req.param("sortDirection", q.dir);
            if (q.minRating >= 0) req.param("minRating", q.minRating);
            if (q.maxRating >= 0) req.param("maxRating", q.maxRating);
            if (q.length >= 0) req.param("length", std::to_string(q.length));
            if (!q.name.empty()) req.param("name", q.name);
            if (q.noTwoPlayer) req.param("twoPlayer", std::string("no"));
            async::spawn(req.get("https://gdladder.com/api/levels"), std::move(h));
        },
        [cb = std::move(cb)](web::WebResponse res) {
            if (!res.ok()) {
                cb(false, {}, describeFailure(res));
                return;
            }
            auto parsed = res.json();
            if (!parsed) {
                cb(false, {}, "GDDL sent something unreadable.");
                return;
            }
            auto root = std::move(parsed).unwrap();
            if (!root.contains("data")) {
                cb(false, {}, "GDDL sent an unexpected answer.");
                return;
            }
            auto arr = root["data"].asArray();
            if (!arr) {
                cb(false, {}, "GDDL sent an unexpected answer.");
                return;
            }

            std::vector<TrailLevel> out;
            for (auto& item : arr.unwrap()) {
                if (!item.contains("rating") || item["rating"].isNull()) continue;
                TrailLevel lvl;
                lvl.id = static_cast<int>(item["id"].asInt().unwrapOr(0));
                lvl.rating = item["rating"].asDouble().unwrapOr(0.0);
                lvl.name = item["name"].asString().unwrapOr(std::string("Unknown"));
                lvl.difficulty = item["difficulty"].asString().unwrapOr(std::string(""));
                lvl.creator = item["publisherName"].asString().unwrapOr(std::string("-"));
                // GDDL also lists GD's own levels (Clubstep is #1); those aren't online demons
                if (lvl.difficulty == "Official" || lvl.id <= 128) continue;
                if (lvl.rating <= 0.0) continue;
                out.push_back(std::move(lvl));
            }
            cb(true, std::move(out), "");
        }
    );
}

void gddl::byId(int levelId, LevelCallback cb) {
    enqueue(
        [levelId](Handler h) {
            web::WebRequest req;
            req.userAgent(kUserAgent);
            async::spawn(req.get(fmt::format("https://gdladder.com/api/levels/{}", levelId)), std::move(h));
        },
        [cb = std::move(cb)](web::WebResponse res) {
            if (!res.ok()) {
                if (res.code() == 404) {
                    cb(false, {}, "That level isn't on GDDL (it needs to be a rated demon).");
                } else {
                    cb(false, {}, describeFailure(res));
                }
                return;
            }
            auto parsed = res.json();
            if (!parsed) {
                cb(false, {}, "GDDL sent something unreadable.");
                return;
            }
            auto root = std::move(parsed).unwrap();
            TrailLevel lvl;
            int length = -1;
            if (!readLevel(root, lvl, length)) {
                cb(false, {}, "That demon has no GDDL rating yet.");
                return;
            }
            if (length == 5) {
                cb(false, {}, "That's a platformer demon. Trails only use classic demons.");
                return;
            }
            cb(true, std::move(lvl), "");
        }
    );
}

void gddl::lookup(int levelId, std::function<void(Lookup)> cb) {
    web::WebRequest req;
    req.userAgent(kUserAgent);

    async::spawn(
        req.get(fmt::format("https://gdladder.com/api/levels/{}", levelId)),
        [cb = std::move(cb)](web::WebResponse res) {
            Lookup out;
            out.code = res.code();
            if (!res.ok()) {
                out.status = res.code() == 404 ? LookupStatus::NotADemon : LookupStatus::Failed;
                out.message = std::string(res.errorMessage());
                if (auto wait = res.header("Retry-After")) {
                    try { out.retryAfter = std::stoi(std::string(*wait)); } catch (...) {}
                }
                cb(std::move(out));
                return;
            }
            auto parsed = res.json();
            if (!parsed) {
                out.status = LookupStatus::Failed;
                out.message = "unreadable answer";
                cb(std::move(out));
                return;
            }
            auto root = std::move(parsed).unwrap();
            int length = -1;
            if (!readLevel(root, out.level, length) || length == 5 || out.level.difficulty == "Official") {
                // platformer demons, official levels and unrated levels don't count
                out.status = LookupStatus::NotADemon;
            } else {
                out.status = LookupStatus::Demon;
            }
            cb(std::move(out));
        }
    );
}
