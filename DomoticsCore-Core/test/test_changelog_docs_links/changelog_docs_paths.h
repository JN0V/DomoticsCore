#pragma once

// The paths under docs/ a CHANGELOG text sends its reader to, for
// test_changelog_docs_links: every one must exist.
//
// A line the release writes from a merged change's title is not a pointer: it
// quotes the title, which may name a folder only to say it is gone (#548).
// Such a line ends with the link to its commit, `([1a2b3c4](.../commit/<sha>))`,
// after the link to its request when it has one. Its paths are left out; every
// other line, written by hand, is read as before.

#include <cctype>
#include <set>
#include <string>

namespace changelog_docs {

inline bool isPathChar(char ch) {
    return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '.' || ch == '/' || ch == '-';
}

inline bool isHex(char ch) { return std::isxdigit(static_cast<unsigned char>(ch)) != 0; }

// True when the line, trailing spaces aside, ends with a commit link:
// `([<hex>](<url>/commit/<hex>))`, as the release closes a merged change's title.
inline bool endsWithCommitLink(const std::string& line) {
    size_t end = line.find_last_not_of(" \t\r");
    if (end == std::string::npos) return false;
    const std::string s = line.substr(0, end + 1);
    if (s.size() < 2 || s.compare(s.size() - 2, 2, "))") != 0) return false;
    // The url: from the last "](" to the closing "))".
    const size_t urlOpen = s.rfind("](");
    if (urlOpen == std::string::npos) return false;
    const std::string url = s.substr(urlOpen + 2, s.size() - 2 - (urlOpen + 2));
    const std::string marker = "/commit/";
    const size_t at = url.rfind(marker);
    if (at == std::string::npos || url.find_first_of(" ()[]") != std::string::npos) return false;
    const std::string sha = url.substr(at + marker.size());
    if (sha.size() < 7) return false;
    for (char c : sha)
        if (!isHex(c)) return false;
    // The label: "([<hex>" just before the url.
    const size_t labelOpen = s.rfind("([", urlOpen);
    if (labelOpen == std::string::npos) return false;
    const std::string label = s.substr(labelOpen + 2, urlOpen - (labelOpen + 2));
    if (label.size() < 7) return false;
    for (char c : label)
        if (!isHex(c)) return false;
    return true;
}

// Every path one line names under docs/, as written (a trailing sentence dot dropped).
inline void linePaths(const std::string& text, std::set<std::string>& paths) {
    const std::string needle = "docs/";
    size_t pos = 0;
    while ((pos = text.find(needle, pos)) != std::string::npos) {
        const bool startsPath = pos == 0 || !isPathChar(text[pos - 1]);
        size_t end = pos;
        while (end < text.size() && isPathChar(text[end])) ++end;
        if (startsPath) {
            std::string path = text.substr(pos, end - pos);
            while (!path.empty() && path.back() == '.') path.pop_back();
            paths.insert(path);
        }
        pos = end > pos ? end : pos + 1;
    }
}

// Every path the text names under docs/, but on the lines made from a merged change's title.
inline std::set<std::string> docsPaths(const std::string& text) {
    std::set<std::string> paths;
    size_t start = 0;
    while (start <= text.size()) {
        size_t nl = text.find('\n', start);
        if (nl == std::string::npos) nl = text.size();
        const std::string line = text.substr(start, nl - start);
        if (!endsWithCommitLink(line)) linePaths(line, paths);
        start = nl + 1;
    }
    return paths;
}

}  // namespace changelog_docs
