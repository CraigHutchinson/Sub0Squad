#include "sub0squad/harness_common.hpp"

#include "json_util.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0squad/attempt_failure.hpp"

#include "sub0squad/contract.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/harness.hpp"
#include "sub0squad/kit_process.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/paths.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/proc.hpp"

#include <print>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <format>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <sstream>

namespace sub0squad {

std::vector<ContractFunction> contractOf(const Harness* harness, const Plan* plan, const std::string& path)
{
    // The scaffold the workspace really starts from: the harness's own files, overlaid by the files the plan supplies (the plan's interface wins).
    std::map<std::string, std::string> files;
    if (harness && harness->scaffoldPaths && harness->scaffoldFile)
        for (const auto& p : harness->scaffoldPaths()) files[p] = harness->scaffoldFile(p);
    if (plan) for (const auto& f : plan->scaffold) files[f.path] = f.content;
    return contractIn(files, path);
}

std::vector<ContractFunction> contractIn(const std::map<std::string, std::string>& files, const std::string& path)
{
    const auto stubIt = files.find(path);
    if (stubIt == files.end() || stubIt->second.empty()) return {};
    std::vector<std::string> headers;
    for (const auto& [p, content] : files) {
        const auto dot = p.rfind('.');
        const std::string ext = dot == std::string::npos ? std::string{} : p.substr(dot);
        if ((ext == ".hpp" || ext == ".h") && p.rfind("tests/", 0) != 0) headers.push_back(content);
    }
    return contractFunctions(path, stubIt->second, headers);
}

std::vector<HarnessFile> builtinScaffold(std::string_view kit)
{
    std::vector<HarnessFile> files;
    for (const KitFile& f : builtinKit(kit).files) files.push_back({f.path, f.content});
    for (const auto& [path, content] : defaultFixture(kit).stubs) files.push_back({path, content});
    return files;
}

std::string fixturePlan(std::string_view kit, std::string_view name)
{
    const KitFixture* fixture = findFixture(name);
    return fixture && fixture->kit.str() == kit ? fixture->plan : std::string{};
}

std::string canonicalFixturePlan(std::string_view kit, std::string_view name)
{
    const std::string text = fixturePlan(kit, name);
    if (text.empty()) return {};
    const auto plan = Plan::fromJson(text);
    return plan ? plan->toJson() : std::string{};
}

void writeScaffold(const Plan& plan, const std::vector<HarnessFile>& harnessFiles, const std::filesystem::path& ws)
{
    // A plan that carries its own scaffold owns the project's interface: of the harness's files only the instruments stay (the build file and the test
    // helpers); its calculator-shaped header and stubs would clash with the plan's own. Only the C++ harness separates the two today.
    const bool selfScaffolded = !plan.scaffold.empty() && plan.harness == "cpp-cmake";
    for (const auto& f : harnessFiles) {
        if (selfScaffolded && f.path != "CMakeLists.txt" && f.path.rfind("tests/helpers/", 0) != 0) continue;
        std::error_code ec;
        std::filesystem::create_directories((ws / f.path).parent_path(), ec);
        std::ofstream(ws / f.path, std::ios::binary | std::ios::trunc) << f.content;
    }
    for (const auto* list : {&plan.scaffold, &plan.given})   // the plan's interface and stubs, then the author's acceptance tests
        for (const auto& f : *list) {
            std::error_code ec;
            std::filesystem::create_directories((ws / f.path).parent_path(), ec);
            std::ofstream(ws / f.path, std::ios::binary | std::ios::trunc) << f.content;
        }
}

std::map<std::string, std::string> startingFiles(const Harness* harness, const Plan& plan)
{
    std::map<std::string, std::string> files;
    const bool selfScaffolded = !plan.scaffold.empty() && plan.harness == "cpp-cmake";   // as writeScaffold: the plan's interface replaces the harness's
    if (harness && harness->scaffoldPaths && harness->scaffoldFile)
        for (const auto& p : harness->scaffoldPaths())
            if (!selfScaffolded || p == "CMakeLists.txt" || p.rfind("tests/helpers/", 0) == 0) files[p] = harness->scaffoldFile(p);
    for (const auto* list : {&plan.scaffold, &plan.given})
        for (const auto& f : *list) files[f.path] = f.content;
    return files;
}

}  // namespace sub0squad

