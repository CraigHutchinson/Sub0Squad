// The prompt census: every authored prompt text the daemon builds, rendered over a matrix of inputs and compared byte for byte with the file under
// tests/data/prompts/census/ that the code produced before the prompts moved into registry/prompts (docs/architecture/prompt-sources.md section 6).
// A difference is a defect in the code that changed, never a file to regenerate: SUB0SQUAD_WRITE_CENSUS=1 rewrites the files only to record a prompt
// that was changed on purpose (a prompt experiment, docs/proving/experiments.md).
#include "agent_impl.hpp"
#include "check.hpp"
#include "sub0squad/briefing.hpp"
#include "sub0squad/fork.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/overseer.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/planner.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/registry_files.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/triage.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace sub0squad;

namespace fs = std::filesystem;

namespace {

/// The word a stance prompt calls a node by (the baselines are named by it).
std::string who(Work work) { return work == Work::tests ? "tester" : work == Work::compose ? "integrator" : "developer"; }

const fs::path kDir = fs::path{SUB0SQUAD_TEST_DATA} / "prompts" / "census";
std::set<std::string> gProduced;

std::string slurp(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

/// A control marker (`=== EDIT: p ===`, `=== END EDIT ===`, ...) run into the text that follows it: a partial that lost its line break (`=== END EDIT ====== EDIT:`,
/// `=== END EDIT ===Use SYMBOL`). A model reads such a prompt as written, so every marker has to end its line.
bool markerGlued(const std::string& text)
{
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        if (line == "=======") continue;   // the SEARCH / REPLACE separator
        if (line.find("====") != std::string::npos) return true;
        for (const std::string_view tail : {"=== END EDIT ===", "=== END FILE ==="}) {
            const auto at = line.find(tail);
            if (at != std::string::npos && at + tail.size() < line.size() && std::string_view{" `.,;:)"}.find(line[at + tail.size()]) == std::string_view::npos) return true;
        }
    }
    return false;
}

/// Compares `text` with the census file `<id>--<name>.txt`.
void census(const std::string& id, const std::string& name, const std::string& text)
{
    const std::string file = id + "--" + name + ".txt";
    gProduced.insert(file);
    if (markerGlued(text)) std::fprintf(stderr, "a control marker runs into the text after it: %s\n", file.c_str());
    CHECK(!markerGlued(text));
    const fs::path path = kDir / file;
    const char* write = std::getenv("SUB0SQUAD_WRITE_CENSUS");
    if (write && std::string_view{write} == "1") {
        fs::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << text;
    }
    const bool same = fs::exists(path) && slurp(path) == text;
    if (!same) std::fprintf(stderr, "census differs: %s\n", file.c_str());
    CHECK(same);
}

/// The string literals of a C++ source as written between their quotes (a raw string without its delimiters); comments and character literals are skipped.
std::vector<std::string> literalsOf(const std::string& text)
{
    std::vector<std::string> out;
    std::size_t i = 0;
    const std::size_t n = text.size();
    while (i < n) {
        const char c = text[i];
        if (text.compare(i, 2, "//") == 0) { const auto j = text.find('\n', i); i = j == std::string::npos ? n : j; continue; }
        if (text.compare(i, 2, "/*") == 0) { const auto j = text.find("*/", i); i = j == std::string::npos ? n : j + 2; continue; }
        if (c == 'R' && text.compare(i, 2, "R\"") == 0 && (i == 0 || !(std::isalnum(static_cast<unsigned char>(text[i - 1])) || text[i - 1] == '_'))) {
            const auto open = text.find('(', i);
            const std::string close = ")" + text.substr(i + 2, open - i - 2) + "\"";
            const auto end = text.find(close, open);
            out.push_back(text.substr(open + 1, end - open - 1));
            i = end + close.size();
            continue;
        }
        if (c == '\'') { for (++i; text[i] != '\''; i += text[i] == '\\' ? 2 : 1) {} ++i; continue; }
        if (c == '"') {
            std::size_t j = i + 1;
            while (text[j] != '"') j += text[j] == '\\' ? 2 : 1;
            out.push_back(text.substr(i + 1, j - i - 1));
            i = j + 1;
            continue;
        }
        ++i;
    }
    return out;
}

/// P1: a sentence-shaped literal (over 60 characters, eight spaces or more) in a prompt-building unit is on the allowlist, or the prompt belongs under registry/prompts.
void checkNoNewProse()
{
    std::set<std::string> allowed;
    std::istringstream list(slurp(kDir.parent_path() / "p1-allowlist.txt"));
    for (std::string line; std::getline(list, line);) allowed.insert(line);
    for (const char* unit : {"stance", "agent_card", "canvas_agent", "llm_agent", "planner", "planner_document", "planner_modules", "planner_review", "planner_slices", "architect", "reviewer", "designer", "triage", "briefing", "overseer"})
        for (const std::string& literal : literalsOf(slurp(fs::path{SUB0SQUAD_SOURCE_DIR} / "src" / (std::string{unit} + ".cpp")))) {
            if (literal.size() <= 60 || std::count(literal.begin(), literal.end(), ' ') < 8) continue;
            std::string key = std::string{unit} + "|" + literal.substr(0, 48);
            for (std::size_t at = key.find('\n'); at != std::string::npos; at = key.find('\n', at + 2)) key.replace(at, 1, "\\n");   // one line of the allowlist per literal
            if (!allowed.contains(key)) std::fprintf(stderr, "prose in code (move it to registry/prompts or allowlist it): %s\n", key.c_str());
            CHECK(allowed.contains(key));
        }
}

}  // namespace

