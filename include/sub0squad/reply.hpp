#pragma once
/// @file reply.hpp
/// How a model's reply ended, what may be read of it, and the JSON object in it: one owner for every role that reads a reply. A reply is `whole`, was
/// `continued` past its limit (the provider's own tool joined several turns; it came to its end, and something may be lost at a join), was `cut` at its
/// limit, was `stopped` by the harness while it streamed, or was `declined` by the provider.

#include <string>
#include <string_view>

namespace sub0squad {

enum class ReplyEnd { whole, continued, cut, stopped, declined };
/// What a finish reason says: `length` cut, `continued`, `aborted` stopped, `content_filter` and `refusal` declined, anything else whole.
[[nodiscard]] ReplyEnd replyEnd(std::string_view finishReason);

/// What a reader needs of a reply.
enum class ReplyNeeds {
    unbroken,   ///< one unbroken answer: a document later work is built on, whose missing words nobody would notice
    ended,      ///< an answer that came to its end; its reader checks what it holds, so one joined from turns will do
    parts,      ///< whatever it holds: parts that stand alone, the last of them doubtful when the reply was cut
};

/// A reply as its reader may use it.
struct ReadReply
{
    ReplyEnd end = ReplyEnd::whole;
    std::string refusal;   ///< why it cannot be used for what it was needed for, to send back or to record; "" when it can
    [[nodiscard]] bool usable() const { return refusal.empty(); }
    [[nodiscard]] bool cut() const { return end == ReplyEnd::cut; }
};
/// Whether a reply that ended with `finishReason` serves `needs`. `limit`, when given, is the reply limit the refusal names.
[[nodiscard]] ReadReply readReply(std::string_view finishReason, ReplyNeeds needs, int limit = 0);

/// Whether the verdict line a reply gives may be acted on, `passes` being whether it lets the work through. A whole reply's always; one cut off, stopped or
/// declined, never. One continued past its limit came to its end, so what it asks for is asked (tennis-haiku-full-1: three finished plan reviews were
/// thrown away, and the plan held for want of one); but a finding may have been lost where its turns were joined, so it never passes anything. The one owner
/// of the rule, for every role that judges.
[[nodiscard]] bool verdictStands(std::string_view finishReason, bool passes);

/// The JSON object in a reply: fences and chatter around it dropped, and the usual slips mended when it does not parse as written (a double quote or a
/// newline inside a string escaped, a trailing comma dropped, a bracket closed a level too early or never). "" when the reply holds no object; an object no
/// mending makes valid is returned as far as it was mended, for its reader to say what is wrong. A cut reply is mended to a shorter one that parses, so a
/// reader asks `readReply` first.
[[nodiscard]] std::string jsonObject(std::string_view reply);

}  // namespace sub0squad
