#include "dupes.hpp"

#include <algorithm>
#include <map>
#include <numeric>
#include <regex>

namespace {

struct Union {
    std::vector<int> parent;
    std::vector<std::string> why;  // reason a root was formed, first one wins
    explicit Union(size_t n) : parent(n), why(n) { std::iota(parent.begin(), parent.end(), 0); }
    int find(int x) { return parent[x] == x ? x : parent[x] = find(parent[x]); }
    void join(int a, int b, const std::string& reason) {
        a = find(a), b = find(b);
        if (a == b) return;
        parent[b] = a;
        if (why[a].empty()) why[a] = why[b].empty() ? reason : why[b];
    }
};

// Letters and digits only, lowercase; non-ASCII bytes are kept so accented
// and non-Latin titles still compare.
std::string squash(const std::string& s) {
    std::string out;
    for (unsigned char c : lower(s))
        if (std::isalnum(c) || c >= 0x80) out += static_cast<char>(c);
    return out;
}

std::string norm_doi(std::string d) {
    d = lower(trim(d));
    for (const char* p : {"https://doi.org/", "http://doi.org/", "https://dx.doi.org/", "http://dx.doi.org/", "doi:"})
        if (d.rfind(p, 0) == 0) d = d.substr(std::string(p).size());
    return d;
}

std::string first_last_name(const Item& it) {
    if (it.authors.empty()) return "";
    std::string first = split(it.authors, ";")[0];
    return squash(split(first, ",")[0]);
}

int year_of(const Item& it) {
    static const std::regex y(R"((\d{4}))");
    std::smatch m;
    return std::regex_search(it.date, m, y) ? std::stoi(m[1].str()) : 0;
}

// Edit distance, giving up (returns > limit) once it can't be within `limit`.
size_t edit_distance(const std::string& a, const std::string& b, size_t limit) {
    if (a.size() > b.size() + limit || b.size() > a.size() + limit) return limit + 1;
    std::vector<size_t> prev(b.size() + 1), cur(b.size() + 1);
    std::iota(prev.begin(), prev.end(), 0);
    for (size_t i = 1; i <= a.size(); ++i) {
        cur[0] = i;
        size_t best = cur[0];
        for (size_t j = 1; j <= b.size(); ++j) {
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (a[i - 1] != b[j - 1])});
            best = std::min(best, cur[j]);
        }
        if (best > limit) return limit + 1;
        std::swap(prev, cur);
    }
    return prev[b.size()];
}

int quality(const Item& it) {
    int score = it.has_pdf() ? 1000 : 0;
    score += static_cast<int>(split(it.tags, ";").size()) * 5 * !it.tags.empty();
    score += it.to_read ? 20 : 0;
    for (const auto& col : kItemColumns)
        if (const std::string* f = it.field(col); f && !f->empty()) ++score;
    return score;
}

}  // namespace

std::vector<DupGroup> find_duplicates(const std::vector<Item>& items) {
    const int n = static_cast<int>(items.size());
    Union uf(items.size());

    // Shared identifiers.
    auto by_id = [&](const char* kind, auto key_of) {
        std::map<std::string, int> seen;
        for (int i = 0; i < n; ++i) {
            std::string key = key_of(items[i]);
            if (key.empty()) continue;
            if (auto [it, fresh] = seen.emplace(key, i); !fresh) uf.join(it->second, i, std::string("same ") + kind);
        }
    };
    by_id("DOI", [](const Item& it) { return norm_doi(it.doi); });
    by_id("ISBN", [](const Item& it) { return squash(it.isbn); });
    by_id("PMID", [](const Item& it) { return squash(it.pmid); });
    by_id("PMCID", [](const Item& it) { return squash(it.pmcid); });

    std::vector<std::string> title(n), last(n), doi(n);
    std::vector<int> year(n);
    for (int i = 0; i < n; ++i) {
        title[i] = squash(items[i].title);
        last[i] = first_last_name(items[i]);
        doi[i] = norm_doi(items[i].doi);
        year[i] = year_of(items[i]);
    }

    // Could these two be the same paper, going by everything but the title?
    // Different editions, reprints and preprint-vs-journal versions can be years apart, so a year gap
    // only rules a pair out when the first author doesn't confirm they're the same work.
    auto compatible = [&](int a, int b) {
        if (!doi[a].empty() && !doi[b].empty() && doi[a] != doi[b]) return false;  // e.g. preprint vs journal
        bool author_confirmed = !last[a].empty() && last[a] == last[b];
        if (!author_confirmed && year[a] && year[b] && std::abs(year[a] - year[b]) > 1) return false;
        return true;
    };
    auto year_note = [&](int a, int b) { return year[a] && year[b] && year[a] != year[b] ? ", different years" : ""; };

    // Same title (exact once normalised), unless the first authors clash.
    std::map<std::string, std::vector<int>> exact;
    for (int i = 0; i < n; ++i)
        if (title[i].size() >= 10) exact[title[i]].push_back(i);
    for (const auto& [t, idx] : exact)
        for (size_t x = 0; x < idx.size(); ++x)
            for (size_t y = x + 1; y < idx.size(); ++y) {
                int a = idx[x], b = idx[y];
                bool authors_ok = last[a].empty() || last[b].empty() || last[a] == last[b];
                if (authors_ok && compatible(a, b)) uf.join(a, b, std::string(last[a].empty() || last[b].empty() ? "same title" : "same title and first author") + year_note(a, b));
            }

    // Near-identical titles (typos, subtitles, punctuation) with the same first author.
    std::map<std::string, std::vector<int>> by_author;
    for (int i = 0; i < n; ++i)
        if (title[i].size() >= 15 && !last[i].empty()) by_author[last[i]].push_back(i);
    for (const auto& [name, idx] : by_author)
        for (size_t x = 0; x < idx.size(); ++x)
            for (size_t y = x + 1; y < idx.size(); ++y) {
                int a = idx[x], b = idx[y];
                if (uf.find(a) == uf.find(b) || !compatible(a, b)) continue;
                size_t longest = std::max(title[a].size(), title[b].size());
                size_t limit = longest / 12;  // ~92% similar
                if (edit_distance(title[a], title[b], limit) <= limit) uf.join(a, b, std::string("very similar title, same first author") + year_note(a, b));
            }

    std::map<int, std::vector<int>> groups;
    for (int i = 0; i < n; ++i) groups[uf.find(i)].push_back(i);

    std::vector<DupGroup> out;
    for (auto& [root, idx] : groups) {
        if (idx.size() < 2) continue;
        std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) {
            int qa = quality(items[a]), qb = quality(items[b]);
            if (qa != qb) return qa > qb;
            return items[a].date_added < items[b].date_added;  // older one wins a tie
        });
        out.push_back({idx, uf.why[root]});
    }
    std::sort(out.begin(), out.end(), [&](const DupGroup& a, const DupGroup& b) {
        return lower(items[a.items[0]].title) < lower(items[b.items[0]].title);
    });
    return out;
}
