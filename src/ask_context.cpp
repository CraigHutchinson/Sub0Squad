#include "ask_context.hpp"

#include "sub0squad/prompts.hpp"
#include "sub0squad/reply.hpp"
#include "view.hpp"

#include <utility>

namespace sub0squad::agent {

std::expected<ChatResult, std::string> askWithContext(ModelCalls& model, ContextDesk* desk, std::vector<ChatMessage>& messages, ContextCall& asked)
{
    const std::string firstKey = asked.call.key;
    for (int read = 1;; ++read) {
        asked.lastLimit = asked.limit(messages);
        auto reply = model.ask(asked.engine, messages, asked.call, asked.lastLimit, asked.timeoutSec, {}, asked.guard);
        if (reply) { asked.tokensIn += reply->promptTokens; asked.tokensOut += reply->completionTokens; }
        if (!desk || !reply || !wholeReply(reply, asked.lastLimit)) return reply;
        const std::vector<ReadRequest> requests = parseReadRequests(reply->content);
        if (requests.empty()) return reply;
        const Asking asking{asked.call.key, *reply};
        const bool answered = asked.answers(reply->content);
        if (answered && !(asked.holdsPass && asked.holdsPass(reply->content))) {
            const auto held = model.hold();
            desk->unserved(requests, asking);
            return reply;
        }
        std::vector<ChatMessage> next = messages;
        next.push_back({"assistant", reply->content});
        const ReadRoom room = roomAfter(asked.engine, next, asked.reply > 0 ? asked.reply : asked.lastLimit);
        const ContextAnswer shown = [&] {
            const auto held = model.hold();
            return desk->answer(requests, asked.own ? *asked.own : ProjectTexts{}, room, asking);
        }();
        if (!shown.fresh || shown.costs) {
            if (answered) {
                const auto held = model.hold();
                desk->unserved(requests, asking);
            }
            return reply;
        }
        model.verdict(asked.call, answered ? "read request beside pass answered; asking again" : "read request answered");
        next.push_back({"user", shown.text() + (answered ? "\nYou asked to read more before passing the work; here it is. " : "\n") + std::string{asked.then}, shown.images()});
        messages = std::move(next);
        if (asked.again) asked.again(asked.call);
        else asked.call.key = firstKey + "/read" + std::to_string(read);
    }
}

std::string howToAsk(const ContextScope& scope)
{
    return renderPrompt("common/ask-context", {{"index", scope.index(true)}, {"route", std::string{askerOf(scope.reader().role).route}}});
}

}  // namespace sub0squad::agent
