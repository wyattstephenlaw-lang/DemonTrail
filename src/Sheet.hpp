#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>

// The GDDL rating list, as one table (level id -> tier and enjoyment). It is downloaded in ONE
// request from the same public spreadsheet that the GDDL Integration mod uses, so nothing ever
// talks to gdladder.com. The table is kept on disk for a few days. If the download fails, the
// saved copy is used, and then GDDL Integration's own saved list.
namespace sheet {

struct Row {
    double tier = 0.0;
    double enjoyment = -1.0; // 0 to 10, -1 when nobody has rated it yet
};

using Table = std::map<int, Row>;

struct Result {
    std::shared_ptr<Table> table; // null when nothing could be loaded
    std::string error;
};

void load(std::function<void(Result)> done);

}
