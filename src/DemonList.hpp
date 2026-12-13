#pragma once
#include <functional>
#include <map>
#include <memory>

// The Demon List (the main list, positions 1 to 150), so Your Trail can end on a real list demon.
// It is asked for once from the list's public site and then kept on disk for a week.
namespace demonlist {

using Table = std::map<int, int>; // level id -> position on the list

// `table` is null when the list could not be loaded at all.
void load(std::function<void(std::shared_ptr<Table> table)> done);

}
