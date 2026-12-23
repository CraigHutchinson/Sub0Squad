#pragma once
/// @file compose.hpp
/// The record of what went into one turn and what was cut from it (docs/architecture/prompt-composer.md 7, step 1): one line per turn in an attempt's
/// `compose.ndjson`. It describes the turn; it changes nothing in it.

#include "json_util.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace sub0squad::agent {

/// One part of a turn: how large it is whole, and how much of it was sent.
struct SectionRecord
{
    std::string id;
    std::size_t full = 0, sent = 0;
};

[[nodiscard]] inline std::string composeLine(int turn, const std::vector<SectionRecord>& sections)
{
    json::Writer w;
    w.beginObject().kv("turn", static_cast<std::int64_t>(turn)).key("sections").beginArray();
    for (const SectionRecord& s : sections)
        w.beginObject().kv("id", s.id).kv("full", static_cast<std::int64_t>(s.full)).kv("sent", static_cast<std::int64_t>(s.sent)).endObject();
    w.endArray().endObject();
    return w.take();
}

}  // namespace sub0squad::agent
