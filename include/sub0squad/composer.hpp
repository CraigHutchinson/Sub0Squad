#pragma once
/// @file composer.hpp
/// The one place a turn is fitted to the model's window (docs/architecture/prompt-composer.md 2 and 3): a turn is a list of sections, each able to give way in
/// its own form, and the composer makes the least important give way first until the turn fits. It records what every section was whole and what was sent
/// (`compose.ndjson`, one line per turn). What a document says that an earlier section said already is sent once. Pure: the caller counts tokens.

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad {

struct EngineProfile;

/// What text costs the reader, in tokens.
using TokenCount = std::function<std::size_t(std::string_view)>;

/// One part of a turn.
struct Section
{
    std::string id;
    std::string text;
    int priority = 0;            ///< the lowest gives way first
    std::size_t floor = 0;       ///< tokens it is never asked to go under
    /// The section in the room given, in whole units that say what they left out; empty: it cannot give way.
    std::function<std::string(std::size_t room)> fit{};
    int revision = 0;            ///< of a view: the canvas revision of the file it was made from (0: not a view)
    /// It is a document: what stands under a heading of it is left out, and said to be, when an earlier section holds it byte for byte. Never set for code or a
    /// reply to be amended, whose every line counts where it stands.
    bool document = false;
};

/// How large a section was whole, and how much of it was sent.
struct SectionRecord
{
    std::string id;
    std::size_t full = 0, sent = 0;   ///< characters
    int revision = 0;
    std::vector<std::string> saidBefore{};   ///< the headings whose text was left out, an earlier section holding it
};

struct Composed
{
    std::vector<std::string> texts;      ///< one per section, in the order given
    std::vector<SectionRecord> record;
    std::size_t tokens = 0;              ///< what the sections cost together
    std::size_t over = 0;                ///< by how much they still pass the budget after every section gave way (0: they fit)
};
[[nodiscard]] Composed compose(std::vector<Section> sections, std::size_t budget, const TokenCount& count);

/// One line of `compose.ndjson`. `focus` is the text whose named lines and symbols were kept open in the turn's views: with a view's revision and the budget,
/// the view can be made again. `overStep`: by how much a turn that could not be made smaller passes the engine's price step; written only when it does.
[[nodiscard]] std::string composeLine(int turn, const std::vector<SectionRecord>& sections, const std::string& focus, std::size_t budget, std::size_t over,
                                      std::size_t overStep = 0);

/// The tokens a turn may hold: the window less the reply and a margin for what the count misses (the chat template, an estimated ratio).
[[nodiscard]] std::size_t turnBudget(int contextTokens, int replyTokens);
/// The same for `engine`, and never more than its price step less that margin (`EngineProfile::priceStepTokens`): the reply does not count towards the step.
[[nodiscard]] std::size_t turnBudget(const EngineProfile& engine, int replyTokens);

}  // namespace sub0squad
