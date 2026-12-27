// One file, several writers (docs/sessions/canvas-backbone-adoption.md, "One file, several writers"; docs/sessions/unified-workflow.md row GW21): the smoke
// rungs S0 to S4 that come before any assembly step, run with SCRIPTED workers (a fake engine, no model) through the real daemon, the real CLI and the real
// kit web/app@1. The deliverable is one `index.html` with its style and script inline.
//   S0  one developer item writes a small page; its tester item reads the page as text; the page parses.
//   S1  the fork executor: forked sections write the functions of the inline script (an `@@` outline, one `=== EDIT ... SYMBOL ===` block each).
//   S2  two writers touch the same lines of one file: rebased or refused naming the holder, no text lost (the canvas library; the fork's ownership rule).
//   S3  two developer items contribute to one file: refused by the plan check today; the refusal is pinned.
//   S4  a fault in the composed file: which block, and so which worker, wrote the line?
// A rung that fails is a FINDING. What stands today is pinned here (the suite stays green and the finding cannot drift), the owner of the mend is named in the
// comment, and the rungs above it run on a STAND-IN for the missing piece, said so where it is used. S1 is the one finding so far: the library expands an
// outline of an `.html` page as C++, so no `@@` outline of a page can pass the skeleton check (`htmlSkeletonParses`). The section phase on the page is run by
// resuming an attempt whose canvas holds the skeleton the library would give a `.js` file with the same text: what a mended library would give the page.
#include "page_syntax.hpp"
#include "recorded.hpp"
#include "agent_bench.hpp"
#include "kit_run.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/contract.hpp"
#include "sub0squad/coverage.hpp"
#include "sub0squad/fork.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/ledger.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/recall.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0canvas/canvas.hpp"
#include "sub0canvas/outline.hpp"
#include "e2e.hpp"

#include <functional>
#include <mutex>

using namespace e2e;
namespace fs = std::filesystem;

