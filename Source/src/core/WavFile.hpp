/**
 * @file WavFile.hpp
 * @brief Reads the first channel of a WAV file.
 */
#pragma once
#include <optional>
#include <string>
#include <vector>

namespace elasto {

/// Supports 8/16/24/32-bit integer and 32-bit float. Damaged files are rejected with a reason in `error`.
std::optional<std::vector<float>> readWav(const std::string& path, std::string& error);

} // namespace elasto
