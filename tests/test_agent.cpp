// The worker agent (`llm-agent`) driven by recorded replies: no model. A fake engine (tests/fake_engine.hpp) streams scripted replies; the real Python gate
// judges what the agent wrote. This pins the reply forms the agent has always accepted (a whole file, a LINES edit against a numbered draft, a read request
// answered in the same conversation, a file cut off at the token limit and continued), so the forms keep working while the loop is rebuilt.
#include "agent_bench.hpp"
#include "sub0squad/review.hpp"
#include "recorded.hpp"
#include "kit_run.hpp"
#include "sub0squad/gate_records.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/attempt_failure.hpp"
#include "sub0squad/coverage.hpp"
#include "sub0squad/failure_class.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/recall.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/stance.hpp"

#include <cstdlib>

using namespace sub0squad;
using namespace bench;

// What a daemon sets for a job it runs: where the job's `result.json` goes.
static void setRunDir(const std::string& dir)
{
#ifdef _WIN32
    _putenv_s("SUB0SQUAD_RUN_DIR", dir.c_str());
#else
    if (dir.empty()) unsetenv("SUB0SQUAD_RUN_DIR"); else setenv("SUB0SQUAD_RUN_DIR", dir.c_str(), 1);
#endif
}

/// The `kind` of an attempt's `failure.json` ("" when it has none).
static std::string failureKind(const fs::path& attempt)
{
    const std::string text = attemptFailureJson(attempt);
    const std::string key = "\"kind\":\"";
    const auto at = text.find(key);
    return at == std::string::npos ? std::string{} : text.substr(at + key.size(), text.find('"', at + key.size()) - at - key.size());
}