namespace sub0squad::harnessutil {

namespace fs = std::filesystem;

Args parseArgs(const std::vector<std::string>& args)
{
    std::map<std::string, std::vector<std::string>> m;
    for (std::size_t i = 0; i + 1 < args.size(); ++i)
        if (args[i].rfind("--", 0) == 0) { m[args[i].substr(2)].push_back(args[i + 1]); ++i; }
    return m;
}
std::string one(const Args& m, const std::string& k, const std::string& d)
{
    auto it = m.find(k);
    return it == m.end() || it->second.empty() ? d : it->second.back();
}
std::string slurp(const fs::path& p) { return sub0platform::readFileText(p); }

/// Whether the line above the test called `name` says why it passes on the stub.
bool passOnStubExplained(const std::string& sources, const std::string& name)
{
    // A runner may report `Class.method`; the source declares the method alone. A JavaScript title has spaces and stays whole.
    const auto dot = name.find(' ') == std::string::npos ? name.rfind('.') : std::string::npos;
    const std::string declared = dot == std::string::npos ? name : name.substr(dot + 1);
    std::istringstream in(sources);
    std::string previous;
    for (std::string line; std::getline(in, line);) {
        if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
        // the name must end where it is written, so `test_case_1` does not claim `test_case_10`
        const auto at = line.find(declared);
        const auto after = at == std::string::npos ? std::string::npos : at + declared.size();
        const bool whole = at != std::string::npos && (after >= line.size() || (!std::isalnum(static_cast<unsigned char>(line[after])) && line[after] != '_'));
        const bool declares = whole && (line.find("test(") != std::string::npos || line.find("it(") != std::string::npos ||
                                        line.find("def " + declared) != std::string::npos || line.find("TEST") != std::string::npos);
        if (declares && previous.find("passes on stub:") != std::string::npos) return true;
        previous = line;
    }
    return false;
}
bool writeFile(const fs::path& p, const std::string& text) { return sub0platform::writeFile(p, text).has_value(); }


Cmd run(const std::vector<std::string>& argv, const fs::path& cwd, int timeoutSec)
{
    ProcResult r = runTree(argv, cwd, Deadline{std::chrono::seconds(timeoutSec)});
    return {r.exitCode, r.timedOut, std::move(r.output)};
}


const IRunner& runnerOf(std::string_view kit)
{
    registerBuiltinRunners();
    const IRunner* runner = findRunner(builtinKit(kit).runner);
    if (!runner) throw std::runtime_error("no runner is called '" + builtinKit(kit).runner + "'");
    return *runner;
}

RunRequest requestFor(std::string_view kit, const fs::path& ws)
{
    RunRequest req;
    req.kit = &builtinKit(kit);
    req.ws.root = ws;
    req.network = sub0platform::getEnvironment("SUB0SQUAD_WEB_NETWORK").value_or("") == "1";
    return req;
}

std::vector<std::string> filesUnder(const fs::path& dir)
{
    std::vector<std::string> files;
    for (const auto& e : fs::recursive_directory_iterator(dir))
        if (e.is_regular_file()) files.push_back(fs::relative(e.path(), dir).generic_string());
    return files;
}

CheckDirectory::CheckDirectory()
{
    const std::string run = sub0platform::getEnvironment("SUB0SQUAD_RUN_DIR").value_or("");
    const fs::path base = fs::absolute((run.empty() ? RuntimePaths::fromEnvironment().stateDir : fs::path{run}) / "scratch");
    std::error_code ec;
    for (fs::path p = base; !p.empty() && !fs::exists(p, ec); p = p.parent_path()) parents_.push_back(p);
    fs::create_directories(base, ec);
    static std::atomic<unsigned> made{0};
    path_ = base / std::format("check-{}-{}", sub0platform::currentProcess(), ++made);
    fs::remove_all(path_, ec);   // a killed process of the same id may have left one
    fs::create_directories(path_, ec);
}

CheckDirectory::~CheckDirectory()
{
    (void)sub0platform::removeTree(path_);
    std::error_code ec;
    for (const fs::path& p : parents_) fs::remove(p, ec);   // only while empty
}

std::string deliverablesJson(const std::string& summary, const std::vector<DeliverableEntry>& items)
{
    json::Writer w;
    w.beginObject().kv("schema", "deliverables-1").kv("summary", summary).key("items").beginArray();
    for (const auto& i : items) {
        w.beginObject().kv("id", i.id).kv("kind", i.kind).kv("title", i.title).kv("path", i.path).kv("open", i.open);
        if (!i.run.empty()) w.kv("run", i.run);
        w.endObject();
    }
    w.endArray().endObject();
    return w.take();
}

namespace {

/// A CHECK_EQ failure whose values span lines (`X is <got> but Y is <want>`, newlines escaped as `\n`) laid out line by line, each line quoted so its
/// spaces show, with the first difference named: a model cannot count columns inside an escaped one-line string, and a one-line message clipped at
/// 300 characters lost the expected value altogether (tier 0 write-file, the --screen frame). Empty when the message is not of that shape.
std::string multilineDiff(const std::string& error)
{
    constexpr std::string_view kHead = "CHECK_EQ failed: ";
    const auto head = error.find(kHead);
    if (head == std::string::npos || error.find("\\n") == std::string::npos) return {};
    const auto is1 = error.find(" is ", head + kHead.size());
    const auto but = is1 == std::string::npos ? std::string::npos : error.find(" but ", is1 + 4);
    const auto is2 = but == std::string::npos ? std::string::npos : error.find(" is ", but + 5);
    if (is2 == std::string::npos) return {};
    const auto lines = [](const std::string& v) {
        std::vector<std::string> out(1);
        for (std::size_t i = 0; i < v.size(); ++i) {
            if (v[i] == '\\' && i + 1 < v.size() && v[i + 1] == 'n') { out.emplace_back(); ++i; }
            else out.back() += v[i];
        }
        if (out.size() > 1 && out.back().empty()) out.pop_back();   // the newline that ends the last line
        return out;
    };
    const auto got = lines(error.substr(is1 + 4, but - is1 - 4)), want = lines(error.substr(is2 + 4));
    if (got.size() < 2 && want.size() < 2) return {};   // one-line values (a `\n` in the test's expression is not one): the message stays as it was
    constexpr std::size_t kMaxLines = 12;
    const auto show = [&](const char* title, const std::vector<std::string>& v) {
        std::string s = std::string("  ") + title + ":\n";
        for (std::size_t i = 0; i < v.size() && i < kMaxLines; ++i) s += "    \"" + v[i] + "\"\n";
        if (v.size() > kMaxLines) s += "    ... (" + std::to_string(v.size() - kMaxLines) + " more lines)\n";
        return s;
    };
    std::string where;
    for (std::size_t i = 0; i < std::max(got.size(), want.size()) && where.empty(); ++i) {
        if (i >= got.size()) { where = "line " + std::to_string(i + 1) + " is missing from what the code gave"; break; }
        if (i >= want.size()) { where = "line " + std::to_string(i + 1) + " is extra: the test expects only " + std::to_string(want.size()) + " lines"; break; }
        if (got[i] == want[i]) continue;
        std::size_t c = 0;
        while (c < got[i].size() && c < want[i].size() && got[i][c] == want[i][c]) ++c;
        where = "line " + std::to_string(i + 1) + ", column " + std::to_string(c + 1) + ": the code's line is " + std::to_string(got[i].size()) +
                " characters, the expected one " + std::to_string(want[i].size()) +
                (got[i].size() == want[i].size() ? std::string{}
                 : got[i].size() < want[i].size() ? " (" + std::to_string(want[i].size() - got[i].size()) + " short)"
                                                  : " (" + std::to_string(got[i].size() - want[i].size()) + " too long)");
    }
    return show("the code gave", got) + show("the test expected", want) + (where.empty() ? std::string{} : "  first difference: " + where + "\n");
}

}  // namespace

std::pair<int, int> gateTestCounts(const std::string& gateText)
{
    if (gateText.rfind("GATE FAIL: ", 0) == 0 && gateText.size() > 11 && std::isdigit(static_cast<unsigned char>(gateText[11]))) {
        const auto of = gateText.find(" of ", 11);
        if (of != std::string::npos && gateText.find(" tests failed", of) != std::string::npos) return {std::atoi(gateText.c_str() + 11), std::atoi(gateText.c_str() + of + 4)};
    }
    if (gateText.rfind("GATE PASS: ", 0) == 0) if (const auto open = gateText.find('('); open != std::string::npos) return {0, std::atoi(gateText.c_str() + open + 1)};
    return {-1, -1};
}

Tap parseTap(const std::string& out)
{
    // Counts come from the summary lines. The excerpt lists LEAF failures (nested subtests too) with their first error lines; a parent whose
    // only message is "N subtests failed" adds nothing for a model that has to fix the code.
    Tap t;
    struct Failure { std::string name, error, expected, actual, where; };
    std::vector<Failure> failures;
    std::istringstream in(out);
    std::string line;
    bool inError = false;
    int errLines = 0;
    auto trimmed = [](const std::string& l) { const auto p = l.find_first_not_of(' '); return p == std::string::npos ? std::string{} : l.substr(p); };
    while (std::getline(in, line)) {
        if (line.rfind("# tests ", 0) == 0) { t.tests = std::atoi(line.c_str() + 8); continue; }
        if (line.rfind("# pass ", 0) == 0) { t.pass = std::atoi(line.c_str() + 7); continue; }
        if (line.rfind("# fail ", 0) == 0) { t.fail = std::atoi(line.c_str() + 7); continue; }
        const std::string tl = trimmed(line);
        if (tl.rfind("ok ", 0) == 0 || tl == "...") {  // a passing test, or the end of a diagnostic block, ends the error message
            if (const auto dash = tl.find(" - "); tl != "..." && dash != std::string::npos) t.passed.push_back(tl.substr(dash + 3, tl.find(" # ", dash) == std::string::npos ? std::string::npos : tl.find(" # ", dash) - dash - 3));
            inError = false;
            continue;
        }
        if (tl.rfind("not ok ", 0) == 0) { failures.push_back({tl.substr(7), "", "", "", ""}); inError = false; errLines = 0; continue; }
        if (failures.empty()) continue;
        // The runner's own observed values: what the test wanted, what the code gave, and the line of the assertion.
        if (tl.rfind("expected: ", 0) == 0 && failures.back().expected.empty()) failures.back().expected = tl.substr(10, 120);
        else if (tl.rfind("actual: ", 0) == 0 && failures.back().actual.empty()) failures.back().actual = tl.substr(8, 120);
        else if (tl.rfind("location: ", 0) == 0 && failures.back().where.empty()) {
            std::string w = tl.substr(10); w.erase(std::remove(w.begin(), w.end(), '\''), w.end());
            const auto slash = w.rfind('/'); failures.back().where = slash == std::string::npos ? w : w.substr(slash + 1);
        }
        if (tl.rfind("error: ", 0) == 0) {
            inError = true; errLines = 0;
            std::string e = tl.substr(7);
            if (e == "|-" || e == "|") e.clear();
            failures.back().error = e;
        } else if (inError && !tl.empty() && errLines < 4 && tl.rfind("code:", 0) != 0 && tl.rfind("name:", 0) != 0 && tl.rfind("stack:", 0) != 0 && tl.rfind("location:", 0) != 0 && tl.rfind("expected:", 0) != 0 && tl.rfind("actual:", 0) != 0 && tl.rfind("operator:", 0) != 0 && tl.rfind("duration_ms", 0) != 0 && tl.rfind("type:", 0) != 0 && tl.rfind("failureType", 0) != 0 && tl.rfind("...", 0) != 0 && tl.rfind("---", 0) != 0 && tl.rfind("1..", 0) != 0) {   // "1..N" is the plan line, not more of the message
            failures.back().error += (failures.back().error.empty() ? "" : " | ") + tl;
            ++errLines;
        } else if (tl.rfind("code:", 0) == 0 || tl.rfind("stack:", 0) == 0 || tl.rfind("name:", 0) == 0) inError = false;
    }
    int shown = 0;
    for (const auto& f : failures) {
        if (f.error.find("subtest") != std::string::npos && f.error.find("failed") != std::string::npos) continue;  // a parent summary
        std::string one;
        if (const std::string diff = multilineDiff(f.error); !diff.empty()) one = "FAIL " + f.name + ": CHECK_EQ failed\n" + diff;   // the diff says it all
        else {
            one = "FAIL " + f.name + (f.error.empty() ? "" : ": " + f.error.substr(0, 300)) + "\n";
            if (!f.expected.empty() || !f.actual.empty())
                one += "  the test expected " + f.expected + " but the code gave " + f.actual + (f.where.empty() ? "" : " (" + f.where + ")") + "\n";
        }
        t.all += one;
        if (shown >= 6 || t.excerpt.size() > 1300) continue;
        ++shown;
        t.excerpt += one;
    }
    if (t.excerpt.empty() && !failures.empty()) t.excerpt = "FAIL " + failures.front().name + "\n";
    return t;
}

void copyTree(const fs::path& from, const fs::path& to)
{
    std::error_code ec;
    if (!fs::exists(from)) return;
    fs::create_directories(to, ec);
    fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
}

std::string builtBy(const fs::path& dir, const std::string& itemId)
{
    const std::string accepted = slurp(dir / "items" / itemId / "accepted.json");
    if (accepted.empty()) return {};
    const auto at = accepted.find("\"attempt\":");
    const int attempt = at == std::string::npos ? 0 : std::atoi(accepted.c_str() + at + 10);
    const std::string agent = slurp(dir / "items" / itemId / ("attempt-" + std::to_string(attempt)) / "agent.json");
    if (agent.empty()) return fs::exists(dir / "items" / itemId / ("attempt-" + std::to_string(attempt)) / "fork.json") ? "model" : "parts";   // forked sections write fork.json; a coordinator has no agent step
    if (agent.find("\"tier\":\"frontier-stub\"") != std::string::npos) return "stub";
    if (agent.find("\"engine\":") != std::string::npos) return "model";
    return "mock";
}

/// True when the accepted attempt's agent sent its prompts off this machine (agent.json `offMachine`, GW8). A fork attempt says so in fork.json.
bool builtOffMachine(const fs::path& dir, const std::string& itemId)
{
    const std::string accepted = slurp(dir / "items" / itemId / "accepted.json");
    const auto at = accepted.find("\"attempt\":");
    if (at == std::string::npos) return false;
    const fs::path attempt = dir / "items" / itemId / ("attempt-" + std::to_string(std::atoi(accepted.c_str() + at + 10)));
    return slurp(attempt / "agent.json").find("\"offMachine\":true") != std::string::npos || slurp(attempt / "fork.json").find("\"offMachine\":true") != std::string::npos;
}

std::string provenanceMarkdown(const Plan& plan, const fs::path& dir)
{
    std::string md = "\n## How each item was built\n\n| item | built by | attempt | checked by its gate |\n|---|---|---|---|\n";
    int model = 0, stub = 0, mock = 0, leaves = 0, offMachine = 0;
    for (const auto& it : plan.items) {
        const std::string by = builtBy(dir, it.id);
        if (builtOffMachine(dir, it.id)) ++offMachine;
        const std::string accepted = slurp(dir / "items" / it.id / "accepted.json");
        const auto at = accepted.find("\"attempt\":");
        const auto ranAt = accepted.find("\"tests\":"), failAt = accepted.find("\"failing\":");
        const std::string checked = ranAt == std::string::npos ? std::string{"-"} :
            std::to_string(std::atoi(accepted.c_str() + ranAt + 8)) + " test(s), " + (failAt == std::string::npos ? std::string{"?"} : std::to_string(std::atoi(accepted.c_str() + failAt + 10))) + " failing";
        md += "| " + it.id + " | " + (by.empty() ? std::string{"(not accepted)"} : by) + " | " + (at == std::string::npos ? std::string{"-"} : std::to_string(std::atoi(accepted.c_str() + at + 10))) + " | " + checked + " |\n";
        if (by == "model") ++model; else if (by == "stub") ++stub; else if (by == "mock") ++mock;
        if (by == "model" || by == "stub" || by == "mock") ++leaves;
    }
    if (leaves == 0) md += "\nNo item was built by an agent.\n";
    else if (model == leaves) md += "\nEvery item was built by a model.\n";
    else md += "\n**" + std::to_string(model) + " of " + std::to_string(leaves) + " items were built by a model.** " + (stub ? std::to_string(stub) + " were written by the frontier STUB tier, which supplies the reference implementation: those passes say nothing about the model. " : std::string{}) +
               (mock ? std::to_string(mock) + " were written by the MOCK agent (reference templates, no model at all). " : std::string{}) + "\n";
    md += offMachine == 0 ? "\nNo prompt left this machine.\n"
                          : "\n**" + std::to_string(offMachine) + " item(s) were built by an engine whose prompts leave this machine.**\n";
    return md;
}

std::set<std::string> closure(const Plan& plan, const std::string& id)
{
    std::set<std::string> seen;
    std::vector<std::string> work{id};
    while (!work.empty()) {
        const WorkItem* it = plan.find(work.back());
        work.pop_back();
        if (!it) continue;
        for (const auto& d : it->deps) if (seen.insert(d).second) work.push_back(d);
    }
    return seen;
}



bool interfaceGap(const std::string& t)
{
    // Judge by the FIRST error only: after a syntax error the compiler reports undeclared names and missing members that are its own confusion, not a gap
    // between modules (seen on the first 35B run: an unterminated string literal followed by "was not declared in this scope").
    std::istringstream in(t);
    for (std::string line; std::getline(in, line);) {
        std::string low = line;
        std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (low.find("error") == std::string::npos && low.find("undefined reference") == std::string::npos) continue;
        for (const char* sig : {"does not provide an export named", "cannot import name", "undefined reference to", "is not a member of", "no member named", "was not declared in this scope",
                                "has no attribute", "is not a function", "is not exported", "no module named"})
            if (low.find(sig) != std::string::npos) return true;
        return false;
    }
    return false;
}

std::string importedNames(const fs::path& ws, const std::vector<std::string>& testFiles, const std::function<bool(std::string_view)>& pythonModule)
{
    static const std::regex js(R"(import\s*\{([^}]*)\}\s*from\s*['"]([^'"]+)['"])");
    static const std::regex py(R"(from\s+([\w.]+)\s+import\s+([\w, ]+))");
    std::string out;
    for (const auto& t : testFiles) {
        const std::string text = slurp(ws / t);
        for (std::sregex_iterator it(text.begin(), text.end(), js), end; it != end; ++it) {
            std::string names = (*it)[1].str();
            names.erase(std::remove_if(names.begin(), names.end(), [](char c) { return c == '\n' || c == '\r'; }), names.end());
            out += t + " imports {" + names + " } from " + (*it)[2].str() + "\n";
        }
        for (std::sregex_iterator it(text.begin(), text.end(), py), end; it != end; ++it)
            if (pythonModule ? pythonModule((*it)[1].str()) : (*it)[1].str().starts_with("calc")) out += t + " imports " + (*it)[2].str() + " from " + (*it)[1].str() + "\n";
    }
    return out;
}

std::optional<MendMatch> gateMend(const fs::path& dir, const fs::path& attemptDir, const WorkItem& item, const std::string& msg, const ContractOfFile& contract)
{
    std::vector<Mend> table = builtinMends();
    if (const std::string own = slurp(dir / "mends.json"); !own.empty()) { if (auto extra = parseMends(own)) table = mergedMends(std::move(table), *extra); else std::println("note: {} is ignored: {}", (dir / "mends.json").string(), extra.error()); }
    const auto leafOf = [](const std::string& n) { const auto c = n.find_last_of(":."); return c == std::string::npos ? n : n.substr(c + 1); };
    // Table order; the first mend whose pattern matches the first error AND whose requirement holds (two mends may share a pattern: an undefined
    // reference is a contract function, or a member the file's own class declares).
    std::optional<MendMatch> m;
    for (const Mend& candidate : table) {
        m = matchMend({candidate}, msg);
        if (!m) continue;
        bool holds = false;
        // The gate clips long output lines, and a long workspace path can cut the line INSIDE the name (`calc::ev`): a name that ends where the line
        // ends is a prefix, and it holds when exactly one candidate begins with it.
        const bool cut = m->error.size() >= m->symbol.size() && m->error.compare(m->error.size() - m->symbol.size(), m->symbol.size(), m->symbol) == 0;
        if (m->requires_ == "contract") {
            int candidates = 0;
            std::string full, file;
            for (const auto& f : item.files) for (const auto& c : undefinedContract(slurp(attemptDir / "out" / f), f, contract(f))) {   // only one the file does NOT define can be the missing one
                const std::string qualified = c.scope.empty() ? c.name : c.scope + "::" + c.name;
                if (m->symbol == qualified || m->symbol == c.name || (cut && (qualified.rfind(m->symbol, 0) == 0 || c.name.rfind(m->symbol, 0) == 0))) { ++candidates; full = qualified; file = f; }
            }
            if (candidates == 1) { holds = true; m->file = file; m->symbol = full; }
        } else if (m->requires_ == "declared") {
            const auto endsWith = [](const std::string& s, const std::string& tail) { return s == tail || (s.size() > tail.size() + 2 && s.compare(s.size() - tail.size() - 2, 2, "::") == 0 && s.compare(s.size() - tail.size(), tail.size(), tail) == 0); };
            for (const auto& f : item.files) for (const auto& member : undefinedMembers(slurp(attemptDir / "out" / f), f)) {
                const std::string full = (member.scope.empty() ? std::string{} : member.scope + "::") + member.qualified();
                if (holds || !(endsWith(full, m->symbol) || endsWith(m->symbol, member.qualified()) || (cut && full.rfind(m->symbol, 0) == 0))) continue;
                holds = true; m->file = f; m->symbol = full;
            }
        } else if (m->requires_ == "prototype") {
            for (const auto& f : item.files) if (!prototypeOf(slurp(attemptDir / "out" / f), leafOf(m->symbol)).empty()) { holds = true; m->file = f; }
        } else if (m->requires_ == "location" && m->line > 0) {
            for (const auto& f : item.files) if (m->file == f || (m->file.size() > f.size() && m->file.compare(m->file.size() - f.size() - 1, f.size() + 1, "/" + f) == 0)) { holds = true; m->file = f; }
        }
        if (holds) break;
        m.reset();
    }
    return m;
}

std::string suiteRatchet(const fs::path& dir, const std::string& itemId, const std::vector<std::string>& passed, bool keep)
{
    const fs::path suite = dir / "items" / itemId / "suite.txt";
    const auto names = [](const std::string& text) {
        std::set<std::string> out;
        std::istringstream in(text);
        for (std::string line; std::getline(in, line);) {
            while (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) out.insert(line);
        }
        return out;
    };
    std::set<std::string> ran;
    for (std::string name : passed) {   // a runner's own line ends are not part of a name
        while (!name.empty() && name.back() == '\r') name.pop_back();
        ran.insert(std::move(name));
    }
    const std::set<std::string> removed = names(slurp(dir / "items" / itemId / "suite-removals.txt"));
    std::string missing;
    for (const std::string& name : names(slurp(suite)))
        if (!ran.count(name) && !removed.count(name)) missing += (missing.empty() ? "" : "; ") + name;
    if (!missing.empty() || !keep) return missing;
    std::string kept;
    for (const std::string& name : ran) kept += name + "\n";
    writeFile(suite, kept);
    return {};
}

void publishAccepted(const Plan& plan, const WorkItem& item, int attempt, const fs::path& dir, int tests, int failing,
                     const std::vector<std::pair<std::string, std::string>>& extra)
{
    const fs::path attemptDir = dir / "items" / item.id / ("attempt-" + std::to_string(attempt));
    const bool coordinator = item.persona == "integrator";
    const bool revisionOnly = (plan.document == "shared" && !item.region.empty());
    const fs::path accDir = dir / "items" / item.id / "accepted";
    std::error_code ec;
    fs::remove_all(accDir, ec);
    if (coordinator || revisionOnly) fs::create_directories(accDir, ec); else copyTree(attemptDir / "out", accDir);
    // What the acceptance says about itself (GW26 item 1) plus content-addressed file provenance (traceability-f1.md)
    // and K3 revision-based acceptance (`{revision, region, document}`) for shared-document region items.
    const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    std::map<std::string, int> fileRevs;
    if (const std::string canvasMeta = slurp(attemptDir / "canvas.json"); !canvasMeta.empty()) {
        try {
            json::withObject(canvasMeta, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) {
                    if (json::keyOf(f) != "files") continue;
                    for (auto rf : f.value().get_object())
                        fileRevs[std::string{json::keyOf(rf)}] = static_cast<int>(rf.value().get_int64());
                }
            });
        } catch (const simdjson::simdjson_error&) {}
    }
    int maxRev = 0;
    for (const auto& [p, r] : fileRevs) maxRev = std::max(maxRev, r);
    json::Writer aw;
    aw.beginObject().kv("item", item.id).kv("attempt", attempt).kv("revision", maxRev).kv("acceptedAtMs", static_cast<std::int64_t>(nowMs))
        .kv("document", plan.document);
    if (!item.region.empty()) aw.kv("region", item.region);
    for (const auto& [key, value] : extra) aw.kv(key, value);
    aw.kv("gate", item.gate.kind).kv("tests", tests).kv("failing", failing).kv("minTests", item.gate.minTests)
        .key("testFiles").beginArray();
    for (const auto& t : item.gate.tests) aw.str(t);
    aw.endArray().kv("notChecked", item.gate.mustFailOnStub
        ? "that the implementation passes these tests (this is a tester's item)"
        : "the integrated whole: this item's own tests only, in a workspace of its accepted dependencies")
        .key("files").beginArray();
    if (!coordinator && !revisionOnly) {
        std::vector<std::string> accFiles;
        for (const auto& f : item.files) if (fs::is_regular_file(accDir / f, ec)) accFiles.push_back(f);
        std::sort(accFiles.begin(), accFiles.end());
        for (const auto& f : accFiles) {
            aw.beginObject().kv("path", f).kv("textId", sub0canvas::contentId(slurp(accDir / f)));
            if (auto itRev = fileRevs.find(f); itRev != fileRevs.end()) aw.kv("revision", itRev->second);
            aw.endObject();
        }
    }
    aw.endArray().endObject();
    writeFile(dir / "items" / item.id / "accepted.json", aw.take());
}

