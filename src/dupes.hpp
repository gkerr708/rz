// Finding papers that are in the library more than once (for `D`).
#pragma once

#include <string>
#include <vector>

#include "db.hpp"

struct DupGroup {
    std::vector<int> items;  // indices into the vector given to find_duplicates; best copy to keep first
    std::string reason;      // "same DOI", "same title and first author", ...
};

// Groups of two or more items that look like the same paper. Matches on
// DOI / ISBN / PMID / PMCID, then on title (exact after normalising, or a
// near match with the same first author), and never merges papers whose
// DOIs differ or whose years are far apart.
std::vector<DupGroup> find_duplicates(const std::vector<Item>& items);
