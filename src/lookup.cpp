#include "lookup.hpp"

#include <regex>

#include "util.hpp"

std::optional<std::string> parse_identifier(const std::string& input) {
    std::string s = trim(input);
    std::smatch m;

    // arXiv first: DataCite registers every arXiv paper as 10.48550/arXiv.<id>.
    static const std::regex arxiv_url(R"(arxiv\.org/(?:abs|pdf)/([^\s?#]+?)(?:v\d+)?(?:\.pdf)?(?:[?#]\S*)?$)",
                                      std::regex::icase);
    static const std::regex arxiv_new(R"(^(?:arxiv:\s*)?(\d{4}\.\d{4,5})(?:v\d+)?$)", std::regex::icase);
    static const std::regex arxiv_old(R"(^(?:arxiv:\s*)?([a-z\-]+(?:\.[A-Z]{2})?/\d{7})(?:v\d+)?$)",
                                      std::regex::icase);
    if (std::regex_search(s, m, arxiv_url) || std::regex_match(s, m, arxiv_new) || std::regex_match(s, m, arxiv_old))
        return "10.48550/arXiv." + m[1].str();

    static const std::regex doi_re(R"((10\.\d{4,9}/[^\s]+))");
    if (std::regex_search(s, m, doi_re)) {
        std::string doi = m[1].str();
        // Trailing punctuation from copy-paste ("... 10.1/x).").
        while (!doi.empty() && std::string(".,;)>\"'").find(doi.back()) != std::string::npos) doi.pop_back();
        return doi;
    }
    return std::nullopt;
}

std::optional<std::string> fetch_bibtex(const std::string& input, std::string& error) {
    auto doi = parse_identifier(input);
    if (!doi) {
        error = "Not a DOI or arXiv ID: " + input;
        return std::nullopt;
    }
    auto out = run_capture({"curl", "-sL", "--fail", "--max-time", "20", "-H", "Accept: application/x-bibtex",
                            "https://doi.org/" + *doi});
    if (!out) {
        error = "Lookup failed for " + *doi + " (is curl installed and are you online?)";
        return std::nullopt;
    }
    std::string text = trim(*out);
    if (text.empty() || text[0] != '@') {
        error = "No BibTeX found for " + *doi;
        return std::nullopt;
    }
    return text;
}

std::vector<std::string> split_identifiers(const std::string& input) {
    std::string text = trim(input);
    std::error_code ec;
    if (fs::path file = expand_user(text); !text.empty() && fs::is_regular_file(file, ec)) text = read_file(file);
    // "arXiv: 2101.00001" is one identifier, not two.
    static const std::regex prefix(R"(arxiv:\s+)", std::regex::icase);
    text = std::regex_replace(text, prefix, "arXiv:");
    static const std::regex sep(R"([\s,;]+)");
    std::vector<std::string> out;
    for (auto it = std::sregex_token_iterator(text.begin(), text.end(), sep, -1); it != std::sregex_token_iterator(); ++it)
        if (std::string t = trim(it->str()); !t.empty() && t[0] != '#') out.push_back(t);
    return out;
}
