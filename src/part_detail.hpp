#pragma once
/// @file part_detail.hpp
/// Shared input checks for catalogue data and retained delivery bundles.
#include "sub0squad/part.hpp"
#include "json_util.hpp"

#include <stdexcept>

namespace sub0squad::parts {

/// Fail the whole operation on the first broken invariant.
inline void require(bool valid, std::string message)
{
    if (!valid) throw std::runtime_error(std::move(message));
}

/// Read a regular file, rejecting escapes, links and aliases.
[[nodiscard]] std::string read(const std::filesystem::path& root, const std::string& path);

/// Read a JSON object in one forward pass without accepting duplicate keys.
template<typename F>
void fields(std::string_view text, F fn)
{
    json::withObject(text, [&](auto& obj) {
        std::map<std::string, bool> seen;
        for (auto f : obj) {
            std::string key{json::keyOf(f)};
            require(seen.emplace(key, true).second, "duplicate field " + key);
            fn(key, f.value());
        }
    });
}

/// A JSON array of strings.
template<typename Value>
[[nodiscard]] std::vector<std::string> strings(Value&& value)
{
    std::vector<std::string> result;
    for (auto s : value.get_array()) result.push_back(json::toString(s));
    return result;
}

/// Verify and attach the matching retained binary delivery.
void attachMesh(PartPackage& part, const std::filesystem::path& workflow, const std::string& recipe,
                const std::string& contract, const std::map<std::string, std::string>& scaffold);
} // namespace sub0squad::parts
