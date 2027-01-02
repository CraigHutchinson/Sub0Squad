#include "ask_context.hpp"
#include "job_args.hpp"
#include "context_desk.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0squad/context_policy.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/supplied.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/validator.hpp"
#include "sub0squad/work_findings.hpp"

#include "sub0squad/canvas.hpp"
#include "sub0squad/workflow_status.hpp"
#include "sub0squad/brief_amend.hpp"
#include "sub0squad/composer.hpp"
#include "sub0squad/base_product.hpp"
#include "sub0squad/design.hpp"
#include "sub0squad/drive_report.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0canvas/canvas.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/judged_shots.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/triage.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/outline.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/planner.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/test_report.hpp"
#include "sub0squad/verdict.hpp"
#include "agent_impl.hpp"
#include "json_util.hpp"
#include "model_calls.hpp"
#include "text_util.hpp"
#include "file_util.hpp"
#include "view.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include <print>
#include <ranges>

namespace sub0squad {

namespace {

namespace fs = std::filesystem;
using std::chrono::milliseconds;
using std::chrono::seconds;


[[nodiscard]] bool safeRelPath(const std::string& rel)
{
    if (rel.empty() || rel.front() == '/' || rel.front() == '\\' || rel.find("..") != std::string::npos) return false;
    return true;
}

/// Select only L1 unit test files potentially affected by the edited source files (for fast intermediate ratchet checks).
[[nodiscard]] std::vector<std::string> selectAffectedL1(const std::vector<std::string>& l1List, const std::vector<PlanFile>& edits, const fs::path& project)
{
    std::vector<std::string> editedNames;
    for (const auto& e : edits) {
        if (e.path == "index.html" || e.path == "project-checks.json") return l1List;
        const fs::path p(e.path);
        editedNames.push_back(p.filename().string());
        editedNames.push_back(p.stem().string());
    }
    std::vector<std::string> affected;
    for (const auto& t : l1List) {
        const std::string tStem = fs::path(t).stem().string();
        bool hit = false;
        for (const auto& name : editedNames) {
            if (!name.empty() && tStem.find(name) != std::string::npos) { hit = true; break; }
        }
        if (!hit) {
            const std::string body = files::slurp(project / t);
            for (const auto& name : editedNames) {
                if (name.size() >= 4 && body.find(name) != std::string::npos) { hit = true; break; }
            }
        }
        if (hit) affected.push_back(t);
    }
    return affected.empty() ? l1List : affected;
}

/// The one walk of the product tree: every regular file but the run's own scratch and installed packages, by its path in the product.
template <class Fn>
void forProductFiles(const fs::path& project, Fn&& fn)
{
    std::error_code ec;
    for (fs::recursive_directory_iterator it(project, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const std::string rel = fs::relative(it->path(), project, ec).generic_string();
        if (rel.starts_with(".") || rel.starts_with("node_modules/") || rel.starts_with("vendor/")) continue;
        fn(rel, it->path());
    }
}

[[nodiscard]] std::vector<std::string> listTests(const fs::path& project, const std::string& suffix)
{
    std::vector<std::string> out;
    if (!suffix.empty()) forProductFiles(project, [&](const std::string& rel, const fs::path&) { if (rel.ends_with(suffix)) out.push_back(rel); });
    std::ranges::sort(out);
    return out;
}

[[nodiscard]] std::map<std::string, std::string> readProductSources(const fs::path& project, const std::string& testSuffix)
{
    std::map<std::string, std::string> out;
    forProductFiles(project, [&](const std::string& rel, const fs::path& path) {
        if (rel == "standalone.html" || rel.starts_with("tests/helpers/") || (!testSuffix.empty() && rel.ends_with(testSuffix))) return;
        const std::string ext = path.extension().string();
        if (ext == ".js" || ext == ".mjs" || ext == ".html" || ext == ".css" || ext == ".py" || ext == ".cpp" || ext == ".hpp" || ext == ".h" || ext == ".c")
            out[rel] = files::slurp(path);
    });
    return out;
}

/// Every text file of the product a repair reply may name (the unit tests too, so a refusal says which file it was).
[[nodiscard]] std::map<std::string, std::string> readRepairFiles(const fs::path& project)
{
    std::map<std::string, std::string> out;
    forProductFiles(project, [&](const std::string& rel, const fs::path& path) {
        std::error_code ec;
        if (fs::file_size(path, ec) <= 1024 * 1024 && path.extension() != ".png") out[rel] = files::slurp(path);
    });
    return out;
}

[[nodiscard]] std::string formatFailureSummary(const RunReport& report)
{
    std::ostringstream os;
    os << report.leafFailed() << " of " << report.leafCount() << " tests failed";
    if (!report.complete) os << " (incomplete run)";
    os << "\n";
    for (const auto& e : report.loadErrors) os << "- LOAD ERROR: " << e.file << ": " << e.message << "\n";
    for (const auto& e : report.buildErrors) os << "- BUILD ERROR: " << e.file << ": " << e.message << "\n";
    int shown = 0;
    for (const auto* t : report.leaves()) {
        if (t->outcome != TestOutcome::failed) continue;
        if (++shown > 25) break;
        os << "- FAIL: " << t->name;
        if (!t->file.empty()) os << " (" << t->file << (t->line > 0 ? ":" + std::to_string(t->line) : std::string{}) << ")";
        if (!t->message.empty()) os << "\n  " << t->message;
        os << "\n";
    }
    if (shown == 0 && !report.note.empty()) {
        os << report.note.substr(0, std::min<std::size_t>(report.note.size(), 2500)) << "\n";
    }
    return os.str();
}

/// An enhancement's integration builds the product again from the items, which hold none of what validation wrote: the journeys and system tests of the
/// version that had passed (`validated-product`) are laid over a product that lacks them. True when there are such checks.
[[nodiscard]] bool carryValidatedChecks(const fs::path& workflowDir)
{
    const fs::path project = WorkflowLayout{workflowDir}.productDir();
    bool held = false;
    std::error_code ec;
    forProductFiles(workflowDir / "validated-product", [&](const std::string& rel, const fs::path& path) {
        if (rel != artefact::projectChecks.file && !(rel.starts_with("tests/") && isCheckFile(rel))) return;
        held = true;
        if (fs::exists(project / rel, ec)) return;
        const std::string text = files::slurp(path);
        files::writeFile(project / rel, text);
        if (rel == artefact::projectChecks.file && !keepArtefact(workflowDir, artefact::projectChecks, {}, text, "validator"))
            std::println(stderr, "llm-validate: could not record carried project-checks.json");
    });
    return held;
}

constexpr std::string_view kDeficienciesBegin = "<!-- sub0squad:validation-deficiencies -->";
constexpr std::string_view kDeficienciesEnd = "<!-- /sub0squad:validation-deficiencies -->";

/// Appends or replaces the validation deficiencies section in `report.md` (same marker pattern as `withEnhancementSection`).
[[nodiscard]] std::string withValidationDeficienciesSection(const std::string& report, const std::vector<std::string>& deficiencies)
{
    std::string out = report;
    const auto from = out.find(kDeficienciesBegin);
    if (from != std::string::npos) {
        const auto to = out.find(kDeficienciesEnd, from);
        std::size_t end = to == std::string::npos ? out.size() : to + kDeficienciesEnd.size();
        if (end < out.size() && out[end] == '\n') ++end;
        out.erase(from, end - from);
    }
    if (deficiencies.empty()) return out;
    if (!out.empty() && out.back() != '\n') out += '\n';
    out += std::string{kDeficienciesBegin} + "\n## Validation deficiencies\n\n";
    for (const std::string& d : deficiencies) out += "- " + d + "\n";
    out += std::string{kDeficienciesEnd} + "\n";
    return out;
}

struct VisualReviewOutcome
{
    bool ran = false;
    bool passed = true;
    std::string notRun;      // why screenshots that exist were not reviewed
    int severityScore = 0;   // blocking = 3, major = 1 so visual progress (blocking -> major -> pass) ratchets forward
    std::string findings;

    [[nodiscard]] std::string_view word() const { return ran ? (passed ? "PASS" : "FAIL") : notRun.empty() ? "no screenshots" : "NOT REVIEWED"; }
};

[[nodiscard]] std::string_view trimLeft(std::string_view s)
{
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    return s;
}

[[nodiscard]] bool isCommentOrImportLine(std::string_view trimmed)
{
    if (trimmed.empty()) return true;
    if (trimmed.starts_with("//") || trimmed.starts_with('#') || trimmed.starts_with("/*") || trimmed.starts_with('*')) return true;
    if (trimmed.starts_with("import ") || trimmed.starts_with("import{") || trimmed.starts_with("from ")) return true;
    if ((trimmed.starts_with("const ") || trimmed.starts_with("let ") || trimmed.starts_with("var ")) && trimmed.contains("require(")) return true;
    return false;
}

/// Whether `trimmed` opens a test case (`test(`, `it(`, `def test_`, `TEST_CASE(`, `TEST(`).
[[nodiscard]] bool isTestHeaderLine(std::string_view trimmed)
{
    if (isCommentOrImportLine(trimmed)) return false;
    if (trimmed.starts_with("await ")) trimmed = trimLeft(trimmed.substr(6));
    if (trimmed.starts_with("async ")) trimmed = trimLeft(trimmed.substr(6));
    static constexpr std::string_view kHeads[] = {"test(", "test.only(", "test.skip(", "it(", "def test_", "TEST_CASE(", "TEST("};
    return std::ranges::any_of(kHeads, [&](std::string_view head) { return trimmed.starts_with(head); });
}

/// How many real assertion calls appear on a non-import, non-comment line (outside string literals and trailing comments).
[[nodiscard]] std::size_t lineAssertionCount(std::string_view trimmed)
{
    if (isCommentOrImportLine(trimmed)) return 0;
    static constexpr std::string_view kStems[] = {"assert.", "assert(", "assert ", "expect(", "CHECK(", "CHECK_", "REQUIRE(", "REQUIRE_", "self.assert"};
    std::size_t n = 0;
    bool inS = false, inD = false, inB = false;
    for (std::size_t i = 0; i < trimmed.size(); ++i) {
        const char c = trimmed[i];
        if ((inS || inD || inB) && c == '\\') { ++i; continue; }
        if (!inD && !inB && c == '\'') { inS = !inS; continue; }
        if (!inS && !inB && c == '"') { inD = !inD; continue; }
        if (!inS && !inD && c == '`') { inB = !inB; continue; }
        if (inS || inD || inB) continue;
        if (c == '/' && i + 1 < trimmed.size() && trimmed[i + 1] == '/') break;
        const bool boundary = i == 0 || (!std::isalnum(static_cast<unsigned char>(trimmed[i - 1])) && trimmed[i - 1] != '_' && trimmed[i - 1] != '.');
        if (!boundary) continue;
        const std::string_view rest = trimmed.substr(i);
        for (const std::string_view stem : kStems) {
            if (rest.starts_with(stem)) {
                ++n;
                i += stem.size() - 1;
                break;
            }
        }
    }
    return n;
}

struct TestFileChecks
{
    std::size_t tests = 0;
    std::size_t assertions = 0;
    std::size_t preambleAssertions = 0;
    std::size_t perTestTotal = 0;
    std::vector<std::pair<std::string, std::size_t>> perTest;
};

[[nodiscard]] TestFileChecks scanTestFile(std::string_view text)
{
    TestFileChecks out;
    std::istringstream in{std::string{text}};
    for (std::string line; std::getline(in, line);) {
        const std::string_view trimmed = trimLeft(line);
        if (isTestHeaderLine(trimmed)) {
            ++out.tests;
            out.perTest.emplace_back(std::string{trimmed}, 0);
        }
        const std::size_t a = lineAssertionCount(trimmed);
        out.assertions += a;
        if (out.perTest.empty()) out.preambleAssertions += a;
        else { out.perTest.back().second += a; out.perTestTotal += a; }
    }
    return out;
}

/// Every test case of `before` stays in `after`, and no test case (or helper preamble) that held assertions is emptied.
[[nodiscard]] bool keepsAllTestsNonEmpty(std::string_view before, std::string_view after)
{
    const TestFileChecks was = scanTestFile(before), now = scanTestFile(after);
    if (now.tests < was.tests) return false;
    if (was.assertions > 0 && now.assertions == 0) return false;
    if (was.preambleAssertions > 0 && now.preambleAssertions == 0 && now.perTestTotal <= was.perTestTotal) return false;
    if (was.tests > 0 && now.tests == was.tests) {
        for (std::size_t i = 0; i < was.perTest.size(); ++i)
            if (was.perTest[i].second > 0 && now.perTest[i].second == 0) return false;
    } else if (was.tests > 0 && now.tests > was.tests) {
        const auto countEmpty = [](const TestFileChecks& f) {
            return std::ranges::count_if(f.perTest, [](const auto& p) { return p.second == 0; });
        };
        if (countEmpty(now) > countEmpty(was)) return false;
        for (const auto& [header, count] : was.perTest) {
            if (count == 0) continue;
            const auto match = std::ranges::find(now.perTest, header, &std::pair<std::string, std::size_t>::first);
            if (match != now.perTest.end() && match->second == 0) return false;
        }
    }
    return true;
}

/// DOM selection APIs HTML5 forbids on non-text `<input>` types (e.g. `type="number"`), where `selectionStart`/`selectionEnd` always return `null`
/// and `setSelectionRange`/`setRangeText` throw `InvalidStateError`.
[[nodiscard]] bool namesImpossibleDomSelectionApi(std::string_view text)
{
    static constexpr std::string_view kApis[] = {"selectionStart", "selectionEnd", "selectionDirection", "setSelectionRange", "setRangeText"};
    return std::ranges::any_of(kApis, [&](std::string_view api) { return text.contains(api); });
}

/// Extract each assertion statement (joining multi-line calls until parentheses balance) as trimmed text.
[[nodiscard]] std::vector<std::string> assertionStatements(std::string_view text)
{
    std::vector<std::string> out;
    std::istringstream in{std::string{text}};
    std::string current;
    int depth = 0;
    const auto updateDepth = [](std::string_view s, int d) {
        bool inS = false, inD = false, inB = false;
        for (std::size_t i = 0; i < s.size(); ++i) {
            const char c = s[i];
            if ((inS || inD || inB) && c == '\\') { ++i; continue; }
            if (!inD && !inB && c == '\'') inS = !inS;
            else if (!inS && !inB && c == '"') inD = !inD;
            else if (!inS && !inD && c == '`') inB = !inB;
            else if (!inS && !inD && !inB) {
                if (c == '/' && i + 1 < s.size() && s[i + 1] == '/') break;
                if (c == '(') ++d;
                else if (c == ')') d = std::max(0, d - 1);
            }
        }
        return d;
    };
    for (std::string line; std::getline(in, line);) {
        const std::string_view trimmed = trimLeft(line);
        if (!current.empty()) {
            current += ' ';
            current += trimmed;
            depth = updateDepth(trimmed, depth);
            if (depth == 0) { out.push_back(std::move(current)); current.clear(); }
            continue;
        }
        const std::size_t count = lineAssertionCount(trimmed);
        if (count == 0) continue;
        depth = updateDepth(trimmed, 0);
        if (depth > 0) current = std::string{trimmed};
        else for (std::size_t k = 0; k < count; ++k) out.emplace_back(trimmed);
    }
    if (!current.empty()) out.push_back(std::move(current));
    return out;
}

/// Whether every net assertion drop between `before` and `after` (in a `sys-*` test file) is explained by removing impossible DOM selection API checks
/// (e.g. `selectionStart`/`selectionEnd` on `<input type="number">`), without dropping any other assertion.
[[nodiscard]] bool onlyImpossibleAssertionsRemoved(std::string_view before, std::string_view after)
{
    std::vector<std::string> gone = assertionStatements(before), come = assertionStatements(after);
    std::erase_if(gone, [&](const std::string& stmt) {
        const auto same = std::ranges::find(come, stmt);
        if (same == come.end()) return false;
        come.erase(same);
        return true;
    });
    if (gone.size() <= come.size()) return true;   // no net real assertions dropped (only comments/strings/imports changed)

    std::vector<std::string> beforeLines, afterLines;
    {
        std::istringstream b{std::string{before}}, a{std::string{after}};
        for (std::string l; std::getline(b, l);) beforeLines.emplace_back(trimLeft(l));
        for (std::string l; std::getline(a, l);) afterLines.emplace_back(trimLeft(l));
    }
    std::erase_if(beforeLines, [&](const std::string& line) {
        const auto same = std::ranges::find(afterLines, line);
        if (same == afterLines.end()) return false;
        afterLines.erase(same);
        return true;
    });
    std::set<std::string> boundNames;
    static const std::regex bindingRe(R"(\b([A-Za-z_$][\w$]*)\s*[:=]\s*[^,;]*\b(?:selectionStart|selectionEnd|selectionDirection|setSelectionRange|setRangeText)\b)");
    for (const std::string& line : beforeLines) {
        if (!namesImpossibleDomSelectionApi(line)) continue;
        for (std::sregex_iterator it(line.begin(), line.end(), bindingRe), end; it != end; ++it)
            boundNames.insert((*it)[1].str());
    }
    const auto referencesBound = [&](std::string_view stmt) {
        for (const std::string& name : boundNames) {
            for (auto at = stmt.find(name); at != std::string_view::npos; at = stmt.find(name, at + name.size())) {
                const bool leftOk = at == 0 || (!std::isalnum(static_cast<unsigned char>(stmt[at - 1])) && stmt[at - 1] != '_');
                const bool rightOk = at + name.size() == stmt.size() || (!std::isalnum(static_cast<unsigned char>(stmt[at + name.size()])) && stmt[at + name.size()] != '_');
                if (leftOk && rightOk) return true;
            }
        }
        return false;
    };

    std::size_t unexplained = 0;
    for (const std::string& stmt : gone)
        if (!namesImpossibleDomSelectionApi(stmt) && !referencesBound(stmt)) ++unexplained;
    return unexplained <= come.size();
}

[[nodiscard]] RepairEdits applyRepairReplyImpl(const std::string& reply, const std::map<std::string, std::string>& files,
                                               const std::set<std::string>& protectedFiles, Surface::Kind surface, bool judgingChecks)
{
    RepairEdits out;
    const sub0canvas::CanvasReply parsed = sub0canvas::parseCanvasReply(reply, {}, files);
    if (!parsed.error.empty()) {
        out.hasEdits = true;
        out.problems.push_back(parsed.error);
        return out;
    }
    out.hasEdits = parsed.hasEdits();
    if (!out.hasEdits) return out;
    sub0canvas::Canvas canvas;
    std::set<std::string> allowed;
    for (const auto& [path, text] : files) {
        canvas.addFile(path, text);
        if (!protectedFiles.contains(path)) allowed.insert(path);
    }
    for (const auto& [path, text] : parsed.wholeFiles)
        if (safeRelPath(path) && !protectedFiles.contains(path)) allowed.insert(path);   // a new file is written whole
    const auto applied = sub0canvas::applyReply(canvas, parsed, {allowed, "validator", true});
    if (!applied) {
        out.problems.push_back(applied.error());
        return out;
    }
    out.problems = applied->skipped;
    for (const auto& [path, text] : canvas.files()) {
        const auto before = files.find(path);
        if (before != files.end() && before->second == text) continue;
        if (path == "project-checks.json") {   // a step the drive cannot read is refused as it is written, not found when it is driven
            const auto held = before == files.end() ? std::vector<std::string>{} : readableChecks(before->second, surface).refused;
            std::string unread;
            for (const std::string& why : readableChecks(text, surface).refused)
                if (!std::ranges::contains(held, why)) unread += (unread.empty() ? "" : "; ") + why;
            if (!unread.empty()) {
                out.problems.push_back(path + ": refused, the drive cannot read " + unread);
                continue;
            }
        }
        // A wrong check is corrected, never emptied: a repair that leaves a check file covering less, or with less to fail, is refused.
        if (path == "project-checks.json" && before != files.end())
            if (const auto dropped = droppedCoverage(before->second, text); !dropped.empty()) {
                std::string named;
                for (const auto& key : dropped) named += (named.empty() ? "" : ", ") + key;
                out.problems.push_back(path + ": refused, no journey would cover " + named + " any more; a journey the runner cannot read is corrected in its form, never removed");
                continue;
            }
        // A journey's actions are the state it checks its covers in: a correction changes a selector, a typed text, a wait or the expectation, never what a
        // person does first (calc-haiku-8: "empty on load" became "after typing 6 and 3 and pressing plus", and o8 still read proved).
        if (path == "project-checks.json" && before != files.end())
            if (const auto rewritten = rewrittenJourneys(before->second, text); !rewritten.empty()) {
                std::string named;
                for (const auto& id : rewritten) named += (named.empty() ? "" : ", ") + id;
                out.problems.push_back(path + ": refused, it changes what a person does in " + named +
                                       ", so the journey would check another state than the one it covers; correct a selector, a typed text, a wait or the expectation");
                continue;
            }
        if (isCheckFile(path) && before != files.end()) {
            const bool isSysTest = path != "project-checks.json";
            const bool droppedTestsOrEmptied = isSysTest && !keepsAllTestsNonEmpty(before->second, text);
            const bool droppedCount = checkCount(text) < checkCount(before->second) &&
                                      (!isSysTest || (!judgingChecks && !onlyImpossibleAssertionsRemoved(before->second, text)));
            if (droppedTestsOrEmptied || droppedCount) {
                out.problems.push_back(path + ": refused, it removes assertions or expectations; correct the wrong value and keep every check");
                continue;
            }
        }
        out.changed.emplace(path, text);
    }
    return out;
}

}  // namespace

std::vector<RankedSource> rankSources(const std::map<std::string, std::string>& sources, const std::string& hint)
{
    // Who imports whom, by file name: `from './x.js'`, `import('./x')`, `<script src=x.js>`, `#include "x.hpp"`, Python `import x` / `from a.x import`.
    static const std::regex imported(R"((?:\bfrom\s+['"]|\bimport\s*\(?\s*['"]|\bsrc\s*=\s*['"]|#include\s+"|^\s*(?:from|import)\s+)([\w./-]+))", std::regex::multiline);
    const auto stemOf = [](const std::string& path) {
        std::string name = fs::path(path).filename().string();
        return name.substr(0, name.rfind('.'));
    };
    std::map<std::string, std::set<std::string>> uses, usedBy;
    for (const auto& [path, body] : sources)
        for (std::sregex_iterator it(body.begin(), body.end(), imported), end; it != end; ++it) {
            std::string named = (*it)[1].str();
            if (named.find('/') == std::string::npos && named.find('.') != std::string::npos && !named.contains(".js") && !named.contains(".h") && !named.contains(".m"))
                named = named.substr(named.rfind('.') + 1);   // a Python module path
            const std::string stem = stemOf(named);
            for (const auto& [other, ignored] : sources)
                if (other != path && stemOf(other) == stem) {
                    uses[path].insert(other);
                    usedBy[other].insert(path);
                }
        }
    const auto named = [&](const std::string& path) {
        return !hint.empty() && (hint.find(path) != std::string::npos || hint.find(fs::path(path).filename().string()) != std::string::npos);
    };
    std::vector<RankedSource> out;
    for (const auto& [path, body] : sources) {
        RankedSource one{path, body, 0, false};
        const bool entry = usedBy[path].empty() && !uses[path].empty();   // nobody imports it and it imports others: where the program starts
        const auto besideNamed = [&](const std::set<std::string>& others) { return std::ranges::any_of(others, named); };
        const bool near = besideNamed(uses[path]) || besideNamed(usedBy[path]);
        one.score = (named(path) ? 1000 : 0) + (near ? 200 : 0) + (entry ? 100 : 0) + static_cast<int>(usedBy[path].size());
        one.focused = named(path) || entry;
        out.push_back(std::move(one));
    }
    std::ranges::stable_sort(out, std::greater<>{}, &RankedSource::score);
    return out;
}

std::vector<DesignModule> modulesBuilt(const DesignProjection& design, const Plan& plan)
{
    std::vector<DesignModule> out = design.modules;
    for (const WorkItem& item : plan.items) {
        if (!item.id.starts_with("dev-") || item.id.contains('.')) continue;   // a dot: a part of an item that was divided, whose module is there
        const std::string slug = item.id.substr(4);
        if (std::ranges::contains(design.modules, slug, [](const DesignModule& m) { return moduleSlug(m.id); })) continue;
        const auto designed = std::ranges::find(design.divided, slug, [](const DesignModule& m) { return moduleSlug(m.id); });
        DesignModule added;
        if (designed != design.divided.end()) added = *designed;
        else added.id = slug;
        for (const std::string& line : item.card.acceptance) {
            if (!std::ranges::contains(added.observable, line)) added.observable.push_back(line);
            added.covers += (added.covers.empty() ? "" : " ") + line;
        }
        added.covers += " " + item.card.contract;
        out.push_back(std::move(added));
    }
    return out;
}

std::string obligationTable(const std::vector<Obligation>& obligations, const std::vector<DesignModule>& modules)
{
    if (obligations.empty()) return {};
    std::string out = "## Obligations\n\n| id | obligation | met by |\n|---|---|---|\n";
    for (const Obligation& o : obligations) {
        std::string owners;
        for (const DesignModule& module : modules)
            if (std::ranges::contains(coveredIds(module.covers), o.id)) owners += (owners.empty() ? "" : ", ") + module.id;
        out += std::format("| {} | {} | {} |\n", o.id, o.text, owners.empty() ? "no module" : owners);
    }
    return out + "\n";
}

std::vector<std::pair<std::string, std::string>> collectDriveImages(const fs::path& project)
{
    std::vector<std::pair<std::string, std::string>> out;
    std::error_code ec;
    const auto addPng = [&](const fs::path& p) {
        if (!fs::is_regular_file(p, ec)) return;
        const std::string uri = encodeImageDataUri(p);
        if (!uri.empty()) out.emplace_back(p.filename().string(), uri);
    };
    addPng(project / "drive.png");
    std::vector<fs::path> extras;
    for (fs::directory_iterator it(project, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string fn = it->path().filename().string();
        if (fn.starts_with("drive-") && fn.ends_with(".png")) extras.push_back(it->path());
    }
    std::ranges::sort(extras);
    for (const fs::path& p : extras) addPng(p);   // every journey's shot: a review shown four of fifteen said PASS for what it never saw (calc-haiku-9)
    return out;
}

std::string shotMoment(std::string_view file, std::string_view noun)
{
    if (file == "drive.png") return "the " + std::string{noun} + " as the whole drive left it, after its last step (not its first state)";
    if (file.starts_with("drive-view.") && (file.ends_with(".dark.png") || file.ends_with(".narrow.png"))) {
        const std::string state = file.contains(".error.") ? "a state showing an error" : "the state";
        const std::string_view seen = file.ends_with(".dark.png") ? "in the dark colour scheme" : "in a window 360 px wide";
        return state + " that drive.txt's `views:` line names, " + std::string{seen};
    }
    if (file.starts_with("drive-") && file.ends_with(".png")) return "journey or step `" + std::string{file.substr(6, file.size() - 10)} + "`, when it ended";
    return "a screenshot";
}

std::string productSources(const std::map<std::string, std::string>& sources, const std::string& hint, std::size_t room, double charsPerToken)
{
    const agent::TokenScale scale{charsPerToken, false};
    std::size_t whole = 0;
    for (const auto& [path, body] : sources) whole += scale.tokens(body);
    const auto block = [](const std::string& path, const std::string& text, const char* how) {
        return "=== FILE: " + path + how + " ===\n" + text + (text.empty() || text.back() == '\n' ? "" : "\n") + "=== END FILE ===\n\n";
    };
    std::string out;
    if (whole <= room) {
        for (const auto& [path, body] : sources) out += block(path, body, "");
        return out;
    }
    agent::ViewInput input;
    input.attempt = sources;
    for (const RankedSource& ranked : rankSources(sources, hint)) (ranked.focused ? input.own : input.nearest).push_back(ranked.path);
    if (input.own.empty() && !input.nearest.empty()) input.own = {input.nearest.front()};
    const agent::RenderedView view = agent::renderView(input, {hint, {}}, {room / 2, room, scale});
    for (const auto& [path, rows] : view.own) out += block(path, rows, " (view)");   // by path, whatever their rank: the prompt cache shares it
    if (!view.context.empty()) out += "=== PROJECT (the other source files; READ any of it) ===\n" + view.context + "=== END PROJECT ===\n\n";
    return out;
}

RepairEdits applyRepairReply(const std::string& reply, const std::map<std::string, std::string>& files, const std::set<std::string>& protectedFiles,
                             Surface::Kind surface)
{
    return applyRepairReplyImpl(reply, files, protectedFiles, surface, false);
}

bool isCheckFile(const std::string& path)
{
    return path == "project-checks.json" || std::filesystem::path(path).filename().string().starts_with("sys-");
}

std::size_t checkCount(std::string_view text)
{
    // What a check file holds that can fail: assertions in a test file, expectations in a project-checks file.
    static constexpr std::string_view kMarks[] = {"assert", "expect(", "CHECK", "REQUIRE", "test(", "\"domTextContains\"", "\"domTextIs\"", "\"focused\"", "\"mustShow\"", "\"mustHide\"", "\"canvas", "\"maxErrors\""};
    std::size_t n = 0;
    for (const std::string_view mark : kMarks)
        for (auto at = text.find(mark); at != std::string_view::npos; at = text.find(mark, at + mark.size())) ++n;
    return n;
}

namespace {

/// One journey of a checks file as written, with its id and what it covers (`checksCoverage`).
struct CheckJourney
{
    std::string raw, id;
    std::set<std::string> covers;
    std::vector<std::string> steps;     ///< each step as written
    std::vector<std::string> actions;   ///< what a person does, in order: each step's `action` but `wait` and `screenshot`, which do nothing to the page
};

/// The journeys of a checks file, in order, and each other top-level field as written; nullopt when the text is not a JSON object.
struct ChecksFile
{
    std::vector<std::pair<std::string, std::string>> fields;   ///< key and raw value, `journeys` left out
    std::vector<CheckJourney> journeys;
};

[[nodiscard]] std::optional<ChecksFile> readChecks(std::string_view text)
{
    ChecksFile out;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                const std::string key{json::keyOf(field)};
                simdjson::ondemand::value value = field.value();
                if (key != "journeys") {
                    out.fields.emplace_back(key, std::string{value.raw_json().value()});
                    continue;
                }
                simdjson::ondemand::array list;
                if (value.get_array().get(list)) continue;   // not a list: nothing a runner drives
                for (auto element : list) {
                    simdjson::ondemand::value journey = element.value();
                    out.journeys.push_back({std::string{journey.raw_json().value()}, {}, {}, {}, {}});
                }
            }
        });
        for (CheckJourney& journey : out.journeys) {
            try {
                json::withObject(journey.raw, [&](simdjson::ondemand::object& obj) {
                    for (auto field : obj) {
                        const std::string_view key = json::keyOf(field);
                        simdjson::ondemand::value value = field.value();
                        std::string_view s;
                        if (key == "id" && !value.get_string().get(s)) journey.id = s;
                        else if (key == "covers") {
                            simdjson::ondemand::array ids;
                            if (value.get_array().get(ids)) continue;
                            for (auto one : ids)
                                if (!one.get_string().get(s) && !s.empty()) journey.covers.emplace(s);
                        }
                        else if (key == "steps") {
                            simdjson::ondemand::array steps;
                            if (value.get_array().get(steps)) continue;
                            for (auto element : steps) {
                                simdjson::ondemand::value step = element.value();
                                journey.steps.emplace_back(std::string_view{step.raw_json().value()});
                                simdjson::dom::parser parser;
                                std::string_view action;
                                if (parser.parse(journey.steps.back())["action"].get_string().get(action)) {
                                    journey.actions.emplace_back("?");   // a step of another shape is a step all the same
                                    continue;
                                }
                                if (action != "wait" && action != "screenshot") journey.actions.emplace_back(action);
                            }
                        }
                    }
                });
            } catch (const simdjson::simdjson_error&) {}   // a journey that is not an object covers nothing
            if (journey.covers.empty() && !journey.id.empty()) journey.covers.insert("journey:" + journey.id);
        }
    } catch (const simdjson::simdjson_error&) { return std::nullopt; }
    return out;
}