int main()
{
    sub0squad::registerBuiltinRunners();   // the registry starts empty: this program is its own composition root
    const std::string ref = reference(), bad = defective();
    CHECK(!ref.empty() && !bad.empty() && ref != bad);
    const int bugLine = lineOf(bad, "v = v / d");
    CHECK(bugLine > 0);
    const std::string fixedLine = lines(ref)[static_cast<std::size_t>(bugLine) - 1];

    {   // A whole-file reply is written, self-checked by the gate and reported as verified. One call.
        const fs::path d = workflow("agent-file");
        fake::Engine engine({{fileBlock(ref)}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 1)), 0);
        CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(1));
        CHECK_EQ(slurp(attemptDir(d, 1) / "out" / kFile), ref);
        CHECK(slurp(attemptDir(d, 1) / "agent.json").find("\"selfcheck\":true") != std::string::npos);
        CHECK(slurp(attemptDir(d, 1) / "agent.json").find("\"offMachine\":false") != std::string::npos);
        CHECK(slurp(attemptDir(d, 1) / "calls.ndjson").find("\"schema\":\"call-1\",\"turn\":0") != std::string::npos);   // D3: one call record per engine call   // GW8: a loopback engine sends nothing off this machine
        {   // the report names what left the machine: it reads agent.json of the accepted attempt
            const std::filesystem::path wfDir = d / "report-offmachine";
            std::filesystem::create_directories(wfDir / "nodes" / "x" / "pass-1");
            recorded::put(wfDir / "nodes" / "x" / "accepted.json", "{\"item\":\"x\",\"attempt\":1}");
            (void)sub0platform::writeFileAtomic(wfDir / "nodes" / "x" / "pass-1" / "agent.json", "{\"engine\":\"h\",\"offMachine\":true}");
            Plan pl; pl.task = "t"; pl.kit = "web/app@1";
            WorkItem w; w.id = "x"; w.title = "x"; w.goal = "g"; w.files = {"a.js"};
            pl.items = {w};
            CHECK(sub0squad::provenanceMarkdown(pl, wfDir).find("1 item(s) were built by an engine whose prompts leave this machine") != std::string::npos);
            std::filesystem::remove(wfDir / "nodes" / "x" / "pass-1" / "agent.json");
            (void)sub0platform::writeFileAtomic(wfDir / "nodes" / "x" / "pass-1" / "fork.json", "{\"passed\":true,\"offMachine\":true}");
            CHECK(sub0squad::provenanceMarkdown(pl, wfDir).find("1 item(s) were built by an engine whose prompts leave this machine") != std::string::npos);   // a fork says so in fork.json
            std::filesystem::remove(wfDir / "nodes" / "x" / "pass-1" / "fork.json");
            (void)sub0platform::writeFileAtomic(wfDir / "nodes" / "x" / "pass-1" / "agent.json", "{\"engine\":\"h\",\"offMachine\":false}");
            CHECK(sub0squad::provenanceMarkdown(pl, wfDir).find("No prompt left this machine.") != std::string::npos);
        }
        const auto rq = engine.requests();
        CHECK(!rq.empty() && rq[0].stream);                                        // the turn streams (store/feeds)
        CHECK(!rq.empty() && rq[0].last().find("Files to write: calc/engine.py") != std::string::npos);
        CHECK(!fs::exists(attemptDir(d, 1) / "live.txt"));                         // retired legacy file
        CHECK(!fs::exists(attemptDir(d, 1) / "conversation.md"));                  // retired legacy file
        CHECK(fs::exists(d / "store" / "feeds" / "feeds.json"));                   // live feed recorded in unified store
        CHECK(coverageOf(d).unaccounted.empty());
    }
    {   // A part that cannot apply never costs the one beside it: the good edit lands, the other is left out.
        const fs::path d = workflow("agent-partial");
        failedAttempt(d, 1, bad);
        fake::Engine engine({{std::string{"=== EDIT: "} + kFile + " LINES " + std::to_string(bugLine) + " ===\n" + fixedLine + "\n=== END EDIT ===\n=== FILE: stray.py ===\nx = 1\n=== END FILE ===\n"}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 2, 0)), 0);
        CHECK_EQ(slurp(attemptDir(d, 2) / "out" / kFile), ref);
        CHECK(!fs::exists(attemptDir(d, 2) / "out" / "stray.py"));
    }
    {   // A version that passed its gate and is sent back is shown as what it is, whatever failed before it: never as nothing usable, nor the older draft.
        const fs::path d = workflow("agent-sent-back");
        failedAttempt(d, 1, bad);
        fs::create_directories((attemptDir(d, 2) / "out" / kFile).parent_path());
        CHECK(sub0platform::writeFileAtomic(attemptDir(d, 2) / "out" / kFile, ref).has_value());
        recorded::put(attemptDir(d, 2) / "gate.txt", "GATE PASS: dev-engine attempt 2 (3 tests, 0 failing)\n");
        recorded::ask(d, "dev-engine", "Your part passed its own tests, but the integration failed.\n");
        fake::Engine engine({{fileBlock(ref)}});
        (void)runLlmAgent(agentArgs(d, engine, 3, 0));
        const auto rq = engine.requests();
        CHECK(!rq.empty() && rq[0].last().contains("Your accepted version is below.") && rq[0].last().contains("the integration failed") && !rq[0].last().contains("It failed:"));
        CHECK(!rq.empty() && rq[0].last().contains("| " + fixedLine) && !rq[0].last().contains("| " + lines(bad)[static_cast<std::size_t>(bugLine) - 1]));
        // The pass after it is told why too, or it takes the change back (calc-haiku-full-21), and starts from what was accepted, a judge's correction included.
        recorded::put(attemptDir(d, 3) / "gate.txt", "GATE PASS: dev-engine attempt 3 (3 tests, 0 failing)\n");
        recorded::answer(d, "dev-engine", 3);
        CHECK(accept(d, "dev-engine", {{kFile, ref + "# put right by a judge\n"}}, "dev-engine").has_value());
        fake::Engine later({{fileBlock(ref)}});
        (void)runLlmAgent(agentArgs(d, later, 4, 0));
        const auto next = later.requests();
        CHECK(!next.empty() && next[0].last().contains("This work was sent back for what follows") && next[0].last().contains("the integration failed"));
        CHECK(!next.empty() && next[0].last().contains("# put right by a judge"));
    }
    {   // A retry is shown the earlier draft with line numbers and repairs it with a LINES edit; nothing else changes.
        const fs::path d = workflow("agent-lines");
        failedAttempt(d, 1, bad);
        fake::Engine engine({{std::string{"=== EDIT: "} + kFile + " LINES " + std::to_string(bugLine) + " ===\n" + fixedLine + "\n=== END EDIT ===\n"}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 2)), 0);
        CHECK_EQ(slurp(attemptDir(d, 2) / "out" / kFile), ref);
        const auto rq = engine.requests();
        CHECK_EQ(rq.size(), static_cast<std::size_t>(1));
        CHECK(!rq.empty() && rq[0].last().find("=== DRAFT: calc/engine.py") != std::string::npos);
        CHECK(!rq.empty() && rq[0].last().find("| " + lines(bad)[static_cast<std::size_t>(bugLine) - 1]) != std::string::npos);   // the defective line, numbered
        CHECK(!rq.empty() && rq[0].last().find("modulo") != std::string::npos);                                                     // the failure text
    }
    {   // A read request is answered in the same conversation and costs no repair turn; the edit that follows is applied.
        const fs::path d = workflow("agent-read");
        failedAttempt(d, 1, bad);
        fake::Engine engine({{std::string{"=== READ: "} + kFile + " SYMBOL term ===\n"},
                             {std::string{"=== EDIT: "} + kFile + " LINES " + std::to_string(bugLine) + " ===\n" + fixedLine + "\n=== END EDIT ===\n"}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 2, 0)), 0);   // no repair turns at all: the read must not use one
        CHECK_EQ(slurp(attemptDir(d, 2) / "out" / kFile), ref);
        const auto rq = engine.requests();
        CHECK_EQ(rq.size(), static_cast<std::size_t>(2));
        CHECK(rq.size() == 2 && rq[1].last().find("def term(self):") != std::string::npos);
    }
    {   // The one read rule: reading the same lines again is answered free once, told so, and the edit still follows without a repair turn.
        const fs::path d = workflow("agent-reread");
        failedAttempt(d, 1, bad);
        const std::string read = std::string{"=== READ: "} + kFile + " SYMBOL term ===\n";
        fake::Engine engine({{read}, {read}, {std::string{"=== EDIT: "} + kFile + " LINES " + std::to_string(bugLine) + " ===\n" + fixedLine + "\n=== END EDIT ===\n"}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 2, 0)), 0);
        const auto rq = engine.requests();
        CHECK_EQ(rq.size(), static_cast<std::size_t>(3));
        CHECK(rq.size() == 3 && rq[2].last().find("do not read them again") != std::string::npos);
    }
    {   // A file cut off at the token limit is continued, not started over: the two replies make one file.
        const fs::path d = workflow("agent-cut");
        const auto cut = ref.rfind('\n', ref.size() / 2) + 1;   // at a line boundary
        fake::Engine engine({{std::string{"=== FILE: "} + kFile + " ===\n" + ref.substr(0, cut), "length"}, {ref.substr(cut) + "=== END FILE ===\n"}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 1, 0)), 0);
        CHECK_EQ(slurp(attemptDir(d, 1) / "out" / kFile), ref);
        const auto rq = engine.requests();
        CHECK_EQ(rq.size(), static_cast<std::size_t>(2));
        CHECK(rq.size() == 2 && rq[1].last().find("finish it with the original closing marker") != std::string::npos);
    }
    // ---- turn control in the session loop (docs/proving/interventions.md rows 34 to 36) ----
    {   // Row 35, as it happened: a file cut in the middle of a string, and a continuation that starts a few characters early. The splice must not duplicate.
        const fs::path d = workflow("agent-overlap");
        const std::string whole = fileBlock(ref);
        const auto cut = whole.find("modulo by zero") + 6;
        fake::Engine engine({{whole.substr(0, cut), "length"}, {whole.substr(cut - 17)}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 1, 0)), 0);
        CHECK_EQ(slurp(attemptDir(d, 1) / "out" / kFile), ref);
    }
    {   // Row 34: an EDIT reply cut off at the token limit is continued by appending (not answered with "write the complete file").
        const fs::path d = workflow("agent-editcut");
        failedAttempt(d, 1, bad);
        const std::string editReply = std::string{"=== EDIT: "} + kFile + " LINES " + std::to_string(bugLine) + " ===\n" + fixedLine + "\n=== END EDIT ===\n";
        const auto cut = editReply.find("math.fmod") + 6;
        fake::Engine engine({{editReply.substr(0, cut), "length"}, {editReply.substr(cut - 10)}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 2, 0)), 0);
        CHECK_EQ(slurp(attemptDir(d, 2) / "out" / kFile), ref);
        const auto rq = engine.requests();
        CHECK(rq.size() == 2 && rq[1].last().find("finish it with the original closing marker") != std::string::npos);
    }
    {   // Row 34: a SEARCH block that copies the file is cancelled while it streams; the re-prompt asks for LINES. A function is replaced by name (SYMBOL).
        const fs::path d = workflow("agent-abort");
        failedAttempt(d, 1, bad);
        fake::Reply slow{std::string{"=== EDIT: "} + kFile + " ===\n<<<<<<< SEARCH\n" + bad + "=======\n" + ref + ">>>>>>> REPLACE\n=== END EDIT ===\n"};
        slow.pieceChars = 64;
        slow.pauseMs = 3;
        std::string term;
        {
            const auto v = lines(ref);
            const int from = lineOf(ref, "def term(self):"), to = lineOf(ref, "# Unary minus binds looser") - 2;
            for (int k = from; k <= to; ++k) term += v[static_cast<std::size_t>(k) - 1] + "\n";
        }
        fake::Engine engine({slow, {std::string{"=== EDIT: "} + kFile + " SYMBOL term ===\n" + term + "=== END EDIT ===\n"}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 2, 0)), 0);
        CHECK_EQ(slurp(attemptDir(d, 2) / "out" / kFile), ref);
        CHECK(engine.abortedAfter(0) >= 0);
        const auto rq = engine.requests();
        CHECK(rq.size() == 2 && rq[1].last().find("SEARCH block copied more than 40 lines") != std::string::npos);
        CHECK(!rq.empty() && rq[0].last().find("=== EDIT: src/labels.cpp LINES 41 ===") != std::string::npos);   // the worked LINES example is in the edit prompt
    }
    {   // Row 36: reads cannot loop. New lines are free and a repeat is free once; the third spends the only turn, so the attempt ends after three calls with the earlier draft's failure standing.
        const fs::path d = workflow("agent-readloop");
        failedAttempt(d, 1, bad);
        fake::Engine engine({{std::string{"=== READ: "} + kFile + " SYMBOL term ===\n"}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 2, 0)), 3);
        CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(3));
        const auto rq = engine.requests();
        CHECK(rq.size() == 3 && rq[2].last().find("do not read them again") != std::string::npos);
    }
    // ---- the stance and the CONCERN channel (stance.hpp, docs/proving/experiments.md E1) ----
    {   // Baseline: the earlier wording, and the worker is told openly how to push back (the reply format allows the block first).
        const fs::path d = workflow("agent-stance-baseline");
        fake::Engine engine({{fileBlock(ref)}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 1)), 0);
        const auto rq = engine.requests();
        const std::string system = rq.empty() || rq[0].messages.empty() ? std::string{} : rq[0].messages[0].second;
        CHECK(system.find("You are the developer on a small software squad: you own one small, focused piece of a whole solution.") != std::string::npos);
        CHECK(system.find("Implement the contract so that the provided tests pass.") != std::string::npos);
        CHECK(system.find("=== CONCERN: <kind> ===") != std::string::npos);
        CHECK(system.find("a CONCERN block, described below, may come first") != std::string::npos);
        CHECK(slurp(attemptDir(d, 1) / "agent.json").find("\"stance\":\"baseline\",\"concerns\":0") != std::string::npos);
    }
    {   // `closed`: the system block of every run up to 2026-12-01, which says nothing of concerns.
        const fs::path d = workflow("agent-stance-closed");
        fake::Engine engine({{fileBlock(ref)}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 1, 2, {"--stance", "closed"})), 0);
        const auto rq = engine.requests();
        const std::string system = rq.empty() || rq[0].messages.empty() ? std::string{} : rq[0].messages[0].second;
        CHECK(!system.empty() && system.find("CONCERN") == std::string::npos);
    }
    {   // Specialist: the assignment and standing are stated; a concern before the file is recorded and the file still counts.
        const fs::path d = workflow("agent-stance-concern");
        fake::Engine engine({{"=== CONCERN: Wrong ===\ntests/test_engine.py:12 expects 2 + 3 * 4 to be 7; the contract's precedence gives 14.\n=== END CONCERN ===\n" + fileBlock(ref)}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 1, 2, {"--stance", "specialist"})), 0);
        CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(1));
        CHECK_EQ(slurp(attemptDir(d, 1) / "out" / kFile), ref);   // the concern is not part of the file
        const std::string raised = slurp(attemptDir(d, 1) / "concerns.md");
        CHECK(raised.find("## CONCERN: wrong") != std::string::npos);
        CHECK(raised.find("the contract's precedence gives 14") != std::string::npos);
        CHECK(slurp(attemptDir(d, 1) / "agent.json").find("\"stance\":\"specialist\",\"concerns\":1") != std::string::npos);
        const auto rq = engine.requests();
        const std::string system = rq.empty() || rq[0].messages.empty() ? std::string{} : rq[0].messages[0].second;
        CHECK(system.find("a dedicated, specialised assignment that is yours alone") != std::string::npos);
        CHECK(system.find("=== CONCERN: <kind> ===") != std::string::npos);
        CHECK(system.find("raise a concern and keep the code that is right") != std::string::npos);
    }
    {   // A reply that holds only a concern is acknowledged and costs no repair turn: with none left, the file still comes on the next call.
        const fs::path d = workflow("agent-stance-concern-only");
        fake::Engine engine({{"=== CONCERN: underspecified ===\nThe contract does not say how division by zero is reported.\n=== END CONCERN ===\n"}, {fileBlock(ref)}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 1, 0, {"--stance", "specialist"})), 0);
        CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(2));
        const auto rq = engine.requests();
        CHECK(rq.size() == 2 && rq[1].last().find("recorded with this attempt") != std::string::npos);
        CHECK(rq.size() == 2 && rq[1].last().find("(underspecified)") != std::string::npos);
    }
    {   // A tester's concern leaves the job as its result, so it reaches the journal with the job's end and the engine can act on it.
        for (const std::string executor : {"session", "canvas"}) {
            const fs::path d = workflow(("agent-concern-result-" + executor).c_str());
            const fs::path runDir = d / "run";
            fs::create_directories(runDir);
            setRunDir(runDir.string());
            fake::Engine engine({{"=== CONCERN: missing ===\nThe contract says the ball moves and gives no way to see it.\n=== END CONCERN ===\n"}, {"I cannot go on."}});
            auto args = agentArgs(d, engine, 2, 0, {"--executor", executor});
            for (std::size_t i = 0; i + 1 < args.size(); ++i) if (args[i] == "--item") args[i + 1] = "test-engine";
            (void)runLlmAgent(args);
            setRunDir("");
            const std::string result = slurp(runDir / "result.json");
            CHECK(result.find("\"concerns\":[{\"kind\":\"missing\"") != std::string::npos);
            CHECK(result.find("no way to see it") != std::string::npos);
        }
    }
    {   // The planner answers a tester's request (the games case, tests/data/games-pushback): it sees the request and the card with its examples, and
        // either changes the card or declines with a reason; either way the answer is the job's result.
        const fs::path fixture = fs::path{SUB0SQUAD_TEST_DATA} / "games-pushback";
        const auto games = Plan::fromJson(slurp(fixture / "plan.json"));
        CHECK(games.has_value());
        const auto ask = [&](const char* tag, const std::string& modelReply, std::string& prompt, std::string& result, std::string& card) {
            const fs::path d = makeTempDir(tag), runDir = d / "run";
            adoptKits(d);
            recorded::put(d / "plan.json", slurp(fixture / "plan.json"));
            std::string text = slurp(fixture / "request.txt");
            CHECK(recordConcerns(d, "test-games", 1, "test-games", 0, takeConcerns(text)));
            fs::create_directories(runDir);
            setRunDir(runDir.string());
            fake::Engine engine({{modelReply}});
            const int rc = runLlmArchitect({"--mode", "answer", "--workflow-dir", d.string(), "--item", "test-games", "--attempt", "2", "--engine", engine.profile(), "--timeout", "30"});
            setRunDir("");
            const auto rq = engine.requests();
            prompt = rq.empty() ? std::string{} : rq[0].all();
            result = slurp(runDir / "result.json");
            card = slurp(d / "nodes" / "test-games" / "pass-2" / "contract.json");   // the card change is a contract revision
            return rc;
        };
        std::string prompt, result, card;
        CHECK_EQ(ask("answer-included",
                     "{\"decision\":\"included\",\"answer\":\"createPong also returns getBall().\",\"context\":\"games\",\"contract\":\"createPong(doc) returns { movePaddle(dir), step(), getScore(), getBall() }; "
                     "getBall() returns {x, y}.\",\"acceptance\":[\"snake and pong behave as specified\"],\"notes\":[]}", prompt, result, card), 0);
        CHECK(prompt.find("no test can see the ball move") != std::string::npos);
        CHECK(prompt.find("pong: movePaddle('left') -> paddle shifted left") != std::string::npos);   // the original worked examples
        CHECK(card.find("getBall()") != std::string::npos);
        CHECK(result.find("\"decision\":\"included\"") != std::string::npos);
        CHECK(result.find("The contract is now") != std::string::npos && result.find("getBall() returns {x, y}") != std::string::npos);
        const auto shown = games->find("test-games")->card.notes;   // whoever may replace a field has read it
        CHECK(prompt.contains("Notes:\n") && std::ranges::all_of(shown, [&](const std::string& note) { return prompt.contains("- " + note); }));
        // A field left out is no change; an empty list clears one.
        auto change = contractChangeFromJson(card);
        CHECK(change && change->changes.contains("card.notes") && change->changes.at("card.notes").values.empty());
        CHECK_EQ(ask("answer-contract-only", "{\"decision\":\"included\",\"answer\":\"It returns getBall().\",\"contract\":\"createPong(doc) returns { getBall() }.\"}", prompt, result, card), 0);
        change = contractChangeFromJson(card);
        CHECK(change && change->changes.size() == 1 && change->changes.contains("card.contract"));
        CHECK(ask("answer-nothing-changed", "{\"decision\":\"included\",\"answer\":\"Yes.\"}", prompt, result, card) != 0);
        CHECK_EQ(ask("answer-declined", "{\"decision\":\"declined\",\"answer\":\"Do not test the ball: test only getScore().\"}", prompt, result, card), 0);
        CHECK(card.empty());
        CHECK(result.find("\"decision\":\"declined\"") != std::string::npos && result.find("test only getScore()") != std::string::npos);
        {   // a ruling that a rule cannot hold rewords the brief itself; the card change carries the edit to the other cards
            const fs::path d = makeTempDir("answer-amends"), runDir = d / "run";
            adoptKits(d);
            recorded::put(d / "plan.json", slurp(fixture / "plan.json"));
            recorded::put(d / "design-brief.md", "## Obligations\n- P1: the ball is seen to move\n");
            std::string text = slurp(fixture / "request.txt");
            CHECK(recordConcerns(d, "test-games", 1, "test-games", 0, takeConcerns(text)));
            fs::create_directories(runDir);
            setRunDir(runDir.string());
            fake::Engine engine({{"{\"decision\":\"declined\",\"answer\":\"It cannot be seen.\",\"amend\":[\"the ball is seen to move | the score is seen to change\"]}"}});
            CHECK_EQ(runLlmArchitect({"--mode", "answer", "--workflow-dir", d.string(), "--item", "test-games", "--attempt", "2", "--engine", engine.profile(), "--timeout", "30"}), 0);
            setRunDir("");
            CHECK(!engine.requests().empty() && engine.requests()[0].all().contains("# Design Brief"));
            CHECK(slurp(d / "design-brief.md").contains("P1: the score is seen to change"));
            const auto ruled = contractChangeFromJson(slurp(d / "nodes" / "test-games" / "pass-2" / "contract.json"));
            CHECK(ruled && ruled->decision == "revised" && ruled->amends.size() == 1u);
        }
        // The planner's JSON reader is every architect mode's: a quote left bare in a string is mended.
        CHECK_EQ(ask("answer-quoted", "{\"decision\":\"declined\",\"answer\":\"Test \"getScore()\" only.\",}", prompt, result, card), 0);
        CHECK(result.contains("getScore()"));
        CHECK(ask("answer-useless", "I am not sure.", prompt, result, card) != 0);
        CHECK(result.empty() && card.empty());
        {   // an answer cut off at its limit is asked for again as that, though what arrived could be mended into one that parses
            const fs::path d = makeTempDir("answer-cut"), runDir = d / "run";
            adoptKits(d);
            recorded::put(d / "plan.json", slurp(fixture / "plan.json"));
            std::string text = slurp(fixture / "request.txt");
            CHECK(recordConcerns(d, "test-games", 1, "test-games", 0, takeConcerns(text)));
            fs::create_directories(runDir);
            setRunDir(runDir.string());
            fake::Engine engine({{"{\"decision\":\"declined\",\"answer\":\"Do not test the", "length"}, {"{\"decision\":\"declined\",\"answer\":\"Do not test the ball.\"}"}});
            CHECK_EQ(runLlmArchitect({"--mode", "answer", "--workflow-dir", d.string(), "--item", "test-games", "--attempt", "2", "--engine", engine.profile(), "--timeout", "30"}), 0);
            setRunDir("");
            CHECK(engine.requestCount() == 2 && engine.requests()[1].last().contains("cut off at its limit"));
            CHECK(slurp(runDir / "result.json").contains("Do not test the ball."));
        }
    }
    {   // The card rewriter is given the evidence (the games case: two attempts that wrote nothing left it with none), and the acceptance lines its new
        // card does not keep are reported.
        const fs::path d = makeTempDir("rewrite-evidence");
        adoptKits(d);
        recorded::put(d / "plan.json", slurp(fs::path{SUB0SQUAD_TEST_DATA} / "games-pushback" / "plan.json"));
        recordAttemptFailure(d / "nodes" / "test-games" / "pass-1", "agent", FailureClass::formatError, "no reply was kept: 6 call(s), 0 transaction(s) refused; last finish stop");
        recordAttemptFailure(d / "nodes" / "test-games" / "pass-2", "gate", FailureClass::testFailure, "GATE FAIL: only 6 of 15 tests fail against the stub");
        recorded::put(d / "nodes" / "test-games" / "pass-2" / "gate.txt", "GATE FAIL: only 6 of 15 tests fail against the stub: they do not exercise the contract\n");
        fake::Engine engine({{"{\"context\":\"games\",\"contract\":\"createSnake(doc) and createPong(doc).\",\"acceptance\":[\"snake and pong behave as specified\"],\"notes\":[\"Do not test food.\"]}"}});
        CHECK_EQ(runLlmArchitect({"--mode", "rearchitect", "--workflow-dir", d.string(), "--item", "test-games", "--attempt", "3", "--engine", engine.profile(), "--timeout", "30"}), 0);
        const auto rq = engine.requests();
        const std::string prompt = rq.empty() ? std::string{} : rq[0].all();
        CHECK(prompt.find("attempt 1: no reply was kept") != std::string::npos);        // an attempt with no gate output is evidence too
        CHECK(prompt.find("attempt 2: GATE FAIL: only 6 of 15") != std::string::npos);
        CHECK(prompt.find("pong: movePaddle('left') -> paddle shifted left") != std::string::npos);   // the original worked examples
        CHECK(prompt.find("the harness keeps them") != std::string::npos);
        const std::string said = recallLastConversation(d, "test-games", 200000);
        const auto at = said.find("The new card does not keep these acceptance lines as written:");
        CHECK(at != std::string::npos);
        const std::string changes = at == std::string::npos ? std::string{} : said.substr(at);
        CHECK(changes.find("tests fail against the stub") != std::string::npos);         // dropped, and said so
        CHECK(changes.find("- snake and pong behave as specified") == std::string::npos);   // kept
        CHECK(coverageOf(d).unaccounted.empty());
    }
    {   // A card of thirty-two acceptance lines at its size limit (calc-haiku-full-4) can be rewritten: the lines are not held to a shorter list than the
        // plan's, the role is told the room it has, and a refusal gives the numbers it needs. What is accepted here is what the daemon reads back.
        const fs::path d = makeTempDir("rewrite-full-card");
        adoptKits(d);
        auto plan = Plan::fromJson(slurp(fs::path{SUB0SQUAD_TEST_DATA} / "games-pushback" / "plan.json"));
        CHECK(plan.has_value());
        std::string lines;
        for (auto& item : plan->items)
            if (item.id == "test-games") {
                item.card.acceptance.clear();
                for (int i = 0; i < 32; ++i) item.card.acceptance.push_back("flow " + std::to_string(i) + " shows its result");
                for (const auto& line : item.card.acceptance) lines += (lines.empty() ? "\"" : ",\"") + line + "\"";
            }
        recorded::put(d / "plan.json", plan->toJson());
        recorded::put(d / "nodes" / "test-games" / "pass-1" / "gate.txt", "GATE FAIL: 1 of 34 tests do not do what their intent says\n");
        const auto card = [&](const std::string& contract, const std::string& acceptance) {
            return "{\"context\":\"games\",\"contract\":\"" + contract + "\",\"acceptance\":[" + acceptance + "],\"notes\":[\"a pitfall\"]}";
        };
        fake::Engine engine({{card(std::string(8000, 'x'), lines)}, {card("createSnake(doc).", "\"" + std::string(450, 'y') + "\"")}, {card("createSnake(doc) and createPong(doc).", lines)}});
        CHECK_EQ(runLlmArchitect({"--mode", "rearchitect", "--workflow-dir", d.string(), "--item", "test-games", "--attempt", "2", "--engine", engine.profile(), "--timeout", "30"}), 0);
        const auto rq = engine.requests();
        CHECK_EQ(rq.size(), static_cast<std::size_t>(3));
        if (rq.size() == 3) {
            CHECK(rq[0].last().contains("The card's size: about ") && rq[0].last().contains("the limit is 1500"));
            CHECK(rq[0].all().contains("however many there are, each at most 400 bytes"));
            CHECK(rq[1].last().contains(" tokens, over the budget of 1500") && rq[1].last().contains("cut at least "));
            CHECK(rq[2].last().contains("each entry must be 1 to 400 bytes: entry 1 is 450 bytes"));
        }
        const auto change = contractChangeFromJson(slurp(d / "nodes" / "test-games" / "pass-2" / "contract.json"));
        CHECK(change.has_value() && change->changes.at("card.acceptance").values.size() == 32);
    }
    {   // An unknown stance is a usage error, before any engine call.
        const fs::path d = workflow("agent-stance-unknown");
        fake::Engine engine({{fileBlock(ref)}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 1, 0, {"--stance", "bold"})), 64);
        CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(0));
    }
    {   // A reply with no usable file fails the attempt with exit 3 (nothing was written), after the turns it was given.
        const fs::path d = workflow("agent-prose");
        fake::Engine engine({{"I think the answer is to use a recursive descent parser."}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 1, 1)), 3);
        CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(2));
        // The record says why in the one vocabulary the harness has: a failure class (the daemon's own `exit` records are the only other kind).
        CHECK_EQ(failureKind(attemptDir(d, 1)), std::string{"format_error"});
    }
    {   // An engine that answers with an error fails the attempt as an outage: the class the daemon's engine health reads.
        const fs::path d = workflow("agent-engine-error");
        fake::Reply broken;
        broken.status = 500;
        fake::Engine engine({{broken}});
        const fs::path runDir = d / "job-run";
        fs::create_directories(runDir);
        setRunDir(runDir.string());
        CHECK(runLlmAgent(agentArgs(d, engine, 1, 0)) != 0);
        setRunDir("");
        // The class also travels in the job's own result, which the daemon journals and the moves ladder reads (not the file above).
        CHECK(slurp(runDir / "result.json").find("\"failureClass\":\"engine_unavailable\"") != std::string::npos);
        const std::string kind = failureKind(attemptDir(d, 1));
        CHECK_EQ(kind, std::string{"engine_unavailable"});
        CHECK(parseFailureClass(kind).has_value());
    }
    return finish();
}
