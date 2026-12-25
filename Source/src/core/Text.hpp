/**
 * @file Text.hpp
 * @brief Minimal string splitting used by the preset and pattern parsers.
 */
#pragma once
#include <string_view>

namespace elasto {

/// Removes and returns everything up to the next `separator`; `rest` becomes what follows it.
inline std::string_view takeUntil(std::string_view& rest, char separator) {
    const size_t end = rest.find(separator);
    const std::string_view head = rest.substr(0, end);
    rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);
    return head;
}

inline std::string_view trim(std::string_view text) {
    const char* const blanks = " \t\r\n";
    const size_t first = text.find_first_not_of(blanks);
    if (first == std::string_view::npos)
        return {};
    return text.substr(first, text.find_last_not_of(blanks) - first + 1);
}

} // namespace elasto