[[nodiscard]] std::string writeChecks(const ChecksFile& checks, const std::vector<std::string>& journeys)
{
    json::Writer w;
    w.beginObject();
    for (const auto& [key, raw] : checks.fields) w.kvRaw(key, raw);
    w.key("journeys").beginArray();
    for (const std::string& raw : journeys) w.raw(raw);
    w.endArray().endObject();
    return w.take();
}

/// Why the page drive cannot press `chord` (or `hold` it, which takes one key); empty when it can. The names are those of the browser helper's `page.press`.
[[nodiscard]] std::string keyFault(std::string_view chord, bool single)
{
    static const std::set<std::string_view> modifiers{"Alt", "Control", "Ctrl", "Meta", "Cmd", "Command", "Option", "Shift"};
    static const std::set<std::string_view> named{"Enter", "Escape", "Esc", "Backspace", "Tab", "Delete", "Del", "ArrowLeft", "ArrowUp", "ArrowRight", "ArrowDown",
                                                  "Left", "Up", "Right", "Down", "Home", "End", "Insert", "PageUp", "PageDown", "Space"};
    const auto isKey = [&](std::string_view key) {
        const bool function = key.size() > 1 && key.front() == 'F' && (key.size() == 2 ? key[1] >= '1' && key[1] <= '9' : key.size() == 3 && key[1] == '1' && key[2] >= '0' && key[2] <= '2');
        const auto characters = std::ranges::count_if(key, [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; });   // UTF-8 lead bytes
        return characters == 1 || function || named.contains(key) || modifiers.contains(key);
    };
    std::size_t from = 0;
    for (std::size_t plus = chord.find('+'); !single && plus != std::string_view::npos && plus + 1 < chord.size(); plus = chord.find('+', from)) {
        if (!modifiers.contains(chord.substr(from, plus - from))) return std::format("`{}` holds no key that is held with another (Control, Shift, Alt, Meta)", chord);
        from = plus + 1;
    }
    const std::string_view key = chord.substr(from);
    return isKey(key) ? std::string{} : std::format("`{}` is no {}: one character, F1 to F12, Enter, Escape, Tab, Space, ArrowUp and the like", key, single ? "one key" : "key");
}

