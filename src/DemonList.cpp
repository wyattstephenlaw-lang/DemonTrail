#include "DemonList.hpp"
#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <ctime>
#include <fstream>

using namespace geode::prelude;

namespace {
    constexpr long long kFreshSeconds = 7LL * 24 * 3600;

    std::string ownFile() { return Mod::get()->getSaveDir().string() + "/demon-list.txt"; }

    std::shared_ptr<demonlist::Table> readOwn(long long& savedAt) {
        savedAt = 0;
        std::ifstream in(ownFile());
        if (!in) return nullptr;
        std::string line;
        if (!std::getline(in, line)) return nullptr;
        try { savedAt = std::stoll(line); } catch (...) { return nullptr; }
        auto table = std::make_shared<demonlist::Table>();
        while (std::getline(in, line)) {
            auto bar = line.find('|');
            if (bar == std::string::npos) continue;
            try { (*table)[std::stoi(line.substr(0, bar))] = std::stoi(line.substr(bar + 1)); } catch (...) {}
        }
        if (table->size() < 60) return nullptr;
        return table;
    }

    void writeOwn(demonlist::Table const& table) {
        std::ofstream out(ownFile(), std::ios::trunc);
        if (!out) return;
        out << static_cast<long long>(std::time(nullptr)) << "\n";
        for (auto const& [id, position] : table) out << id << "|" << position << "\n";
    }

    // one page of up to 100 demons that come after position `after`
    void fetchPage(int after, std::shared_ptr<demonlist::Table> table, std::function<void(bool ok)> next) {
        web::WebRequest req;
        req.userAgent("LevelTrails/1.0 (Geode mod)");
        req.timeout(asp::Duration::fromSecs(25));
        async::spawn(
            req.get(fmt::format("https://pointercrate.com/api/v2/demons/listed/?limit=100&after={}", after)),
            [after, table, next = std::move(next)](web::WebResponse res) {
                if (!res.ok()) { next(false); return; }
                auto parsed = matjson::parse(res.string().unwrapOr(std::string()));
                if (!parsed.isOk()) { next(false); return; }
                auto data = parsed.unwrap();
                auto array = data.asArray();
                if (!array.isOk()) { next(false); return; }
                size_t count = 0;
                for (auto item : array.unwrap()) {
                    int position = static_cast<int>(item["position"].asInt().unwrapOr(0));
                    int id = static_cast<int>(item["level_id"].asInt().unwrapOr(0));
                    count++;
                    if (position > 0 && id > 0) (*table)[id] = position;
                }
                if (count == 0) { next(false); return; }
                next(true);
            }
        );
    }
}

void demonlist::load(std::function<void(std::shared_ptr<Table>)> done) {
    long long savedAt = 0;
    auto own = readOwn(savedAt);
    long long now = static_cast<long long>(std::time(nullptr));
    if (own && now - savedAt < kFreshSeconds) {
        done(own);
        return;
    }
    auto table = std::make_shared<Table>();
    fetchPage(0, table, [table, own, done = std::move(done)](bool ok) mutable {
        if (!ok) { done(own); return; }
        fetchPage(100, table, [table, own, done = std::move(done)](bool) mutable {
            // the second page is a bonus: the first page alone is already worth using
            if (table->size() < 60) { done(own); return; }
            writeOwn(*table);
            done(table);
        });
    });
}