// ---- the shared gate ----------------------------------------------------------------------------------------------------------------
namespace {
std::set<std::string> failLines(const std::string& gateText)
{
    std::set<std::string> s;
    std::istringstream in(gateText);
    for (std::string l; std::getline(in, l);) if (l.rfind("FAIL ", 0) == 0) s.insert(l);
    return s;
}
}  // namespace

std::string runPrecheckFlow(const GateHooks& hooks, const std::vector<std::string>& args)
{
    const auto a = parseArgs(args);
    const fs::path dir = one(a, "workflow-dir", "");
    const std::string itemId = one(a, "item", "");
    const int attempt = std::atoi(one(a, "attempt", "1").c_str());
    auto plan = Plan::fromJson(slurp(dir / "plan.json"));
    if (!plan) return "cannot load plan: " + plan.error();
    if (!plan->find(itemId)) return "no item '" + itemId + "'";
    if (!hooks.precheck) return {};
    const fs::path attemptDir = dir / "items" / itemId / ("attempt-" + std::to_string(attempt));
    const fs::path files = one(a, "files-dir", (attemptDir / "out").string());
    if (!fs::exists(files)) return "there are no files to check";
    const fs::path ws = attemptDir / "ws-pre";
    std::error_code ec;
    fs::remove_all(ws, ec);
    writeScaffold(*plan, hooks.scaffold(), ws);
    for (const auto& dep : closure(*plan, itemId)) copyTree(dir / "items" / dep / "accepted", ws);
    copyTree(files, ws);
    const bool partial = one(a, "partial", "") == "1";
    ScopedRunStore gateStore(dir, itemId, attempt, true);
    std::string bad = partial && hooks.precheckPartial ? hooks.precheckPartial(files, ws) : hooks.precheck(files, ws);
    fs::remove_all(ws, ec);
    return bad;
}

