#pragma once

/// @file
/// What a job's model calls used, said as job metrics (event_channel.hpp) and read back into its ledger record (ledger.hpp): one place for the
/// names, so every engine kind (a completion engine, a priced bridge, a command-line worker) reports the same things in the same way and a run on
/// one model can be set beside a run on another (validation/run_kpis.py).

#include "sub0squad/reply.hpp"

#include <string_view>

namespace sub0squad {

namespace usage_metric {
inline constexpr std::string_view tokensIn = "tokens.in";                ///< every prompt token, cached or not
inline constexpr std::string_view tokensOut = "tokens.out";              ///< completion tokens, thinking included
inline constexpr std::string_view tokensCached = "tokens.cached";        ///< prompt tokens read from a prompt cache (part of tokens.in)
inline constexpr std::string_view tokensCacheWrite = "tokens.cache_write";///< prompt tokens written to a priced prompt cache (part of tokens.in)
inline constexpr std::string_view costUsd = "cost.usd";                  ///< what the provider charged, where it says (0 for a local engine)
inline constexpr std::string_view calls = "calls";                       ///< requests answered
inline constexpr std::string_view cutOff = "calls.cut_off";              ///< replies that stopped at the reply limit
inline constexpr std::string_view refused = "calls.refused";             ///< replies the provider declined to give
inline constexpr std::string_view replayed = "calls.replayed";           ///< replies given again from a job that lost a later call, not paid twice
}  // namespace usage_metric

/// A job's running totals. Each is said again after every call, so a job that is killed has still reported what it spent.
struct CallUsage
{
    double tokensIn = 0, tokensOut = 0, tokensCached = 0, tokensCacheWrite = 0, costUsd = 0;
    double calls = 0, cutOff = 0, refused = 0, replayed = 0;

    /// One answered call; `finish` is its finish reason (`replyEnd`). One that ran past its limit counts as cut off, joined or not.
    void add(double in, double out, double cached, double cacheWrite, double cost, std::string_view finish)
    {
        tokensIn += in; tokensOut += out; tokensCached += cached; tokensCacheWrite += cacheWrite; costUsd += cost; ++calls;
        const ReplyEnd end = replyEnd(finish);
        if (end == ReplyEnd::cut || end == ReplyEnd::continued) ++cutOff;
        else if (end == ReplyEnd::declined) ++refused;
    }
    /// Says every total as a job metric.
    void report() const;
};

}  // namespace sub0squad
