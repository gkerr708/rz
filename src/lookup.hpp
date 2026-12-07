// Look a paper up by DOI or arXiv ID (for `a`): fetches BibTeX from doi.org.
#pragma once

#include <optional>
#include <string>
#include <vector>

// "10.1038/x", "https://doi.org/10.1038/x", "arXiv:2101.00001",
// "https://arxiv.org/abs/2101.00001v2" -> the DOI to look up, or nullopt
// when the text is neither.
std::optional<std::string> parse_identifier(const std::string& input);

// BibTeX for the identifier, or nullopt (with `error` set) on failure.
// Needs the network and `curl`.
std::optional<std::string> fetch_bibtex(const std::string& input, std::string& error);

// One identifier or many, separated by spaces, commas, semicolons or
// newlines. A path to a text file is read, one identifier per line.
std::vector<std::string> split_identifiers(const std::string& input);