int runGateFlow(const GateHooks& hooks, const std::vector<std::string>& args)
{
    const auto a = parseArgs(args);
    const fs::path dir = one(a, "workflow-dir", "");
    const std::string itemId = one(a, "item", "");
    const int attempt = std::atoi(one(a, "attempt", "1").c_str());
    auto plan = Plan::fromJson(slurp(dir / "plan.json"));
    if (!plan) { std::printf("GATE FAIL: cannot load plan: %s\n", plan.error().c_str()); return 1; }
    const WorkItem* item = plan->find(itemId);
    if (!item) { std::printf("GATE FAIL: no item '%s'\n", itemId.c_str()); return 1; }
    ScopedRunStore gateStore(dir, itemId, attempt, false);
    const fs::path attemptDir = dir / "items" / itemId / ("attempt-" + std::to_string(attempt));
    const fs::path out = attemptDir / "out";
    const fs::path mendFile = attemptDir / "mend.json";
    std::error_code mendEc;
    fs::remove(mendFile, mendEc);
    // The failing gate JOB's result (`result.json` in its run directory, which the shim carries into the exit record and so the journal): whether the
    // tests ran and how many failed, so the ladder can tell code that failed its tests from code that never reached them (a compile error, a missing
    // file); and the mend, when the mends table knows the first error. An agent's self-check (--no-publish) publishes nothing.
    std::string mendJson;
    int testsRun = -1, testsFailed = -1;
    const auto publishResult = [&] {
        const char* runDir = std::getenv("SUB0SQUAD_RUN_DIR");
        if (!runDir || !*runDir || !one(a, "no-publish", "").empty()) return;
        std::string r = "{";
        if (!mendJson.empty()) r += "\"mend\":" + mendJson + ",";
        r += std::string{"\"testsRan\":"} + (testsRun >= 0 ? "true" : "false");
        if (testsRun >= 0) r += ",\"tests\":" + std::to_string(testsRun) + ",\"failed\":" + std::to_string(testsFailed);
        writeFile(fs::path{runDir} / "result.json", r + "}\n");
    };
    // A failure the mends table knows (mends.hpp) is reported with the failure: `attempt-N/mend.json`, and as this job's result (which the journal carries),
    // so the engine can have the harness repair the cause instead of asking a model or the ladder. The table is the built-in one plus the workflow's own
    // `<workflow>/mends.json` (a mend of the same name replaces the built-in one). A requirement that does not hold means no mend.
    const auto reportMend = [&](const std::string& msg) {
        if (item->persona != "developer") return;
        const auto m = gateMend(dir, attemptDir, *item, msg, [&](const std::string& f) { return contractOf(findHarness(plan->harness), &*plan, f); });
        if (!m) return;
        mendJson = m->toJson();
        writeFile(mendFile, "{\"mend\":" + mendJson + "}\n");   // the job's result carries it too (publishResult, after this)
        std::printf("mend available: %s (%s) for %s\n", m->name.c_str(), m->action.c_str(), m->symbol.c_str());
    };
    // A fork that left a section unaccepted (catalogue row 75): its stub stands in the file, so that section is the FIRST cause of whatever fails here.
    // The gate says so first, answers exit 8, and reports no mend for an error about unused code (a consequence: the only caller is the missing section).
    const std::string unaccepted = item->persona == "developer" ? unacceptedSections(slurp(attemptDir / "fork.json")) : std::string{};
    const auto fail = [&](const std::string& why) {
        const std::string msg = "GATE FAIL: " + (unaccepted.empty() ? std::string{} : "FIRST CAUSE: never accepted: " + unaccepted + " (a stub stands in its place; errors about unused code below are consequences)\n") + why + "\n";
        writeFile(attemptDir / "gate.txt", msg);
        std::fputs(msg.c_str(), stdout);
        if (unaccepted.empty() || !isUnusedConsequence(firstErrorLine(msg))) reportMend(msg);
        else std::printf("no mend: the error is a consequence of the unaccepted section(s) %s\n", unaccepted.c_str());
        publishResult();
        if (one(a, "no-publish", "").empty()) {   // the gate JOB: why this attempt failed, in a few lines (an agent's self-check leaves that to the agent)
            const std::string first = firstErrorLine(msg);
            recordAttemptFailure(attemptDir, "gate", "gate", msg.substr(0, msg.find('\n')) + (first.empty() || msg.rfind(first, 0) == 0 ? std::string{} : "\n" + first));
        }
        return unaccepted.empty() ? 1 : 8;
    };

    const bool coordinator = item->persona == "integrator";  // writes nothing: its tests run over the merged outputs of its parts
    events::progress(0, 4, "allowlist");
    std::set<std::string> allowed(item->files.begin(), item->files.end());
    if (!coordinator && !fs::exists(out)) return fail("the agent wrote nothing");
    if (!coordinator) for (auto& e : fs::recursive_directory_iterator(out)) {
        if (!e.is_regular_file()) continue;
        const std::string rel = fs::relative(e.path(), out).generic_string();
        if (!allowed.count(rel)) return fail("'" + rel + "' is outside the item's editable files (" + item->files.front() + "...)");
    }
    if (!coordinator) for (const auto& f : item->files) if (!fs::exists(out / f) || fs::file_size(out / f) == 0) return fail("expected file '" + f + "' is missing or empty");

    const fs::path ws = attemptDir / "ws";
    std::error_code ec;
    fs::remove_all(ws, ec);
    writeScaffold(*plan, hooks.scaffold(), ws);
    for (const auto& dep : closure(*plan, itemId)) copyTree(dir / "items" / dep / "accepted", ws);
    if (!coordinator) copyTree(out, ws);

    const auto failWidely = [&](const std::string& why) {
        // An interface mismatch is not a bug in this one file: say which names the tests need, and exit 6 so the policy goes up a scope.
        if (!interfaceGap(why)) return fail(why);
        const std::string names = importedNames(ws, item->gate.tests);
        fail("INTERFACE MISMATCH: " + why + (names.empty() ? std::string{} : "The tests need these names from the module (provide exactly these, with these spellings):\n" + names));
        return 6;
    };
    events::progress(1, 4, "check");
    if (!coordinator && hooks.precheck) if (const std::string bad = hooks.precheck(out, ws); !bad.empty()) return failWidely(bad);
    for (const auto& t : item->gate.tests) if (!fs::exists(ws / t)) return fail("gate test file '" + t + "' does not exist in the workspace");

    events::progress(2, 4, "test");
    Tap tap;
    bool timedOut = false;
    if (const std::string bad = hooks.buildAndRun(ws, item->gate.tests, tap, timedOut); !bad.empty()) return failWidely(bad);
    if (timedOut) return fail("tests timed out");
    events::progress(3, 4, "judge");
    if (tap.tests < 0) return fail("the test runner produced no result");
    testsRun = tap.tests;
    testsFailed = tap.fail;
    if (tap.tests < item->gate.minTests)
        return failWidely("only " + std::to_string(tap.tests) + " test(s) ran, at least " + std::to_string(item->gate.minTests) + " are required\n" + tap.excerpt +
                    (tap.note.empty() ? std::string{} : "The runner reported (a test file that fails while loading counts as one failed test):\n" + tap.note));
    if (item->gate.mustFailOnStub) {
        // A tester's tests must be about something real: against the stubs most of them must fail.
        // SUB0SQUAD_TESTER_GATE=justified (off by default; docs/sessions/tester-gate.md): a test that rightly passes on the stub may stay when the line
        // above it says why, and at least half the tests still fail.
        const char* mode = std::getenv("SUB0SQUAD_TESTER_GATE");
        const bool justified = mode && std::string_view{mode} == "justified";
        std::vector<std::string> unexplained = tap.passed;
        if (justified) {
            std::string sources;
            for (const auto& t : item->gate.tests) sources += slurp(ws / t) + "\n";
            std::erase_if(unexplained, [&](const std::string& name) { return passOnStubExplained(sources, name); });
        }
        const bool excused = justified && unexplained.empty() && !tap.passed.empty() && tap.fail * 2 >= tap.tests;
        if (tap.fail * 10 < tap.tests * 7 && !excused) {
            // Name them, and say the other thing a tester may send: a refusal that is only a count leaves a worker to invent a rule or fail again.
            constexpr std::size_t kNamed = 12;
            std::string named;
            for (std::size_t i = 0; i < tap.passed.size() && i < kNamed; ++i) named += (i ? ", " : "") + tap.passed[i];
            if (tap.passed.size() > kNamed) named += " (and " + std::to_string(tap.passed.size() - kNamed) + " more)";
            return fail("only " + std::to_string(tap.fail) + " of " + std::to_string(tap.tests) + " tests fail against the stub: they do not exercise the contract" +
                        (named.empty() ? std::string{} : "\nThese pass against the stub, so they would pass with nothing implemented: " + named) +
                        (justified ? "\nA test that rightly passes on the stub may stay: write `passes on stub: <reason>` in a comment on the line above it. "
                                     "At least half the tests must still fail." : "") +
                        "\nWhere the contract gives no way to observe a fact, do not invent a rule so that a test fails: raise a CONCERN (missing) that says what a test would need.");
        }
        if (hooks.afterTesterJudged) if (const std::string bad = hooks.afterTesterJudged(GateContext{item, dir, attemptDir, out, ws, attempt}, tap); !bad.empty()) return fail(bad);
    } else if (tap.fail != 0) {
        const std::string failedText = std::to_string(tap.fail) + " of " + std::to_string(tap.tests) + " tests failed\n" + tap.excerpt + tap.note;
        if (interfaceGap(failedText)) return failWidely(failedText);
        // Every failure, unclipped, beside the verdict: the canvas's issues layer lists them all where gate.txt has room for six (Sub0Canvas docs/LAYERED_DOCUMENT.md).
        writeFile(attemptDir / "failures.txt", std::to_string(tap.fail) + " of " + std::to_string(tap.tests) + " tests failed\n" + tap.all);
        const int code = fail(std::to_string(tap.fail) + " of " + std::to_string(tap.tests) + " tests failed\n" + tap.excerpt);
        if (attempt > 1) {
            const auto now = failLines(slurp(attemptDir / "gate.txt"));
            const auto before = failLines(slurp(dir / "items" / itemId / ("attempt-" + std::to_string(attempt - 1)) / "gate.txt"));
            // The same few tests fail the same way after a repair: the tests are suspect. Not when the FILES are the same too (an attempt whose rounds were
            // undone ends on the best earlier state, catalogue row 70): the same failure of the same code says nothing new about the tests.
            bool sameFiles = true;
            for (const auto& f : item->files) if (slurp(out / f) != slurp(dir / "items" / itemId / ("attempt-" + std::to_string(attempt - 1)) / "out" / f)) sameFiles = false;
            if (!sameFiles && !now.empty() && now == before && tap.tests >= 5 && tap.fail * 100 <= tap.tests * 40) return 5;
            // 7: a STUCK near pass. The files are the previous attempt's, so its near pass is this one's: the repair changed nothing that stands.
            if (sameFiles && tap.tests >= 10 && tap.fail * 100 <= tap.tests * 15) return 7;
        }
        return tap.tests >= 10 && tap.fail * 100 <= tap.tests * 15 ? 3 : code;  // 3: a near pass, repaired rather than divided
    }
    const bool publish = one(a, "no-publish", "").empty();  // the optimiser judges attempts without touching the accepted outputs
    // The suite is a ratchet (docs/sessions/design-first.md 5.2 H1): a test name once accepted must pass again, unless `suite-removals.txt` records a decision.
    if (one(a, "ratchet", "") == "1" && !item->gate.mustFailOnStub)
        if (const std::string missing = suiteRatchet(dir, itemId, tap.passed, publish); !missing.empty()) return fail("test removed without a decision: " + missing);
    if (publish) publishAccepted(*plan, *item, attempt, dir, tap.tests, tap.fail);
    char passLine[200];
    std::snprintf(passLine, sizeof passLine, "GATE PASS: %s attempt %d (%d tests, %d failing against stubs where expected)\n", itemId.c_str(), attempt, tap.tests, tap.fail);
    writeFile(attemptDir / "gate.txt", passLine);
    if (publish) clearAttemptFailure(attemptDir);
    events::progress(4, 4, "accepted");
    std::fputs(passLine, stdout);
    return 0;
}

}  // namespace sub0squad::harnessutil
