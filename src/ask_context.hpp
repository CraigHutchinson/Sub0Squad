#pragma once
/// @file ask_context.hpp
/// One call of a role that may ask for more before it answers (docs/architecture/context-access.md): the one loop of every role whose answers are appended to its
/// conversation, so that what a reply of requests costs, what a request beside an answer means, and what is on record of both are the same for each.

#include "context_desk.hpp"
#include "model_calls.hpp"

#include <expected>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace sub0squad::agent {

/// What is asked, and how its reply is told from a request for more.
struct ContextCall
{
    const EngineProfile& engine;
    ModelCall call;                                                      ///< the call as it is made first; afterwards the one that was answered
    int timeoutSec = 0;
    std::function<int(const std::vector<ChatMessage>&)> limit;           ///< the most tokens a reply to these messages may take
    int reply = 0;                                                       ///< the tokens kept for the answer while reading; 0: `limit`
    std::string_view then;                                               ///< what the role is told after what it asked for
    std::function<bool(std::string_view reply)> answers;                 ///< whether a reply holds an answer: its requests are then recorded and not served
    std::function<bool(std::string_view reply)> holdsPass = {};          ///< Stage 6: when true on an answering reply with READ requests, answer the reads and ask once more
    std::function<void(ModelCall&)> again = {};                          ///< names the next call after a reply of requests; without it the key says which it is
    const ProjectTexts* own = nullptr;                                   ///< the files the role works on, which a request may name
    int lastLimit = 0;                                                   ///< the limit of the call that was answered
    long tokensIn = 0, tokensOut = 0;                                    ///< of every call it took, those that only asked included
    StreamGuard guard = {};                                              ///< may cancel a reply as it streams (`ModelCalls::ask`)
};

/// Asks `asked` of `messages`. A reply that only asks is answered from `desk`, both are appended to `messages`, and the call is made again, as long as what is asked
/// for is new and within the desk's allowance; then that reply is returned as it is, for the caller to refuse. Without a desk nothing may be asked for.
[[nodiscard]] std::expected<ChatResult, std::string> askWithContext(ModelCalls& model, ContextDesk* desk, std::vector<ChatMessage>& messages, ContextCall& asked);

/// What a role that has no view of the project is told of asking: how, and what there is to read (`common/ask-context`).
[[nodiscard]] std::string howToAsk(const ContextScope& scope);

}  // namespace sub0squad::agent
