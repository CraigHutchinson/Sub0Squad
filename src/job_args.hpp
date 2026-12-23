#pragma once
/// @file job_args.hpp
/// The `--key value` pairs and `--flag`s of a job's or command's arguments: the one reader every tool uses.

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

/// The value after the first `--key`, or `fallback`.
[[nodiscard]] inline std::string jobArg(const std::vector<std::string>& args, std::string_view key, std::string fallback = {})
{
    for (std::size_t i = 0; i + 1 < args.size(); ++i)
        if (args[i].starts_with("--") && std::string_view{args[i]}.substr(2) == key) return args[i + 1];
    return fallback;
}

/// Every value of a `--key` that repeats, in order.
[[nodiscard]] inline std::vector<std::string> jobArgAll(const std::vector<std::string>& args, std::string_view key)
{
    std::vector<std::string> values;
    for (std::size_t i = 0; i + 1 < args.size(); ++i)
        if (args[i].starts_with("--") && std::string_view{args[i]}.substr(2) == key) values.push_back(args[++i]);
    return values;
}

/// Whether `--key` is among the arguments, with or without a value.
[[nodiscard]] inline bool jobFlag(const std::vector<std::string>& args, std::string_view key)
{
    return std::ranges::any_of(args, [&](const std::string& a) { return a.starts_with("--") && std::string_view{a}.substr(2) == key; });
}

}  // namespace sub0squad
