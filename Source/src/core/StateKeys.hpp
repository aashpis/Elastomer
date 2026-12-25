/**
 * @file StateKeys.hpp
 * @brief Names of the project data that are not parameters. Part of the file format: never rename one.
 */
#pragma once
#include "Wavetable.hpp"

namespace elasto::statekey {

/// The whole SequenceBank. The other states describe only the current sequence. They are still written so that a
/// project opens in versions before 1.2, and read so that projects from those versions open here.
inline constexpr const char* kSequences = "sequences";
inline constexpr const char* kPattern = "pattern";
inline constexpr const char* kUserTables[elasto::kUserTables] = {"user1", "user2"};
inline constexpr const char* kPresetName = "name";

/// A message from the interface rather than a state: changes parts of one sequence, see SequenceBank::applyMessage().
inline constexpr const char* kEditSequence = "editSequence";

} // namespace elasto::statekey