/// Every prompt file has a row in registry/prompt-index.md (what it is for and where its remit ends), so a wording is reviewed against a stated job.
void checkEveryPromptIsIndexed()
{
    const std::string index = slurp(fs::path{SUB0SQUAD_SOURCE_DIR} / "registry" / "prompt-index.md");
    for (const EmbeddedFile& f : embeddedRegistryFiles()) {
        const std::string path{f.path};
        if (!path.starts_with("prompts/") || !path.ends_with(".md")) continue;
        const std::string id = path.substr(8, path.size() - 11);
        const bool listed = index.find("| `" + id + "` |") != std::string::npos;
        if (!listed) std::fprintf(stderr, "registry/prompt-index.md has no row for %s\n", id.c_str());
        CHECK(listed);
    }
}

/// Every prompt that takes no values is recorded as it renders, so a wording change to any of them shows as a census diff even when no scenario sends it
/// (the plan reviewer's prompt was in none). Prompts that need values are recorded by the cases above.
void censusStaticPrompts()
{
    for (const EmbeddedFile& f : embeddedRegistryFiles()) {
        const std::string path{f.path};
        if (!path.starts_with("prompts/") || !path.ends_with(".md")) continue;
        const std::string id = path.substr(8, path.size() - 11);
        // A prompt that names no value, only the scope lever's wording, or only what a person opens (surface.hpp: a page, and then a window). One that names
        // others is rendered by a case above.
        std::string text;
        bool rendered = false;
        for (const PromptValues& values : {PromptValues{}, PromptValues{{"scope", std::string{"SCOPE."}}}, PromptValues{{"window", false}}}) {
            try {
                text = renderPrompt(id, values);
                rendered = true;
                break;
            } catch (const PromptError&) {}
        }
        if (!rendered) continue;
        std::string dotted = id;
        std::replace(dotted.begin(), dotted.end(), '/', '.');
        // a case above may record it already, under its own id
        if (std::ranges::any_of(gProduced, [&](const std::string& file) { return file.starts_with(dotted + "--"); })) continue;
        census("static." + dotted, "constant", text);
        try {
            census("static." + dotted, "window", renderPrompt(id, {{"window", true}}));
        } catch (const PromptError&) {}   // the same for every surface
    }
}

