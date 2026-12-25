/**
 * @file Files.hpp
 * @brief Whole-file reading and writing with UTF-8 paths on every platform.
 */
#pragma once
#include <optional>
#include <string>

namespace elasto::files {

/// Reads a whole file. Returns nothing if it cannot be read or is larger than `maxBytes`.
std::optional<std::string> read(const std::string& path, size_t maxBytes);

/// Writes a whole file. The old content is only replaced once the new one is completely written.
bool write(const std::string& path, const std::string& content);

/// Per-user folder for settings, created on demand. Empty if the system has none.
std::string settingsFolder();

/// Last path component without the given extension.
std::string baseName(const std::string& path, const std::string& extension);

} // namespace elasto::files