/// The `visualRubric` of the project checks `text`, as written; "" when they have none.
[[nodiscard]] std::string visualRubric(std::string_view text)
{
    const auto checks = readChecks(text);
    if (!checks) return {};
    const auto rubric = std::ranges::find(checks->fields, "visualRubric", &std::pair<std::string, std::string>::first);
    return rubric == checks->fields.end() ? std::string{} : rubric->second;
}

/// Why the drive of `surface` cannot read the step `raw`; empty when it can.
[[nodiscard]] std::string stepFault(const std::string& raw, Surface::Kind surface)
{
    simdjson::dom::parser parser;
    simdjson::dom::object step;
    std::string_view name;
    if (parser.parse(raw).get_object().get(step) || step["action"].get_string().get(name)) return "it is not an object with an `action`";
    const auto& actions = journeyActions(surface);
    const auto action = std::ranges::find(actions, name, &JourneyAction::name);
    if (action == actions.end()) return std::format("there is no action `{}`", name);
    for (const auto& [names, shape] : action->needs) {
        bool held = false;
        for (const auto part : std::views::split(names, '|')) {
            simdjson::dom::element value;
            if (step[std::string_view{part.begin(), part.end()}].get(value)) continue;
            std::string_view text;
            if (shape == "string") held = held || (!value.get_string().get(text) && !text.empty());
            else if (shape == "number") held = held || value.is_number();
            else if (shape == "array") held = held || value.is_array();
            else held = held || !value.is_null();
        }
        if (!held) return std::format("`{}` needs `{}` ({})", name, names, shape);
    }
    if (std::string_view key; surface == Surface::Kind::page && (name == "press" || name == "hold") && !step["key"].get_string().get(key))
        if (const std::string why = keyFault(key, name == "hold"); !why.empty()) return why;
    return {};
}

[[nodiscard]] std::set<std::string> coverageOf(const ChecksFile& checks)
{
    std::set<std::string> out;
    for (const CheckJourney& journey : checks.journeys) out.insert(journey.covers.begin(), journey.covers.end());
    return out;
}

/// What a later version answers for of what an earlier covered: its coverage, and each of its journeys by id. A journey the earlier version identified
/// by its id alone (`journey:<id>`) is still there when it names what it covers (validator/journey-steps.md asks for `covers`).
[[nodiscard]] std::set<std::string> answeredBy(const ChecksFile& checks)
{
    std::set<std::string> out = coverageOf(checks);
    for (const CheckJourney& journey : checks.journeys)
        if (!journey.id.empty()) out.insert("journey:" + journey.id);
    return out;
}

}  // namespace

std::set<std::string> checksCoverage(std::string_view checks)
{
    const auto read = readChecks(checks);
    return read ? coverageOf(*read) : std::set<std::string>{};
}

std::vector<std::string> droppedCoverage(std::string_view before, std::string_view after)
{
    const auto later = readChecks(after);
    const std::set<std::string> kept = later ? answeredBy(*later) : std::set<std::string>{};
    std::vector<std::string> out;
    for (const std::string& key : checksCoverage(before))
        if (!kept.contains(key)) out.push_back(key);
    return out;
}

std::vector<std::string> rewrittenJourneys(std::string_view before, std::string_view after)
{
    const auto earlier = readChecks(before), later = readChecks(after);
    std::vector<std::string> out;
    if (!earlier || !later) return out;
    for (const CheckJourney& was : earlier->journeys) {
        if (was.id.empty()) continue;
        const auto now = std::ranges::find(later->journeys, was.id, &CheckJourney::id);
        if (now != later->journeys.end() && now->actions != was.actions) out.push_back(was.id);
    }
    return out;
}

std::string keepCoverage(std::string_view before, std::string_view after, std::vector<std::string>& carried)
{
    carried.clear();
    const auto earlier = readChecks(before);
    if (!earlier || earlier->journeys.empty()) return std::string{after};
    const auto later = readChecks(after);
    if (!later) {
        for (const CheckJourney& journey : earlier->journeys) carried.push_back(journey.id);
        return std::string{before};
    }
    std::vector<std::string> journeys;
    for (const CheckJourney& journey : later->journeys) journeys.push_back(journey.raw);
    for (const CheckJourney& journey : earlier->journeys) {
        // Replaced by its id, or written again as it was: every other one stays, whatever else claims what it covers (calc-haiku-full-16).
        if (std::ranges::any_of(later->journeys, [&](const CheckJourney& now) { return journey.id.empty() ? now.raw == journey.raw : now.id == journey.id; })) continue;
        journeys.push_back(journey.raw);
        carried.push_back(journey.id);
    }
    return carried.empty() ? std::string{after} : writeChecks(*later, journeys);
}

std::set<std::string> changedJourneys(std::string_view before, std::string_view after)
{
    const auto earlier = readChecks(before), later = readChecks(after);
    std::set<std::string> out;
    if (!earlier || !later) return out;
    for (const CheckJourney& was : earlier->journeys) {
        const auto now = std::ranges::find(later->journeys, was.id, &CheckJourney::id);
        if (!was.id.empty() && now != later->journeys.end() && now->raw != was.raw) out.insert(was.id);
    }
    return out;
}

std::string changedLines(std::string_view was, std::string_view now)
{
    const auto linesOf = [](std::string_view text) {
        std::vector<std::string> out;
        for (const auto part : std::views::split(text, '\n'))
            if (std::string line{text::trimmedLine(std::string_view{part})}; !line.empty()) out.push_back(std::move(line));
        return out;
    };
    std::vector<std::string> gone = linesOf(was), come = linesOf(now);
    std::erase_if(gone, [&](const std::string& line) {
        const auto same = std::ranges::find(come, line);
        if (same == come.end()) return false;
        come.erase(same);
        return true;
    });
    constexpr std::size_t kLines = 6, kRoom = 400, kBefore = 80;
    std::string out;
    const auto show = [&](const std::vector<std::string>& lines, const std::vector<std::string>& others, const char* mark) {
        for (std::size_t i = 0; i < std::min(lines.size(), kLines); ++i) {
            const std::string& line = lines[i];
            if (line.size() <= kRoom) { out += mark + line + "\n"; continue; }
            const auto parted = i < others.size() ? static_cast<std::size_t>(std::ranges::mismatch(line, others[i]).in1 - line.begin()) : 0;
            const std::size_t from = parted > kBefore ? parted - kBefore : 0;
            out += mark + std::string{from > 0 ? "..." : ""} + text::validUtf8(std::string_view{line}.substr(from, kRoom)) + (from + kRoom < line.size() ? "..." : "") + "\n";
        }
        if (lines.size() > kLines) out += mark + std::format("({} more lines)\n", lines.size() - kLines);
    };
    show(gone, come, "- ");
    show(come, gone, "+ ");
    return out;
}

std::string keepJudged(std::string_view current, std::string_view after, const std::set<std::string>& judged, std::vector<std::string>& kept)
{
    kept.clear();
    const auto held = readChecks(current), later = readChecks(after);
    if (!held || !later) return std::string{after};
    std::vector<std::string> journeys;
    for (const CheckJourney& journey : later->journeys) {
        const auto was = judged.contains(journey.id) ? std::ranges::find(held->journeys, journey.id, &CheckJourney::id) : held->journeys.end();
        if (was == held->journeys.end() || was->raw == journey.raw) { journeys.push_back(journey.raw); continue; }
        journeys.push_back(was->raw);
        kept.push_back(journey.id);
    }
    return kept.empty() ? std::string{after} : writeChecks(*later, journeys);
}

ReadableChecks readableChecks(std::string_view checks, Surface::Kind surface)
{
    ReadableChecks out{std::string{checks}, {}};
    const auto read = readChecks(checks);
    if (!read) return out;
    std::vector<std::string> kept;
    for (const CheckJourney& journey : read->journeys) {
        std::string fault;
        for (std::size_t i = 0; i < journey.steps.size() && fault.empty(); ++i)
            if (const std::string why = stepFault(journey.steps[i], surface); !why.empty()) fault = std::format("step {}: {}", i + 1, why);
        if (fault.empty()) kept.push_back(journey.raw);
        else out.refused.push_back("journey `" + journey.id + "`, " + fault);
    }
    if (!out.refused.empty()) out.text = writeChecks(*read, kept);
    return out;
}

std::string visualFindingSeverity(const std::string& line)
{
    const auto first = line.find('|');
    if (first == std::string::npos) return {};
    const auto second = line.find('|', first + 1);
    std::string field = line.substr(first + 1, second == std::string::npos ? std::string::npos : second - first - 1);
    const auto from = field.find_first_not_of(" \t\r`*<>");
    if (from == std::string::npos) return {};
    field = field.substr(from, field.find_last_not_of(" \t\r`*<>") - from + 1);
    for (auto& c : field) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return field == "blocking" || field == "major" || field == "minor" ? field : std::string{};
}

int visualSeverityScore(const std::string& findings)
{
    int score = 0;
    std::istringstream in(findings);
    for (std::string line; std::getline(in, line);) {
        const std::string severity = visualFindingSeverity(line);
        score += severity == "blocking" ? 3 : severity == "major" ? 1 : 0;
    }
    return score;
}

VisualReading readVisualReview(const std::string& content, const std::string& finishReason)
{
    VisualReading out;
    bool verdictFail = false;
    std::ostringstream fOut;
    std::istringstream in(content);
    for (std::string line; std::getline(in, line);) {
        const auto b = line.find_first_not_of(" \t`*-");
        if (b == std::string::npos) continue;
        line.erase(0, b);
        if (line.starts_with("VISUAL_VERDICT:")) {
            std::string word;
            std::istringstream(line.substr(15)) >> word;
            for (auto& c : word) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            word.erase(std::remove_if(word.begin(), word.end(), [](unsigned char c) { return !std::isalpha(c); }), word.end());
            if (word == "fail") { verdictFail = true; out.judged = true; }
            else if (word == "pass") out.judged = true;
        } else if (line.starts_with("VISUAL_FINDING")) {
            fOut << "- " << line << "\n";
        }
    }
    const std::string findings = fOut.str();
    const int score = std::max(visualSeverityScore(findings), verdictFail ? 1 : 0);
    if (!verdictStands(finishReason, score == 0)) { out.judged = false; out.notRun = readReply(finishReason, ReplyNeeds::unbroken).refusal; return out; }
    if (!out.judged) { out.notRun = "the review gave no VISUAL_VERDICT line"; return out; }
    out.findings = findings;
    out.severityScore = score;
    out.passed = score == 0;
    return out;
}