int main()
{
    const char* const stances[] = {"closed", "baseline", "specialist"};
    const Work works[] = {Work::code, Work::tests, Work::compose};
    const struct { WorkerShape shape; const char* name; } shapes[] = {{WorkerShape::files, "files"}, {WorkerShape::canvas, "canvas"}, {WorkerShape::section, "section"}};

    const std::vector<std::string> briefs{std::string{}, std::string{"THE KIT BRIEF.\nSecond line."}};
    for (const char* stance : stances) {
        for (const Work work : works)
            for (const auto& shape : shapes)
                census("stance.text", std::string{stance} + "-" + who(work) + "-" + shape.name, stanceText(stance, work, shape.shape));
        for (const Work work : {Work::code, Work::tests}) {
            for (const std::string& brief : briefs) {
                const std::string tag = std::string{stance} + "-" + who(work) + (brief.empty() ? "-nobrief" : "-brief");
                census("agent.system-block", tag, agent::systemBlock(work, brief, stance));
                census("canvas.system-block", tag, agent::canvasSystemBlock(work, brief, stance));
            }
        }
    }
    census("stance.concern-acknowledgement", "one", concernAcknowledgement({{"wrong", "x"}}));
    census("stance.concern-acknowledgement", "two", concernAcknowledgement({{"wrong", "x"}, {"", "y"}}));
    census("agent.file-syntax", "constant", agent::fileSyntax());
    census("agent.edit-syntax", "constant", agent::editSyntax());

    // The planner: every stance and slot count, with and without the catalogue lookup.
    for (const char* stance : {"baseline", "specialist"})
        for (const int slots : {0, 1, 4})
            for (const std::string_view discovery : {std::string_view{}, std::string_view{"a web page with an inline svg"}})
                census("planner.system", std::string{stance} + "-slots" + std::to_string(slots) + (discovery.empty() ? "-listed" : "-discovery"),
                       plannerSystemPrompt(slots, stance, builtinKits(), discovery));
    for (const int slots : {0, 1, 3})
        for (const std::string_view discovery : {std::string_view{}, std::string_view{"a web page with an inline svg"}})
            census("planner.prose", "slots" + std::to_string(slots) + (discovery.empty() ? "-listed" : "-discovery"), prosePlannerPrompt(slots, builtinKits(), discovery));

    // Kit frames over every built-in kit.
    std::vector<const KitManifest*> every;
    for (const KitManifest& kit : builtinKits().all()) {
        every.push_back(&kit);
        std::string id = kit.id.family + "-" + kit.id.kind + "-" + std::to_string(kit.id.version);
        census("kit.describe", id, describeKit(kit));
        census("kit.detail", id, kitDetail(kit));
        census("kit.detail-json", id, kitDetail(kit, true));
        census("kit.worker-brief", id, workerBrief(kit, Plan{}));   // the brief every worker of the kit reads, with its supplied files' view
    }
    census("kit.index", "all", kitIndex(every));
    census("kit.index-json", "all", kitIndex(every, true));
    census("kit.index-page", "all-1", kitIndexPage(every, 1));
    census("kit.index-page", "all-2", kitIndexPage(every, 2));
    census("kit.planning-index", "svg", kitPlanningIndex(builtinKits(), "an inline svg diagram"));
    census("kit.planning-index", "plain", kitPlanningIndex(builtinKits(), "write a word counter"));

    // Packets: the triage packet and the decider briefing.
    for (const char* task : {"write a word counter", "a calculator web page"}) {
        const TriageResult t = triage(task);
        census("triage.needs-plan", task[0] == 'w' ? "word-counter" : "calculator", needsPlanPacket(task, t, "w-000001"));
    }
    {
        BriefingInput in;
        in.workflow = "w-000001"; in.request = "r-1"; in.kind = "decide"; in.title = "stuck node";
        in.task = "write a word counter"; in.item = "dev-count"; in.work = "developer"; in.itemTitle = "Counter"; in.goal = "count words";
        in.files = {"src/count.js", "src/util.js"};
        in.contract = "count(text) returns the number of words";
        in.acceptance = {"empty text is 0", "words are split on spaces"};
        in.harnessFacts = "The gate runs node --test.";
        in.gates = {"GATE FAIL: one", "GATE FAIL: two"};
        in.agentNote = "the engine call failed";
        in.lastConversation = "(the last turn)";
        in.history = {"attempt 1 failed", "attempt 2 failed"};
        in.triage = "owner"; in.analysis = "No mechanical cause."; in.options = {"retry", "stop"};
        census("briefing.build", "full", buildBriefing(in));
        BriefingInput bare;
        bare.workflow = "w-2"; bare.request = "r-2"; bare.title = "t"; bare.task = "x"; bare.item = "i"; bare.work = "tester"; bare.itemTitle = "T"; bare.goal = "g";
        bare.contract = "c"; bare.harnessFacts = "f"; bare.triage = "guidance"; bare.analysis = "a";
        census("briefing.build", "bare", buildBriefing(bare));
    }
    {
        Review review;
        Finding a;
        a.id = "f1"; a.text = "the loop ignores empty input"; a.anchor = "src/a.cpp:12"; a.trace = "a1"; a.question = Question::gap; a.value = 2; a.proposed = Disposition::now;
        Finding b;
        b.id = "f2"; b.text = "an error is not reported"; b.trace = "contract"; b.question = Question::wrong; b.value = 3; b.proposed = Disposition::now;
        Finding c;
        c.id = "f3"; c.text = "registered only"; c.proposed = Disposition::registered;
        review.findings = {a, b, c};
        census("briefing.findings-guidance", "two", findingsGuidance(review));
        review.findings = {a};
        census("briefing.findings-guidance", "one", findingsGuidance(review));
        review.findings = {c};
        census("briefing.findings-guidance", "none", findingsGuidance(review));
    }
    {
        WorkItem item;
        item.id = "dev-count";
        item.files = {"src/count.js"};
        item.card.contract = "count(text) -> n\nThe count of words.";
        item.card.acceptance = {"empty text is 0", "words are split on spaces"};
        census("review.scope-syntax", "item", scopeSyntax(item));
    }
    census("fork.page-primer-note", "one", pagePrimerNote({"index.html"}));
    census("fork.page-primer-note", "two", pagePrimerNote({"index.html", "style.css"}));

    // The overseer's guidance: one verdict per branch of its analysis.
    {
        struct Case { const char* name; OverseerInput in; };
        const Case cases[] = {
            {"environment", {{"GATE FAIL"}, "engine call failed: Connection refused"}},
            {"loading", {{"GATE FAIL: 2 test(s) ran, at least 3 required\nThe runner reported\n  SyntaxError: Unexpected token"}, ""}},
            {"loading-noreason", {{"GATE FAIL: Cannot find module"}, ""}},
            {"stub", {{"GATE FAIL: 4 tests fail against the stub"}, ""}},
            {"outside", {{"GATE FAIL: x.js is outside the item's editable files"}, ""}},
            {"nothing", {{"GATE FAIL: the agent wrote nothing"}, ""}},
            {"repeated", {{"FAIL 1 - a\nFAIL 2 - b", "FAIL 1 - a\nFAIL 2 - b"}, ""}},
            {"unknown", {{"GATE FAIL: x"}, ""}},
            {"nogates", {{}, ""}},
        };
        for (const auto& c : cases) {
            const OverseerVerdict v = analyseEscalation(c.in);
            census("overseer.verdict", c.name, "triage: " + v.triage + "\nanalysis: " + v.analysis + "\nguidance: " + v.guidance + "\n");
        }
    }

    // The prompts only the architect, the designer and the reviewer's correction turn send: no fake engine reaches them, so each is rendered here with marked values.
    // Their files were recorded from the text those builders held in code (git history of src/architect.cpp, designer.cpp, reviewer.cpp).
    census("architect.decompose-system", "marked", renderPrompt("architect/decompose-system", {{"kit", "@@kit@@"}, {"testSuffix", "@@testSuffix@@"}, {"kitText", "@@kitText@@"}, {"cardBudget", "@@cardBudget@@"}}));
    census("architect.flexible-decompose-system", "marked", renderPrompt("architect/flexible-decompose-system", {{"kit", "@@kit@@"}, {"testSuffix", "@@testSuffix@@"}, {"kitText", "@@kitText@@"}, {"cardBudget", "@@cardBudget@@"}}));
    census("architect.rearchitect-system", "constant", renderPrompt("architect/rearchitect-system", {{"statementBytes", "@@statementBytes@@"}}));
    census("architect.answer-system", "constant", renderPrompt("architect/answer-system", {{"statementBytes", "@@statementBytes@@"}}));
    census("architect.repair-review-system", "constant", renderPrompt("architect/repair-review-system"));
    census("architect.revise-system", "marked", renderPrompt("architect/revise-system", {{"fields", std::vector<std::string>{"@@fields@@"}}, {"statementBytes", "@@statementBytes@@"}, {"cardBudget", "@@cardBudget@@"}}));
    census("architect.revise-system", "two-fields", renderPrompt("architect/revise-system", {{"fields", std::vector<std::string>{"card.contract", "card.acceptance"}}, {"statementBytes", "400"}, {"cardBudget", "1500"}}));
    census("architect.arbitrate-system", "constant", renderPrompt("architect/arbitrate-system"));
    census("architect.rejected-retry", "marked", renderPrompt("architect/rejected-retry", {{"error", "@@error@@"}}));
    census("reviewer.rejected-retry", "marked", renderPrompt("reviewer/rejected-retry", {{"error", "@@error@@"}}));
    census("reviewer.plan-slice", "marked", renderPrompt("reviewer/plan-slice", {{"what", "@@what@@"}, {"index", "@@index@@"}}));
    census("reviewer.plan-changed", "marked", renderPrompt("reviewer/plan-changed", {{"index", "@@index@@"}}));
    census("designer.system", "constant", renderPrompt("designer/system", {{"divideAt", "3500"}, {"wholeUnder", "1750"}}));
    census("enhancer.critique-system", "marked", renderPrompt("enhancer/critique-system", {{"rubric", "@@rubric@@"}}));
    census("enhancer.rubric-web-3d", "constant", renderPrompt("enhancer/rubric-web-3d"));
    census("enhancer.rubric-web-app", "constant", renderPrompt("enhancer/rubric-web-app"));
    census("enhancer.rubric-cpp-qt-app", "constant", renderPrompt("enhancer/rubric-cpp-qt-app"));
    census("enhancer.rubric-default", "constant", renderPrompt("enhancer/rubric-default"));

    const std::string modPlain = renderPrompt("planner/module-card-system", {{"obligations", false}});
    const std::string modObl = renderPrompt("planner/module-card-system", {{"obligations", true}});
    CHECK(!modPlain.contains("# Obligations it meets") && modObl.contains("# Obligations it meets"));
    CHECK(modPlain.contains("copies them onto") && !modPlain.contains("gives `test-<slug>` the same two"));
    census("planner.module-card-system", "constant", modPlain);
    census("planner.module-card-system", "obligations", modObl);
    census("planner.asked-of-module", "one", renderPrompt("planner/asked-of-module", {{"reader", "dev-a"}, {"what", "STEP, in units"}}));
    census("planner.revision", "one", renderPrompt("planner/revision", {{"previous", "## dev-a\ncontract: f() returns 1\n"}, {"findings", "- [interface] add g()\n"}, {"edits", false}}));
    census("planner.revision", "edits", renderPrompt("planner/revision", {{"previous", "## dev-a\ncontract: f() returns 1\n"}, {"findings", "- [interface] add g()\n"}, {"edits", true}}));
    census("planner.card-rejected", "edits", renderPrompt("planner/card-rejected", {{"error", "@@error@@"}, {"edits", true}}));
    census("worker.laid-files", "marked", renderPrompt("worker/laid-files", {{"index", "@@index@@\n"}, {"route", "@@route@@"}}));
    const auto askedAgain = [](const char* what, bool everything) {
        const std::vector<std::string> listed = everything ? std::vector<std::string>{"@@one@@", "@@two@@"} : std::vector<std::string>{};
        const auto given = [&](const char* text) { return std::string{everything ? text : ""}; };
        const std::string_view which{what};
        return renderPrompt("worker/asked", {{"asked", which == "asked"}, {"tests", which == "tests"}, {"parts", which == "parts"}, {"from", "dev-a"}, {"by", given("@@by@@")}, {"note", "@@note@@"},
            {"failures", given("@@failures@@")}, {"concluded", given("@@concluded@@")}, {"answers", given("@@answers@@")}, {"said", listed}, {"showIds", everything}, {"ids", listed},
            {"deepEqual", everything}, {"floats", everything}, {"leftover", everything}});
    };
    for (const char* what : {"tests", "parts", "asked"}) {
        census("worker.asked", std::format("{}-all", what), askedAgain(what, true));
        census("worker.asked", std::format("{}-least", what), askedAgain(what, false));
    }
    census("common.standing-dispute", "one", renderPrompt("common/standing-dispute", {{"text", "@@text@@"}}));
    census("worker.carried-findings", "tests", renderPrompt("worker/carried-findings", {{"findings", "@@findings@@"}, {"tests", true}}));
    census("worker.carried-findings", "code", renderPrompt("worker/carried-findings", {{"findings", "@@findings@@"}, {"tests", false}}));
    censusStaticPrompts();
    checkNoNewProse();
    checkEveryPromptIsIndexed();

    // No census file may be left behind by a case that no longer exists.
    if (fs::exists(kDir)) for (const auto& entry : fs::directory_iterator(kDir)) {
        const std::string name = entry.path().filename().string();
        if (name.starts_with("requests--")) continue;
        if (!gProduced.contains(name)) {
            std::fprintf(stderr, "stale census file: %s\n", name.c_str());
            CHECK(false);
        }
    }
    return finish();
}
