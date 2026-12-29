// The stance texts and the CONCERN parser (include/sub0squad/stance.hpp). No model, no files except one temporary directory.
#include "check.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/workflow.hpp"

#include <fstream>
#include <sstream>

using namespace sub0squad;

int main()
{
    {   // `closed` is exactly the wording of every run up to 2026-12-01, with no way to object (an A/B arm must not drift).
        CHECK_EQ(stanceText("closed", Work::tests, WorkerShape::files),
                 std::string{"You are the tester on a small software squad: you own one small, focused piece of a whole solution. Be the expert and do it as well as it can be done, "
                             "keep to your contract and the exact interfaces you are given so the other pieces fit, and write only the files you are asked to write. "
                             "Write tests for the contract; do not write the implementation.\n"});
        CHECK_EQ(stanceText("closed", Work::code, WorkerShape::canvas),
                 std::string{"You are the developer on a small software squad: you own one small, focused piece of a whole solution. Be the expert and do it as well as it can be done, "
                             "keep to your contract and the exact interfaces you are given so the other pieces fit, and change only the files you are asked to write. "
                             "Implement the contract so that the provided tests pass.\n"});
        CHECK_EQ(stanceText("closed", Work::code, WorkerShape::section), std::string{"You are the developer on a small software squad.\n"});
        CHECK(isKnownStance("closed"));
    }
    {   // Every flow is two-way (owner, 2026-12-01): under every other stance, every work kind and shape is told openly that it can push back, to whom and how.
        for (const std::string stance : {"baseline", "specialist"})
            for (const Work work : {Work::tests, Work::code})
                for (const WorkerShape shape : {WorkerShape::files, WorkerShape::canvas, WorkerShape::section}) {
                    const std::string text = stanceText(stance, work, shape);
                    CHECK(text.find("push back") != std::string::npos);
                    CHECK(text.find("the planner owns the card and the contract") != std::string::npos);
                    CHECK(text.find("=== CONCERN: <kind> ===") != std::string::npos);
                    for (const auto& k : concernKinds()) CHECK(text.find(k + " (") != std::string::npos);
                    // A tester is never left to choose between inventing a rule and failing: each fact gets a test or a request.
                    CHECK((text.find("you owe each fact of the contract a test or a CONCERN") != std::string::npos) == (work == Work::tests));
                }
        // The work kind stays last, and the baseline's opening is unchanged.
        const std::string dev = stanceText("baseline", Work::code, WorkerShape::files);
        CHECK(dev.starts_with("You are the developer on a small software squad: you own one small, focused piece of a whole solution."));
        CHECK(dev.ends_with("Implement the contract so that the provided tests pass.\n"));
    }
    {   // `specialist`: a dedicated assignment, the standing to contest and delegate, the concern form, the work kind last.
        const std::string dev = stanceText("specialist", Work::code, WorkerShape::files);
        CHECK(dev.find("dedicated, specialised assignment") != std::string::npos);
        CHECK(dev.find("claims made by other specialists, not orders") != std::string::npos);
        CHECK(dev.find("Never bend correct work") != std::string::npos);
        CHECK(dev.find("split off and delegated") != std::string::npos);
        CHECK(dev.find("=== CONCERN: <kind> ===") != std::string::npos);
        CHECK(dev.find("write only the files") != std::string::npos);
        CHECK(dev.rfind("Your piece is the implementation") > dev.find("=== CONCERN"));   // work kind last: the shared text comes first for the prompt cache
        CHECK(stanceText("specialist", Work::code, WorkerShape::canvas).find("change only the files") != std::string::npos);
        CHECK(stanceText("specialist", Work::tests, WorkerShape::files).find("A test is right only if a correct implementation passes it") != std::string::npos);
        const std::string section = stanceText("specialist", Work::code, WorkerShape::section);
        CHECK(section.find("ONE function") != std::string::npos);
        CHECK(section.find("before your edit block") != std::string::npos);
        for (const auto& k : concernKinds()) CHECK(renderPrompt("stance/concern-syntax").find(k + " (") != std::string::npos);
        CHECK(isKnownStance("baseline") && isKnownStance("specialist") && !isKnownStance("") && !isKnownStance("Specialist"));
    }
    {   // A concern with its END line, then the work: the concern comes out, the work is left exactly as it was.
        std::string reply = "=== CONCERN: Contradictory ===\ntests/a.py:3 expects 7.\nThe contract gives 14.\n=== END CONCERN ===\n=== FILE: a.py ===\nx = 1\n=== END FILE ===\n";
        const auto c = takeConcerns(reply);
        CHECK_EQ(c.size(), static_cast<std::size_t>(1));
        CHECK(c.size() == 1 && c[0].kind == "contradictory");
        CHECK(c.size() == 1 && c[0].text == "tests/a.py:3 expects 7.\nThe contract gives 14.");
        CHECK_EQ(reply, std::string{"=== FILE: a.py ===\nx = 1\n=== END FILE ===\n"});
    }
    {   // No END line: the concern ends at the next block; two concerns; a trailing one runs to the end of the reply.
        std::string reply = "=== CONCERN: wrong ===\nfirst\n=== EDIT: a.py LINES 2 ===\ny = 2\n=== END EDIT ===\n=== CONCERN: better-idea ===\nuse a table\n";
        const auto c = takeConcerns(reply);
        CHECK_EQ(c.size(), static_cast<std::size_t>(2));
        CHECK(c.size() == 2 && c[0].kind == "wrong" && c[0].text == "first");
        CHECK(c.size() == 2 && c[1].kind == "better-idea" && c[1].text == "use a table");
        CHECK_EQ(reply, std::string{"=== EDIT: a.py LINES 2 ===\ny = 2\n=== END EDIT ===\n"});
    }
    {   // The form filled in to say there is nothing to say: out of the reply, and no concern. A concern that begins with the same word is one.
        for (const std::string nothing : {"none", "None.", "- N/A", "No concerns at this time.", "**None**", "", "nothing to report"}) {
            std::string reply = "=== CONCERN: missing ===\n" + nothing + "\n=== END CONCERN ===\n=== FILE: a.py ===\nx = 1\n=== END FILE ===\n";
            CHECK(saysNothing(nothing) && takeConcerns(reply).empty());
            CHECK_EQ(reply, std::string{"=== FILE: a.py ===\nx = 1\n=== END FILE ===\n"});
        }
        for (const std::string something : {"None of the tests cover zero.", "No unit is given for the width.", "7", "nothing checks the width"}) CHECK(!saysNothing(something));
        std::string sentence = "=== CONCERN: the tests need a browser ===\n=== END CONCERN ===\n";
        CHECK_EQ(takeConcerns(sentence).size(), static_cast<std::size_t>(1));
    }
    {   // Not at the start of a line (inside a file's text, a string, a comment): not a concern, and the reply is untouched.
        std::string reply = "=== FILE: a.py ===\ns = \"=== CONCERN: wrong ===\"\n=== END FILE ===\n";
        const std::string before = reply;
        CHECK(takeConcerns(reply).empty());
        CHECK_EQ(reply, before);
    }
    {   // A literal FILE body can carry a complete example concern.
        std::string reply = "=== FILE: markdown.txt UNTIL doc ===\n=== CONCERN: example ===\nliteral\n"
                            "=== END CONCERN ===\n=== END FILE doc ===\n";
        const std::string original = reply;
        CHECK(takeConcerns(reply).empty());
        CHECK_EQ(reply, original);
    }
    {   // A reply with only a concern leaves nothing behind; the acknowledgement names the kinds and says what to do now.
        std::string reply = "=== CONCERN: too-big ===\nThe CLI and the engine are two pieces.\n=== END CONCERN ===\n";
        const auto c = takeConcerns(reply);
        CHECK_EQ(c.size(), static_cast<std::size_t>(1));
        CHECK(reply.find("=== ") == std::string::npos);
        const std::string ack = concernAcknowledgement(c);
        CHECK(ack.find("(too-big)") != std::string::npos);
        CHECK(ack.find("keep code that is right") != std::string::npos);
        // It says only what happens today: nothing carries a concern to anyone.
        CHECK(ack.find("recorded with this attempt") != std::string::npos);
        CHECK(ack.find("for the owner") == std::string::npos);
        CHECK(renderPrompt("stance/concern-syntax").find("for the owner") == std::string::npos);
    }
    {   // The concerns about one item's tests, for its author when the tests are disputed (calc-haiku-1): those that name a file or the item, each once.
        const auto dir = makeTempDir("stance-naming");
        CHECK(recordConcerns(dir, "dev-page", 1, "dev-page", 1, {{"wrong", "tests/app-page.test.mjs needs serveStatic, which serve.mjs does not export."}}));
        CHECK(recordConcerns(dir, "dev-page", 1, "dev-page", 2, {{"missing", "The contract does not say what an empty display shows."}}));
        CHECK(recordConcerns(dir, "dev-page", 1, "dev-page", 3, {{"wrong", "tests/app-page.test.mjs needs serveStatic, which serve.mjs does not export."}}));
        std::stringstream ss;
        ss << std::ifstream(dir / "nodes/dev-page/pass-1/concerns.md").rdbuf();
        const std::string about = concernsNaming(ss.str(), {"test-page", "tests/app-page.test.mjs"});
        CHECK(about.contains("## CONCERN: wrong  (dev-page, turn 1)") && about.contains("serveStatic") && !about.contains("empty display"));
        CHECK(!about.contains("turn 3"));                                                       // the same words, raised again
        CHECK_EQ(concernsNaming(ss.str(), {"app-page.test.mjs"}), about);                        // by the file's own name as well
        CHECK(concernsNaming(ss.str(), {"test-other", "tests/other.test.mjs"}).empty());
        // read back as raised, each once: what the register gives the node that can act on it
        const auto all = recordedConcerns(ss.str());
        CHECK(all.size() == 2 && all[0].kind == "wrong" && all[0].text.starts_with("tests/app-page.test.mjs needs") && all[1].kind == "missing");
        CHECK(all.size() == 2 && all[1].text == "The contract does not say what an empty display shows.");
        CHECK(recordedConcerns("").empty());
        CHECK_EQ(concernList("## CONCERN: wrong  (t, turn 1)\n\nfirst\n\n## CONCERN: (no kind)  (t, turn 1)\n\nsecond\n\n"), std::string{"- wrong: first\n- second\n"});
        CHECK(concernList("").empty());
    }
    {   // Recorded with the attempt: who raised it, on which turn, its kind and text; appended, never overwritten.
        const auto dir = makeTempDir("stance");
        CHECK(recordConcerns(dir, "dev-engine", 1, "dev-engine", 0, {{"wrong", "first"}}));
        CHECK(recordConcerns(dir, "dev-engine", 1, "dev-engine", 2, {{"missing", "second"}}));
        CHECK(recordConcerns(dir, "dev-engine", 1, "dev-engine", 3, {}));
        std::stringstream ss;
        ss << std::ifstream(dir / "nodes/dev-engine/pass-1/concerns.md").rdbuf();
        const std::string text = ss.str();
        CHECK(text.find("## CONCERN: wrong  (dev-engine, turn 0)\n\nfirst") != std::string::npos);
        CHECK(text.find("## CONCERN: missing  (dev-engine, turn 2)\n\nsecond") != std::string::npos);
        removeTree(dir);
    }
    {   // The workflow spec carries the stance: written only when it is not baseline (a baseline spec reads as before), read back, and checked.
        WorkflowSpec s;
        s.task = "calculator-cpp";
        CHECK(s.toJson().find("\"stance\"") == std::string::npos);
        s.stance = "specialist";
        const auto back = WorkflowSpec::fromJson(s.toJson());
        CHECK(back.has_value() && back->stance == "specialist");
        std::string bad = s.toJson();
        bad.replace(bad.find("\"specialist\""), 12, "\"bold\"");
        CHECK(!WorkflowSpec::fromJson(bad).has_value());
    }
    return finish();
}
