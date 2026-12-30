// Asking for more of the run (docs/architecture/context-access.md): each request is on record with its answer, a job killed after any of them says the same again
// and pays for no reply twice, what is read stays under the engine's price step, and what stands beside work is recorded as unserved. No model.
#include "agent_bench.hpp"
#include "context_desk.hpp"
#include "recorded.hpp"
#include "sub0squad/composer.hpp"
#include "sub0squad/reviewer.hpp"
#include "sub0squad/run_record.hpp"

#include <cstdlib>
#include <functional>

using namespace sub0squad;
using namespace bench;
using agent::Answered;
using agent::ContextDesk;
using agent::ContextRole;
using agent::ContextScope;

namespace {

/// The answers recorded in the segment `name` of the run in `d`: the path, and how it was answered.
std::vector<std::string> onRecord(const fs::path& d, const std::string& name)
{
    std::vector<std::string> out;
    const LoadedRunStore loaded = loadRunStoreFiles({RunStoreWriter::segmentPath(d / "store", name)});
    for (const auto& [key, item] : loaded.store.state().items)
        if (key.starts_with("context/")) out.push_back(item.item.title);
    return out;
}

ChatResult said(const std::string& text)
{
    ChatResult out;
    out.content = text;
    return out;
}

/// How far the job is, by what it was last shown: the reviewer keeps its whole conversation, the session worker its last exchange.
std::size_t shownSoFar(const fake::Request& r)
{
    return r.last().contains("=== @plan/dev-app.md: read only") ? 2 : r.last().contains("=== calc/__main__.py: read only") ? 1 : 0;
}

/// Runs `job` once whole and then, for each of its requests, as it is run again after a kill while that request was out, with a sibling's work accepted in
/// between: it ends the same, and asks only what was not answered, word for word.
void endsTheSameWhereverKilled(const fs::path& d, const std::vector<std::string>& replies, const std::function<int(const std::string&)>& job)
{
    const fs::path kept = makeTempDir("desk-killed");
    std::vector<std::string> asked;
    bool keep = true;
    fake::Engine engine([&](const fake::Request& r, int) -> fake::Reply {
        if (keep) fs::copy(d, kept / std::to_string(asked.size()), fs::copy_options::recursive);
        asked.push_back(r.all());
        return {replies[shownSoFar(r)]};
    });
    const std::string profile = engine.profile(32768) + ",offmachine=1";
    CHECK_EQ(job(profile), 0);
    const auto whole = asked;
    CHECK_EQ(whole.size(), replies.size());
    keep = false;
    for (std::size_t n = 1; n < whole.size(); ++n) {
        fs::remove_all(d);
        fs::copy(kept / std::to_string(n), d, fs::copy_options::recursive);
        CHECK(accept(d, "dev-app", {{"calc/__main__.py", "def accepted_meanwhile():\n    pass\n"}}, "dev-app").has_value());
        asked.clear();
        CHECK_EQ(job(profile), 0);
        CHECK_EQ(asked.size(), whole.size() - n);
        CHECK(asked == std::vector<std::string>(whole.begin() + static_cast<std::ptrdiff_t>(n), whole.end()));
    }
    fs::remove_all(kept);
}

}  // namespace

