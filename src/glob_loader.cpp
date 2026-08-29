#include "mukettex.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <glob/glob.h>
#include <string>
#include <vector>

namespace {

bool has_magic(const std::string &pattern) {
    return pattern.find_first_of("*?[") != std::string::npos;
}

} // namespace

extern "C" int
mx_glob_expand_paths(int count, const char *const *patterns, char ***paths,
                     int *path_count)
{
    if (count < 0 || paths == nullptr || path_count == nullptr)
        return -1;

    std::vector<std::string> expanded;
    for (int i = 0; i < count; ++i) {
        if (patterns == nullptr || patterns[i] == nullptr)
            return -1;
        const std::string pattern(patterns[i]);
        if (pattern == "-") {
            expanded.push_back(pattern);
            continue;
        }

        std::vector<std::filesystem::path> matches;
        try {
            matches = glob::glob(pattern);
        } catch (...) {
            return -1;
        }
        if (matches.empty()) {
            if (has_magic(pattern))
                continue;
            expanded.push_back(pattern);
            continue;
        }

        std::sort(matches.begin(), matches.end(),
                  [](const std::filesystem::path &a,
                     const std::filesystem::path &b) {
                      return a.string() < b.string();
                  });
        for (const auto &match : matches)
            expanded.push_back(match.string());
    }

    if (expanded.empty()) {
        *paths = nullptr;
        *path_count = 0;
        return 0;
    }

    char **result = static_cast<char **>(
        std::calloc(expanded.size(), sizeof(*result)));
    if (result == nullptr)
        return -1;
    for (std::size_t i = 0; i < expanded.size(); ++i) {
        result[i] = static_cast<char *>(std::malloc(expanded[i].size() + 1));
        if (result[i] == nullptr) {
            mx_glob_free_paths(result, static_cast<int>(i));
            return -1;
        }
        std::memcpy(result[i], expanded[i].c_str(), expanded[i].size() + 1);
    }
    *paths = result;
    *path_count = static_cast<int>(expanded.size());
    return 0;
}

extern "C" void
mx_glob_free_paths(char **paths, int path_count)
{
    if (paths == nullptr)
        return;
    for (int i = 0; i < path_count; ++i)
        std::free(paths[i]);
    std::free(paths);
}
