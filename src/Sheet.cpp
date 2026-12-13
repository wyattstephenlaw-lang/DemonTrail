#include "Sheet.hpp"
#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <ctime>
#include <fstream>
#include <sstream>

using namespace geode::prelude;

namespace {
    constexpr char const* kSheetUrl =
        "https://docs.google.com/spreadsheets/d/1qKlWKpDkOpU1ZF6V6xGfutDY2NvcA8MNPnsv6GBkKPQ/gviz/tq?tqx=out:csv&sheet=GDDL";
    constexpr long long kFreshSeconds = 3LL * 24 * 3600;
    constexpr size_t kMinRows = 500; // anything smaller is treated as a broken download

    std::string ownFile() {
        return Mod::get()->getSaveDir().string() + "/gddl-tiers.txt";
    }

    // Our own saved copy: first line is "<time saved> v2", then "id|tier|enjoyment" lines.
    std::shared_ptr<sheet::Table> readOwn(long long& savedAt) {
        savedAt = 0;
        std::ifstream in(ownFile());
        if (!in) return nullptr;
        auto table = std::make_shared<sheet::Table>();
        std::string line;
        if (!std::getline(in, line)) return nullptr;
        if (line.find(" v2") == std::string::npos) return nullptr; // an older format: download again
        try { savedAt = std::stoll(line); } catch (...) { return nullptr; }
        while (std::getline(in, line)) {
            auto a = line.find('|');
            if (a == std::string::npos) continue;
            auto b = line.find('|', a + 1);
            if (b == std::string::npos) continue;
            try {
                sheet::Row row;
                row.tier = std::stod(line.substr(a + 1, b - a - 1));
                row.enjoyment = std::stod(line.substr(b + 1));
                (*table)[std::stoi(line.substr(0, a))] = row;
            } catch (...) {}
        }
        if (table->size() < kMinRows) return nullptr;
        return table;
    }

    void writeOwn(sheet::Table const& table) {
        std::ofstream out(ownFile(), std::ios::trunc);
        if (!out) return;
        out << static_cast<long long>(std::time(nullptr)) << " v2\n";
        for (auto const& [id, row] : table) out << id << "|" << row.tier << "|" << row.enjoyment << "\n";
    }

    // GDDL Integration keeps its own list (rounded tiers) in its save folder.
    std::shared_ptr<sheet::Table> readIntegration() {
        auto mod = Loader::get()->getLoadedMod("b1rtek.gddlintegration");
        if (!mod) return nullptr;
        std::ifstream in(mod->getSaveDir().string() + "/gddlcache.json");
        if (!in) return nullptr;
        std::stringstream content;
        content << in.rdbuf();
        auto parsed = matjson::parse(content.str());
        if (!parsed.isOk()) return nullptr;
        auto data = parsed.unwrap();
        if (!data.contains("list") || !data["list"].isArray()) return nullptr;
        auto table = std::make_shared<sheet::Table>();
        for (auto pair : data["list"].asArray().unwrap()) {
            int id = static_cast<int>(pair["ID"].asInt().unwrapOr(-1));
            int tier = static_cast<int>(pair["Rating"].asInt().unwrapOr(-1));
            if (id > 0 && tier > 0) {
                sheet::Row row;
                row.tier = static_cast<double>(tier);
                (*table)[id] = row;
            }
        }
        if (table->size() < kMinRows) return nullptr;
        return table;
    }

    std::vector<std::vector<std::string>> parseCsv(std::string const& text) {
        std::vector<std::vector<std::string>> rows;
        std::vector<std::string> row;
        std::string field;
        bool quoted = false;
        for (size_t i = 0; i < text.size(); i++) {
            char c = text[i];
            if (quoted) {
                if (c == '"') {
                    if (i + 1 < text.size() && text[i + 1] == '"') { field.push_back('"'); i++; }
                    else quoted = false;
                } else field.push_back(c);
            } else if (c == '"') {
                quoted = true;
            } else if (c == ',') {
                row.push_back(std::move(field)); field.clear();
            } else if (c == '\n' || c == '\r') {
                if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') i++;
                row.push_back(std::move(field)); field.clear();
                rows.push_back(std::move(row)); row.clear();
            } else field.push_back(c);
        }
        if (!field.empty() || !row.empty()) { row.push_back(std::move(field)); rows.push_back(std::move(row)); }
        return rows;
    }

    std::shared_ptr<sheet::Table> parseSheet(std::string const& text) {
        auto rows = parseCsv(text);
        if (rows.size() < 2) return nullptr;
        size_t idCol = 0, tierCol = 5, enjoyCol = 6;
        for (size_t i = 0; i < rows[0].size(); i++) {
            if (rows[0][i] == "ID") idCol = i;
            if (rows[0][i] == "Tier") tierCol = i;
            if (rows[0][i] == "Enjoyment") enjoyCol = i;
        }
        auto table = std::make_shared<sheet::Table>();
        for (size_t r = 1; r < rows.size(); r++) {
            auto const& row = rows[r];
            if (row.size() <= std::max(idCol, tierCol)) continue;
            try {
                int id = std::stoi(row[idCol]);
                double tier = std::stod(row[tierCol]);
                if (id <= 128 || tier <= 0.0) continue;
                sheet::Row out;
                out.tier = tier;
                if (row.size() > enjoyCol && !row[enjoyCol].empty()) {
                    try { out.enjoyment = std::stod(row[enjoyCol]); } catch (...) {}
                }
                (*table)[id] = out;
            } catch (...) {}
        }
        if (table->size() < kMinRows) return nullptr;
        return table;
    }
}

void sheet::load(std::function<void(Result)> done) {
    long long savedAt = 0;
    auto own = readOwn(savedAt);
    long long now = static_cast<long long>(std::time(nullptr));
    if (own && now - savedAt < kFreshSeconds) {
        done({own, ""});
        return;
    }

    web::WebRequest req;
    req.userAgent("DemonTrails/1.0 (Geode mod)");
    req.timeout(asp::Duration::fromSecs(40)); // never wait forever
    async::spawn(
        req.get(kSheetUrl),
        [done = std::move(done), own](web::WebResponse res) {
            if (res.ok()) {
                auto text = res.string().unwrapOr(std::string());
                if (auto table = parseSheet(text)) {
                    writeOwn(*table);
                    done({table, ""});
                    return;
                }
            }
            // download failed: fall back to what we already have
            if (own) { done({own, ""}); return; }
            if (auto table = readIntegration()) { done({table, ""}); return; }
            done({nullptr, "Couldn't download the GDDL ratings list. Check your internet connection and try again."});
        }
    );
}
