#pragma once

#include <cstddef>
#include <string>

namespace wrsr::zip {

/// Inspects ONLY the ZIP End-of-Central-Directory + Central Directory (never reads the full archive).
/// Returns the number of music entries (.xwma anywhere, or .wav inside a music/ subtree),
/// skipping uninstall/backup folders.
size_t countMusicEntries(const std::wstring& zipPath);

/// Extracts music entries from `zipPath` into `cacheDir` (skipping uninstall/backup folders).
/// Uses a `.cache_stamp` file (`size:mtime`) to skip re-extraction when unchanged.
/// Returns true if at least one music entry is cached/extracted.
bool extractMusicEntries(const std::wstring& zipPath, const std::wstring& cacheDir);

} // namespace wrsr::zip