int main()
{
    const std::string readSibling = "=== READ: calc/__main__.py ===\n", readCard = "=== READ: @plan/dev-app.md ===\n";
    {   // The node reviewer, killed after each request.
        const fs::path d = workflow("desk-reviewer");
        CHECK_EQ(runMockAgent({"--workflow-dir", d.string(), "--item", kItem, "--attempt", "1", "--delay-ms", "0"}), 0);
        CHECK_EQ(kitGateCode({"--workflow-dir", d.string(), "--item", kItem, "--attempt", "1", "--no-publish", "1"}), 0);
        const std::string verdict = "VERDICT: revise\nSTATEMENT | a1 | met | test:evaluates a sum\nSTATEMENT | a2 | unmet |\n"
                                    "FINDING | wrong | a2 | 3 | S | now | calc/engine.py:12 | the stdlib-only rule is not shown to hold\n";
        const auto review = [&](const std::string& profile) {
            return runLlmReviewer({"--workflow-dir", d.string(), "--item", kItem, "--attempt", "1", "--engine", profile, "--independence", "fresh-context", "--timeout", "30"});
        };
        endsTheSameWhereverKilled(d, {readSibling, readCard, verdict}, review);
        const auto told = onRecord(d, "reviewer-dev-engine-a1-p1");
        CHECK(std::ranges::contains(told, "reviewer asks for calc/__main__.py: text") && std::ranges::contains(told, "reviewer asks for @plan/dev-app.md: text"));
        // A read beside a verdict is not answered, and no longer lost without a trace.
        fake::Engine beside({{readCard + verdict}});
        CHECK_EQ(review(beside.profile()), 0);
        CHECK_EQ(beside.requestCount(), std::size_t{1});
        CHECK(std::ranges::contains(onRecord(d, "reviewer-dev-engine-a1-p1"), "reviewer asks for @plan/dev-app.md: unserved"));
        // A window that the review nearly fills: reading never takes the room the next call needs, so the job ends with a review and not with a refused call.
        fake::Engine narrow([&](const fake::Request& r, int) -> fake::Reply { return {r.last().contains("no room left") ? verdict : readSibling}; });
        CHECK_EQ(review(narrow.profile(8192) + ",offmachine=1"), 0);
        CHECK_EQ(narrow.requestCount(), std::size_t{2});
        fs::remove_all(d);
    }
    {   // The session worker, the same.
        const fs::path d = workflow("desk-session");
        failedAttempt(d, 1, defective());
        const std::string ref = reference(), bad = defective();
        int bugLine = 1;
        while (lines(ref)[static_cast<std::size_t>(bugLine) - 1] == lines(bad)[static_cast<std::size_t>(bugLine) - 1]) ++bugLine;
        endsTheSameWhereverKilled(d, {readSibling, readCard, std::string{"=== EDIT: "} + kFile + " LINES " + std::to_string(bugLine) + " ===\n" + lines(ref)[static_cast<std::size_t>(bugLine) - 1] + "\n=== END EDIT ===\n"}, [&](const std::string& profile) {
            return runLlmAgent({"--workflow-dir", d.string(), "--item", kItem, "--tier", "local", "--attempt", "2", "--engine", profile, "--max-tokens", "3000", "--timeout", "30", "--repair-turns", "0"});
        });
        CHECK_EQ(slurp(attemptDir(d, 2) / "out" / kFile), ref);
        fs::remove_all(d);
    }
    const fs::path d = workflow("desk");
    const auto plan = Plan::fromJson(readArtefact(d, artefact::plan, {}));
    CHECK(plan.has_value());
    const auto desk = [&](RunStoreWriter& writer) { return ContextDesk{ContextScope::open(d, &*plan, {ContextRole::reviewer, kItem, 1}), writer, d / "store"}; };
    const auto segment = RunStoreWriter::segmentPath(d / "store", "w");
    const std::vector<ReadRequest> sibling{{"calc/__main__.py", 0, 0, {}}};
    {   // An answer is given again only to the reply that was given again: any other is answered from the run as it stands.
        ChatResult reply;
        reply.content = readSibling;
        std::string first;
        {
            RunStoreWriter writer(segment, "d", "w");
            first = desk(writer).answer(sibling, {}, {20000, 20000}, {"call/x", reply}).text();
        }
        CHECK(accept(d, "dev-app", {{"calc/__main__.py", "def later():\n    pass\n"}}, "dev-app").has_value());
        RunStoreWriter writer(segment, "d", "w");
        reply.replayed = true;
        CHECK(desk(writer).answer(sibling, {}, {20000, 20000}, {"call/x", reply}).text() == first && !first.contains("later()"));
        CHECK(desk(writer).answer(sibling, {}, {20000, 20000}, {"call/y", reply}).text().contains("later()"));
        reply.content += "and more";
        CHECK(desk(writer).answer(sibling, {}, {20000, 20000}, {"call/x", reply}).text().contains("later()"));
        reply = said(readSibling);
        CHECK(desk(writer).answer(sibling, {}, {20000, 20000}, {"call/x", reply}).text().contains("later()"));
    }
    {   // Free while it shows something new, free once more, then a turn; what left the prompt may be asked for again.
        RunStoreWriter writer(segment, "d", "w");
        ContextDesk one = desk(writer);
        const ChatResult reply = said("r");
        const auto ask = [&] { return one.answer(sibling, {}, {20000, 20000}, {"call/z", reply}); };
        const auto first = ask(), second = ask(), third = ask();
        CHECK(first.fresh && !first.costs && !second.fresh && !second.costs && !third.fresh && third.costs);
        one.forget();
        const auto again = ask();
        CHECK(again.fresh && !again.costs);
        CHECK(!one.answer(sibling, {}, {20000, 20000}, {"call/z", reply}, true).costs);
    }
    {   // What is read stays under the price step while the prompt is under it; over it already, the window is what is left.
        const auto priced = EngineProfile::parse("e=http://127.0.0.1:1/v1,model=m,ctx=200000,step=20000");
        CHECK(priced && priced->priceStepTokens == 20000);
        std::string big;
        for (int i = 0; i < 4000; ++i) big += "value_" + std::to_string(i) + " = " + std::to_string(i) + "\n";
        CHECK(accept(d, "dev-app", {{"calc/__main__.py", big}, {"calc/more.py", big}}, "dev-app").has_value());
        RunStoreWriter writer(segment, "d", "w");
        const std::vector<ReadRequest> much{{"calc/__main__.py", 0, 0, {}}, {"calc/more.py", 0, 0, {}}, {"calc/__main__.py", 1, 160, {}}, {"calc/more.py", 1, 160, {}}, {"@plan/dev-app.md", 0, 0, {}}};
        for (const std::size_t chars : {1000uz, 20000uz, 40000uz, 47000uz}) {
            std::vector<ChatMessage> messages{{"user", std::string(chars, 'x')}};
            const auto room = agent::roomAfter(*priced, messages, 2500);
            const auto shown = desk(writer).answer(much, {}, room, {"call/p" + std::to_string(chars), said("r")});
            CHECK_EQ(shown.parts.size(), much.size());
            std::size_t notices = 0;
            for (const auto& part : shown.parts)
                if (part.found.how == Answered::noRoom) notices += part.found.text.size();
            CHECK(shown.text().size() - notices <= room.all);
            messages.push_back({"user", shown.text()});
            CHECK(replyBudget(*priced, messages, 0).promptEstimate < 20000);
        }
        CHECK(agent::roomAfter(*priced, {{"user", std::string(60000, 'x')}}, 2500).all > 100000);
        const auto none = desk(writer).answer(sibling, {}, {20000, 0}, {"call/none", said("r")});
        CHECK(none.parts.front().found.how == Answered::noRoom && none.notFound() == 1 && none.text().contains("Ask for less"));
    }
    fs::remove_all(d);
    return finish();
}