namespace {

std::string field(const std::string& s, const std::string& key)
{
    const std::string pat = "\"" + key + "\":";
    auto p = s.find(pat);
    if (p == std::string::npos) return {};
    p += pat.size();
    if (s[p] == '"') { auto e = s.find('"', p + 1); return s.substr(p + 1, e - p - 1); }
    return s.substr(p, s.find_first_of(",}", p) - p);
}
bool has(const std::string& text, const std::string& needle) { return text.find(needle) != std::string::npos; }
/// `key` of the section named `name` in fork.json (`"name":"increment",...,"refused":1,...`): the first occurrence after the name.
std::string sectionField(const std::string& stats, const std::string& name, const std::string& key)
{
    const auto at = stats.find("\"name\":\"" + name + "\"");
    return at == std::string::npos ? std::string{} : field(stats.substr(at), key);
}
std::string data(const char* name) { return slurp(fs::path{SUB0SQUAD_TEST_DATA} / "ladder" / name); }
/// The 1-based line of `needle` in `text` (0: absent).
int lineOf(const std::string& text, const std::string& needle) { return bench::lineOf(text, needle); }
/// The name of the function-like region of `text` that holds `line` (the library's own block finder, as the fork uses it), or "".
std::string blockAt(const std::string& text, int line)
{
    for (const auto& r : sub0canvas::foldRegionsFor("case.cpp", text, true)) if (line >= r.first && line <= r.bodyTo) return r.name;
    return {};
}

const char* const kTests = "tests/page.test.mjs";
const char* const kRunTests = "tests/page-run.test.mjs";

std::string card(const std::string& context, const std::string& contract, const std::string& include)
{
    return "{\"context\":\"" + fake::jsonEscape(context) + "\",\"contract\":\"" + fake::jsonEscape(contract) + "\",\"acceptance\":[\"every test passes\"],\"include\":[" + include + "],\"notes\":[]}";
}
std::string quoted(const std::vector<std::string>& v)
{
    std::string out;
    for (const auto& s : v) out += (out.empty() ? "\"" : ",\"") + s + "\"";
    return out;
}
std::string item(const std::string& id, const std::vector<std::string>& files, const std::vector<std::string>& deps, const std::string& cardJson,
                 const std::vector<std::string>& tests)
{
    return "{\"id\":\"" + id + "\",\"title\":\"" + id + "\",\"complexity\":2,\"goal\":\"" + id + "\",\"files\":[" + quoted(files) + "],\"deps\":[" + quoted(deps) + "],\"card\":" +
           cardJson + ",\"gate\":{\"tests\":[" + quoted(tests) + "],\"minTests\":2}}";
}
const char* const kContract =
    "One file, index.html, with its style and script inline (no other file is loaded). It shows a count in <p id=\"count\">, a button id=\"inc\" and a button id=\"reset\". The inline script keeps `let count = 0;` "
    "and defines function render() (shows count in #count), function increment() (adds one, then renders) and function reset() (sets zero, then renders), and wires the two buttons' click events to them.";

/// The plan of the page: the tester item(s), then `developers` developer items (one: the normal case; two: both edit index.html, which the plan check
/// refuses). `withRunTest` adds a second tester item whose tests RUN the inline script on the fake DOM.
std::string pagePlan(int developers, bool withRunTest = false)
{
    const std::string testCard = card("A developer will build the page against your tests; there is no browser.", kContract, "");
    std::vector<std::string> tests = {kTests}, testers = {"test-page"};
    std::string items = item("test-page", {kTests}, {}, testCard, {kTests});
    if (withRunTest) {
        tests.push_back(kRunTests);
        testers.push_back("test-run");
        items += "," + item("test-run", {kRunTests}, {}, testCard, {kRunTests});
    }
    std::string include;
    for (const auto& t : tests) include += (include.empty() ? "\"" : ",\"") + t + "\"";
    const std::string devCard = card("Write the page; the tests are the specification.", kContract, include);
    items += "," + item(developers == 1 ? "dev-page" : "dev-head", {"index.html"}, testers, devCard, tests);
    if (developers == 2) items += "," + item("dev-script", {"index.html"}, testers, devCard, tests);
    return "{\"schema\":\"plan-4\",\"task\":\"a counter page\",\"kit\":\"web/app@1\",\"project\":\"counter\",\"scaffold\":[],\"reasons\":[\"the ladder's one-page plan\"],\"items\":[" + items + "]}";
}

/// The page's outline as a primer declares it: the reference page with each inline function replaced by one `@@` line. `functions` receives each function's text.
/// `bare`: each `@@` line is preceded by the function's bare declaration (what local2's model wrote).
std::string pageOutline(const std::string& page, std::map<std::string, std::string>& functions, bool bare)
{
    const std::string declared = bench::skeletonOf(page, {"render", "increment", "reset"}, functions, false);
    std::string outline;
    for (const auto& l : bench::lines(declared)) {
        if (bare && l.rfind("@@ function ", 0) == 0) outline += l.substr(3, l.find_last_not_of(" {") - 2) + ";\n";
        outline += l + "\n";
    }
    return outline;
}

struct Outcome
{
    std::string wf, state, note, status;
    fs::path dir;
    [[nodiscard]] bool succeeded() const { return state == "succeeded"; }
};

/// Submit a custom plan to the daemon the way a hand-supplied plan goes (`do`, then `project plan --file`) with scripted workers and `executor`, and wait.
Outcome buildThroughDaemon(Squad& sq, const std::string& plan, const fake::Engine& engine, const char* executor, const char* label)
{
    Outcome o;
    const Result d = sq.cli({"do", "make a counter page with two buttons", "--agent", "llm", "--blueprint", "--engine", engine.profile(8192) + ",slots=4", "--executor", executor, "--max-tokens", "3000",
                             "--repair-turns", "2", "--size-budget", "0"}, true);
    CHECK_EQ(d.exitCode, 0);
    o.wf = "w-000001";
    const fs::path planFile = sq.home() / "plan.json";
    bench::put(planFile, plan);
    const Result p = sq.cli({"project", "plan", o.wf, "--file", planFile.string()}, true);
    if (p.exitCode != 0) { std::fprintf(stderr, "[%s] the plan was refused: %s\n", label, p.out.c_str()); o.state = "refused"; o.note = p.out; return o; }
    for (int i = 0; i < 1500; ++i) {   // five minutes
        o.status = sq.cli({"project", "status", o.wf, "--json"}).out;
        o.state = field(o.status, "state");
        o.note = field(o.status, "note");
        if (o.state != "running" && !o.state.empty()) break;
        sleepMs(200);
    }
    o.dir = sq.home() / "state" / "workflows" / o.wf;
    return o;
}

bool testerAsked(const fake::Request& rq) { return has(rq.last(), std::string{"Files to write: "} + kTests) || has(rq.last(), std::string{"Files to write: "} + kRunTests); }
fake::Reply wholeFile(const std::string& path, const std::string& text) { return {"=== FILE: " + path + " ===\n" + text + "=== END FILE ===\n"}; }
/// The scripted tester: the tests of whichever file it is asked for.
fake::Reply testerReply(const fake::Request& rq)
{
    return has(rq.last(), std::string{"Files to write: "} + kRunTests) ? wholeFile(kRunTests, data("page-run.test.mjs")) : wholeFile(kTests, data("page.test.mjs"));
}

/// What a primer's outline of the page becomes under `path`'s language, and whether the page then parses (the check every skeleton must pass).
struct Expanded { std::string text, parseError; };
Expanded expandedPage(const std::string& outline, const std::string& path)
{
    const sub0canvas::Skeleton sk = sub0canvas::expandSkeleton(outline, path);
    CHECK(sk.error.empty());
    const fs::path root = makeTempDir("single-expand");
    bench::put(root / "index.html", sk.text);
    Expanded e{sk.text, pageScriptSyntax(root, "index.html")};
    removeTree(root);
    return e;
}

// ---- S0 ---------------------------------------------------------------------------------------------------------------------------------------------
void rungS0(const std::string& exe)
{
    Squad sq(exe, "single-s0");
    sq.startDaemon(4, {"--frontier", "off"});
    const std::string page = data("page.html");
    CHECK(!page.empty());
    std::mutex mu;
    fake::Engine engine([&](const fake::Request& rq, int) {
        std::lock_guard<std::mutex> l(mu);
        if (testerAsked(rq)) return testerReply(rq);
        if (has(rq.last(), "Files to write: index.html")) return wholeFile("index.html", page);
        return fake::Reply{"I do not know that file."};
    });
    const Outcome o = buildThroughDaemon(sq, pagePlan(1), engine, "canvas", "S0");
    if (!o.succeeded()) std::fprintf(stderr, "[S0] workflow ended %s: %s\n", o.state.c_str(), o.note.c_str());
    CHECK(o.succeeded());
    if (!o.succeeded()) return;
    CHECK(!has(o.status, "\"status\":\"failed\"") && !has(o.status, "frontier-stub"));       // no stub rescued anything
    CHECK(sub0squad::hasAccepted(o.dir, "test-page") && sub0squad::hasAccepted(o.dir, "dev-page"));
    CHECK(has(slurp(o.dir / "nodes" / "dev-page" / "pass-1" / "gate.txt"), "GATE PASS"));   // the gate passed
    const fs::path project = o.dir / "product";
    CHECK(fs::exists(project / "index.html"));
    CHECK_EQ(slurp(project / "index.html"), page);
    CHECK_EQ(pageScriptSyntax(project, "index.html"), std::string{});               // the page parses
    CHECK(fs::exists(project / kTests) && fs::exists(o.dir / "report.md"));
    CHECK_GE(engine.requestCount(), static_cast<std::size_t>(2));
}

// ---- S1 ---------------------------------------------------------------------------------------------------------------------------------------------
/// The scripted primer and sections of the fork executor on the page. `sectionReply(name, call, text)` may change a section's reply (`call`: how many times
/// the section was asked, from 0; `text`: the reference function).
struct PageFork
{
    std::string page;
    std::map<std::string, std::string> functions;   // declared before `outline`, which fills it
    std::string outline;
    std::mutex mu;
    std::map<std::string, int> calls;
    std::function<std::string(const std::string& name, int call, const std::string& text)> sectionReply;
    explicit PageFork(bool bare) : page(data("page.html")), outline(pageOutline(page, functions, bare)) {}
    fake::Reply answer(const fake::Request& rq)
    {
        const std::string& ask = rq.last();
        if (testerAsked(rq)) return testerReply(rq);
        if (has(ask, "Declare the STRUCTURE")) return {bench::skeletonBlock("index.html", outline)};
        const auto own = ask.rfind("You own `"), sym = ask.rfind(" SYMBOL ");   // a retry names the function in the block it asks for
        if (own != std::string::npos || sym != std::string::npos) {
            const std::string name = own != std::string::npos ? ask.substr(own + 9, ask.find('`', own + 9) - own - 9) : ask.substr(sym + 8, ask.find(' ', sym + 8) - sym - 8);
            std::lock_guard<std::mutex> l(mu);
            const auto it = functions.find(name);
            if (it == functions.end()) return {"I do not know that function."};
            const std::string text = sectionReply ? sectionReply(name, calls[name]++, it->second) : it->second;
            return {text.rfind("=== EDIT:", 0) == 0 ? text : "=== EDIT: index.html SYMBOL " + name + " ===\n" + text + "=== END EDIT ===\n"};   // a whole block is sent as it is
        }
        return {"I do not know that request."};
    }
};

/// A fork attempt on the page, for the section phase: the workflow directory holds the plan, the accepted tests, and an earlier attempt whose canvas is the page
/// with every inline function a stub (the skeleton of `.js` text, see the head of this file); the attempt under test resumes it.
struct SectionRun
{
    int exitCode = -1;
    std::string stats, page, canvasLog;
    std::vector<fake::Request> requests;
};
SectionRun runSections(const char* tag, bool withRunTest, const std::function<std::string(const std::string&, int, const std::string&)>& sectionReply)
{
    PageFork fork(false);
    fork.sectionReply = sectionReply;
    const fs::path d = makeTempDir(tag);
    adoptKits(d);
    recorded::put(d / "plan.json", pagePlan(1, withRunTest));
    for (const char* t : {kTests, kRunTests}) {
        if (std::string{t} == kRunTests && !withRunTest) continue;
        const std::string id = std::string{t} == kTests ? "test-page" : "test-run";
        CHECK(sub0squad::accept(d, id, {{t, data(std::string{t} == kTests ? "page.test.mjs" : "page-run.test.mjs")}}, id).has_value());
        recorded::put(d / "nodes" / id / "accepted.json", "{\"item\":\"" + id + "\",\"attempt\":1}");
    }
    const Expanded stub = expandedPage(fork.outline, "outline.js");
    CHECK_EQ(stub.parseError, std::string{});
    const fs::path first = d / "nodes" / "dev-page" / "pass-1";
    bench::put(first / "out" / "index.html", stub.text);
    std::string sections;
    for (const char* n : {"render", "increment", "reset"})
        sections += std::string{sections.empty() ? "" : ","} + "{\"name\":\"" + n + "\",\"file\":\"index.html\",\"symbol\":\"" + n + "\",\"signature\":\"function " + n + "()\",\"indent\":\"\"}";
    bench::put(first / "fork.json", "{\"failure\":\"budget\",\"sections\":[" + sections + "]}\n");
    SectionRun run;
    {
        fake::Engine engine([&](const fake::Request& rq, int) { return fork.answer(rq); });
        run.exitCode = sub0squad::runLlmFork({"--workflow-dir", d.string(), "--item", "dev-page", "--attempt", "2", "--engine", engine.profile() + ",slots=4", "--max-tokens", "3000", "--timeout", "30",
                                              "--repair-turns", "2"});
        run.requests = engine.requests();
    }
    const fs::path second = d / "nodes" / "dev-page" / "pass-2";
    run.stats = slurp(second / "fork.json");
    run.page = slurp(second / "out" / "index.html");
    run.canvasLog = slurp(second / "canvas.json");
    removeTree(d);
    return run;
}
/// The page with each `)` newline `{` made `) {`. A section's function lands with its brace on its own line, because `applySectionSignature` (src/fork.cpp) takes
/// only `.js` and `.mjs` for scripts and an HTML page's inline script gets the C++ layout: the same language-by-extension fault as the skeleton's, cosmetic here.
std::string braceStyle(std::string page)
{
    for (auto at = page.find(")\n{"); at != std::string::npos; at = page.find(")\n{", at)) page.replace(at, 3, ") {");
    return page;
}
/// The page's own text before the script and after it: the style and the body markup.
std::string aroundScript(const std::string& page) { return page.substr(0, page.find("<script>")) + page.substr(page.find("</script>")); }

void rungS1(const std::string& exe)
{
    const std::string page = data("page.html");
    std::map<std::string, std::string> functions;
    std::map<std::string, std::string> again;
    const std::string clean = pageOutline(page, functions, false), bare = pageOutline(page, again, true);
    CHECK_EQ(functions.size(), static_cast<std::size_t>(3));
    CHECK(has(clean, "@@ function render() {\n") && !has(clean, "function render();"));
    CHECK(has(bare, "function render();\n@@ function render() {\n"));

    // Bare forward declarations are dropped now (GW23): the fork removes them from a script's outline before it expands it, and the outline is then the clean one.
    CHECK_EQ(sub0squad::withoutForwardDeclarations(bare, "index.html"), clean);

    // THE FINDING: the outline of a page is expanded as C++. The library gives `.js` a script stub and every other extension, `.html` included, the C++ one: a
    // prototype `function render();` per file-scope function, a `std::logic_error` body and a `#include <stdexcept>` line at the top of the page. No outline of
    // a page can therefore pass the skeleton's syntax check, bare declarations or none. Owner of the mend: Sub0Canvas, `expandSkeleton` (lib/src/outline.cpp):
    // the language of a skeleton is chosen by `.js`, `.mjs` and `.ts` only; an HTML page's inline script is script.
    const Expanded asHtml = expandedPage(clean, "index.html"), asScript = expandedPage(clean, "outline.js");
    CHECK_EQ(asScript.parseError, std::string{});                                            // the same outline under a script's rules parses
    CHECK(has(asScript.text, "throw new Error('not implemented: render');") && !has(asScript.text, "#include"));
    const bool htmlSkeletonParses = asHtml.parseError.empty();
    if (!htmlSkeletonParses) {
        CHECK(has(asHtml.text, "function render();") && has(asHtml.text, "std::logic_error(\"not implemented: render\")") && has(asHtml.text, "#include <stdexcept>"));
        CHECK(has(asHtml.parseError, "syntax error in index.html"));
        // ... and through the daemon the fork's primer is refused twice and the item fails with that error: the rung as specified does not pass.
        Squad sq(exe, "single-s1");
        sq.startDaemon(4, {"--frontier", "off"});
        PageFork fork(false);
        fake::Engine engine([&](const fake::Request& rq, int) { return fork.answer(rq); });
        const Outcome o = buildThroughDaemon(sq, pagePlan(1), engine, "fork", "S1");
        const std::string stats = slurp(o.dir / "nodes" / "dev-page" / "pass-1" / "fork.json");
        CHECK(!o.succeeded());
        CHECK(has(stats, "\"failure\":\"skeleton\"") && has(stats, "\"skeletonTries\":2") && has(stats, "\"passed\":false"));
        CHECK(has(stats, "no usable skeleton: syntax error in index.html"));
        CHECK(!fs::exists(o.dir / "nodes" / "dev-page" / "pass-1" / "conversation-skeleton.md"));
        CHECK(has(sub0squad::recallLastConversation(o.dir, "dev-page", 200000), "function render();"));   // what the library made of the outline
        CHECK(sub0squad::coverageOf(o.dir).unaccounted.empty());
    } else {
        // The library is mended: the rung as specified, through the daemon, with the clean outline and with the bare declarations.
        for (const bool withBare : {false, true}) {
            Squad sq(exe, withBare ? "single-s1b" : "single-s1");
            sq.startDaemon(4, {"--frontier", "off"});
            PageFork fork(withBare);
            fake::Engine engine([&](const fake::Request& rq, int) { return fork.answer(rq); });
            const Outcome o = buildThroughDaemon(sq, pagePlan(1), engine, "fork", "S1");
            CHECK(o.succeeded());
            const std::string stats = slurp(o.dir / "nodes" / "dev-page" / "pass-1" / "fork.json");
            CHECK(has(stats, "\"passed\":true") && has(stats, "\"lostEdits\":0") && has(stats, "\"refused\":0"));
            const std::string composed = slurp(o.dir / "product" / "index.html");
            CHECK_EQ(pageScriptSyntax(o.dir / "product", "index.html"), std::string{});
            CHECK_EQ(aroundScript(composed), aroundScript(page));
            CHECK(!has(composed, "#include") && !has(composed, "not implemented:"));
        }
    }

    // The section phase on the page, on the stand-in skeleton: all three sections land, none lost, none refused; the composed page parses and its style and
    // body markup are untouched.
    const SectionRun ok = runSections("single-s1-sections", false, {});
    CHECK_EQ(ok.exitCode, 0);
    CHECK(has(ok.stats, "\"passed\":true") && has(ok.stats, "\"failure\":\"\"") && has(ok.stats, "\"resumedFrom\":1"));
    CHECK(has(ok.stats, "\"lostEdits\":0") && has(ok.stats, "\"refused\":0") && has(ok.stats, "\"conflicts\":0"));
    for (const char* n : {"render", "increment", "reset"}) {
        CHECK_EQ(sectionField(ok.stats, n, "committed"), std::string("true"));                 // every section landed
        CHECK(has(ok.canvasLog, std::string{"\"by\":\""} + n + "\""));                          // and the log says which worker changed what
    }
    CHECK_EQ(ok.requests.size(), static_cast<std::size_t>(3));                                // one session per section, no new skeleton
    CHECK(!has(ok.page, "not implemented:"));
    CHECK_EQ(aroundScript(ok.page), aroundScript(page));
    CHECK_EQ(braceStyle(ok.page), page);
    {
        const fs::path root = makeTempDir("single-s1-page");
        bench::put(root / "index.html", ok.page);
        CHECK_EQ(pageScriptSyntax(root, "index.html"), std::string{});
        removeTree(root);
    }

    // A reply that breaks the script is REFUSED and the refusal names its section (it is answered in that section's own session, with its own function as it
    // would stand, line numbers of the page); a section that edits a neighbour's function is refused naming the holder (S2, at the fork's level). Neither changes
    // the page: the second reply of each lands and nothing is lost.
    const SectionRun refused = runSections("single-s1-refuse", false, [](const std::string& name, int call, const std::string& text) {
        if (name == "increment" && call == 0) return std::string{"function increment() {\n  count += ;\n  render();\n}\n"};            // does not parse
        if (name == "reset" && call == 0)   // not its own function: the block names the neighbour
            return std::string{"=== EDIT: index.html SYMBOL increment ===\nfunction increment() {\n  count += 2;\n  render();\n}\n=== END EDIT ===\n"};
        return text;
    });
    CHECK_EQ(refused.exitCode, 0);
    CHECK(has(refused.stats, "\"refused\":2") && has(refused.stats, "\"lostEdits\":0"));
    CHECK_EQ(sectionField(refused.stats, "increment", "refused"), std::string("1"));
    CHECK_EQ(sectionField(refused.stats, "reset", "refused"), std::string("1"));
    CHECK_EQ(sectionField(refused.stats, "render", "refused"), std::string("0"));
    CHECK_EQ(braceStyle(refused.page), page);
    bool sawSyntax = false, sawHolder = false;
    for (const auto& r : refused.requests) {
        const std::string& ask = r.last();
        if (has(ask, "SYMBOL increment ===") && has(ask, "does not pass the check") && has(ask, "syntax error in index.html") && has(ask, "Your function as you wrote it, with the line numbers the errors use:")) sawSyntax = true;
        if (has(ask, "SYMBOL reset ===") && has(ask, "`increment` is held by the worker writing increment")) sawHolder = true;
    }
    CHECK(sawSyntax);
    CHECK(sawHolder);
}

// ---- S2 ---------------------------------------------------------------------------------------------------------------------------------------------
/// Two writers on one page through canvas transactions (the library: tests/test_canvas_agent.cpp and Sub0Canvas's own tests cover it on source files; this is
/// the page). The fork's ownership rule on the page is in `rungS1`: the neighbour's function is refused naming its holder.
void rungS2()
{
    using sub0canvas::Canvas;
    using sub0canvas::CanvasOp;
    using sub0canvas::Transaction;
    const std::string page = data("page.html");
    const int incFirst = lineOf(page, "function increment()"), resetFirst = lineOf(page, "function reset()");
    CHECK(incFirst > 0 && resetFirst > incFirst);
    const auto replaceLine = [](const std::string& by, int base, int line, const std::string& text) {
        return Transaction{"index.html", base, by, {{CanvasOp::Kind::replaceLines, line, line, "", text}}};
    };
    {   // Different lines, the second writer one revision behind: rebased through the first one's insertion (the lines shift), and both texts are in the page.
        Canvas canvas;
        canvas.addFile("index.html", page);
        const auto a = canvas.apply({"index.html", 1, "writer-a", {{CanvasOp::Kind::insertAfter, incFirst - 1, 0, "", "// writer a: one more line above increment\n"}}});
        CHECK(a.ok);
        const auto b = canvas.apply(replaceLine("writer-b", 1, resetFirst + 1, "  count = 0; // writer b\n"));
        CHECK(b.ok);                                                                         // base 1, the file is at revision 2: rebased
        CHECK_EQ(b.revision, 3);
        const std::string& text = canvas.text("index.html");
        CHECK(has(text, "// writer a: one more line above increment") && has(text, "count = 0; // writer b"));
        CHECK(lineOf(text, "count = 0; // writer b") == resetFirst + 2);                      // one line further down than the writer saw it
        CHECK_EQ(canvas.log().size(), static_cast<std::size_t>(2));
    }
    {   // The same lines: the second writer is refused, the holder is named with the revision and the lines, and nothing of either is lost or merged.
        Canvas canvas;
        canvas.addFile("index.html", page);
        CHECK(canvas.apply(replaceLine("writer-a", 1, incFirst + 1, "  count += 5; // writer a\n")).ok);
        const std::string afterA = canvas.text("index.html");
        const auto b = canvas.apply(replaceLine("writer-b", 1, incFirst + 1, "  count += 7; // writer b\n"));
        CHECK(!b.ok);
        CHECK(has(b.error, "were changed by writer-a in revision 2") && has(b.error, "read the current text and redo this edit"));
        CHECK_EQ(canvas.text("index.html"), afterA);                                        // the refusal changed nothing
        CHECK(has(afterA, "count += 5; // writer a") && !has(afterA, "writer b"));
        CHECK_EQ(canvas.revision("index.html"), 2);
        // Redone against the current revision it lands (the holder's lines are the writer's to read first).
        CHECK(canvas.apply(replaceLine("writer-b", 2, incFirst + 1, "  count += 7; // writer b\n")).ok);
    }
}

// ---- S3 ---------------------------------------------------------------------------------------------------------------------------------------------
void rungS3(const std::string& exe)
{
    // The plan check, alone: two developer items that both edit index.html.
    const std::string plan = pagePlan(2);
    const auto parsed = sub0squad::Plan::fromJson(plan);
    CHECK(!parsed.has_value());
    if (!parsed.has_value()) {
        CHECK(has(parsed.error(), "items 'dev-head' and 'dev-script' both edit 'index.html' (editable sets must be disjoint)"));
    }
    CHECK(sub0squad::Plan::fromJson(pagePlan(1)).has_value());                                // the same plan with one developer is sound: it is the sharing that is refused
    // The same through the daemon: the workflow is waiting for a plan, the plan is refused with that message, the workflow is still waiting, nothing is built.
    Squad sq(exe, "single-s3");
    sq.startDaemon(2, {"--frontier", "off"});
    fake::Engine engine({fake::Reply{"unused"}});
    CHECK_EQ(sq.cli({"do", "make a counter page with two buttons", "--agent", "llm", "--blueprint", "--engine", engine.profile(8192), "--executor", "fork"}, true).exitCode, 0);
    const fs::path planFile = sq.home() / "plan.json";
    bench::put(planFile, plan);
    const Result refused = sq.cli({"project", "plan", "w-000001", "--file", planFile.string()}, true);
    CHECK(refused.exitCode != 0);
    CHECK(has(refused.out, "plan rejected: items 'dev-head' and 'dev-script' both edit 'index.html' (editable sets must be disjoint)"));
    // So is one whose items are sound and whose scaffold no worker could start from.
    std::string headless = pagePlan(1);
    headless.replace(headless.rfind("\"files\":[\"index.html\"]"), 22, "\"files\":[\"src/page.js\"]");
    bench::put(planFile, headless);
    const Result unsound = sq.cli({"project", "plan", "w-000001", "--file", planFile.string()}, true);
    CHECK(unsound.exitCode != 0 && has(unsound.out, "plan rejected: "));
    if (!has(unsound.out, "plan rejected: ")) std::fprintf(stderr, "%s\n", unsound.out.c_str());
    CHECK_EQ(field(sq.cli({"project", "status", "w-000001", "--json"}).out, "state"), std::string("awaiting-plan"));
    CHECK_EQ(engine.requestCount(), static_cast<std::size_t>(0));
}

// ---- S4 ---------------------------------------------------------------------------------------------------------------------------------------------
void rungS4()
{
    const std::string page = data("page.html");

    // (a) A SYNTAX fault in the composed page. The web gate's precheck names the page's own line and the token. The library can say which block holds a line
    // (`foldRegions`), so the line maps to the block, and a block is one worker's section: the line maps to its worker. What does NOT map: the fork reads a
    // compiler's `file:line:` form (`compileFindings`), and the page's message has none, so a syntax fault that is found late (after the sections are composed)
    // reaches no section. By construction the fork finds it at COMMIT, in the writing section's own session (S1: the refusal), so the route holds there.
    // Owner of the mend for a late finding: the fork executor (src/fork.cpp: a located-finding reader for the page's `script N, line L` form) with the web kit
    // (`pageScriptSyntax`, which could say `index.html:L`).
    std::string broken = page;
    broken.replace(broken.find("  count += 1;"), 13, "  count += ;");
    const fs::path root = makeTempDir("single-s4");
    bench::put(root / "index.html", broken);
    const std::string syntax = pageScriptSyntax(root, "index.html");
    removeTree(root);
    const int faultLine = lineOf(broken, "count += ;");
    CHECK(has(syntax, "syntax error in index.html, script 1, line " + std::to_string(faultLine)));   // the page's line, not the script's
    CHECK_EQ(blockAt(broken, faultLine), std::string("increment"));                                  // the line maps to its block, and so to the section `increment`
    const auto syntaxFindings = sub0squad::compileFindings(syntax, "index.html");
    CHECK(!syntaxFindings.empty() && syntaxFindings[0].line == faultLine);                           // S3/S4: late page script syntax fault parses cleanly and routes to its block
    CHECK_EQ(blockAt(broken, syntaxFindings[0].line), std::string("increment"));
    CHECK(!sub0squad::compileFindings("index.html:" + std::to_string(faultLine) + ": error: x\n", "index.html").empty());   // compiler's form also works
    // The block finder by PATH (the language is detected) finds the same three blocks in the page as the one the fork uses: block identity (U3, U4) has
    // something to attach to in a page.
    std::vector<std::string> byPath, byBraces;
    for (const auto& r : sub0canvas::foldRegionsFor("index.html", broken, true)) byPath.push_back(r.name);
    for (const auto& r : sub0canvas::foldRegionsFor("case.cpp", broken, true)) byBraces.push_back(r.name);
    CHECK_EQ(byPath, byBraces);
    CHECK_EQ(byPath, (std::vector<std::string>{"render", "increment", "reset"}));

    // (b) A section that PARSES but throws when run. The gate's tests read the page as text, so they cannot see it; the entry-node live Chrome drive does (it loads the
    // page and clicks), reports the runtime error as a gate failure, and the failure is routed to the section by the message it raised. This was a documented gap ("accepted,
    // never questioned") until the drive gate; the run now fails after its repair rounds instead of accepting a page that throws when a person uses it.
    const std::string explodes = "function increment() {\n  count += 1;\n  throw new Error('the counter exploded');\n  render();\n}\n";
    const SectionRun silent = runSections("single-s4-silent", false, [&](const std::string& name, int, const std::string& text) { return name == "increment" ? explodes : text; });
    CHECK(silent.exitCode != 0);
    CHECK(has(silent.stats, "\"passed\":false") && has(silent.stats, "\"failure\":\"tests\"") && !has(silent.stats, "\"rounds\":0"));   // questioned, repaired, and refused while the section still throws
    CHECK(has(silent.stats, "\"routedByMessage\":2"));                                           // the runtime error reached its section by the message it raised
    CHECK(has(silent.page, "the counter exploded"));                                              // the failing section is the one that was last written

    // (c) The same fault where a test RUNS the script. The failing test's message names no function, so it is routed by the message it raised
    // (`routedByMessage`): the section whose text holds that message owns it. Only that section is asked again, with the failure; the page is then right.
    const SectionRun routed = runSections("single-s4-routed", true, [&](const std::string& name, int call, const std::string& text) { return name == "increment" && call == 0 ? explodes : text; });
    CHECK_EQ(routed.exitCode, 0);
    CHECK(has(routed.stats, "\"passed\":true") && !has(routed.stats, "\"rounds\":0"));
    CHECK(!has(routed.stats, "\"routedByMessage\":0"));
    CHECK_EQ(sectionField(routed.stats, "increment", "calls"), std::string("2"));                 // asked again
    CHECK_EQ(sectionField(routed.stats, "render", "calls"), std::string("1"));                    // `render` was not
    CHECK_EQ(sectionField(routed.stats, "reset", "calls"), std::string("2"));                     // `reset` was too, but only because the failing test's TITLE says "reset"
    bool sawOwner = false, sawNeighbour = false;
    for (const auto& r : routed.requests) {
        const std::string& ask = r.last();
        if (!has(ask, "The merged file was checked by running the tests and failed")) continue;
        const bool message = has(ask, "These failures carry a message that YOUR function produces") && has(ask, "the counter exploded");
        if (has(ask, "You own `increment`") && message) sawOwner = true;                         // the owner of the message is told so
        if (has(ask, "You own `reset`") && !message) sawNeighbour = true;                        // the neighbour is only shown the failure
    }
    CHECK(sawOwner);
    CHECK(sawNeighbour);
    CHECK_EQ(braceStyle(routed.page), page);
}

}  // namespace

