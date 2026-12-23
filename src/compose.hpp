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
    int revision = 0;         ///< of a view: the canvas revision of the file it was made from (0: not a view)
    std::size_t budget = 0;   ///< of a view: the characters it was folded to fit
};

/// `focus` is the text whose named lines and symbols were kept open in the turn's views: with a view's revision and budget, the view can be made again.
[[nodiscard]] inline std::string composeLine(int turn, const std::vector<SectionRecord>& sections, const std::string& focus)
{
    json::Writer w;
    w.beginObject().kv("turn", static_cast<std::int64_t>(turn)).kv("focus", focus).key("sections").beginArray();
    for (const SectionRecord& s : sections) {
        w.beginObject().kv("id", s.id).kv("full", static_cast<std::int64_t>(s.full)).kv("sent", static_cast<std::int64_t>(s.sent));
        if (s.revision > 0) w.kv("revision", static_cast<std::int64_t>(s.revision)).kv("budget", static_cast<std::int64_t>(s.budget));
        w.endObject();
    }
    w.endArray().endObject();
    return w.take();
}

}  // namespace sub0squad::agent
