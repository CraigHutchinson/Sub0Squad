#pragma once
/// @file job_args.hpp
/// The `--key value` pairs of a job command line.

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace sub0squad {

using JobArgs = std::map<std::string, std::vector<std::string>>;

/// `--key value` pairs of a job command line (a key may repeat).
[[nodiscard]] inline JobArgs parseJobArgs(const std::vector<std::string>& args)
{
    JobArgs out;
    for (std::size_t i = 0; i + 1 < args.size(); ++i)
        if (args[i].starts_with("--")) { out[args[i].substr(2)].push_back(args[i + 1]); ++i; }
    return out;
}

/// The last value of `key`, or `fallback`.
[[nodiscard]] inline std::string jobArg(const JobArgs& args, const std::string& key, const std::string& fallback = {})
{
    const auto it = args.find(key);
    return it == args.end() || it->second.empty() ? fallback : it->second.back();
}

}  // namespace sub0squad
