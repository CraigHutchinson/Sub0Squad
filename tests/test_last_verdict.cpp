// What the gate last said of an item's work, and whether it still holds (last_verdict.hpp): a verdict names the tests that judged it, and once they are
// written again it is history. A worker starts from what the tests as they are now say of its draft, judged without a model; a reader is told which it reads.
#include "agent_bench.hpp"
#include "recorded.hpp"
#include "sub0squad/last_verdict.hpp"
#include "sub0squad/recall.hpp"
#include "sub0squad/run_record.hpp"

using namespace sub0squad;
using namespace bench;

namespace {

constexpr const char* kTests = "tests/eval_test.py";

/// The accepted tests of `test-engine` with one more case, first in their first class.
std::string withCase(const std::string& tests, const std::string& name, const std::string& body)
{
    const auto at = tests.find("    def test_");
    CHECK(at != std::string::npos);
    return tests.substr(0, at) + "    def " + name + "(self):\n        " + body + "\n\n" + tests.substr(at);
}

void acceptTests(const fs::path& d, const std::string& text) { CHECK(amendAccepted(d, "test-engine", kTests, text, "test").has_value()); }

}  // namespace

int main()
{
    const std::string right = reference(), wrong = defective();
    {   // The rule: a verdict holds while its tests stand, whatever else happens; a change of them, or their being written again, ends it and is named.
        const fs::path d = workflow("last-verdict-rule");
        const std::string tests = acceptedText(d, "test-engine", kTests).value_or("");
        failedAttempt(d, 1, wrong);
        const GateVerdict said = ItemVerdicts{d, kItem}.at(1);
        CHECK(said.pass == 1 && said.current() && !said.passed() && said.told() == said.text);
        CHECK(slurp(attemptDir(d, 1) / "verdict.json").contains(std::string{"\"testIds\":{\""} + kTests + "\":\""));
        CHECK_EQ(ItemVerdicts(d, kItem).at(2).pass, 0);
        acceptTests(d, withCase(tests, "test_added_since", "self.assertEqual(1, 1)"));
        const GateVerdict old = ItemVerdicts{d, kItem}.last(5, true);
        CHECK(old.pass == 1 && !old.current() && old.changed == std::string{kTests} + " has changed");
        CHECK(old.told().starts_with("HISTORY") && old.told().contains(old.changed) && old.told().ends_with(old.text));
        CHECK(old.rank() > said.rank());
        const auto hits = recallSearch(d, "tests failed", 40, kItem);
        CHECK(std::ranges::any_of(hits, [](const RecallHit& h) { return h.kind == "superseded gate"; }));
        CHECK(std::ranges::none_of(hits, [](const RecallHit& h) { return h.kind == "gate"; }));
        std::filesystem::remove(acceptedList(d, "test-engine"));
        CHECK(ItemVerdicts(d, kItem).at(1).changed.contains("is being written again"));
        acceptTests(d, tests);
        CHECK(ItemVerdicts(d, kItem).at(1).current());   // the tests it was judged by are back
        // A verdict that names no tests (the gate stopped before a workspace was made) has nothing to be outlived by.
        recorded::put(attemptDir(d, 2) / "gate.txt", "GATE FAIL: no output\n");
        CHECK(ItemVerdicts(d, kItem).at(2).current());
    }
    {   // A draft that only the old tests failed is judged again and handed on: no model is asked, and the old pass keeps its verdict.
        const fs::path d = workflow("last-verdict-hand-on");
        const std::string tests = acceptedText(d, "test-engine", kTests).value_or("");
        acceptTests(d, withCase(tests, "test_wrong_expectation", "self.assertEqual(1, 2)"));
        failedAttempt(d, 1, right);
        acceptTests(d, tests);
        const std::string before = slurp(attemptDir(d, 1) / "gate.txt");
        fake::Engine engine({{fileBlock(wrong)}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 2)), 0);
        CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(0));
        CHECK_EQ(slurp(attemptDir(d, 2) / "out" / kFile), right);
        CHECK(slurp(attemptDir(d, 2) / "agent.json").contains("\"draftOf\":1"));
        CHECK_EQ(slurp(attemptDir(d, 1) / "gate.txt"), before);
        CHECK_EQ(kitGateCode({"--workflow-dir", d.string(), "--item", kItem, "--attempt", "2"}), 0);
    }
    {   // Findings of a pass before the draft's were its brief, and it is their answer: it is handed on. Findings on the draft itself ask for a change.
        for (const int reviewed : {1, 2}) {
            const fs::path d = workflow("last-verdict-reviewed");
            const std::string tests = acceptedText(d, "test-engine", kTests).value_or("");
            failedAttempt(d, 1, wrong);
            acceptTests(d, withCase(tests, "test_wrong_expectation", "self.assertEqual(1, 2)"));
            failedAttempt(d, 2, right);
            acceptTests(d, withCase(tests, "test_added_since", "self.assertEqual(1, 1)"));
            Review review;
            review.node = kItem;
            review.pass = reviewed;
            review.verdict = "revise";
            review.reviewer = "reviewer:test";
            Finding finding;
            finding.id = "f1"; finding.text = "a wrong name"; finding.question = Question::wrong; finding.trace = "contract"; finding.value = 2; finding.proposed = Disposition::now;
            review.findings = {finding};
            recorded::put(attemptDir(d, reviewed) / "review.json", toJson(review));
            fake::Engine engine({{fileBlock(right)}, {fileBlock(right)}, {fileBlock(right)}});
            CHECK_EQ(runLlmAgent(agentArgs(d, engine, 3)), 0);
            CHECK_EQ(engine.requestCount() == 0, reviewed == 1);
        }
    }
    {   // One that still fails is told what the tests as they are now find, and nothing of the old failure.
        const fs::path d = workflow("last-verdict-judged-again");
        const std::string tests = acceptedText(d, "test-engine", kTests).value_or("");
        acceptTests(d, withCase(tests, "test_old_expectation", "self.assertEqual(1, 2)"));
        failedAttempt(d, 1, wrong);
        CHECK(slurp(attemptDir(d, 1) / "gate.txt").contains("test_old_expectation"));
        acceptTests(d, tests);
        for (const std::string executor : {"session", "canvas"}) {
            fake::Engine engine({{fileBlock(right)}});
            CHECK_EQ(runLlmAgent(agentArgs(d, engine, 2, 1, {"--executor", executor})), 0);
            const auto rq = engine.requests();
            const std::string prompt = rq.empty() ? std::string{} : rq[0].all();
            CHECK(prompt.contains("tests failed") && !prompt.contains("test_old_expectation") && !prompt.contains("HISTORY"));
            CHECK_EQ(slurp(attemptDir(d, 2) / "out" / kFile), right);
            fs::remove_all(attemptDir(d, 2));
        }
    }
    {   // A dispute asks for a change whatever the tests say: the draft that passes them now is still sent back.
        const fs::path d = workflow("last-verdict-dispute");
        const std::string tests = acceptedText(d, "test-engine", kTests).value_or("");
        acceptTests(d, withCase(tests, "test_wrong_expectation", "self.assertEqual(1, 2)"));
        failedAttempt(d, 1, right);
        acceptTests(d, tests);
        recorded::ask(d, kItem, "Name the error in the message.\n");
        fake::Engine engine({{fileBlock(right)}});
        CHECK_EQ(runLlmAgent(agentArgs(d, engine, 2)), 0);
        const auto rq = engine.requests();
        CHECK(!rq.empty());
        CHECK(!rq.empty() && rq[0].all().contains("Name the error in the message."));
        CHECK(!rq.empty() && rq[0].all().contains("Your accepted version is below.") && !rq[0].all().contains("test_wrong_expectation"));
    }
    return finish();
}
