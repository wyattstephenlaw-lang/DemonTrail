#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>

// The GDDL rating list, as one table (level id -> tier). It is downloaded in ONE request from
// the same public spreadsheet that the GDDL Integration mod uses, so there is no flood of
// requests to gdladder.com. The table is kept on disk for a few days. If the download fails,
// the saved copy is used, and then GDDL Integration's own saved list.
namespace sheet {

using Table = std::map<int, double>;

struct Result {
    std::shared_ptr<Table> table; // null when nothing could be loaded
    std::string error;
};

void load(std::function<void(Result)> done);

}