// ---- GW3: the ledger keeps the planner's tokens -------------------------------------------------------------------------------------------------------
/// The planner job's row of a ledger text, or "" when there is none yet.
std::string plannerRow(const std::string& ledgerText)
{
    std::istringstream in(ledgerText);
    for (std::string line; std::getline(in, line);)
        if (has(line, "\"role\":\"planner\"")) return line;
    return {};
}

/// A planned run through the daemon with a scripted planner: the planner job's ledger row holds the tokens it spent (local2 and the counter runs showed 0 for a
/// 122 s planner job on a real engine, so the ledger's totals left the planner out).
void plannerLedger(const std::string& exe)
{
    Squad sq(exe, "single-ledger");
    sq.startDaemon(2, {"--frontier", "off"});
    const std::string plan = slurp(fs::path{SUB0SQUAD_TEST_DATA} / "plans" / "planner-wordcount.json");
    CHECK(!plan.empty());
    fake::Engine engine([&](const fake::Request&, int) { return fake::Reply{plan}; });
    const Result d = sq.cli({"do", "a word counting library", "--agent", "llm", "--engine", engine.profile(8192) + ",slots=2", "--process", "planned", "--max-tokens", "3000", "--repair-turns", "2"}, true);
    CHECK_EQ(d.exitCode, 0);
    const fs::path storeDir = sq.home() / "state" / "workflows" / "w-000001" / "store";
    sub0squad::LedgerRecord found;
    bool ok = false;
    for (int i = 0; i < 600 && !ok; ++i) {   // up to two minutes for the planner job to end
        for (const auto& r : sub0squad::readStoreLedger(storeDir)) {
            if (r.role == "planner") { found = r; ok = true; break; }
        }
        if (!ok) sleepMs(200);
    }
    CHECK(ok);
    CHECK(!fs::exists(sq.home() / "state" / "ledger.ndjson"));
    CHECK(found.tokensIn > 0 && found.tokensOut > 0);
    (void)sq.cli({"project", "cancel", "w-000001"});
}

int main(int, char** argv)
{
    sub0squad::registerBuiltinRunners();   // the registry starts empty: this program is its own composition root
    const std::string exe = argv[1];
    rungS0(exe);
    rungS1(exe);
    rungS2();
    rungS3(exe);
    rungS4();
    plannerLedger(exe);
    return finish();
}
