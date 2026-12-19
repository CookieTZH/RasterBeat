#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace rb::community {

struct SearchItem {
    std::string title, detail, url, downloadUrl;
};

struct SearchResult {
    std::vector<SearchItem> items;
    std::string error;
};

// Blocking; all strings are UTF-8. Browser-only entries have an empty downloadUrl.
// A network error may accompany a usable browser search entry.
SearchResult searchCharts(const std::string& query, bool phigros);

// Returns an empty string on success. Does not overwrite an existing file.
std::string downloadChart(const SearchItem& item, const std::filesystem::path& outputFile);

} // namespace rb::community
