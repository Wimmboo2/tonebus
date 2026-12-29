#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <string>
#include <vector>

namespace tonebus::purge_safety {

namespace detail {

inline std::string toLowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

inline std::string normalizeSlashes(std::string s) {
    std::replace(s.begin(), s.end(), '/', '\\');
    // Collapse repeated backslashes (preserve leading UNC prefix if any).
    std::string out;
    out.reserve(s.size());
    bool prevSlash = false;
    for (size_t i = 0; i < s.size(); ++i) {
        const char ch = s[i];
        if (ch == '\\') {
            if (prevSlash && i > 1) continue;
            prevSlash = true;
        } else {
            prevSlash = false;
        }
        out.push_back(ch);
    }
    // Strip trailing slashes (unless drive root like C:\).
    while (out.size() > 3 && out.back() == '\\') {
        out.pop_back();
    }
    if (out.size() > 1 && out[0] == '/' && out.back() == '\\') {
        out.pop_back();
    }
    return out;
}

inline std::vector<std::string> splitComponents(const std::string& norm) {
    std::vector<std::string> parts;
    size_t i = 0;
    while (i < norm.size()) {
        while (i < norm.size() && norm[i] == '\\') ++i;
        if (i >= norm.size()) break;
        const size_t start = i;
        while (i < norm.size() && norm[i] != '\\') ++i;
        parts.push_back(norm.substr(start, i - start));
    }
    return parts;
}

}  // namespace detail

// Exact allowlist of relative files that --delete-binaries is permitted to remove inside <app-dir>.
// NEVER recursively delete <app-dir> because the user may run tonebus.exe from Desktop or Downloads.
inline const std::array<const char*, 5>& allowlistedAppFiles() {
    static const std::array<const char*, 5> kFiles = {
        "tonebus.exe",
        "driver\\TonebusAudio.inf",
        "driver\\TonebusAudio.sys",
        "driver\\TonebusAudio.cat",
        "driver\\TonebusAudioTest.cer"
    };
    return kFiles;
}

inline bool isAllowlistedAppBinary(const std::string& relPath) {
    if (relPath.empty()) return false;
    if (relPath.find("..") != std::string::npos) return false;
    if (relPath.find(':') != std::string::npos) return false;

    std::string norm = detail::normalizeSlashes(relPath);
    while (!norm.empty() && norm.front() == '\\') return false;
    norm = detail::toLowerAscii(norm);

    for (const char* allowed : allowlistedAppFiles()) {
        if (norm == detail::toLowerAscii(allowed)) {
            return true;
        }
    }
    return false;
}

// Validates that a config/data directory path is strictly safe to recursively delete:
//   - Must be absolute (Windows drive path X:\... or POSIX /... for tests)
//   - Must NOT contain '..' traversal segments
//   - Must NOT be a root, Windows dir, Desktop, Downloads, or shallow path like C:\tonebus
//   - Must have >= 2 parent components (e.g. C:\Users\Name\AppData\Roaming\tonebus)
//   - Final path segment must be case-insensitively "tonebus"
inline bool isSafeAppDataPurgePath(const std::string& rawPath) {
    if (rawPath.empty()) return false;

    const std::string norm = detail::normalizeSlashes(rawPath);
    const bool isWinAbs = (norm.size() >= 3 &&
                           std::isalpha(static_cast<unsigned char>(norm[0])) &&
                           norm[1] == ':' &&
                           norm[2] == '\\');
    const bool isPosixAbs = (rawPath[0] == '/');
    if (!isWinAbs && !isPosixAbs) return false;

    const auto parts = detail::splitComponents(norm);
    // Windows parts[0] is "C:", so C:\Users\X\AppData\Roaming\tonebus has >= 4 parts (drive + >=2 parents + leaf).
    // For strict safety require >= 3 components after drive letter (or >= 3 components on POSIX).
    const size_t minParts = isWinAbs ? 4 : 3;
    if (parts.size() < minParts) return false;

    for (const auto& p : parts) {
        if (p == ".." || p == ".") return false;
    }

    const std::string leaf = detail::toLowerAscii(parts.back());
    if (leaf != "tonebus") return false;

    // Guard against known dangerous parent/exact names anywhere in lowercase full path check.
    const std::string lowerFull = detail::toLowerAscii(norm);
    if (lowerFull.find("\\windows\\") != std::string::npos ||
        lowerFull == "c:\\windows" ||
        lowerFull.find("\\program files\\") != std::string::npos ||
        lowerFull.find("\\program files (x86)\\") != std::string::npos) {
        return false;
    }

    // Explicitly reject if final segment is not strictly "tonebus" (already checked above)
    // and ensure parent is not drive root / bare Desktop / bare Downloads.
    const std::string parent = detail::toLowerAscii(parts[parts.size() - 2]);
    if (parent == "desktop" || parent == "downloads" || parent == "documents" || parent == "users") {
        return false;
    }
    return true;
}

// Validates safe deletion of portable data folders strictly INSIDE <app-dir>:
// only exact leaf names "data" or "tonebus_data" are allowed as immediate children.
inline bool isSafePortableDataChildName(const std::string& leafName) {
    const std::string lo = detail::toLowerAscii(leafName);
    return (lo == "data" || lo == "tonebus_data");
}

}  // namespace tonebus::purge_safety
