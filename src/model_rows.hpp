#pragma once
/// @file model_rows.hpp
/// Framed model reply rows with a fixed prefix and an arbitrary text payload.

#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// Trim the whitespace that frames a row field, preserving every character within it.
[[nodiscard]] inline std::string_view trimRowField(std::string_view field)
{
    const auto first = field.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) return {};
    return field.substr(first, field.find_last_not_of(" \t\r") - first + 1);
}

/// Split at most `maximum` fields, leaving the entire final payload intact even when it contains pipes.
[[nodiscard]] inline std::vector<std::string> splitBars(std::string_view line, std::size_t maximum)
{
    std::vector<std::string> fields;
    if (maximum == 0) return fields;
    std::size_t from = 0;
    while (fields.size() + 1 < maximum) {
        const auto bar = line.find('|', from);
        if (bar == std::string_view::npos) break;
        fields.emplace_back(trimRowField(line.substr(from, bar - from)));
        from = bar + 1;
    }
    fields.emplace_back(trimRowField(line.substr(from)));
    return fields;
}

}  // namespace sub0squad