static int llmValidator(const std::vector<std::string>& args)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const fs::path dir = jobArg(args, "workflow-dir");
    const std::string request = jobArg(args, "request");
    if (dir.empty() || request.empty()) {
        std::println(stderr, "llm-validate: --workflow-dir and --request are required");
        return 64;
    }
    auto engine = EngineProfile::parse(jobArg(args, "engine"));
    if (!engine) {
        std::println(stderr, "llm-validate: {}", engine.error());
        return 64;
    }
    const auto context = ContextPolicy::fromArg(jobArg(args, "context"));
    if (!context) {
        std::println(stderr, "llm-validate: {}", context.error());
        return 64;
    }
    const bool asksAll = context->everyRoleAsks();
    const int validationRounds = std::max(0, std::atoi(jobArg(args, "validation-rounds", "2").c_str()));
    const int repairAttempts = std::max(1, std::atoi(jobArg(args, "repair-attempts", "3").c_str()));
    const int runCap = std::atoi(jobArg(args, "max-tokens", "0").c_str());
    const int maxTokens = runCap > 0 ? runCap : 12000;   // what a turn is composed to leave for its reply; the reply's limit is what is really left
    const auto replyLimit = [&](const EngineProfile& asked, const std::vector<ChatMessage>& messages) { return longReplyBudget(asked, messages, runCap, maxTokens).tokens; };
    const int timeoutSec = std::atoi(jobArg(args, "timeout", "1800").c_str());
    const bool driveStrict = jobArg(args, "drive-strict", "1") == "1";

    if (validationRounds == 0) {
        std::println("llm-validate: validation-rounds=0, skipped");
        return 0;
    }

    const fs::path project = WorkflowLayout{dir}.productDir();
    std::error_code ec;
    if (!fs::exists(project, ec)) {
        std::println(stderr, "llm-validate: {} does not exist (run kit:integrate first)", project.string());
        return 1;
    }

    const std::string planText = readArtefact(dir, artefact::plan, {});
    const auto plan = Plan::fromJson(planText);
    if (!plan) {
        std::println(stderr, "llm-validate: cannot load plan.json: {}", plan.error());
        return 1;
    }
    const KitManifest kit = builtinKit(plan->kit);
    // What the supplied files provide, read from their code: every turn that writes, judges or repairs a test that calls them is shown it, as a worker is
    // (calc-haiku-7: the test audit guessed how to read DOM text and whether page.type replaces a value).
    // Where a person meets the product; a kit with none (a library, a command-line program) is never driven, so nothing is said of a drive.
    static const Surface kNone{Surface::Kind::page, "", "product", "Browser", "Chrome", ""};
    const Surface& surface = surfaceOf(kit) ? *surfaceOf(kit) : kNone;
    const PromptValues surfaceWords = surfaceValues(kit);
    const std::string supplied = suppliedView(kit, SuppliedDetail::signatures, kSuppliedRoom);
    const IRunner* runner = findRunner(kit.runner);
    if (!runner) {
        std::println(stderr, "llm-validate: no runner registered for '{}'", kit.runner);
        return 1;
    }

    agent::ModelCalls model(dir, "validator");
    const fs::path& storeDir = model.storeDir();
    RunStoreWriter* const runStore = model.store();

    // Record L1 unit tests before validation begins: these are strictly protected from modification (exclude any prior sys-* validation tests).
    std::vector<std::string> l1List;
    for (const auto& t : listTests(project, kit.testSuffix))
        if (t.find("sys-") == std::string::npos) l1List.push_back(t);
    const std::set<std::string> l1Tests(l1List.begin(), l1List.end());
    const auto shownFile = [](const std::string& path, const std::string& text) { return "=== FILE: " + path + " ===\n" + text + "\n=== END FILE ===\n\n"; };

    const auto runSuite = [&](const std::vector<std::string>& tests) -> RunReport {
        RunRequest req;
        req.kit = &kit;
        req.ws.root = project;
        req.tests = tests;
        req.deadline = Deadline{seconds{300}};
        req.perStep = seconds{180};
        req.perTest = seconds{45};
        req.perCheck = seconds{30};
        req.network = false;
        return runner->run(req);
    };

    const std::string vision = readArtefact(dir, artefact::designVision, {});
    std::string brief = readArtefact(dir, artefact::designBrief, {});
    std::string driveText = readArtefact(dir, artefact::drive, {});
    std::vector<std::string> observables, numbered;   // the design's, in its order: what the report gives a row each
    std::vector<std::pair<std::string, std::string>> moduleTests;   // the modules with observables, and the test file of the tester item of each
    const std::vector<Obligation> obligations = obligationsOf(brief);
    std::vector<DesignModule> modules;
    std::string designText = readArtefact(dir, artefact::design, {});
    std::vector<std::string> contradictions;   // what a judge found the design to say against the brief and that could not be put right in it
    const auto readDesign = [&] {
        observables.clear(); numbered.clear(); moduleTests.clear();
        if (const auto design = projectDesign(designText, {}, baseModules(dir))) modules = modulesBuilt(*design, *plan);
        for (const DesignModule& module : modules) {
            const WorkItem* tester = plan->find("test-" + moduleSlug(module.id));
            const std::string testFile = tester && !tester->gate.tests.empty() ? tester->gate.tests.front() : std::string{};
            if (!module.observable.empty() && !testFile.empty()) moduleTests.emplace_back(module.id, testFile);
            for (const auto& one : module.observable) {
                observables.push_back(module.id + ": " + one);
                numbered.push_back("- o" + std::to_string(observables.size()) + " " + observables.back());
            }
        }
    };
    readDesign();

    std::ostringstream reportMd;
    reportMd << "# Post-Build Integration & System Validation Report\n\n";
    reportMd << "- Kit: `" << kit.id.str() << "`\n";
    reportMd << "- Protected L1 unit test files: " << l1Tests.size() << "\n";
    reportMd << "- Validation rounds configured: " << validationRounds << " (max " << repairAttempts << " repair attempts/round)\n\n";

    int calls = 0;
    // What a turn may hold, and what its sources may take of it: a third, so the failures, the tests and the reads always have the rest.
    const std::size_t turnRoom = turnBudget(*engine, maxTokens), sourceRoom = turnRoom / 3;
    std::optional<agent::TokenScale> scale;   // the engine's characters per token, measured once when a turn first needs it
    const auto tokenScaleOf = [&](const std::map<std::string, std::string>& sources) {
        if (!scale) {
            std::string sample;
            for (const auto& [path, body] : sources) if (sample.size() < 20000) sample += body;
            scale = agent::tokenScale(*engine, sample, dir);
        }
        return *scale;
    };
    // One turn, fitted by the composer and recorded (`validator/compose.ndjson`): the sections in the order given.
    const auto composeTurn = [&](std::vector<Section> sections, const std::string& focus) {
        const auto count = [&](std::string_view text) { return scale->tokens(text); };
        const Composed composed = compose(std::move(sections), turnRoom, count);
        fs::create_directories(dir / "validator", ec);
        std::ofstream(dir / "validator" / "compose.ndjson", std::ios::app | std::ios::binary) << composeLine(calls, composed.record, focus, turnRoom, composed.over) << '\n';
        std::string user;
        for (const auto& text : composed.texts) user += text;
        return user;
    };
    // A document of the design: whole while it fits a share of the window, else in whole lines that say what was left out.
    const auto documentRoom = windowRoom(engine->contextTokens, 4);
    int unresolvedCount = 0;
    std::vector<std::string> sysTestsCreated;

    // An edit undone: the product's files as they were, and the project checks recorded so too.
    const auto putBack = [&](const std::map<std::string, std::optional<std::string>>& before) {
        for (const auto& [path, prev] : before) {
            if (prev) files::writeFile(project / path, *prev);
            else fs::remove(project / path, ec);
            if (prev && path == artefact::projectChecks.file && !keepArtefact(dir, artefact::projectChecks, {}, *prev, "validator"))
                std::println(stderr, "llm-validate: could not restore project-checks.json artefact");
        }
    };
    // Publish `standalone.html` and raw PNG screenshots (`shots.json` manifest + stored PNG bodies) into the run record so every role can read them through
    // `ContextScope` (`standalone.html`, `@shots/`).
    const auto publishProductEvidence = [&] {
        std::error_code pec;
        const fs::path standalonePath = project / artefact::standalone.file;
        if (fs::is_regular_file(standalonePath, pec)) {
            const std::string html = files::slurp(standalonePath);
            if (!html.empty()) {
                if (const auto written = writeArtefact(dir, artefact::standalone, {}, html, "validator"); !written)
                    std::println(stderr, "llm-validate: {}", written.error());
            }
        }
        std::vector<fs::path> shotFiles;
        if (fs::is_regular_file(project / "drive.png", pec)) shotFiles.push_back(project / "drive.png");
        std::vector<fs::path> extras;
        for (fs::directory_iterator it(project, pec), end; !pec && it != end; it.increment(pec)) {
            const std::string fn = it->path().filename().string();
            if (fn.starts_with("drive-") && fn.ends_with(".png") && it->is_regular_file(pec)) extras.push_back(it->path());
        }
        std::ranges::sort(extras);
        shotFiles.insert(shotFiles.end(), extras.begin(), extras.end());
        if (!shotFiles.empty()) {
            json::Writer w;
            w.beginArray();
            int count = 0;
            for (const fs::path& p : shotFiles) {
                const std::string raw = files::slurp(p);
                if (raw.empty()) continue;
                const std::string bodyId = storeBody(dir / "store", raw);
                if (bodyId.empty()) {
                    std::println(stderr, "llm-validate: could not store screenshot '{}'", p.filename().string());
                    continue;
                }
                const std::string file = p.filename().string();
                w.beginObject()
                    .kv("file", file)
                    .kv("bodyId", bodyId)
                    .kv("bytes", static_cast<std::int64_t>(raw.size()))
                    .kv("moment", shotMoment(file, surface.noun))
                    .endObject();
                ++count;
            }
            w.endArray();
            if (count > 0) {
                if (const auto written = writeArtefact(dir, artefact::shots, {}, w.take() + "\n", "validator"); !written)
                    std::println(stderr, "llm-validate: {}", written.error());
            }
        }
    };
    // What the drive sees of the product: every file but its tests and what a drive or a delivery writes. While it is the same, the last drive that checked it
    // stands.
    const auto productState = [&] {
        std::map<std::string, std::string> held;
        forProductFiles(project, [&](const std::string& rel, const fs::path& path) {
            if (rel != "standalone.html" && !rel.starts_with("tests/") && !(rel.starts_with("drive") && rel.ends_with(".png"))) held.emplace(rel, files::slurp(path));
        });
        std::string all;
        for (const auto& [rel, body] : held) all += std::format("{}\n{}\n{}", rel, body.size(), body);
        return all;
    };
    std::string drivenOn;   // the product `driveText` was seen on, when this run drove it
    const auto driveStands = [&] { return !drivenOn.empty() && drivenOn == productState() && readDrive(driveText).notChecked.empty(); };
    const auto takeDrive = [&](const std::string& driven) {
        if (driven.empty()) return;
        driveText = driven;
        drivenOn = productState();
        if (const auto written = writeArtefact(dir, artefact::drive, {}, driveText, "validator"); !written)
            std::println(stderr, "llm-validate: {}", written.error());
        publishProductEvidence();
    };
    const auto refreshDrive = [&] {
        if (driveStands()) return;
        drivenOn.clear();
        // Remove stale per-journey screenshots so visual review only inspects screenshots from this drive run.
        for (fs::directory_iterator it(project, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string fn = it->path().filename().string();
            if (fn.starts_with("drive-") && fn.ends_with(".png")) fs::remove(it->path(), ec);
        }
        RunRequest dReq;
        dReq.kit = &kit;
        dReq.ws.root = project;
        dReq.tests = l1List;
        dReq.deadline = Deadline{seconds{240}};
        dReq.perStep = seconds{150};
        dReq.perTest = seconds{45};
        dReq.perCheck = seconds{30};
        dReq.network = false;
        dReq.drive = true;
        takeDrive(runner->deliver(dReq).driven);
    };
    // What the drive holds against the product, for the repair to act on. A drive that did not check the page has nothing to repair, and takes back nothing
    // either: what `stood` before it still stands.
    const auto openDriveDefects = [&](std::vector<std::string> stood = {}) {
        std::vector<std::string> open;
        if (!driveStrict) return open;
        const DriveReading now = readDrive(driveText);
        for (const DriveDefect& d : now.defects) open.push_back(d.text);
        return open.empty() && !now.notChecked.empty() ? stood : open;
    };

    const auto suiteClean = [](const RunReport& r) { return r.complete && r.leafFailed() == 0 && r.loadErrors.empty() && r.buildErrors.empty() && r.leafCount() > 0; };
    const auto driveDefectSubject = [](DriveDefect::Kind kind) -> std::string_view {
        switch (kind) {
            case DriveDefect::Kind::runtimeErrors: return "drive-runtime-errors";
            case DriveDefect::Kind::lowResolution: return "drive-low-resolution";
            case DriveDefect::Kind::obscured: return "drive-obscured";
            case DriveDefect::Kind::blankCanvas: return "drive-blank-canvas";
            case DriveDefect::Kind::deadModules: return "drive-dead-modules";
            case DriveDefect::Kind::failedCheck: return "drive-check";
            case DriveDefect::Kind::measured: return "drive-measured";
            case DriveDefect::Kind::neverChanged: return "drive-never-changed";
        }
        return "drive-defect";
    };
    const auto recordSuiteIssues = [&](const RunReport& report, int round) {
        const std::string ev = std::format("validation/r{}", round);
        if (suiteClean(report)) {
            if (const auto closed = closeOpenValidationIssues(dir, ValidationIssueKind::systemTest, std::format("suite passed ({} tests)", report.leafCount()), round, ev); !closed)
                std::println(stderr, "llm-validate: {}", closed.error());
            return;
        }
        bool recorded = false;
        for (const auto* t : report.leaves()) {
            const std::string subject = !t->file.empty() ? (t->file + ":" + t->name) : t->name;
            if (subject.empty()) continue;
            if (t->outcome == TestOutcome::failed) {
                const std::string summary = t->message.empty() ? t->name : t->name + ": " + fitText(t->message, 300);
                if (const auto ok = recordValidationIssue(dir, ValidationIssueKind::systemTest, subject, summary, round, ev); !ok)
                    std::println(stderr, "llm-validate: {}", ok.error());
                recorded = true;
            } else if (t->outcome == TestOutcome::passed) {
                if (const auto ok = closeValidationIssue(dir, ValidationIssueKind::systemTest, subject, "test passed", round, ev); !ok)
                    std::println(stderr, "llm-validate: {}", ok.error());
            }
        }
        for (const auto& e : report.loadErrors) {
            const std::string subject = e.file.empty() ? std::string{"suite-load"} : e.file;
            if (const auto ok = recordValidationIssue(dir, ValidationIssueKind::systemTest, subject, "load error: " + fitText(e.message, 300), round, ev); !ok)
                std::println(stderr, "llm-validate: {}", ok.error());
            recorded = true;
        }
        for (const auto& e : report.buildErrors) {
            const std::string subject = e.file.empty() ? std::string{"suite-build"} : e.file;
            if (const auto ok = recordValidationIssue(dir, ValidationIssueKind::systemTest, subject, "build error: " + fitText(e.message, 300), round, ev); !ok)
                std::println(stderr, "llm-validate: {}", ok.error());
            recorded = true;
        }
        if (!recorded) {
            if (const auto ok = recordValidationIssue(dir, ValidationIssueKind::systemTest, "suite", fitText(formatFailureSummary(report), 300), round, ev); !ok)
                std::println(stderr, "llm-validate: {}", ok.error());
        }
    };
    const auto recordDriveIssues = [&](int round) {
        if (!driveStrict) return;
        const DriveReading reading = readDrive(driveText);
        if (!reading.driven) return;
        const std::string ev = latestKey(dir, artefact::drive);
        if (reading.defects.empty() && reading.notChecked.empty()) {
            if (const auto closed = closeOpenValidationIssues(dir, ValidationIssueKind::journey, "drive journeys passed", round, ev); !closed)
                std::println(stderr, "llm-validate: {}", closed.error());
            return;
        }
        std::set<std::string> failedJourneys;
        for (const DrivenJourney& j : reading.journeys) {
            if (j.id.empty()) continue;
            if (!j.passed) {
                std::string summary = "journey `" + j.id + "` failed";
                for (const DriveDefect& d : reading.defects) {
                    if (d.kind == DriveDefect::Kind::failedCheck && d.text.contains("check " + j.id)) {
                        summary = d.text;
                        break;
                    }
                }
                if (const auto ok = recordValidationIssue(dir, ValidationIssueKind::journey, j.id, summary, round, ev); !ok)
                    std::println(stderr, "llm-validate: {}", ok.error());
                failedJourneys.insert(j.id);
            } else {
                if (const auto ok = closeValidationIssue(dir, ValidationIssueKind::journey, j.id, "journey passed", round, ev); !ok)
                    std::println(stderr, "llm-validate: {}", ok.error());
            }
        }
        for (const DriveDefect& d : reading.defects) {
            if (d.kind == DriveDefect::Kind::failedCheck && !failedJourneys.empty()) continue;
            if (const auto ok = recordValidationIssue(dir, ValidationIssueKind::journey, driveDefectSubject(d.kind), d.text, round, ev); !ok)
                std::println(stderr, "llm-validate: {}", ok.error());
        }
    };

    // Each screenshot is judged once as it is (`JudgedShots`, persisted on `kValidationDesk`), here and in the validation of an enhanced product. `disputed`:
    // the findings of an earlier review, with why the repair engineer found nothing to repair in them; the reviewer judges those screenshots again knowing both.
    JudgedShots judgedShots(dir);
    const auto runVisualReview = [&](const std::string& tag, const std::string& disputed = {}) -> VisualReviewOutcome {
        VisualReviewOutcome out;
        std::ostringstream asked;
        asked << "# Request\n" << request << "\n\n";
        if (!vision.empty()) asked << "# Design Vision\n" << fitText(vision, documentRoom, asksAll ? "@brief/vision.md" : "") << "\n\n";
        if (!obligations.empty()) {   // what the brief obliges, styling and layout among it: a screenshot is where some of it can be seen (calc-haiku-8)
            asked << "# Obligations (design brief)\n";
            for (const Obligation& o : obligations) asked << "- " << o.id << ": " << o.text << "\n";
            asked << "\n";
        }
        const std::string pcText = files::slurp(project / "project-checks.json");
        const std::vector<DriveShot> shown = driveShots(project, driveText, asked.str() + visualRubric(pcText));
        if (shown.empty()) return out;
        if (!engine->vision) {
            out.notRun = "engine cannot see pictures (vision=0)";
            return out;
        }
        const std::vector<DriveShot> sent = disputed.empty() ? judgedShots.unjudged(shown) : judgedShots.found(shown);
        if (!sent.empty()) {
            const auto among = [](const std::vector<DriveShot>& shots) { return [&shots](const std::string& file) { return std::ranges::contains(shots, file, &DriveShot::file); }; };
            std::ostringstream vu;
            vu << asked.str();
            if (!pcText.empty()) vu << "# Project Checks & Visual Rubric (project-checks.json)\n" << fitText(pcText, documentRoom, asksAll ? "@checks/project-checks.json" : "") << "\n\n";
            if (!driveText.empty()) {   // all of it but what is about screenshots that are not sent
                vu << "# " << surface.drive << " Drive Telemetry (drive.txt)\n";
                for (const ShotLines& lines : linesByShot(driveText))
                    if (std::ranges::contains(lines.shots, "drive.png") || std::ranges::any_of(lines.shots, among(sent)) || !std::ranges::all_of(lines.shots, among(shown))) vu << lines.text;
                vu << "\n\n";
            }
            vu << "# Attached Screenshots (in order)\n";
            std::vector<std::string> uris;
            for (const DriveShot& shot : sent) {
                vu << "- " << shot.file << ": " << shotMoment(shot.file, surface.noun) << "\n";
                uris.push_back(shot.image);
            }
            if (sent.size() < shown.size()) {
                vu << "\nJudged already, unchanged, and not attached:";
                const char* between = " ";
                for (const DriveShot& shot : shown)
                    if (!among(sent)(shot.file)) vu << std::exchange(between, ", ") << shot.file;
                vu << ".\n";
            }
            vu << "\n" << (disputed.empty() ? withdrawnSection(dir) : disputed);
            ++calls;
            std::string visSystem = renderPrompt("validator/visual-review-system", surfaceWords);
            std::optional<agent::ContextDesk> visDesk;
            if (asksAll && runStore) {
                visDesk.emplace(agent::ContextScope::open(dir, &*plan, {agent::ContextRole::visualReviewer, {}, 0, engine->vision}), *runStore, storeDir);
                visSystem += "\n" + agent::howToAsk(visDesk->scope());
            }
            std::vector<ChatMessage> msgs{
                {"system", std::move(visSystem)},
                {"user", vu.str(), uris},
            };
            const agent::ModelCall visCall{"call/validator/visual/" + tag, "visual reviewer " + tag, "visual-reviewer", tag, "reviewer", 1, calls};
            std::expected<ChatResult, std::string> reply;
            if (visDesk) {
                agent::ContextCall askedCall{
                    .engine = *engine,
                    .call = visCall,
                    .timeoutSec = std::min(timeoutSec, 180),
                    .limit = [&](const std::vector<ChatMessage>& m) { return replyBudget(*engine, m, 0, 2048).tokens; },
                    .reply = 2048,
                    .then = "Now give your visual review.",
                    .answers = [](std::string_view text) { return text.contains("VISUAL_VERDICT:"); },
                    .holdsPass = [](std::string_view text) {
                        const VisualReading r = readVisualReview(std::string{text}, "stop");
                        return r.judged && r.passed;
                    },
                };
                reply = agent::askWithContext(model, &*visDesk, msgs, askedCall);
            } else {
                reply = model.ask(*engine, msgs, visCall, replyBudget(*engine, msgs, 0, 2048).tokens, std::min(timeoutSec, 180));
            }
            if (!reply) {
                std::println(stderr, "llm-validate: visual review ({}) skipped: {}", tag, reply.error());
                out.notRun = reply.error();
                return out;
            }
            const VisualReading read = readVisualReview(reply->content, reply->finishReason);
            if (!read.judged) {   // a reply that judged nothing is not a pass: the report says nobody looked (calc-haiku-7's class: a failed check read as clean)
                std::println(stderr, "llm-validate: visual review ({}) judged nothing: {}", tag, read.notRun);
                out.notRun = read.notRun;
                return out;
            }
            judgedShots.judge(sent, read);
        }
        const VisualReading stands = judgedShots.standing(shown);
        out.ran = true;
        out.passed = stands.passed;
        out.severityScore = stands.severityScore;
        out.findings = stands.findings;
        return out;
    };

    // What the check judge corrected while the brief still says the old thing: the audit, which reads that brief, does not write it back. Persisted in
    // `kValidationDesk` session facts for any validation of the enhanced product.
    JudgedChecks judgedChecks = loadJudgedChecks(dir);
    const auto persistJudgedChecks = [&] {
        if (const auto saved = saveJudgedChecks(dir, judgedChecks); !saved)
            std::println(stderr, "llm-validate: cannot save judged checks: {}", saved.error());
    };
    const auto keepCorrection = [&](const std::string& path, const std::string& was, const std::string& now, const std::string& failures) {
        const std::string change = changedLines(was, now);
        if (change.empty()) return;
        std::string why;
        std::istringstream lines(failures);
        for (std::string line; why.empty() && std::getline(lines, line);)
            if (line.contains(fs::path{path}.filename().string())) why = "It failed: " + fitText(line, 300) + "\n";
        const std::string one = "## " + path + "\n" + change + why;
        if (!judgedChecks.corrections.contains(one)) {
            judgedChecks.corrections += one;
            persistJudgedChecks();
        }
    };

    // The checks are model-written too: before the product is touched, a failing check is judged against the brief, on its own and with reasoning.
    std::string checksRefused;   // what the judge last corrected in a way that was not taken: the next round's judge is told
    const auto correctChecks = [&](int round, const std::string& failures) -> std::vector<std::string> {
        std::ostringstream u;
        u << "# Request\n" << request << "\n\n";
        if (!brief.empty()) u << "# Design Brief (what the product must do)\n" << fitText(brief, documentRoom, asksAll ? "@brief/brief.md" : "") << "\n\n";
        u << kitBriefSection(kit) << "\n";
        if (!supplied.empty()) u << supplied << "\n";
        u << "# Validation Checks\n";
        for (const auto& t : listTests(project, kit.testSuffix))
            if (!l1Tests.contains(t)) u << shownFile(t, files::slurp(project / t));
        const std::string checks = files::slurp(project / "project-checks.json");
        if (!checks.empty()) u << shownFile("project-checks.json", checks);
        u << "# Failures\n" << failures << "\n";
        if (!judgedChecks.corrections.empty()) u << "\n# Corrections Made Before (settled: `-` as it was, `+` as it was put right)\n" << judgedChecks.corrections << "\n";
        if (!checksRefused.empty()) u << "\n# Your Corrections Not Applied Last Round\n" << checksRefused << "\n";

        EngineProfile judge = *engine;
        judge.thinking = true;
        ++calls;
        std::string judgeSystem = renderPrompt("validator/check-system", surfaceWords);
        std::optional<agent::ContextDesk> judgeDesk;
        if (asksAll && runStore) {
            judgeDesk.emplace(agent::ContextScope::open(dir, &*plan, {agent::ContextRole::checkJudge, {}, round, judge.vision}), *runStore, storeDir);
            judgeSystem += "\n" + agent::howToAsk(judgeDesk->scope());
        }
        std::vector<ChatMessage> msgs{{"system", std::move(judgeSystem)}, {"user", u.str()}};
        agent::ModelCall asked{std::format("call/validator/checks/r{}", round), std::format("validator checks r{}", round), "validator", "checks", "validator", round, calls};
        std::expected<ChatResult, std::string> reply;
        if (judgeDesk) {
            const ProjectTexts ownChecks = readRepairFiles(project);
            agent::ContextCall askedCall{
                .engine = judge,
                .call = asked,
                .timeoutSec = timeoutSec,
                .limit = [&](const std::vector<ChatMessage>& m) { return replyLimit(judge, m); },
                .reply = maxTokens,
                .then = "Now give your check judgement (edit blocks or NONE).",
                .answers = [](std::string_view text) {
                    const std::string_view trimmed = text::trimmedBlock(text);
                    return trimmed == "NONE" || trimmed.starts_with("NONE\n") || text.contains("=== EDIT:") || text.contains("=== FILE:") || text.contains("REPLACE |");
                },
                .holdsPass = [](std::string_view text) {
                    const std::string_view trimmed = text::trimmedBlock(text);
                    return trimmed == "NONE" || trimmed.starts_with("NONE\n") || (!text.contains("=== EDIT:") && !text.contains("=== FILE:") && !text.contains("REPLACE |"));
                },
            };
            askedCall.own = &ownChecks;
            reply = wholeReply(agent::askWithContext(model, &*judgeDesk, msgs, askedCall), askedCall.lastLimit);
            asked = askedCall.call;
        } else {
            const int limit = replyLimit(judge, msgs);
            reply = wholeReply(model.ask(judge, msgs, asked, limit, timeoutSec), limit);
        }
        if (!reply) {
            std::println(stderr, "llm-validate: check judge r{}: {}", round, reply.error());
            if (const auto rec = recordHarnessFinding(dir, std::format("check-judge/r{}", round), reply.error(), asked.key); !rec)
                std::println(stderr, "llm-validate: {}", rec.error());
            return {};
        }

        // Where the drive proves the brief asks for what cannot happen, the judge amends it: a check corrected under an unchanged brief would be written back.
        std::string rest = reply->content;
        const std::vector<std::string> edits = takeEdits(rest);
        const Ruling ruling = amendByRuling({.brief = brief, .design = designText}, edits);
        if (!ruling.made.empty()) {
            if (ruling.texts.brief != brief) {
                brief = ruling.texts.brief;
                if (!keepArtefact(dir, artefact::designBrief, {}, brief, "validator"))
                    std::println(stderr, "llm-validate: could not record amended design-brief.md");
            }
            if (ruling.texts.design != designText) {
                designText = ruling.texts.design;
                if (!keepArtefact(dir, artefact::design, {}, designText, "validator", latestKey(dir, artefact::designBrief)))
                    std::println(stderr, "llm-validate: could not record amended design.md");
                readDesign();
            }
            reportMd << "The design brief asked for what cannot happen (round " << round << "); it was amended:\n\n";
            for (const std::string& one : ruling.made) reportMd << "- `" << one << "`\n";
            reportMd << "\n";
        }
        const RepairEdits repair = applyRepairReplyImpl(rest, readRepairFiles(project), l1Tests, surface.kind, true);
        checksRefused.clear();
        for (const auto& one : ruling.refused) checksRefused += "- amendment not made: " + one + "\n";
        for (const auto& problem : repair.problems) checksRefused += "- " + problem + "\n";
        // The count is not read: the judge is asked once a round, about checks that may be new.
        if (checksRefused.empty()) model.accepted(asked);
        else (void)model.refused(asked, {.kind = "check-corrections-refused", .reason = checksRefused, .reply = reply->content});
        std::vector<std::string> corrected;
        for (const auto& [path, content] : repair.changed) {
            if (!isCheckFile(path)) continue;
            const std::string was = files::slurp(project / path);
            if (!was.empty()) keepCorrection(path, was, content, failures);
            if (ruling.made.empty()) {
                if (path == artefact::projectChecks.file) judgedChecks.journeys.merge(changedJourneys(was, content));
                else if (fs::exists(project / path, ec)) judgedChecks.files.insert(path);
                persistJudgedChecks();
            }
            files::writeFile(project / path, content);
            if (path == artefact::projectChecks.file && !keepArtefact(dir, artefact::projectChecks, {}, content, "validator"))
                std::println(stderr, "llm-validate: could not record corrected project-checks.json");
            corrected.push_back(path);
        }
        return corrected;
    };

    // Product files a repair wrote, kept past the next integration when validation passes. The list lives in the product, so a retried validation still has
    // the earlier run's and a re-integration starts it afresh.
    const fs::path repairedList = project / ".repaired";
    std::set<std::string> repaired;
    std::istringstream earlier(files::slurp(repairedList));
    for (std::string line; std::getline(earlier, line);) repaired.insert(line);
    int idleRounds = 0;   // unresolved rounds in a row that improved nothing
    // An enhanced product is validated again from the checks it passed with: the first round adds only what is missing and may say nothing is.
    const bool revalidating = carryValidatedChecks(dir);
    if (revalidating) refreshDrive();
    publishProductEvidence();
    std::string journeysRefused;   // what the last audit wrote that no drive could read: the next is told
    // A repair's edits that were not taken, kept across rounds and restarts on `kValidationDesk` until a check they concern changes (by content hash): the check
    // file, and each test the failures of that attempt name, as they stood then (calc-haiku-full-17: one refused change was sent again in the next round, and
    // paid for again). When resuming a killed hosted job (`model.resuming()`), replay from round 1 repopulates this round's refused edits so cached round-1
    // prompts match byte for byte.
    std::vector<RefusedEditRecord> refusedEdits = model.resuming() ? std::vector<RefusedEditRecord>{} : loadRefusedEdits(dir);
    const auto checkHashesNow = [&](const std::string& failures) {
        std::map<std::string, std::string> hashes{{std::string{artefact::projectChecks.file}, sub0canvas::contentId(files::slurp(project / artefact::projectChecks.file))}};
        for (const auto& t : listTests(project, kit.testSuffix))
            if (failures.contains(fs::path{t}.filename().string())) hashes.emplace(t, sub0canvas::contentId(files::slurp(project / t)));
        return hashes;
    };
    const auto persistRefusedEdits = [&] {
        if (const auto saved = saveRefusedEdits(dir, refusedEdits); !saved)
            std::println(stderr, "llm-validate: cannot save refused edits: {}", saved.error());
    };
    const auto keepRefused = [&](const std::string& note, const std::string& failures, bool persist) {
        if (!std::ranges::contains(refusedEdits, note, &RefusedEditRecord::note)) {
            refusedEdits.push_back({note, checkHashesNow(failures)});
            if (persist) persistRefusedEdits();
        }
    };
    const auto stillRefused = [&] {
        const std::size_t before = refusedEdits.size();
        std::erase_if(refusedEdits, [&](const RefusedEditRecord& r) {
            return std::ranges::any_of(r.checkHashes, [&](const auto& check) {
                return sub0canvas::contentId(files::slurp(project / check.first)) != check.second;
            });
        });
        if (refusedEdits.size() != before) persistRefusedEdits();
        std::string notes;
        for (const RefusedEditRecord& r : refusedEdits) notes += "- " + r.note + "\n";
        return notes;
    };
    // A passing fault is the engine client's to ask again (chatCompleteMessages, for a hosted engine, where each asking may be paid for). Here a request is
    // asked again only as a smaller one: one that did not fit, or one a server of this machine refused, at no cost, which may be for its size.
    const auto askSmaller = [&](const std::vector<ChatMessage>& msgs) { return !engine->leavesMachine() || !replyBudget(*engine, msgs, 0).fits; };
    const auto beforeAskingSmaller = [&](int netTry) { if (netTry > 0 && !engine->leavesMachine()) std::this_thread::sleep_for(seconds{3 * netTry}); };
    for (int round = 1; round <= validationRounds; ++round) {
        events::progress(round - 1, validationRounds + 1, std::format("integration/system test audit (round {})", round));
        const auto sources = readProductSources(project, kit.testSuffix);
        const auto allTestsNow = listTests(project, kit.testSuffix);

        // If project-checks.json and sys-* tests already exist and existing drive/visual checks already have defects,
        // repair those known defects first before authoring additional tests that could add noise.
        const bool hasExistingSys = listTests(project, kit.testSuffix).size() > l1List.size();
        const bool hasExistingChecks = fs::exists(project / "project-checks.json", ec);
        bool skipAuditThisRound = false;
        if (hasExistingSys && hasExistingChecks) {
            const auto preDefects = openDriveDefects();
            const VisualReviewOutcome preVis = runVisualReview(std::format("r{}-pre", round));
            if (agent::providerStopped()) return 2;   // nothing more is judged: the job runs again when the provider answers (providerBound)
            if (!preDefects.empty() || !preVis.passed) skipAuditThisRound = true;
        }

        std::vector<std::string> roundNewTests, keptJourneys;
        bool updatedProjectChecks = false;
        bool convergedAudit = false;
        if (!skipAuditThisRound) {
            const agent::TokenScale measured = tokenScaleOf(sources);
            std::expected<ChatResult, std::string> auditReply = std::unexpected(std::string{"not run"});
            std::string user;
            for (int netTry = 0; netTry < 3 && !agent::providerStopped(); ++netTry) {
                beforeAskingSmaller(netTry);
                const auto sourcesAt = [&](std::size_t room) { return "# Assembled Product Sources\n" + productSources(sources, driveText, room, measured.charsPerToken); };
                const auto documentAt = [&](const std::string& whole, std::string readPath = {}) {
                    return [&whole, &measured, readPath = std::move(readPath)](std::size_t room) { return fitText(whole, measured.chars(room), readPath) + "\n\n"; };
                };
                const std::string head = "# Request\n" + request + "\n\n# Kit\n" + kit.id.str() + " (testSuffix: " + kit.testSuffix + ")\n" + kitBrief(kit) + "\n" + supplied + "\n";
                const std::string visionText = vision.empty() ? std::string{} : "# Feature Vision\n" + vision, briefText = brief.empty() ? std::string{} : "# Design Brief\n" + brief;
                std::string middle;
                if (!numbered.empty()) {
                    middle += "# Observables (a journey names those it exercises in its `covers`)\n";
                    for (const auto& line : numbered) middle += line + "\n";
                    middle += "\n";
                }
                if (!driveText.empty()) middle += "# " + std::string{surface.drive} + " Drive Report (drive.txt)\n" + driveText + "\n\n";
                if (!judgedChecks.journeys.empty() || !judgedChecks.files.empty() || !judgedChecks.corrections.empty()) {
                    middle += "# Checks The Check Judge Corrected (they stand as corrected: write the earlier value or step nowhere again, not in these and not in a new check)\n";
                    for (const auto& one : judgedChecks.journeys) middle += "- journey " + one + "\n";
                    for (const auto& one : judgedChecks.files) middle += "- " + one + "\n";
                    if (!judgedChecks.corrections.empty()) middle += "What was corrected, `-` as it was and `+` as it was put right:\n" + judgedChecks.corrections;
                    middle += "\n";
                }
                if (!journeysRefused.empty())
                    middle += "# Journeys Not Written Last Round (the drive cannot read a step of each: write them again in the form given)\n" + journeysRefused + "\n";
                middle += "# Existing Test Files\n";
                for (const auto& t : allTestsNow) middle += "- " + t + "\n";
                middle += "\n";
                // What a reply may replace is shown as it stands: the journeys whole, and the system tests as far as the turn has room.
                if (const std::string now = files::slurp(project / "project-checks.json"); !now.empty()) middle += "# Current project-checks.json\n" + shownFile("project-checks.json", now) + "\n";
                std::vector<std::string> sysTestPaths;
                std::string systemTests;
                for (const auto& t : allTestsNow)
                    if (!l1Tests.contains(t) && t.contains("sys-")) {
                        sysTestPaths.push_back(t);
                        systemTests += shownFile(t, files::slurp(project / t));
                    }
                if (!systemTests.empty()) systemTests = "# Current System Tests (one cut short here cannot be replaced: write a new file)\n" + systemTests;
                const std::string sysReadPath = !asksAll || sysTestPaths.empty() ? std::string{} : (sysTestPaths.size() == 1 ? sysTestPaths.front() : std::string{"<file>"});
                user = composeTurn({{"request", head, 9, 0, {}},
                                    {"vision", visionText.empty() ? visionText : visionText + "\n\n", 6, 0, documentAt(visionText, asksAll ? "@brief/vision.md" : "")},
                                    {"brief", briefText.empty() ? briefText : briefText + "\n\n", 7, 0, documentAt(briefText, asksAll ? "@brief/brief.md" : "")},
                                    {"state", middle, 8, 0, {}},
                                    {"system tests", systemTests.empty() ? systemTests : systemTests + "\n\n", 5, 0, documentAt(systemTests, sysReadPath)},
                                    // A third less on each retry: the engine may have refused the size.
                                    {"view", sourcesAt(sourceRoom * static_cast<std::size_t>(3 - netTry) / 3), 4, turnRoom / 16, sourcesAt},
                                    {"closer", "# Validation Round " + std::to_string(round) + "\n", 9, 0, {}}},
                                   driveText);
                ++calls;
                std::string auditSystem = renderPrompt("validator/test-audit-system", surfaceWords);
                std::optional<agent::ContextDesk> auditDesk;
                if (asksAll && runStore) {
                    auditDesk.emplace(agent::ContextScope::open(dir, &*plan, {agent::ContextRole::testAuditor, {}, round, engine->vision}), *runStore, storeDir);
                    auditSystem += "\n" + agent::howToAsk(auditDesk->scope());
                }
                std::vector<ChatMessage> auditMsgs{{"system", std::move(auditSystem)}, {"user", user}};
                const std::string trySuffix = netTry > 0 ? ("-try" + std::to_string(netTry)) : std::string{};
                const agent::ModelCall auditCall{std::format("call/validator/audit/r{}{}", round, trySuffix),
                                                 std::format("validator audit r{}{}", round, trySuffix), "validator",
                                                 std::format("audit-r{}{}", round, trySuffix), "validator", 1, calls};
                if (auditDesk) {
                    const ProjectTexts ownProject = readRepairFiles(project);
                    agent::ContextCall askedCall{
                        .engine = *engine,
                        .call = auditCall,
                        .timeoutSec = timeoutSec,
                        .limit = [&](const std::vector<ChatMessage>& m) { return replyLimit(*engine, m); },
                        .reply = maxTokens,
                        .then = "Now give your test audit (file blocks or CONVERGED).",
                        .answers = [](std::string_view text) {
                            const std::string_view trimmed = text::trimmedBlock(text);
                            return trimmed.starts_with("CONVERGED") || text.contains("=== FILE:") || text.contains("REPLACE |");
                        },
                        .holdsPass = [](std::string_view text) {
                            return text::trimmedBlock(text).starts_with("CONVERGED");
                        },
                    };
                    askedCall.own = &ownProject;
                    auditReply = agent::askWithContext(model, &*auditDesk, auditMsgs, askedCall);
                } else {
                    auditReply = model.ask(*engine, auditMsgs, auditCall, replyLimit(*engine, auditMsgs), timeoutSec);
                }
                if (auditReply || !askSmaller(auditMsgs)) break;
            }
            if (!auditReply) {
                std::println(stderr, "llm-validate: audit round {}: {}", round, auditReply.error());
                return 2;
            }

            if (runStore) {
                const std::string bodyId = storeBody(storeDir, auditReply->content + "\n");
                sub0canvas::ItemInput in;
                in.item = {"planning", 0, std::format("validation-audit-r{}", round), std::format("Integration/system test audit (round {})", round),
                           "validation-report.md", {}, std::format("planning/validation-audit@r{}", round)};
                in.data = std::format("{{\"kind\":\"validation-audit\",\"round\":{},\"bodyId\":\"{}\",\"bytes\":{}}}", round, bodyId, auditReply->content.size());
                (void)runStore->putItem("planning", "validator", in);
            }

            std::string rest;
            std::vector<std::string> cut;
            auto blocks = extractFileBlocks(auditReply->content, rest, &cut);
            // An observable the brief contradicts is settled where it is written: every reader was held to both, and a journey can show only one (calc-haiku-qt-3).
            const std::vector<std::string> edits = takeEdits(rest);
            if (DesignAmendment amended = amendDesign(designText, brief, edits); !edits.empty()) {
                for (const std::string& refused : amended.refused) {
                    (void)recordDropped(dir, "validator", std::format("audit r{}", round), "design.md", "an amendment was not made: " + refused);
                    if (!std::ranges::contains(contradictions, refused)) contradictions.push_back(refused);
                }
                if (!amended.made.empty()) {
                    designText = std::move(amended.design);
                    (void)keepArtefact(dir, artefact::design, {}, designText, "validator", latestKey(dir, artefact::designBrief));
                    readDesign();
                    reportMd << "The module design was amended where the design brief contradicts it (round " << round << "); it now says:\n\n";
                    for (const std::string& now : amended.made) reportMd << "- " << now << "\n";
                    reportMd << "\n";
                }
            }
            convergedAudit = (round > 1 || revalidating) && rest.starts_with("CONVERGED");
            journeysRefused.clear();
            if (convergedAudit) blocks.clear();
            // A block the reply never ended is half a test, which is not written.
            const auto leftOut = [&](const PlanFile& b, const std::string& why) { (void)recordDropped(dir, "validator", std::format("audit r{}", round), b.path, why); };
            std::erase_if(blocks, [&](const PlanFile& b) {
                const bool safe = safeRelPath(b.path), ended = !std::ranges::contains(cut, b.path);
                if (!safe || !ended) leftOut(b, safe ? "the audit's file block was cut off" : "the audit's file is outside the project");
                return !safe || !ended;
            });
            for (const auto& b : blocks) {
                if (l1Tests.contains(b.path)) { leftOut(b, "the audit rewrote a module's own test, which only its item may change"); continue; }
                if (b.path == "project-checks.json") {
                    // A later version keeps every earlier journey the audit did not replace by its id.
                    const ReadableChecks readable = readableChecks(b.content, surface.kind);
                    for (const std::string& why : readable.refused) {
                        leftOut(b, "a step the drive cannot read: " + why);
                        journeysRefused += "- " + why + "\n";
                    }
                    std::vector<std::string> carried, stood;
                    const std::string current = files::slurp(project / "project-checks.json");
                    const std::string checks = keepJudged(current, keepCoverage(current, readable.text, carried), judgedChecks.journeys, stood);
                    for (const std::string& id : stood) leftOut(b, "journey `" + id + "` was corrected by the check judge: it is kept as corrected");
                    if (!carried.empty()) {
                        keptJourneys.insert(keptJourneys.end(), carried.begin(), carried.end());
                        std::println(stderr, "llm-validate: the audit's project checks left out {} earlier journey(s); kept", carried.size());
                    }
                    files::writeFile(project / "project-checks.json", checks);
                    if (!keepArtefact(dir, artefact::projectChecks, {}, checks, "validator"))
                        std::println(stderr, "llm-validate: could not record updated project-checks.json");
                    updatedProjectChecks = true;
                    continue;
                }
                if ((!kit.testSuffix.empty() && !b.path.ends_with(kit.testSuffix)) || b.path.find("sys-") == std::string::npos) {
                    leftOut(b, "the audit's file is not a system test (a name with `sys-` that ends in `" + kit.testSuffix + "`)");
                    continue;
                }
                if (judgedChecks.files.contains(b.path)) { leftOut(b, "the check judge corrected this test: it is kept as corrected"); continue; }
                if (const std::string held = files::slurp(project / b.path); !held.empty() && !user.contains(shownFile(b.path, held))) {
                    leftOut(b, "the audit was not shown the whole of the test it rewrote: it is kept as it is");
                    continue;
                }
                files::writeFile(project / b.path, b.content);
                roundNewTests.push_back(b.path);
                if (std::ranges::find(sysTestsCreated, b.path) == sysTestsCreated.end()) sysTestsCreated.push_back(b.path);
            }
        }

        if (updatedProjectChecks) refreshDrive();

        RunReport rep = runSuite(listTests(project, kit.testSuffix));
        auto initDriveDefects = openDriveDefects();
        std::vector<std::string> correctedChecks;
        if (!suiteClean(rep) || !initDriveDefects.empty()) {
            std::string failures = formatFailureSummary(rep);
            for (const auto& defect : initDriveDefects) failures += "- " + defect + "\n";
            if (!driveText.empty()) failures += "\n# " + std::string{surface.drive} + " Drive Report\n" + driveText;
            correctedChecks = correctChecks(round, failures);
            if (!correctedChecks.empty()) {
                refreshDrive();
                rep = runSuite(listTests(project, kit.testSuffix));
                initDriveDefects = openDriveDefects(std::move(initDriveDefects));
            }
        }
        const bool testsPassedInitial = suiteClean(rep);
        recordSuiteIssues(rep, round);
        recordDriveIssues(round);
        VisualReviewOutcome visInit = runVisualReview(std::format("r{}-init", round));
        if (agent::providerStopped()) return 2;
        const bool passedInitial = testsPassedInitial && initDriveDefects.empty() && visInit.passed;
        // The whole product was judged again and passed: what an earlier round left unresolved no longer stands (calc-haiku-10: a run whose last two rounds and
        // final review passed failed on a finding of round 1). An unreviewed product, or one the drive did not check, clears nothing.
        const auto judgedWhole = [&](const VisualReviewOutcome& seen) { return seen.notRun.empty() && readDrive(driveText).notChecked.empty(); };
        const auto driveWord = [&] { return readDrive(driveText).verdict(); };
        if (passedInitial && judgedWhole(visInit)) unresolvedCount = 0;
        const std::string_view visWord = visInit.word();

        if (convergedAudit && passedInitial) {
            reportMd << "## Round " << round << "\n- Status: **CONVERGED** (tests PASS; " << surface.driveWord() << " drive: " << driveWord() << "; visual review: " << visWord << ").\n\n";
            break;
        }
        if (roundNewTests.empty() && !updatedProjectChecks && passedInitial) {
            reportMd << "## Round " << round << "\n- Status: No new `sys-*` tests or `project-checks.json` authored (tests PASS; " << surface.driveWord() << " drive: " << driveWord() << "; visual review: " << visWord << ").\n\n";
            continue;
        }
        reportMd << "## Round " << round << "\n";
        for (const auto& path : correctedChecks) reportMd << "- Corrected a check that disagreed with the brief: `" << path << "`\n";
        if (updatedProjectChecks) reportMd << "- Updated `project-checks.json` (scriptable UI journeys & visual rubric)\n";
        if (!keptJourneys.empty()) {
            reportMd << "- Kept earlier journeys the update left out:";
            for (const auto& id : keptJourneys) reportMd << " `" << (id.empty() ? std::string{"(no id)"} : id) << "`";
            reportMd << "\n";
        }
        if (!roundNewTests.empty()) {
            reportMd << "- Authored tests: ";
            for (std::size_t i = 0; i < roundNewTests.size(); ++i) reportMd << (i ? ", " : "") << "`" << roundNewTests[i] << "`";
            reportMd << "\n";
        }
        reportMd << "- Initial run: " << (testsPassedInitial ? "PASS" : "FAIL") << " (" << rep.leafCount() << " tests, " << rep.leafFailed() << " failed)";
        if (!initDriveDefects.empty()) reportMd << "; drive defects: " << initDriveDefects.size();
        if (visInit.ran || !visInit.notRun.empty()) reportMd << "; visual review: " << visWord;
        reportMd << "\n";
        if (visInit.ran && !visInit.findings.empty()) reportMd << visInit.findings;

        if (passedInitial) {
            reportMd << "\n";
            continue;
        }
        // All that is open is journeys that type what no field holds: the check judge was asked for them above and is asked again next round, and a repair of
        // the product has nothing to change (calc-haiku-full-18: repair attempts spent on three blanks typed into a number field).
        const DriveReading typed = readDrive(driveText);
        if (testsPassedInitial && visInit.passed && !initDriveDefects.empty() && !typed.defects.empty() && std::ranges::all_of(typed.defects, typesWhatNoFieldHolds)) {
            ++unresolvedCount;
            reportMd << "- **UNRESOLVED**, left to the check judge: every failing check types what its field cannot hold, so no repair of the product is asked for.\n";
            for (const std::string& defect : initDriveDefects) reportMd << "  - " << defect << "\n";
            reportMd << "\n";
            continue;
        }

        std::string lastSummary = formatFailureSummary(rep);
        if (!initDriveDefects.empty()) {
            lastSummary += "\nDrive defects:\n";
            for (const auto& dd : initDriveDefects) lastSummary += "- " + dd + "\n";
        }
        if (visInit.ran && !visInit.passed && !visInit.findings.empty()) {
            lastSummary += "\nVisual review findings:\n" + visInit.findings;
        }

        bool fixed = false;
        std::string extraNote, previousReply, previousFate, unapplied;   // the note on the last attempt, its reply, what became of it, and its parts not applied
        int attemptsMade = 0;
        // Keep a clean pre-round snapshot and a best-progress ratchet so L1-safe partial fixes are preserved across rounds.
        const auto preRoundSources = readProductSources(project, kit.testSuffix);
        auto bestSources = preRoundSources;
        const int initialFailed = rep.leafFailed() + static_cast<int>(rep.loadErrors.size() + rep.buildErrors.size() + initDriveDefects.size()) + visInit.severityScore;
        int bestFailed = initialFailed;
        // What stands open: `factsOpen`, a failed test or drive check, which was run and is no opinion; `openVis`, a reviewer's findings, which can be wrong.
        bool factsOpen = !testsPassedInitial || !initDriveDefects.empty(), visualDisputed = false;
        VisualReviewOutcome openVis = visInit;
        std::string undoneFor;   // what the last undone edit broke of the protected unit tests
        std::vector<std::string> zoomedReads;   // whole answers, oldest first
        // Opened each round: the round before may have changed the brief.
        std::optional<agent::ContextDesk> desk;
        desk.emplace(agent::ContextScope::open(dir, &*plan, {agent::ContextRole::validator, {}, round, engine->vision}), *runStore, storeDir);
        const std::string earlierRefused = stillRefused();   // of the rounds before: this round's own are in its attempt note
        for (int attempt = 1; attempt <= repairAttempts && !fixed; ++attempt) {
            attemptsMade = attempt;
            events::progress(round - 1, validationRounds + 1, std::format("repairing integration/visual defects (round {}, attempt {})", round, attempt));
            const auto curSources = readProductSources(project, kit.testSuffix);
            const std::string focus = driveText + "\n" + lastSummary + "\n" + extraNote + unapplied;
            std::vector<std::string> repImageUris;
            std::string visionNote;
            if (!engine->vision) {
                visionNote = "Note: this engine cannot see pictures (vision=0); no screenshots are attached. Rely on drive telemetry, failing tests, and source code.\n\n";
            } else {
                const auto curImgs = collectDriveImages(project);
                for (const auto& [name, uri] : curImgs)   // the page as it stands, and each shot a finding names: a finding is judged from the shot it is about
                    if (repImageUris.empty() || lastSummary.contains(name)) repImageUris.push_back(uri);
            }
            std::expected<ChatResult, std::string> repReply = std::unexpected(std::string{"not run"});
            agent::ModelCall asked;
            const agent::TokenScale measured = tokenScaleOf(curSources);
            for (int netTry = 0; netTry < 3 && !agent::providerStopped(); ++netTry) {
                beforeAskingSmaller(netTry);
                // Cache-friendly layout: stable prefix FIRST (request, brief, the sources by path, the test files), volatile diagnostics LAST (project checks,
                // drive report, failing tests, reads, attempt note) so the prompt cache hits across retries.
                const std::string briefText = brief.empty() ? std::string{} : "# Design Brief (what the product must do)\n" + brief;
                const auto sourcesAt = [&](std::size_t room) { return "# Product Source Files\n" + productSources(curSources, focus, room, measured.charsPerToken); };
                const auto fitted = [&](const std::string& whole, std::string readPath = {}) {
                    return [&whole, &measured, readPath = std::move(readPath)](std::size_t room) { return fitText(whole, measured.chars(room), readPath) + "\n\n"; };
                };
                // Every test that grades the repair is here or can be READ: the unit tests are protected and long, so only those the failures name are shown whole.
                std::string tests = "# Validation Test Files\n", unshown;
                for (const auto& t : listTests(project, kit.testSuffix)) {
                    if (l1Tests.contains(t) && !lastSummary.contains(fs::path{t}.filename().string())) { unshown += "- " + t + "\n"; continue; }
                    tests += shownFile(t, files::slurp(project / t));
                }
                if (!unshown.empty()) tests += "# Unit Tests That Also Grade This Product (read only; ask with === READ: <path> === to see one)\n" + unshown + "\n";
                const std::string pcText = files::slurp(project / "project-checks.json");
                const std::string checks = pcText.empty() ? std::string{} : "# Project Checks (project-checks.json)\n" + pcText + "\n\n";
                const std::string drive = driveText.empty() ? std::string{} : "# " + std::string{surface.drive} + " Drive Report (drive.txt)\n" + driveText;
                // What was read this round, newest kept longest: whole answers, never part of one.
                const auto readsAt = [&](std::size_t room) {
                    std::string held;
                    for (auto answer = zoomedReads.rbegin(); answer != zoomedReads.rend() && measured.tokens(held) + measured.tokens(*answer) <= room; ++answer)
                        held = *answer + "\n" + held;
                    return held.empty() ? held : "# Zoomed-In Source Lines (from your READ requests)\n" + held + "\n";
                };
                const std::string previous = previousReply.empty() ? std::string{} : std::format("# Your Previous Reply ({})\n{}", previousFate, previousReply);
                const std::string user = composeTurn({{"request", "# Request\n" + request + "\n\n", 9, 0, {}},
                                                      {"brief", briefText.empty() ? briefText : briefText + "\n\n", 8, 0, fitted(briefText, asksAll ? "@brief/brief.md" : "")},
                                                      {"view", sourcesAt(sourceRoom * static_cast<std::size_t>(3 - netTry) / 3), 4, turnRoom / 16, sourcesAt},
                                                      {"tests", tests, 9, 0, {}},
                                                      {"supplied", supplied.empty() ? supplied : supplied + "\n", 9, 0, {}},
                                                      {"checks", checks, 9, 0, {}},
                                                      {"drive", drive.empty() ? drive : drive + "\n\n", 3, 0, fitted(drive, asksAll ? "@drive/drive.txt" : "")},
                                                      {"failures", "# Failing Tests, Drive & Visual Findings\n" + visionNote + lastSummary + "\n", 9, 0, {}},
                                                      {"reads", readsAt(turnRoom), 5, turnRoom / 16, readsAt},
                                                      {"note", extraNote.empty() && unapplied.empty() ? std::string{} : "# Previous Attempt Note\n" + extraNote + "\n" + unapplied + "\n", 9, 0, {}},
                                                      {"refused", earlierRefused.empty() ? std::string{} : "# Edits Refused In Earlier Rounds\n" + earlierRefused + "\n", 9, 0, {}},
                                                      {"previous", previous.empty() ? previous : previous + "\n\n", 1, 0, fitted(previous)}},
                                                     focus);
                ++calls;
                // Drop attached screenshot on final retry in case a text-only model rejects image_url.
                const std::vector<std::string> tryImgs = (netTry < 2) ? repImageUris : std::vector<std::string>{};
                if (asksAll)
                    desk.emplace(agent::ContextScope::open(dir, &*plan, {agent::ContextRole::validator, {}, round, engine->vision}), *runStore, storeDir);
                std::string repairSystem = renderPrompt("validator/repair-system", surfaceWords);
                if (asksAll) repairSystem += "\n" + agent::howToAsk(desk->scope());
                std::vector<ChatMessage> repMsgs{{"system", std::move(repairSystem)}, {"user", user, tryImgs}};
                const std::string trySuffix = netTry > 0 ? ("-try" + std::to_string(netTry)) : std::string{};
                agent::ModelCall repCall{std::format("call/validator/repair/r{}-a{}{}", round, attempt, trySuffix),
                                         std::format("validator repair r{} a{}{}", round, attempt, trySuffix),
                                         "validator", std::format("repair-r{}-a{}{}", round, attempt, trySuffix), "validator", attempt, calls};
                if (asksAll) {
                    const ProjectTexts repairFiles = readRepairFiles(project);
                    agent::ContextCall askedCall{
                        .engine = *engine,
                        .call = repCall,
                        .timeoutSec = timeoutSec,
                        .limit = [&](const std::vector<ChatMessage>& m) { return replyLimit(*engine, m); },
                        .reply = maxTokens,
                        .then = "Now reply with surgical === EDIT: <path> === patches to fix the root causes.",
                        .answers = [](std::string_view text) {
                            const std::string_view trimmed = text::trimmedBlock(text);
                            return text.contains("=== EDIT:") || text.contains("=== FILE:") || trimmed.starts_with("NOTHING TO REPAIR");
                        },
                        .holdsPass = [](std::string_view text) {
                            return text::trimmedBlock(text).starts_with("NOTHING TO REPAIR");
                        },
                    };
                    askedCall.own = &repairFiles;
                    repReply = agent::askWithContext(model, &*desk, repMsgs, askedCall);
                    repCall = askedCall.call;
                } else {
                    repReply = model.ask(*engine, repMsgs, repCall, replyLimit(*engine, repMsgs), timeoutSec);
                }
                asked = repCall;
                asked.section = "repair";   // one run of refusals across the rounds
                if (repReply || !askSmaller(repMsgs)) break;
            }
            if (!repReply) {
                std::println(stderr, "llm-validate: repair r{} a{}: {}", round, attempt, repReply.error());
                for (const auto& [path, body] : bestSources) files::writeFile(project / path, body);
                return 2;
            }

            const RepairEdits repair = applyRepairReply(repReply->content, readRepairFiles(project), l1Tests, surface.kind);
            // A retry is shown what it replied, what became of it (else its text reads as part of the sources shown), and which parts of it were not applied.
            previousReply = repReply->content;
            previousFate = "it held no edit";
            unapplied.clear();
            for (const auto& problem : repair.problems) {
                unapplied += "- not applied: " + problem + "\n";
                keepRefused("not applied: " + problem, lastSummary, !repReply->replayed);
            }
            const auto requests = parseReadRequests(repReply->content);
            if (!asksAll && repair.hasEdits) desk->unserved(requests, {asked.key, *repReply});   // the edit stands
            if (!repair.hasEdits) {
                // A reply of reads costs no attempt while it asks for something new (the one read rule of every worker, with its runaway ceiling).
                if (!asksAll) {
                    const agent::ContextAnswer shown = requests.empty() ? agent::ContextAnswer{}
                        : desk->answer(requests, readRepairFiles(project), agent::roomWithin(*engine, maxTokens), {asked.key, *repReply});
                    if (shown.fresh && !shown.costs) {
                        previousFate = "read requests, answered above";
                        for (const auto& part : shown.parts)
                            if (part.fresh) zoomedReads.push_back(part.found.text);
                        extraNote = "Your requested source lines are shown above under 'Zoomed-In Source Lines'. Now reply with surgical === EDIT: <path> === patches to fix the root causes.";
                        --attempt;
                        continue;
                    }
                }
                // No edit is the engineer's answer that nothing is to be repaired. A reviewer's finding can be wrong, so the review is asked once more with the
                // reason, and its new verdict stands; what was run is not argued with (calc-haiku-10: "no repair is needed" six times, each refused as no edit).
                if (!factsOpen && openVis.ran && !openVis.passed && !visualDisputed) {
                    visualDisputed = true;
                    const VisualReviewOutcome again = runVisualReview(std::format("r{}-a{}", round, attempt), "# Findings In Dispute\n" + openVis.findings +
                                                                      "\n# Why The Repair Engineer Found Nothing To Repair\n" + fitText(repReply->content, documentRoom) + "\n");
                    if (agent::providerStopped()) break;
                    if (again.ran) keepWithdrawn(dir, openVis.findings, again.findings, fitText(repReply->content, documentRoom));
                    if (again.ran && again.passed) {
                        fixed = true;
                        unresolvedCount = 0;
                        reportMd << "- Nothing to repair (attempt " << attempt << "): the visual review, given the engineer's reason, withdrew its findings.\n\n";
                        break;
                    }
                    if (again.ran) {
                        openVis = again;
                        lastSummary = formatFailureSummary(rep) + "\nVisual review findings:\n" + again.findings;
                    }
                }
                extraNote = renderPrompt(factsOpen ? "validator/repair-facts-stand" : "validator/repair-findings-stand");
                // The same answer to the same failures: no edits for another round's findings is no repeat.
                if (model.refused(asked, {.kind = "repair-without-edits", .reason = extraNote, .reply = repReply->content, .same = extraNote + lastSummary}) >= agent::kRefusalsToStop) break;
                continue;
            }

            if (repair.changed.empty()) {
                previousFate = "refused: none of it was applied, the files shown are without it";
                extraNote = repair.problems.empty() ? "Your edits leave every file as it is." : "None of your edits was applied:";
                if (model.refused(asked, {.kind = "repair-edits-refused", .reason = extraNote + "\n" + unapplied, .reply = repReply->content}) >= agent::kRefusalsToStop) break;   // refused for the same thing twice running
                continue;
            }
            // Snapshot modified files so we can roll back cleanly on L1 regression or patch mismatch.
            std::map<std::string, std::optional<std::string>> snapshot;
            std::vector<PlanFile> acceptedEdits;
            for (const auto& [path, content] : repair.changed) acceptedEdits.push_back({path, content});
            for (const auto& e : acceptedEdits) {
                const fs::path target = project / e.path;
                if (!snapshot.contains(e.path))
                    snapshot[e.path] = fs::exists(target, ec) ? std::optional<std::string>{files::slurp(target)} : std::nullopt;
                files::writeFile(target, e.content);
                if (repaired.insert(e.path).second) {
                    std::string list;
                    for (const auto& one : repaired) list += one + "\n";
                    files::writeFile(repairedList, list);
                }
                if (e.path == artefact::projectChecks.file && !keepArtefact(dir, artefact::projectChecks, {}, e.content, "validator"))
                    std::println(stderr, "llm-validate: could not record repaired project-checks.json");
            }

            // Undone and refused; true when it broke the same tests as the reply before it, which ends the round's repairs.
            const auto rollBack = [&](const std::string& broke, const RunReport& run) {
                putBack(snapshot);
                undoneFor = formatFailureSummary(run);
                previousFate = "rolled back: it broke the unit tests, the files shown are without it";
                extraNote = "Rolled back: edit regressed " + broke + ":\n" + formatFailureSummary(run);
                std::string edited;
                for (const auto& e : acceptedEdits) edited += (edited.empty() ? "" : ", ") + e.path;
                keepRefused("undone: an edit of " + edited + " broke the " + broke, lastSummary, !repReply->replayed);
                return model.refused(asked, {.kind = "repair-rolled-back", .reason = extraNote, .reply = repReply->content}) >= agent::kRefusalsToStop;
            };
            // Fast scoped L1 ratchet: run only L1 test files affected by the edited modules first (full L1 verified before accepting `fixed`).
            const auto affectedL1 = selectAffectedL1(l1List, acceptedEdits, project);
            const RunReport l1Rep = runSuite(affectedL1);
            if (!l1Rep.complete || l1Rep.leafFailed() > 0 || !l1Rep.loadErrors.empty() || !l1Rep.buildErrors.empty()) {
                if (rollBack("protected L1 unit tests", l1Rep)) break;
                continue;
            }

            // Run only L2/L3 integration & system tests (avoid re-running all 22 L1 files twice per attempt!).
            std::vector<std::string> l2l3List;
            for (const auto& t : listTests(project, kit.testSuffix)) {
                if (!l1Tests.contains(t)) l2l3List.push_back(t);
            }
            const RunReport fullRep = l2l3List.empty() ? l1Rep : runSuite(l2l3List);
            bool testsClean = fullRep.complete && fullRep.leafFailed() == 0 && fullRep.loadErrors.empty() && fullRep.buildErrors.empty() && fullRep.leafCount() > 0;
            // Before declaring testsClean, verify the full L1 suite if we only ran a scoped subset above.
            if (testsClean && affectedL1.size() < l1List.size()) {
                const RunReport fullL1Rep = runSuite(l1List);
                if (!fullL1Rep.complete || fullL1Rep.leafFailed() > 0 || !fullL1Rep.loadErrors.empty() || !fullL1Rep.buildErrors.empty()) {
                    if (rollBack("full L1 unit suite", fullL1Rep)) break;
                    continue;
                }
            }
            // The edit stands from here: what fails is what fails with it. A rolled-back one leaves the findings as they were.
            recordSuiteIssues(fullRep, round);
            lastSummary = formatFailureSummary(fullRep);
            extraNote.clear();
            std::vector<std::string> curDriveDefects = initDriveDefects;
            VisualReviewOutcome curVis = visInit;
            if (testsClean || !initDriveDefects.empty() || !visInit.passed) {
                refreshDrive();
                recordDriveIssues(round);
                curDriveDefects = openDriveDefects(std::move(curDriveDefects));
                if (curDriveDefects.empty() || testsClean) curVis = runVisualReview(std::format("r{}-a{}", round, attempt));
                if (agent::providerStopped()) break;
                if (!curVis.ran && !openVis.passed) curVis = openVis;   // nobody looked again: what was found still stands
                if (!curDriveDefects.empty()) {
                    lastSummary += "\nDrive defects:\n";
                    for (const auto& dd : curDriveDefects) lastSummary += "- " + dd + "\n";
                }
                if (curVis.ran && !curVis.passed && !curVis.findings.empty()) {
                    lastSummary += "\nVisual review findings:\n" + curVis.findings;
                }
            }
            factsOpen = !testsClean || !curDriveDefects.empty();
            openVis = curVis;
            const int curFailed = fullRep.leafFailed() + static_cast<int>(fullRep.loadErrors.size() + fullRep.buildErrors.size() + curDriveDefects.size()) + curVis.severityScore;
            if (fullRep.leafCount() > 0 && fullRep.loadErrors.empty() && fullRep.buildErrors.empty() && curFailed < bestFailed) {
                bestFailed = curFailed;
                bestSources = readProductSources(project, kit.testSuffix);
            }
            if (testsClean && curDriveDefects.empty() && curVis.passed) {
                fixed = true;
                if (judgedWhole(curVis)) unresolvedCount = 0;   // the full suite, the drive and the visual review all ran, and none found anything
                // both runs of this attempt: the module tests kept and the validation checks (calc-haiku-9 counted only the checks as "total")
                const int moduleTests = l2l3List.empty() ? 0 : l1Rep.leafCount();
                reportMd << "- Repaired on attempt " << attempt << " (" << moduleTests << " module tests re-run and " << fullRep.leafCount()
                         << " validation tests passing, 0 failed; " << surface.driveWord() << " drive: " << driveWord() << "; visual review: " << curVis.word() << ").\n\n";
                model.accepted(asked);
                break;
            }
            // Kept, and not enough. Counted, and told when nothing moved, but no stop: each is a different edit to a product that holds the one before it,
            // and a second cause shows only once the first is mended. The attempts of a round, and two idle rounds, bound it.
            // A drive that did not check the page says nothing of this edit: what stood before still stands, and is no repeat.
            const bool checked = readDrive(driveText).notChecked.empty();
            const int unmoved = checked ? model.refused(asked, {.kind = "repair-still-fails", .reason = lastSummary, .reply = repReply->content}) : 0;
            previousFate = std::string{unapplied.empty() ? "applied: the files shown hold it" : "applied in part: the files shown hold the rest of it"} +
                           (!checked ? ", but the page was not checked again, so what is listed above still stands" :
                            unmoved > 1 ? ", and what is listed above fails exactly as it did before it" : ", and what is listed above still fails");
        }

        if (agent::providerStopped()) {   // an edit nobody judged is not kept
            for (const auto& [path, body] : bestSources) files::writeFile(project / path, body);
            return 2;
        }
        if (!fixed) {
            for (const auto& [path, body] : bestSources) files::writeFile(project / path, body);
            ++unresolvedCount;
            reportMd << "- **UNRESOLVED** after " << attemptsMade << " repair attempt(s) (best score: " << bestFailed << " remaining, down from " << initialFailed << "):\n```\n" << lastSummary << "```\n\n";
            if (!undoneFor.empty())
                reportMd << "An edit was undone because it broke a module's own tests, which a repair may not change. If such a test and a failing check ask "
                            "opposite things, no repair satisfies both:\n```\n" << undoneFor << "```\n\n";
        }
        if (fixed || bestFailed < initialFailed) {
            refreshDrive();
        }
        idleRounds = !fixed && bestFailed >= initialFailed ? idleRounds + 1 : 0;
        if (idleRounds == 2) {
            reportMd << "- Stopped: two rounds in a row improved nothing.\n\n";
            break;
        }
    }

    // Re-deliver (what the kit delivers made again, a fresh drive of it and an updated report.md).
    events::progress(validationRounds, validationRounds + 1, "re-delivering validated product");
    RunRequest delivReq;
    delivReq.kit = &kit;
    delivReq.ws.root = project;
    delivReq.tests = (unresolvedCount == 0) ? listTests(project, kit.testSuffix) : l1List;
    delivReq.deadline = Deadline{seconds{300}};
    delivReq.perStep = seconds{180};
    delivReq.perTest = seconds{60};
    delivReq.perCheck = seconds{30};
    delivReq.network = false;
    delivReq.drive = !driveStands();
    const Delivery done = runner->deliver(delivReq);
    takeDrive(done.driven);
    publishProductEvidence();
    if (done.ok) writeReport(*plan, kit, done, dir);

    const DriveReading finalDrive = readDrive(driveText);
    recordDriveIssues(validationRounds + 1);
    if (finalDrive.driven) {
        reportMd << "## Final " << (surface.kind == Surface::Kind::page ? surface.driver : surface.drive) << " Drive Validation\n- **" << finalDrive.verdict() << "**";
        if (!finalDrive.notChecked.empty()) reportMd << ": the " << surface.noun << " was not checked to its end (" << finalDrive.notChecked << ")";
        reportMd << "\n";
        for (const DriveDefect& d : finalDrive.defects) reportMd << "  - " << d.text << "\n";
        reportMd << "```\n" << driveText << "```\n\n";
    }
    if (driveStrict && !finalDrive.defects.empty()) ++unresolvedCount;

    VisualReviewOutcome finalVis = runVisualReview("final");
    if (agent::providerStopped()) return 2;   // before the report, the store and any roll back of an enhancement
    if (finalDrive.driven && !finalVis.ran && finalVis.notRun.empty())
        finalVis.notRun = !engine->vision ? "engine cannot see pictures (vision=0)" : "no screenshots captured by the drive";
    std::vector<std::string> deficiencies;
    if (!finalVis.notRun.empty()) {
        reportMd << "## Final Visual Review\n- **NOT REVIEWED**: nobody looked at the screenshots (" << finalVis.notRun << ")\n\n";
        if (const auto rec = recordHarnessFinding(dir, "visual-review-not-run", finalVis.notRun, "call/validator/visual/final"); !rec)
            std::println(stderr, "llm-validate: {}", rec.error());
        deficiencies.push_back("visual-review-not-run: " + finalVis.notRun);
    }
    if (finalVis.ran) {
        if (const auto closed = closeHarnessFinding(dir, "visual-review-not-run", "final visual review ran", "call/validator/visual/final"); !closed)
            std::println(stderr, "llm-validate: {}", closed.error());
        reportMd << "## Final Visual Review\n- **" << (finalVis.passed ? "PASS" : "FAIL") << "**\n";
        if (!finalVis.findings.empty()) reportMd << finalVis.findings;
        reportMd << "\n";
        if (!finalVis.passed && driveStrict) ++unresolvedCount;
    }
    if (!deficiencies.empty()) {
        reportMd << "## Deficiencies\n";
        for (const std::string& d : deficiencies) reportMd << "- " << d << "\n";
        reportMd << "\n";
    }
    if (fs::exists(dir / "report.md", ec)) {
        if (!files::writeFile(dir / "report.md", withValidationDeficienciesSection(files::slurp(dir / "report.md"), deficiencies)))
            std::println(stderr, "llm-validate: failed to update report.md with validation deficiencies");
    }

    if (!moduleTests.empty()) {   // the modules' own tests, run once more on the product as delivered: the report says what they did, not what they were meant to do
        std::vector<std::string> files;
        for (const auto& [module, file] : moduleTests)
            if (fs::exists(project / file) && !std::ranges::contains(files, file)) files.push_back(file);
        const RunReport moduleRun = files.empty() ? RunReport{} : runSuite(files);
        for (auto& [module, file] : moduleTests) file = std::ranges::contains(files, file) ? testFileReading(moduleRun, file) : file + ": not in the product";
    }
    if (!contradictions.empty()) {
        reportMd << "## Contradictions left in the design\n\nFor the design's owner: the validation found the module design to say something else than the design brief here, and the change it asked for was not made.\n\n";
        for (const std::string& one : contradictions) reportMd << "- " << one << "\n";
        reportMd << "\n";
    }
    reportMd << observableTable(observables, finalDrive, moduleTests);
    reportMd << obligationTable(obligations, modules);
    // A page nobody checked is neither passed nor failed: when nothing else stands against the product, the run is paused for the harness's or the host's repair,
    // and when the browser could not start, whatever else was found is not the product's either.
    const bool noBrowser = driveText.contains("S0Q-INFRA:");
    const bool unverified = noBrowser || (driveStrict && done.ok && unresolvedCount == 0 && !finalDrive.notChecked.empty());
    if (unverified) {
        const std::string why = noBrowser ? "the browser could not start" : "the drive did not check the " + std::string{surface.noun} + ": " + finalDrive.notChecked;
        reportMd << "## " << surface.drive << "\n- **NOT VERIFIED**: " << why << "\n\n";
        if (const auto rec = recordHarnessFinding(dir, noBrowser ? "browser-not-started" : "drive-not-checked", why, latestKey(dir, artefact::drive)); !rec)
            std::println(stderr, "llm-validate: {}", rec.error());
    }
    if (const auto written = writeArtefact(dir, artefact::validationReport, {}, reportMd.str(), "validator"); !written)
        std::println(stderr, "llm-validate: {}", written.error());
    if (done.ok && unresolvedCount == 0 && !unverified) {
        if (const auto closed = closeOpenValidationIssues(dir, ValidationIssueKind::systemTest, std::format("final delivery passed ({} tests)", done.passed),
                                                          validationRounds + 1, latestKey(dir, artefact::validationReport)); !closed)
            std::println(stderr, "llm-validate: {}", closed.error());
    }

    if (unverified) {
        std::println(stderr, "VALIDATION NOT VERIFIED: {} (see validation-report.md)", finalDrive.notChecked);
        (void)publishResult(R"({"failureClass":"harness_defect"})");
        return 1;
    }
    std::erase_if(repaired, [&](const std::string& path) { return isCheckFile(path) || l1Tests.contains(path); });
    if (!done.ok || unresolvedCount > 0) {
        std::vector<std::string> discarded = failingChecks(reportMd.str());
        for (std::string& one : discarded)
            for (auto at = one.find("**"); at != std::string::npos; at = one.find("**")) one.erase(at, 2);   // said of another version: no verdict of this one
        const auto restored = restoreValidated(dir, *plan, {}, discarded);
        if (!restored) std::println(stderr, "llm-validate: the enhancement could not be taken back: {}", restored.error());
        else if (*restored) {
            std::println("ENHANCEMENT ROLLED BACK: the improved product did not pass validation; the version that had passed is put back");
            return 0;
        }
        std::println(stderr, "VALIDATION FAIL: {} unresolved integration/system issue(s) (see validation-report.md)", unresolvedCount + (done.ok ? 0 : 1));
        return 1;
    }
    if (const auto kept = keepValidated(dir, *plan, repaired); !kept) {
        std::println(stderr, "llm-validate: {}", kept.error());
        return 1;
    }
    std::println("VALIDATION PASS: {} sys-* test file(s) added, {} total tests passed, {} model call(s)", sysTestsCreated.size(), done.passed, calls);
    return 0;
}

int runLlmValidator(const std::vector<std::string>& args)
{
    return agent::providerBound([&] { return llmValidator(args); });
}

}  // namespace sub0squad
