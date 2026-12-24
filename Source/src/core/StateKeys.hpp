/**
 * @file StateKeys.hpp
 * @brief Names of the project data that are not parameters. Part of the file format: never rename one.
 */
#pragma once
#include "Wavetable.hpp"

namespace elasto::statekey {

inline constexpr const char* kPattern = "pattern";
inline constexpr const char* kUserTables[elasto::kUserTables] = {"user1", "user2"};
inline constexpr const char* kPresetName = "name";
inline constexpr const char* kAllParams = "params"; ///< a message rather than a state: sets every parameter at once

} // namespace elasto::statekey
