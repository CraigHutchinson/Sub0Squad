#include "text_util.hpp"
#include "sub0squad/verdict.hpp"

#include "report_json.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/supplied.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <format>
#include <map>
#include <regex>
#include <sstream>

namespace sub0squad {

namespace {

constexpr std::size_t kShownFindings = 12, kShownFailures = 6, kShownBytes = 1300, kNamed = 12;

/// Whether a line is a comment in the syntax of any kit's test files (`//`, `/*`, `*`, `#`).
[[nodiscard]] bool isCommentLine(const std::string& line)
{
    const auto at = line.find_first_not_of(" \t\r");
    if (at == std::string::npos) return false;
    return line.compare(at, 2, "//") == 0 || line.compare(at, 2, "/*") == 0 || line[at] == '*' || line[at] == '#';
}

/// A comment line as plain text: its leader (`//`, `/*`, `*`, `#`) and a closing `*/` taken off.
[[nodiscard]] std::string commentText(std::string line)
{
    const auto start = line.find_first_not_of(" \t\r/*#");
    line = start == std::string::npos ? std::string{} : line.substr(start);
    while (!line.empty() && (line.back() == ' ' || line.back() == '\t' || line.back() == '\r' || line.back() == '/' || line.back() == '*')) line.pop_back();
    return line;
}

/// Whether `line` opens a test call whose title is on the next line (`test(` alone).
[[nodiscard]] bool opensTest(std::string line)
{
    while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
    return line.ends_with("test(") || line.ends_with("it(");
}

/// The comment lines that touch each declaration of the test `name` (blank lines ignored), one text per declaration: the whole block above it, past any
/// decorator, and the block that opens its body, where models write it as often (calc-haiku-12: a `guard` there was read as no intent).
[[nodiscard]] std::vector<std::string> notesAbove(const std::vector<std::string>& sources, const std::string& name)
{
    // A runner may report `Class.method`; the source declares the method alone. A JavaScript title has spaces and stays whole.
    const auto dot = name.contains(' ') ? std::string::npos : name.rfind('.');
    const std::string declared = dot == std::string::npos ? name : name.substr(dot + 1);
    std::vector<std::string> notes;
    for (const auto& source : sources) {
        std::istringstream in(source);
        std::vector<std::string> above;   // the lines before, blank ones left out
        std::size_t body = std::string::npos;   // the indent of the last declaration while its body has only had comments; npos otherwise
        for (std::string line; std::getline(in, line);) {
            if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
            const auto indent = line.find_first_not_of(" \t");
            if (body != std::string::npos && isCommentLine(line) && indent > body) notes.back() += (notes.back().empty() ? "" : "\n") + commentText(line);
            else body = std::string::npos;
            // the name must end where it is written, so `test_case_1` does not claim `test_case_10`
            const auto at = line.find(declared);
            const auto after = at == std::string::npos ? std::string::npos : at + declared.size();
            const bool whole = at != std::string::npos && (after >= line.size() || (!std::isalnum(static_cast<unsigned char>(line[after])) && line[after] != '_'));
            const bool declares = whole && (line.contains("test(") || line.contains("it(") || line.contains("def " + declared) || line.contains("TEST") ||
                                            (!above.empty() && opensTest(above.back())));
            if (declares) {
                std::size_t top = above.size();
                const auto decorates = [](const std::string& l) { return l[l.find_first_not_of(" \t\r")] == '@'; };
                while (top > 0 && (opensTest(above[top - 1]) || decorates(above[top - 1]))) --top;
                std::string text;
                for (; top > 0 && isCommentLine(above[top - 1]); --top) text = commentText(above[top - 1]) + (text.empty() ? "" : "\n") + text;
                notes.push_back(std::move(text));
                const char last = line[line.find_last_not_of(" \t\r")];
                if (last == '{' || last == ':' || last == '(') body = indent;
            }
            above.push_back(line);
        }
    }
    return notes;
}

/// The text after `marker` up to `stop` (or the end of the line); nullopt when the line has no marker.
[[nodiscard]] std::optional<std::string> textAfter(const std::string& line, std::string_view marker, std::string_view stop = {})
{
    const auto at = line.find(marker);
    if (at == std::string::npos) return std::nullopt;
    std::string rest = line.substr(at + marker.size());
    if (!stop.empty())
        if (const auto cut = rest.find(stop); cut != std::string::npos) rest.erase(cut);
    return std::string{text::trimmedLine(rest)};
}

/// The intent a block of comment lines declares.
[[nodiscard]] TestIntent intentOfNotes(const std::string& notes)
{
    TestIntent intent;
    std::istringstream in(notes);
    for (std::string line; std::getline(in, line);) {
        if (const auto said = textAfter(line, "intent:", "covers:"); said && intent.kind == IntentKind::unstated && intent.problem.empty()) {
            const auto end = said->find_first_not_of("abcdefghijklmnopqrstuvwxyz-");
            const std::string word = said->substr(0, end);
            std::string rest = end == std::string::npos ? std::string{} : std::string{text::trimmedLine(std::string_view{*said}.substr(end))};
            if (word == "new") intent.kind = IntentKind::fresh;
            else if (word == "preserve") intent.kind = IntentKind::preserve;
            else if (word == "fix") intent.kind = IntentKind::fix;
            else if (word == "guard") intent.kind = IntentKind::guard;
            else intent.problem = word.empty() ? std::string{"`intent:` names nothing"} : std::format("`intent: {}` is not an intent", word);
            if (intent.kind == IntentKind::guard) {
                if (rest.starts_with(':')) intent.reason = text::trimmedLine(std::string_view{rest}.substr(1));
                if (intent.reason.empty()) intent.problem = "a `guard` says why the test rightly passes before the change: write `intent: guard: <reason>`";
            }
        }
        if (const auto ids = textAfter(line, "covers:")) {
            std::string token;
            const auto take = [&] {
                if (token.empty()) return;
                const bool id = (token[0] == 'a' || token[0] == 'R') && token.size() > 1 && std::ranges::all_of(token.substr(1), [](unsigned char c) { return std::isdigit(c) != 0; });
                if (id) intent.covers.push_back(token);
                else if (intent.problem.empty()) intent.problem = std::format("`covers: {}` is not a statement id (a1, a2, ... or R1, ...)", token);
                token.clear();
            };
            for (const char c : *ids) {
                if (c == ',' || c == ' ' || c == '\t') take();
                else token += c;
            }
            take();
        }
    }
    return intent;
}

/// Whether the FIRST error says that a module does not provide what another needs. Only the first counts: after a syntax error a compiler
/// reports undeclared names that are its own confusion, not a gap between modules.
/// Whether a `... is not a function` line is about something the tests import: `input.removeAttribute` on a value of the test's own is a plain failing
/// test, not a module that lacks an export (calc-17: the developer was told to add names it already had). With no imports on record, it may be either.
[[nodiscard]] bool aboutAnImport(const std::string& line, const std::vector<std::string>& imported)
{
    if (imported.empty()) return true;
    const auto at = line.find(" is not a function");
    const auto from = line.find_last_of(" :(", at == 0 ? 0 : at - 1);
    const std::string subject = line.substr(from == std::string::npos ? 0 : from + 1, at - (from == std::string::npos ? 0 : from + 1));
    for (std::size_t start = 0; start < subject.size();) {
        const auto dot = std::min(subject.find('.', start), subject.size());
        const std::string name = subject.substr(start, dot - start);
        start = dot + 1;
        for (std::string one : imported) {
            const auto open = one.find("imports"), close = one.find(" from ");
            if (open == std::string::npos) continue;
            one = one.substr(open + 7, close == std::string::npos ? std::string::npos : close - open - 7);
            std::ranges::transform(one, one.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            std::istringstream words(one);
            for (std::string word; words >> word;) {
                std::erase_if(word, [](char c) { return c == '{' || c == '}' || c == ','; });
                if (word == name) return true;
            }
        }
    }
    return false;
}

/// `text` with only what a page line (`kPageLine`) says of the page's errors: the console and the elements hold words that say nothing of how a test ended.
[[nodiscard]] std::string withoutPageState(std::string text)
{
    const auto page = text.find(kPageLine);
    if (page == std::string::npos) return text;
    constexpr std::string_view kErrors = "page errors: ";
    const auto from = text.find(kErrors, page);
    std::string errors = from == std::string::npos ? std::string{} : text.substr(from, text.find("; console: ", from) - from);
    if (errors.ends_with(": none")) errors.clear();
    return text.substr(0, page) + errors;
}

/// The stubs of other items that the pages of the failed tests were given: no change to the item's own files alters what they do. A test that was not run by
/// itself is read as having opened what its file did.
[[nodiscard]] std::string stubsServed(const GateObservation& seen)
{
    std::string out;
    const auto given = [](const std::vector<ServedPage>& pages, const std::string& path, const std::string& test) {
        return std::ranges::any_of(pages, [&](const ServedPage& page) { return (test.empty() || page.test == test) && std::ranges::contains(page.files, path); });
    };
    for (const OtherFile& other : seen.others) {
        if (!other.stub) continue;
        const auto& path = other.path;
        const auto& owner = other.writer;
        const bool served = std::ranges::any_of(seen.run->leaves(), [&](const TestResult* t) {
            return t->outcome == TestOutcome::failed && (t->served.empty() ? given(seen.run->served, path, t->file) : given(t->served, path, {}));
        });
        if (served) out += std::format("The {} these tests were served is still the scaffold's stub, not the finished file: '{}' writes it and is not built before this item.\n", path, owner);
    }
    if (!out.empty()) out += "What a test needs of a stub no file of yours can give it: if that is what fails, raise a CONCERN that names the test and the file.\n";
    return out;
}

[[nodiscard]] bool namesMissingSymbol(const std::string& text, const std::vector<std::string>& imported = {})
{
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        line = withoutPageState(std::move(line));
        std::ranges::transform(line, line.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (!line.contains("error") && !line.contains("undefined reference")) continue;
        for (const std::string_view sign : {"does not provide an export named", "cannot import name", "undefined reference to", "is not a member of", "no member named",
                                            "was not declared in this scope", "has no attribute", "is not exported", "no module named"})
            if (line.contains(sign)) return true;
        if (line.contains("is not a function")) return aboutAnImport(line, imported);
        return false;
    }
    return false;
}

/// `  file:line:column: error: message`, the shape every compiler finding is shown in (the mends table reads it).
[[nodiscard]] std::string located(const Diagnostic& d)
{
    std::string at = d.file;
    if (d.line) at += std::format(":{}", d.line);
    if (d.line && d.column) at += std::format(":{}", d.column);
    const bool says = d.message.contains("error:") || d.message.contains("undefined reference");
    return std::format("  {}{}{}{}\n", at, at.empty() ? "" : ": ", says ? "" : "error: ", d.message);
}

[[nodiscard]] std::string locatedList(const std::vector<Diagnostic>& list)
{
    std::string out;
    for (std::size_t i = 0; i < list.size() && i < kShownFindings; ++i) out += located(list[i]);
    if (list.size() > kShownFindings) out += std::format("  (and {} more)\n", list.size() - kShownFindings);
    return out;
}

/// One failed test as a worker reads it.
[[nodiscard]] std::string failText(const TestResult& t)
{
    const std::string name = std::format("{} - {}", t.number, t.name);
    if (t.message.starts_with("CHECK_EQ failed\n")) return std::format("FAIL {}: {}", name, t.message);   // the line diff says it all
    std::string out = std::format("FAIL {}{}{}\n", name, t.message.empty() ? "" : ": ", t.message);
    if (!t.expected.empty() || !t.actual.empty()) {
        std::string where;
        if (!t.file.empty()) where = std::format(" ({}:{})", t.file.substr(t.file.rfind('/') + 1), t.line);
        out += std::format("  the test expected {} but the code gave {}{}\n", t.expected, t.actual, where);
    }
    return out;
}

[[nodiscard]] std::vector<const TestResult*> failedLeaves(const RunReport& run)
{
    std::vector<const TestResult*> out;
    for (const auto* t : run.leaves())
        if (t->outcome == TestOutcome::failed) out.push_back(t);
    return out;
}

[[nodiscard]] std::string failuresText(const std::vector<const TestResult*>& failed)
{
    std::string out;
    std::size_t shown = 0;
    for (; shown < failed.size() && shown < kShownFailures && out.size() <= kShownBytes; ++shown) out += failText(*failed[shown]);
    if (shown < failed.size()) out += std::format("(and {} more failing)\n", failed.size() - shown);
    return out;
}
[[nodiscard]] std::string failuresText(const RunReport& run) { return failuresText(failedLeaves(run)); }

[[nodiscard]] Diagnostic testFinding(const TestResult& t, FailureClass cls)
{
    Diagnostic d;
    d.cls = cls;
    d.test = t.name;
    d.file = t.file;
    d.line = t.line;
    d.message = t.message.empty() ? std::string{"the test failed"} : t.message;
    d.expected = t.expected;
    d.actual = t.actual;
    d.hint = "make this test pass";
    return d;
}

/// The names of the top-level or leaf tests that ran, as the minimum counts them.
[[nodiscard]] std::vector<std::string> counted(const RunReport& run, const JudgeRules& rules)
{
    std::vector<std::string> names;
    for (const auto& t : run.tests) {
        const bool ran = t.outcome == TestOutcome::passed || t.outcome == TestOutcome::failed;
        if (ran && (rules.countSubtests ? t.leaf : t.parent.empty())) names.push_back(t.name);
    }
    return names;
}

[[nodiscard]] std::string listed(const std::vector<std::string>& names)
{
    std::string out;
    for (std::size_t i = 0; i < names.size() && i < kNamed; ++i) out += (i ? ", " : "") + names[i];
    if (names.size() > kNamed) out += std::format(" (and {} more)", names.size() - kNamed);
    return out;
}

/// Set the failing verdict's class and text, and put `findings` (the first cause) before what is there.
void refuse(Verdict& v, FailureClass cls, std::vector<Diagnostic> findings, const std::string& headline, const std::string& body, const std::string& next)
{
    v.outcome = failureCategory(cls) == FailureCategory::harness ? Outcome::infra : Outcome::fail;
    v.cls = cls;
    for (auto& f : findings) {
        f.cls = cls;
        if (f.hint.empty()) f.hint = next;
    }
    v.findings.insert(v.findings.begin(), findings.begin(), findings.end());
    std::string text = std::format("GATE {}: {}\n{}", v.outcome == Outcome::infra ? "NOT RUN" : "FAIL", headline, body);
    if (!text.ends_with('\n')) text += '\n';
    v.forWorker = std::format("{}Next: {}\n", text, next);
}

/// A missing name between modules is not a bug in one file: say which names the tests need, so the ladder goes up a scope.
void refuseGap(Verdict& v, const GateObservation& seen, std::vector<Diagnostic> findings, const std::string& why)
{
    std::string body;
    if (!seen.importedNames.empty()) {
        body = "The tests need these names from the module (provide exactly these, with these spellings):\n";
        for (const auto& line : seen.importedNames) body += line + (line.ends_with('\n') ? "" : "\n");
    }
    refuse(v, FailureClass::interfaceGap, std::move(findings), "INTERFACE MISMATCH: " + why, body, "provide exactly the names the tests import, with these spellings.");
}

[[nodiscard]] const OtherFile* otherFile(const GateObservation& seen, const std::string& path)
{
    const auto at = std::ranges::find(seen.others, path, &OtherFile::path);
    return at == seen.others.end() ? nullptr : &*at;
}

/// The errors of the first step that failed: the check, the build, or the loading of a file.
[[nodiscard]] const std::vector<Diagnostic>& firstErrors(const GateObservation& seen)
{
    static const std::vector<Diagnostic> none;
    if (!seen.precheck.empty()) return seen.precheck;
    if (!seen.run) return none;
    return seen.run->buildErrors.empty() ? seen.run->loadErrors : seen.run->buildErrors;
}

/// The one judge of whether a failure is outside what the item can change; nullopt when it is not shown to be. Three proofs: every error is in files that fail
/// without the item's work too, a failed test, seen by itself, opened only pages that are other items' stubs and were given nothing of the item's, or every
/// failed test misuses its helper (`kMisuseMarker`) in a file another item wrote.
[[nodiscard]] std::optional<OutsideReach> outsideReach(const GateObservation& seen)
{
    OutsideReach out;
    std::string named;
    const auto blame = [&](const OtherFile& file) {
        if (std::ranges::contains(out.files, file.path)) return;
        out.files.push_back(file.path);
        out.writers.push_back(file.writer);
        for (const auto& id : file.uses) if (!std::ranges::contains(out.uses, id)) out.uses.push_back(id);
        named += std::format("{}{} ({})", named.empty() ? "" : ", ", file.path, file.writer.empty() ? "of the plan's scaffold" : "written by '" + file.writer + "'");
    };
    for (const std::string& path : errorsInOthers(seen))
        if (const OtherFile* file = otherFile(seen, path); file->broken) blame(*file);
    if (!out.files.empty()) {
        out.shared = seen.precheck.empty() && seen.run && !seen.run->buildErrors.empty();
        out.why = std::format("{} of {} fails without anything '{}' writes", out.shared ? "the build" : "the check", named, seen.item);
        return out;
    }
    if (seen.role != Role::code || !seen.precheck.empty() || !seen.run) return std::nullopt;
    const auto failed = failedLeaves(*seen.run);
    const bool misused = !failed.empty() && seen.run->complete && !seen.run->timedOut && std::ranges::all_of(failed, [&](const TestResult* t) {
        const OtherFile* file = otherFile(seen, t->file);
        return t->message.contains(kMisuseMarker) && file && !file->writer.empty();
    });
    if (misused) {
        for (const TestResult* t : failed) blame(*otherFile(seen, t->file));
        out.check = true;
        out.why = std::format("{} of {} tests failed because they ask what nobody can do (S0Q-MISUSE), in {}", failed.size(), seen.run->leafCount(), named);
        return out;
    }
    for (const TestResult* t : failed) {
        std::vector<const OtherFile*> stubs;
        const bool only = !t->served.empty() && std::ranges::all_of(t->served, [&](const ServedPage& page) {
            const auto document = std::ranges::find_if(page.files, [](const std::string& file) { return file.ends_with(".html") || file.ends_with(".htm"); });
            const OtherFile* stub = document == page.files.end() ? nullptr : otherFile(seen, *document);
            stubs.push_back(stub);
            return stub && stub->stub && std::ranges::none_of(page.files, [&](const std::string& file) { return std::ranges::contains(seen.files, file); });
        });
        if (!only) continue;
        for (const OtherFile* stub : stubs) blame(*stub);
        out.why = std::format("the test '{}' opens {}, which is still the scaffold's stub and loads nothing '{}' writes", t->name, named, seen.item);
        return out;
    }
    return std::nullopt;
}

void refuseOutside(Verdict& v, const GateObservation& seen, OutsideReach outside)
{
    std::vector<Diagnostic> findings = firstErrors(seen);
    std::string body = locatedList(findings);
    if (findings.empty()) {
        for (const auto* t : failedLeaves(*seen.run)) findings.push_back(testFinding(*t, FailureClass::outsideReach));
        body = failuresText(*seen.run) + stubsServed(seen);
        v.findings.clear();   // the failures are the first cause
    }
    for (auto& f : findings) f.hint.clear();
    refuse(v, FailureClass::outsideReach, std::move(findings), "NOT THIS ITEM'S FAULT: " + outside.why, body,
           std::string{"nothing: no file of this item can change it, and no attempt is charged. "} +
               (outside.check ? "The tests have to change." : "The plan's scaffold or the order of its items has to change."));
    v.outside = std::move(outside);
}

void refuseCompile(Verdict& v, const GateObservation& seen, const std::vector<Diagnostic>& errors, std::string_view what)
{
    const std::string list = locatedList(errors);
    if (namesMissingSymbol(list)) return refuseGap(v, seen, errors, std::format("{}:\n{}", what, list));
    const std::string& file = errors.front().file;
    refuse(v, FailureClass::compileError, errors, std::format("{}{}{}", what, file.empty() ? "" : ": ", file), list,
           "fix the first error above; the later ones may follow from it.");
}

void refuseInfra(Verdict& v, Diagnostic fault)
{
    if (failureCategory(fault.cls) != FailureCategory::harness)
        fault.cls = fault.message.starts_with("S0Q-INFRA: no ") ? FailureClass::toolMissing : FailureClass::harnessDefect;
    const FailureClass cls = fault.cls;
    const std::string message = fault.message;
    refuse(v, cls, {std::move(fault)}, std::format("the gate could not run, and this is not the worker's fault: {}", message), {},
           "provide the tool or repair the harness, then run the gate again; no code needs to change.");
}

/// A test file (or build of one) that never ran: row 6.
void refuseLoad(Verdict& v, const GateObservation& seen, const RunReport& run)
{
    std::vector<Diagnostic> errors = run.loadErrors;
    const bool cutShort = errors.empty();   // no file is known to have failed to load: only that the report stopped
    if (cutShort) {   // the report ends without a summary: a crash, or a runner that printed nothing
        Diagnostic d;
        d.message = run.note.empty() ? std::string{"the test run ended before it reported a result"}
                                     : std::format("the test run ended before it reported a result; it printed:\n{}", run.note);
        d.test = run.slowest;
        errors.push_back(std::move(d));
    }
    std::string list;
    for (std::size_t i = 0; i < errors.size() && i < kShownFindings; ++i) {
        const Diagnostic& d = errors[i];
        list += std::format("{}{}", d.test.empty() || d.test == d.file ? "" : std::format("  while loading {}:\n", d.test), located(d));
    }
    // The findings alone are searched: the "while loading" lines carry file names, which may themselves say "error".
    if (namesMissingSymbol(locatedList(errors))) return refuseGap(v, seen, errors, std::format("a file failed while loading:\n{}", list));
    const bool syntax = errors.front().message.contains("SyntaxError");
    const FailureClass cls = seen.role == Role::tests ? FailureClass::formatError : syntax ? FailureClass::compileError : FailureClass::testFailure;
    if (cutShort)
        return refuse(v, cls, errors, "the test run ended before it reported a result (this is not a test count)", list,
                      "read what it printed above; nothing shows which file or test ended it.");
    refuse(v, cls, errors, "a file failed while loading, so its tests did not run (this is not a test count)", list,
           "make the file load: fix the first error above.");
}

/// Whether a failed test failed because the run was cut off (a time limit, a kill, a crash), not because something it checks was false.
[[nodiscard]] bool endedInCrash(const TestResult& t)
{
    std::string text = withoutPageState(t.message);
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (const std::string_view sign : {"timed out", "did not finish", "cancelled", "segmentation fault", "aborted", "core dumped", "killed", "terminated by signal",
                                        "cannot find module", "err_module_not_found", "syntaxerror:",
                                        "document is not defined", "window is not defined", "navigator is not defined"})
        if (text.contains(sign)) return true;
    return false;
}

/// How a test came out where the intent rule looks at it (the baseline, or the stub run of a tester).
enum class Before { passed, assertion, crashed, absent, neutral };

[[nodiscard]] Before beforeOf(const TestResult& t)
{
    switch (t.outcome) {
    case TestOutcome::passed: return Before::passed;
    case TestOutcome::failed: return endedInCrash(t) ? Before::crashed : Before::assertion;
    default: return Before::neutral;   // skipped and todo tests did not run: they count neither way
    }
}

/// The baseline's test that is `t` (same name, and the same file where both say one); absent when it did not run there.
[[nodiscard]] Before baselineOf(const RunReport* baseline, const TestResult& t)
{
    if (!baseline) return Before::absent;
    for (const auto& b : baseline->tests)
        if (b.leaf && b.name == t.name && b.parent == t.parent && (b.file.empty() || t.file.empty() || b.file == t.file)) return beforeOf(b);
    return Before::absent;
}

[[nodiscard]] bool owns(const GateObservation& seen, const TestResult& t)
{
    return t.file.empty() || seen.ownTests.empty() || std::ranges::find(seen.ownTests, t.file) != seen.ownTests.end();
}

/// `source` with comments and strings blanked: the code a name can be used in. A quoted string ends with its line at the latest, so a quote the scan misreads
/// blanks no more than that.
[[nodiscard]] std::string codeOnly(const std::string& source)
{
    std::string out = source;
    for (std::size_t i = 0; i < source.size();) {
        const char c = source[i];
        const char next = i + 1 < source.size() ? source[i + 1] : '\0';
        std::size_t end = i + 1;
        if (c == '/' && next == '/') end = std::min(source.find('\n', i), source.size());
        else if (c == '/' && next == '*') {
            const auto close = source.find("*/", i + 2);
            end = close == std::string::npos ? source.size() : close + 2;
        }
        else if (c == '\'' || c == '"' || c == '`') {
            while (end < source.size() && source[end] != c && (c == '`' || source[end] != '\n')) end += source[end] == '\\' ? 2 : 1;
            end = std::min(end + 1, source.size());
        }
        else { ++i; continue; }
        std::fill(out.begin() + static_cast<std::ptrdiff_t>(i), out.begin() + static_cast<std::ptrdiff_t>(end), ' ');
        i = end;
    }
    return out;
}

/// Whether `source` may bind `name` somewhere: a declaration, an assignment, an import, a parameter or a destructuring pattern. It errs towards yes.
[[nodiscard]] bool mayBind(const std::string& source, const std::string& code, const std::string& name)
{
    std::string word;
    for (const char c : name) {
        if (c == '$') word += '\\';
        word += c;
    }
    const std::regex declared{std::format(
        R"((\b(const|let|var|function\*?|class|def|as|for|import|catch\s*\()\s*{0}(?![\w$]))|((^|[^\w$.]){0}\s*(=(?![=>])|=>))|(\b(globalThis|window|global)\.{0}(?![\w$]))|(\b(const|let|var)\s[^;\n]*,\s*{0}\s*([,;=]|$)))", word)};
    if (std::regex_search(source, declared)) return true;
    // A name inside brackets that are then assigned, iterated or given a body is a pattern or a parameter.
    const std::regex use{std::format(R"((^|[^\w$.]){}(?![\w$]))", word)};
    for (std::sregex_iterator it{code.begin(), code.end(), use}, end; it != end; ++it) {
        int depth = 0;
        for (std::size_t i = static_cast<std::size_t>(it->position() + it->length()); i < code.size(); ++i) {
            const char c = code[i];
            if (c == '(' || c == '[' || c == '{') ++depth;
            else if (c == ')' || c == ']' || c == '}') {
                if (depth > 0) { --depth; continue; }
                const auto next = code.find_first_not_of(" \t\r\n", i + 1);
                if (next == std::string::npos) break;
                const std::string_view rest = std::string_view{code}.substr(next);
                if ((rest.starts_with("=") && !rest.starts_with("==")) || rest.starts_with("of ") || rest.starts_with("in ") || rest.starts_with("from ")) return true;
                if (c == ')' && (rest.starts_with("{") || rest.starts_with(":"))) return true;
            }
        }
    }
    return false;
}

/// The name a failure says is not defined; empty unless that is all the message says (a page's own errors come with the call that met them).
[[nodiscard]] std::string undefinedName(const std::string& message)
{
    static const std::regex kUndefined{R"(^(?:ReferenceError: )?([A-Za-z_$][\w$]*) is not defined(?:\n|$)|^(?:NameError: )?name '(\w+)' is not defined(?:\n|$))"};
    std::smatch m;
    if (!std::regex_search(message, m, kUndefined)) return {};
    return m[1].matched ? m[1].str() : m[2].str();
}

/// The tests that no program can pass, by what their own files say: one that fails on a name its file uses and never defines, and an assertion that an
/// expression differs from itself. Nothing else is judged here.
[[nodiscard]] std::vector<Diagnostic> impossibleTests(const GateObservation& seen)
{
    std::vector<Diagnostic> out;
    const auto refuseOne = [&](std::string test, std::string file, int line, std::string why) {
        Diagnostic d;
        d.cls = FailureClass::formatError;
        d.test = std::move(test);
        d.file = std::move(file);
        d.line = line;
        d.message = std::move(why);
        out.push_back(std::move(d));
    };
    std::vector<std::pair<std::string, std::string>> sources;   // each test source as written, and its code alone
    for (const auto& source : seen.testSources) sources.emplace_back(source, codeOnly(source));
    // A file imported for its effects alone may define globals.
    static const std::regex kEffects{R"((^|\n)\s*import\s*['"])"};
    for (const TestResult* t : failedLeaves(*seen.run)) {
        const std::string name = undefinedName(t->message);
        if (name.empty() || name == "document" || name == "window" || name == "navigator" || !owns(seen, *t)) continue;
        std::string word;
        for (const char c : name) {
            if (c == '$') word += '\\';
            word += c;
        }
        const std::regex used{std::format(R"((^|[^\w$.]){}(?![\w$]))", word)};
        const bool inTests = std::ranges::any_of(sources, [&](const auto& s) { return std::regex_search(s.second, used); });
        const bool bound = std::ranges::any_of(sources, [&](const auto& s) { return std::regex_search(s.first, kEffects) || mayBind(s.first, s.second, name); });
        if (inTests && !bound) refuseOne(t->name, t->file, t->line, std::format("'{}' uses `{}`, which its file never defines or imports", t->name, name));
    }
    // Operands without a call, an assignment or a step: the same text is then the same value.
    static const std::regex kItself{R"((\b(?:notEqual|notStrictEqual|notDeepEqual|notDeepStrictEqual|assertNotEqual|CHECK_NE))\s*\(\s*([A-Za-z_$][\w$]*(?:\.[A-Za-z_$][\w$]*|\[\w+\])*)\s*,\s*\2\s*(?=[,)]))"};
    for (const auto& [source, code] : sources)
        for (std::sregex_iterator it{code.begin(), code.end(), kItself}, end; it != end; ++it)
            refuseOne({}, {}, 0, std::format("`{}({}, {})` compares an expression with itself, so it can never hold", (*it)[1].str(), (*it)[2].str(), (*it)[2].str()));
    return out;
}

/// Row 9 for `intent`: each test the node wrote this pass against what it says it is for. A tester's tests are judged on the stub run (they have no code to run
/// against: the node that consumes them is judged on them after); a node that wrote tests and code is judged on the baseline run too. Empty when every test does what it says.
/// A `new` test that passes before the change proves nothing but harms nothing (a stub's neutral value often answers a negative case): it goes to `unproven`. The
/// suite is refused only when fewer `new` tests fail there than `required` (or than there are), or when a statement they claim to cover has none that does.
[[nodiscard]] std::vector<Diagnostic> intentMismatches(const GateObservation& seen, std::size_t& judged, std::size_t required, std::vector<std::string>& unproven)
{
    const bool tester = seen.role == Role::tests;
    const RunReport& run = *seen.run;
    std::vector<const TestResult*> mine;
    for (const auto* t : run.leaves())
        if ((t->outcome == TestOutcome::passed || t->outcome == TestOutcome::failed) && owns(seen, *t)) mine.push_back(t);
    judged = mine.size();
    std::vector<std::string> names;
    for (const auto* t : mine) names.push_back(t->name);
    const auto intents = intentsOf(seen.testSources, names);
    const std::string where = tester ? "the stub" : "the baseline";

    std::vector<Diagnostic> found;
    std::vector<std::size_t> vacuous;   // where in `found` the `new` tests are that pass before the change
    std::size_t proven = 0;
    std::map<std::string, bool> covered;   // statement id -> whether a test claiming it fails before the change
    for (const TestResult* t : mine) {
        TestIntent intent;
        if (const auto at = intents.find(t->name); at != intents.end()) intent = at->second;
        const Before before = tester ? beforeOf(*t) : baselineOf(seen.baseline ? &*seen.baseline : nullptr, *t);
        IntentKind kind = intent.kind;
        const bool stated = kind != IntentKind::unstated;
        // An author that said nothing is held to nothing it did not say: a test that passed in the last accepted verdict is kept when it still passes, and is
        // a new test when it now fails (calc-haiku-full-4: a reviewer had it made to fail, and three passes were refused as a `preserve` nobody wrote).
        if (!stated)
            kind = before == Before::passed && std::ranges::find(seen.lastPassing, t->name) != seen.lastPassing.end() ? IntentKind::preserve : IntentKind::fresh;
        const std::string claim = stated ? std::format("`intent: {}`", toString(kind)) : "no comment says its intent, so it counts as `new`,";

        const bool fresh = kind == IntentKind::fresh && intent.problem.empty();
        if (fresh)
            for (const auto& id : intent.covers) covered[id] = covered[id] || before == Before::assertion;
        if ((fresh || kind == IntentKind::fix) && intent.problem.empty() && before == Before::assertion) ++proven;

        std::string what, hint;
        bool idle = false;
        if (!intent.problem.empty()) {
            what = intent.problem;
            hint = "write the intent as `intent: new`, `preserve`, `fix` or `guard: <reason>`, and `covers: a1, a2` for the statements it checks";
        } else if (before != Before::neutral && kind != IntentKind::guard) {
            const bool wantsFailure = kind != IntentKind::preserve;
            if (before == Before::absent) {
                what = std::format("{} but it did not run on {} (its file failed to load or to build there)", claim, where);
                hint = "make the test file load against what exists before the change (a missing name should fail the test, not the file), or write `intent: guard: <reason>`";
            } else if (wantsFailure && before == Before::passed) {
                what = std::format("{} but it passes on {}, so it does not test the new behaviour", claim, where);
                hint = "a `new` test must fail before the change; if it rightly passes, write `intent: guard: <reason>`";
                idle = kind == IntentKind::fresh;
            } else if (wantsFailure && before == Before::crashed) {
                std::string detail;
                if (!t->message.empty()) {
                    const auto nl = t->message.find('\n');
                    detail = fitText(t->message.substr(0, nl), 600);
                }
                what = detail.empty()
                    ? std::format("{} but it fails on {} by a crash or a time limit, not by an assertion", claim, where)
                    : std::format("{} but it fails on {} by a crash or a time limit, not by an assertion: {}", claim, where, detail);
                hint = detail.find("Cannot find module") != std::string::npos
                    ? "it imports a file that does not exist: import only files the workspace holds, and write no test that needs a helper it was not given"
                    : "make it fail by what it checks, not by running out of time or crashing";
            } else if (!wantsFailure && before != Before::passed) {
                what = std::format("`intent: preserve` but it fails on {}", where);
                hint = "a `preserve` test passes before the change; if it checks new behaviour, write `intent: new`";
            }
        }
        if (what.empty()) continue;
        Diagnostic d;
        d.cls = FailureClass::intentMismatch;
        d.test = t->name;
        d.file = t->file;
        d.line = t->line;
        d.message = std::move(what);
        d.hint = std::move(hint);
        if (idle) vacuous.push_back(found.size());
        found.push_back(std::move(d));
    }
    const std::size_t claims = proven + vacuous.size();
    std::string uncovered;
    for (const auto& [id, fails] : covered)
        if (!fails) uncovered += (uncovered.empty() ? "" : ", ") + id;
    if (proven < std::min(required, claims) || !uncovered.empty()) {
        if (!uncovered.empty() && !vacuous.empty()) found[vacuous.front()].message += std::format(" (no test covering {} fails there)", uncovered);
    } else {
        for (const auto at : vacuous) unproven.push_back(found[at].test);
        for (auto at = vacuous.rbegin(); at != vacuous.rend(); ++at) found.erase(found.begin() + static_cast<std::ptrdiff_t>(*at));
    }
    return found;
}

/// Refuse with the tests that do not do what their intent says.
void refuseIntent(Verdict& v, std::vector<Diagnostic> found, std::size_t judged)
{
    const std::string headline = std::format("{} of {} tests do not do what their intent says", found.size(), judged);
    std::string body;
    for (std::size_t i = 0; i < found.size() && i < kNamed; ++i) body += std::format("- {}: {}\n", found[i].test, found[i].message);
    if (found.size() > kNamed) body += std::format("(and {} more)\n", found.size() - kNamed);
    refuse(v, FailureClass::intentMismatch, std::move(found), headline, body,
           "make each test do what its intent says: a `new` or `fix` test must fail by an assertion before the change (a test that rightly passes there says so with "
           "`intent: guard: <reason>` in a comment above it), and a `preserve` test must pass.");
}

/// A run that ran out of time while its tests kept finishing: what it got through. nullopt for a hang, or when the run cannot say which it was: the build
/// ran out, fewer than three tests finished, a test was ended by its own limit, the tests ran side by side (their times add to more than the run's), or the
/// time no finished test accounts for is more than one more test would take.
struct SlowSuite
{
    std::size_t ran = 0;
    std::chrono::milliseconds each{};
};

[[nodiscard]] std::optional<SlowSuite> slowSuite(const RunReport& run)
{
    std::size_t ran = 0;
    std::chrono::milliseconds sum{}, longest{};
    for (const TestResult* t : run.leaves()) {
        if (t->outcome != TestOutcome::passed && t->outcome != TestOutcome::failed) continue;
        if (t->message.contains("test timed out after")) return std::nullopt;   // node's `--test-timeout` ended it
        ++ran;
        sum += t->took;
        longest = std::max(longest, t->took);
    }
    if (run.slowest == "the build" || ran < 3 || sum > run.took) return std::nullopt;
    const std::chrono::milliseconds each = sum / static_cast<long>(ran), rest = run.took - sum;
    if (rest > std::max(longest, each * 3) || rest > sum) return std::nullopt;
    return SlowSuite{ran, each};
}

/// Row 7, what was measured, said before the advice guesses at a cause: how many tests had finished, and after how long when that is known.
[[nodiscard]] std::string finishedText(const RunReport& run)
{
    const auto ran = std::ranges::count_if(run.leaves(), [](const TestResult* t) { return t->outcome == TestOutcome::passed || t->outcome == TestOutcome::failed; });
    const std::string after = run.took.count() > 0 ? std::format(" after {:.0f} s", static_cast<double>(run.took.count()) / 1000.0) : std::string{};
    return std::format("measured: {} test(s) had finished when the time ran out{}\n", ran, after);
}

/// Row 7 when the build used the time: no test ran, so there is nothing to say about what the code does.
void refuseSlowBuild(Verdict& v, const RunReport& run)
{
    Diagnostic d;
    d.message = "tests timed out: the build did not finish within its time limit, so no test ran";
    const std::string headline = d.message;
    refuse(v, FailureClass::testFailure, {std::move(d)}, headline, failuresText(run),
           "look at what makes the build slow. No test ran, so this says nothing of what the code does.");
}

/// Row 7 for a suite too slow for its budget: nothing to find in a loop, and only the tests' author can make them cheaper.
void refuseSlowSuite(Verdict& v, const GateObservation& seen, SlowSuite slow)
{
    const RunReport& run = *seen.run;
    const std::string count = seen.declaredTests >= slow.ran ? std::format("{} of {} tests", slow.ran, seen.declaredTests) : std::format("{} tests", slow.ran);
    Diagnostic d;
    d.message = std::format("tests timed out: {} ran in {:.0f} s, about {:.1f} s each, and they kept finishing: the suite is too slow for its time limit", count,
                            static_cast<double>(run.took.count()) / 1000.0, static_cast<double>(slow.each.count()) / 1000.0);
    const bool author = seen.role == Role::tests || !seen.ownTests.empty();
    const std::string headline = d.message;
    refuse(v, FailureClass::testFailure, {std::move(d)}, headline, failuresText(run),
           author ? "make the tests cheaper, not the code: nothing hung. Do the costly setup once and share it (one page opened in `before()` and closed in "
                    "`after()`), resetting state between tests, instead of one per test."
                  : "nothing hung, so look for no loop. Fix any failure above; the time is spent by the tests, which are not yours to change: raise a CONCERN that "
                    "their author must share the costly setup (one page for the suite) instead of making it in each test.");
}

/// Rows 3 to 13: what a run says about the code.
void judgeRun(Verdict& v, const GateObservation& seen, const JudgeRules& rules)
{
    const RunReport& run = *seen.run;
    std::vector<Diagnostic> failures;
    for (const auto* t : failedLeaves(run)) failures.push_back(testFinding(*t, FailureClass::testFailure));
    // A tester's tests are meant to fail against the stubs: their failures are findings only when something else refuses the suite.
    if (seen.role != Role::tests) v.findings = failures;

    if (!run.buildErrors.empty()) return refuseCompile(v, seen, run.buildErrors, "the build failed");
    if (!run.loadErrors.empty() || (!run.complete && !run.timedOut)) return refuseLoad(v, seen, run);
    if (run.timedOut) {
        if (run.slowest == "the build") return refuseSlowBuild(v, run);
        if (const auto slow = slowSuite(run)) return refuseSlowSuite(v, seen, *slow);
        Diagnostic d;
        d.test = run.slowest;
        d.message = run.slowest.empty() ? std::string{"tests timed out"} : std::format("tests timed out: time ran out in {}", run.slowest);
        const std::string headline = d.message;
        return refuse(v, FailureClass::testFailure, {std::move(d)}, headline, finishedText(run) + failuresText(run), "look for a loop or a wait that never ends.");
    }

    const std::vector<std::string> names = counted(run, rules);
    const int required = std::max(seen.minTests > 0 ? seen.minTests : rules.defaultMinTests, 1);   // no tests never passes
    const int ran = static_cast<int>(names.size());
    const int total = run.leafCount(), failed = run.leafFailed();
    if (ran < required) {
        const std::string headline = std::format("only {} test(s) ran, at least {} are required", ran, required);
        const std::string failures = failuresText(run);
        const std::string body = (names.empty() ? std::string{} : std::format("you wrote: {}\n", listed(names))) + failures;
        std::vector<Diagnostic> found(1);
        found[0].message = headline;
        if (!run.tests.empty()) { found[0].test = run.tests.front().name; found[0].file = run.tests.front().file; found[0].line = run.tests.front().line; }
        if (namesMissingSymbol(failures, seen.importedNames)) return refuseGap(v, seen, std::move(found), std::format("{}\n{}", headline, body));
        return refuse(v, seen.role == Role::tests ? FailureClass::formatError : FailureClass::testFailure, std::move(found), headline, body,
                      std::format("write {} separate tests, one `test()` call (or test function) for each behaviour.", required));
    }

    // Row 9: the tests this node wrote, each against its own intent. A node with no test of its own is judged below as a code node (every test must pass).
    if (seen.role == Role::tests || !seen.ownTests.empty()) {
        // A test that calls a helper wrongly fails against stubs as expected, and then against every program (calc-20): it is the test's fault now.
        auto misused = failedLeaves(run);
        std::erase_if(misused, [&](const TestResult* t) { return !t->message.contains(kMisuseMarker) || !owns(seen, *t); });
        if (!misused.empty()) {
            std::vector<Diagnostic> found;
            for (const TestResult* t : misused) {
                found.push_back(testFinding(*t, FailureClass::formatError));
                found.back().hint.clear();
            }
            v.findings.clear();   // these are the first cause
            return refuse(v, FailureClass::formatError, std::move(found), "a test calls a test helper wrongly", failuresText(misused), "call the helper as its message says.");
        }
        if (std::vector<Diagnostic> impossible = impossibleTests(seen); !impossible.empty()) {
            std::string said;
            for (std::size_t i = 0; i < impossible.size() && i < kShownFindings; ++i) said += impossible[i].message + "\n";
            return refuse(v, FailureClass::formatError, std::move(impossible), "a test that cannot pass", said, "change each test named so that a correct program passes it.");
        }
        std::size_t judged = 0;
        std::vector<Diagnostic> found = intentMismatches(seen, judged, static_cast<std::size_t>(required), v.unproven);
        if (!found.empty()) return refuseIntent(v, std::move(found), judged);
        if (seen.role == Role::tests) return;
    }

    if (failed == 0) return;
    const std::string headline = std::format("{} of {} tests failed", failed, total);
    const std::string body = failuresText(run) + stubsServed(seen);
    v.findings.clear();   // the failures are the first cause
    if (namesMissingSymbol(std::format("{}\n{}", headline, body), seen.importedNames)) return refuseGap(v, seen, std::move(failures), std::format("{}\n{}", headline, body));

    const bool nearPass = rules.nearPass(total, failed);
    if (seen.previous) {
        const auto now = failingTestNames(run);
        std::vector<std::string> before = seen.previous->failingTests;
        std::ranges::sort(before);
        // The same few tests fail after a repair: the tests are suspect. Not when the FILES are the same too: the same failure of the same code says
        // nothing new about the tests.
        if (!seen.previous->sameFiles && now == before && total >= rules.sameFailuresMinTests && failed * 100 <= total * rules.sameFailuresMaxFailPercent)
            return refuse(v, FailureClass::sameFailures, std::move(failures), headline, body + "The same tests fail again: they may be wrong.\n",
                          "if the code is right, raise a CONCERN that says which test is wrong and why.");
        // A STUCK near pass: the files are the previous attempt's, so the repair changed nothing that stands.
        if (seen.previous->sameFiles && nearPass)
            return refuse(v, FailureClass::stuckNearPass, std::move(failures), headline, body, "change the code the first failure above runs: the last repair changed nothing.");
    }
    if (nearPass) return refuse(v, FailureClass::nearPass, std::move(failures), headline, body, "repair only what these failures name; the rest passes.");
    refuse(v, FailureClass::testFailure, std::move(failures), headline, body, "fix the first failure above, then the next.");
}

[[nodiscard]] std::string_view nameOf(Outcome outcome)
{
    switch (outcome) {
    case Outcome::pass: return "pass";
    case Outcome::fail: return "fail";
    case Outcome::infra: return "infra";
    }
    return "fail";
}

}  // namespace

std::string_view toString(IntentKind kind)
{
    switch (kind) {
    case IntentKind::unstated: return "";
    case IntentKind::fresh: return "new";
    case IntentKind::preserve: return "preserve";
    case IntentKind::fix: return "fix";
    case IntentKind::guard: return "guard";
    }
    return "";
}

std::size_t declaredTestCount(const std::string& source)
{
    static const std::regex kDeclares{R"(^\s*(?:(?:await\s+)?(?:test|it|t\.test)\s*\(|TEST_CASE\s*\(|(?:async\s+)?def\s+test_))"};
    std::size_t count = 0;
    std::istringstream lines(source);
    for (std::string line; std::getline(lines, line);) count += std::regex_search(line, kDeclares) ? 1 : 0;
    return count;
}

std::map<std::string, TestIntent> intentsOf(const std::vector<std::string>& sources, const std::vector<std::string>& names)
{
    std::map<std::string, TestIntent> intents;
    for (const auto& name : names) {
        for (const auto& note : notesAbove(sources, name)) {   // a name declared twice: the first declaration that says something
            TestIntent intent = intentOfNotes(note);
            if (intent.kind == IntentKind::unstated && intent.covers.empty() && intent.problem.empty()) continue;
            intents.emplace(name, std::move(intent));
            break;
        }
    }
    return intents;
}

std::vector<std::string> onlyCoveredBy(const std::vector<std::string>& sources, const std::vector<std::string>& names)
{
    std::map<std::string, std::size_t> declared, named;
    for (const auto& source : sources) {
        std::istringstream lines(source);
        for (std::string line; std::getline(lines, line);)
            if (line.contains("covers:"))
                for (const auto& id : intentOfNotes(line).covers) ++declared[id];
    }
    for (const auto& [name, intent] : intentsOf(sources, names))
        for (const auto& id : intent.covers) ++named[id];
    std::vector<std::string> out;
    for (const auto& [id, count] : named)
        if (count >= declared[id]) out.push_back(id);
    return out;
}

std::string allFailuresText(const RunReport& report)
{
    std::string out;
    for (const auto* t : failedLeaves(report)) out += failText(*t);
    return out;
}

std::vector<std::string> failingTestNames(const RunReport& report)
{
    std::vector<std::string> names;
    for (const auto* t : failedLeaves(report)) names.push_back(t->parent.empty() ? t->name : std::format("{} > {}", t->parent, t->name));
    std::ranges::sort(names);
    const auto repeats = std::ranges::unique(names);
    names.erase(repeats.begin(), repeats.end());
    return names;
}

std::pair<int, int> gateTestCounts(const std::string& gateText)
{
    if (gateText.starts_with("GATE FAIL: ") && gateText.size() > 11 && std::isdigit(static_cast<unsigned char>(gateText[11]))) {
        const auto of = gateText.find(" of ", 11);
        if (of != std::string::npos && gateText.find(" tests failed", of) != std::string::npos) return {std::atoi(gateText.c_str() + 11), std::atoi(gateText.c_str() + of + 4)};
    }
    if (gateText.starts_with("GATE PASS: ")) if (const auto open = gateText.find('('); open != std::string::npos) return {0, std::atoi(gateText.c_str() + open + 1)};
    return {-1, -1};
}

std::string withoutAdvice(const std::string& gateText)
{
    std::string out;
    std::istringstream lines(gateText);
    for (std::string line; std::getline(lines, line);)
        if (!line.starts_with("Next: ")) out += line + "\n";
    return out;
}

std::string describeRules(const JudgeRules& rules)
{
    const std::string count = rules.countSubtests ? "subtests count one each" : "only top-level tests count";
    const std::string stub = "each says what it is for in a comment above it: `intent: new` (the default: it should FAIL by an assertion against the stubs, so it checks what the "
                             "stubs cannot give; one that passes there is only recorded as unproven, but at least the minimum number of `new` tests, and one for each statement they cover, must fail), `intent: preserve` (it passes against the stubs and keeps passing), `intent: fix` (it fails there by an assertion today) or "
                             "`intent: guard: <reason>` (it rightly passes against the stubs, and says why); `covers: a1, a2` names the acceptance statements it checks";
    return std::format("- Tester gate: the tests must load, number at least the item's minimum ({}), and {}. A file that fails while loading is a load error, "
                       "never a test.\n"
                       "- Developer gate: every test of the item's test files must pass. One failing test of at least {}, or at most {} % failing, is a near "
                       "pass and is repaired rather than divided; the same tests failing again, with at least {} tests and at most {} % failing, sends the tests "
                       "back to the tester. A node that writes tests as well as code has its own tests run before its change too, and judged by their intent there.\n"
                       "- Every gate: a file outside the item's allowed files is rejected, and a missing or empty file fails.\n",
                       count, stub, rules.nearPassMinTests, rules.nearPassMaxFailPercent, rules.sameFailuresMinTests, rules.sameFailuresMaxFailPercent);
}

std::string onNextLine(std::string text, std::string_view more)
{
    if (more.empty()) return text;
    if (!text.empty() && !text.ends_with('\n')) text += '\n';
    return text += more;
}

std::string describeTestRule(const KitManifest& kit)
{
    if (kit.lineComment.empty()) return {};
    return std::format("A tester's tests of new behaviour fail against the stubs, by {}; a test that rightly passes there has the comment `{} {}: guard: <reason>` on "
                       "the line above it.",
                       kit.stubFailure, kit.lineComment, kit.judge.testRule);
}

std::string kitBrief(const KitManifest& kit) { return onNextLine(kit.brief, describeTestRule(kit)); }

namespace {

/// The statements a passing test covers, and every test that passed: what the acceptance floor reads from a verdict. Not for a tester's stub run, where a passing
/// test is a guard, not evidence: the node that consumes its tests is judged on them. A tester's accepted suite is named instead, by how each test came out there.
void addEvidence(Verdict& v, const GateObservation& seen)
{
    if (seen.role == Role::tests && seen.run && seen.precheck.empty() && v.outcome == Outcome::pass)
        for (const auto* t : seen.run->leaves()) {
            if (!owns(seen, *t)) continue;
            if (t->outcome == TestOutcome::failed) v.failsBefore.push_back(t->name);
            else if (t->outcome == TestOutcome::passed) v.passesBefore.push_back(t->name);
        }
    if (seen.statementIds.empty() || !seen.run || seen.role == Role::tests || !seen.precheck.empty()) return;
    for (const auto* t : seen.run->leaves())
        if (t->outcome == TestOutcome::passed) v.passing.push_back(t->name);
    std::ranges::sort(v.passing);
    const auto repeats = std::ranges::unique(v.passing);
    v.passing.erase(repeats.begin(), repeats.end());
    const auto intents = intentsOf(seen.testSources, v.passing);
    for (const auto& id : seen.statementIds) {
        StatementEvidence evidence{id, {}};
        for (const auto& name : v.passing)
            if (const auto at = intents.find(name); at != intents.end() && std::ranges::find(at->second.covers, id) != at->second.covers.end()) evidence.tests.push_back(name);
        if (!evidence.tests.empty()) v.statements.push_back(std::move(evidence));
    }
}

[[nodiscard]] Verdict judgeObserved(const GateObservation& seen, const JudgeRules& rules);

}  // namespace

Verdict judge(const GateObservation& seen, const JudgeRules& rules)
{
    Verdict v = judgeObserved(seen, rules);
    addEvidence(v, seen);
    return v;
}

namespace {

Verdict judgeObserved(const GateObservation& seen, const JudgeRules& rules)
{
    Verdict v;
    v.rules = rules.id();
    if (seen.run) {
        v.tests = seen.run->leafCount();
        v.failed = seen.run->leafFailed();
    }
    const auto fault = [&](std::string message) {
        Diagnostic d;
        d.cls = FailureClass::harnessDefect;
        d.message = std::move(message);
        refuseInfra(v, std::move(d));
        return v;
    };
    if (rules.testRule != kTestRule) return fault(std::format("unknown test rule '{}' (intent is the only rule)", rules.testRule));

    if (!seen.scope.empty()) {   // row 1
        std::string body;
        for (std::size_t i = 1; i < seen.scope.size() && i < kShownFindings; ++i) body += seen.scope[i].message + "\n";
        const Diagnostic& first = seen.scope.front();
        refuse(v, first.cls, {}, first.message, body, "change only the item's own files, and write every one of them.");
        v.findings = seen.scope;
        for (auto& f : v.findings)
            if (f.hint.empty()) f.hint = "change only the item's own files, and write every one of them";
        return v;
    }

    // Row 3, before anything that would blame the worker.
    if (seen.run && seen.run->infra) { refuseInfra(v, *seen.run->infra); return v; }
    if (seen.baseline && seen.baseline->infra) { refuseInfra(v, *seen.baseline->infra); return v; }
    if (seen.baseline)
        for (const auto& t : seen.baseline->tests)
            if (t.infra) {
                Diagnostic d = testFinding(t, FailureClass::testFailure);
                d.hint.clear();
                refuseInfra(v, std::move(d));
                return v;
            }
    for (const auto& d : seen.precheck)
        if (failureCategory(d.cls) == FailureCategory::harness) {
            refuseInfra(v, d);
            return v;
        }
    if (seen.run)
        for (const auto& t : seen.run->tests)
            if (t.infra) {
                Diagnostic d = testFinding(t, FailureClass::testFailure);
                d.hint.clear();
                refuseInfra(v, std::move(d));
                return v;
            }

    if (auto outside = outsideReach(seen)) refuseOutside(v, seen, std::move(*outside));
    else if (!seen.precheck.empty() && seen.precheck.front().cls == FailureClass::intentMismatch) {   // refused before any run: tests that could not pass
        refuse(v, FailureClass::intentMismatch, seen.precheck, "a test that cannot pass", seen.precheck.front().message + "\n", "change the test as the message says.");
        v.onTrial = seen.onTrial;
    }
    else if (!seen.precheck.empty() && seen.precheck.front().cls == FailureClass::testFailure) {   // the entry's live page: it loaded and ran, and did the wrong thing
        // The headline holds the cause, since a short record keeps no more of the text, and the count of the tests, by which drafts are ranked (`gateTestCounts`):
        // without them 17 passes read "errors: 0", and a draft that failed a test was taken for better than one that failed none (calc-haiku-full-9).
        const std::string& said = seen.precheck.front().message;
        const std::size_t end = std::min(said.find('\n'), said.size());
        const std::string tests = seen.run && seen.run->complete && seen.run->leafCount() > 0 ? std::format("{} of {} tests failed, but ", seen.run->leafFailed(), seen.run->leafCount()) : std::string{};
        refuse(v, FailureClass::testFailure, seen.precheck, tests + "the page fails in the browser: " + said.substr(0, end), said.substr(std::min(end + 1, said.size())),
               "fix what the first line says; when your card forbids that, say so in a CONCERN.");
    }
    else if (!seen.precheck.empty()) refuseCompile(v, seen, seen.precheck, "does not compile");
    else if (seen.run) judgeRun(v, seen, rules);
    else return fault("the gate observed no test run");

    if (v.forWorker.empty()) {   // nothing refused it
        v.outcome = Outcome::pass;
        v.findings.clear();
        const std::string idle = v.unproven.empty() ? std::string{} : std::format(", {} unproven: they pass before the change", v.unproven.size());
        v.forWorker = std::format("GATE PASS: {} attempt {} ({} tests, {} failing against stubs where expected{})\n", seen.item, seen.attempt, v.tests, v.failed, idle);
        if (!v.unproven.empty()) {   // named, every one: a count sent a tester looking for the test it was told to change (calc-haiku-full-4)
            v.forWorker += "Unproven:\n";
            for (const auto& name : v.unproven) v.forWorker += "- " + name + "\n";
        }
        return v;
    }

    // Row 2: a section that was never accepted stands as a stub, so it is the FIRST cause of whatever failed.
    if (!seen.unacceptedSections.empty() && !v.outside) {
        std::string sections;
        for (const auto& s : seen.unacceptedSections) sections += (sections.empty() ? "" : ", ") + s;
        Diagnostic d;
        d.cls = FailureClass::unacceptedSection;
        d.message = std::format("never accepted: {}", sections);
        d.hint = "write the section(s) that were never accepted";
        v.cls = FailureClass::unacceptedSection;
        v.findings.insert(v.findings.begin(), std::move(d));
        const std::string_view head = "GATE FAIL: ";
        v.forWorker.insert(head.size(), std::format("FIRST CAUSE: never accepted: {} (a stub stands in its place; errors about unused code below are consequences)\n", sections));
    }
    return v;
}

}  // namespace

std::vector<std::string> errorsInOthers(const GateObservation& seen)
{
    std::vector<std::string> files;
    for (const Diagnostic& d : firstErrors(seen)) {
        if (d.file.empty()) continue;
        if (!otherFile(seen, d.file)) return {};
        if (!std::ranges::contains(files, d.file)) files.push_back(d.file);
    }
    return files;
}

std::string toJson(const OutsideReach& outside)
{
    json::Writer w;
    w.beginObject().key("files").beginArray();
    for (const auto& file : outside.files) w.str(file);
    w.endArray().key("writers").beginArray();
    for (const auto& writer : outside.writers) w.str(writer);
    w.endArray().key("uses").beginArray();
    for (const auto& id : outside.uses) w.str(id);
    w.endArray().kvBool("shared", outside.shared);
    if (outside.check) w.kvBool("check", true);
    return w.kv("why", outside.why).endObject().take();
}

std::optional<OutsideReach> outsideReachFromJson(std::string_view text)
{
    OutsideReach out;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string key{json::keyOf(f)};
                if (key == "files") { for (auto file : f.value().get_array()) out.files.push_back(json::toString(file.value())); }
                else if (key == "writers") { for (auto writer : f.value().get_array()) out.writers.push_back(json::toString(writer.value())); }
                else if (key == "uses") { for (auto id : f.value().get_array()) out.uses.push_back(json::toString(id.value())); }
                else if (key == "check") out.check = f.value().get_bool();
                else if (key == "shared") out.shared = f.value().get_bool();
                else if (key == "why") out.why = json::toString(f.value());
            }
        });
    } catch (const simdjson::simdjson_error&) { return std::nullopt; }
    if (out.files.empty() || out.files.size() != out.writers.size()) return std::nullopt;
    return out;
}

std::string toJson(const Verdict& verdict)
{
    const bool passed = verdict.outcome == Outcome::pass;
    json::Writer w;
    w.beginObject().kv("schema", "verdict-1").kv("rules", verdict.rules).kv("outcome", nameOf(verdict.outcome));
    if (!passed) w.kv("class", toString(verdict.cls)).kv("category", toString(failureCategory(verdict.cls)));
    w.kvBool("burnsAttempt", !passed && burnsTaskAttempt(verdict.cls)).kv("tests", verdict.tests).kv("failed", verdict.failed).key("findings").beginArray();
    for (const auto& d : verdict.findings) json::writeDiagnostic(w, d);
    w.endArray();
    if (!verdict.statements.empty()) {
        w.key("statements").beginArray();
        for (const auto& e : verdict.statements) {
            w.beginObject().kv("id", e.id).key("tests").beginArray();
            for (const auto& t : e.tests) w.str(t);
            w.endArray().endObject();
        }
        w.endArray();
    }
    if (!verdict.passing.empty()) {
        w.key("passing").beginArray();
        for (const auto& t : verdict.passing) w.str(t);
        w.endArray();
    }
    for (const auto& [name, tests] : {std::pair{"unproven", &verdict.unproven}, {"failsBefore", &verdict.failsBefore}, {"passesBefore", &verdict.passesBefore}}) {
        if (tests->empty()) continue;
        w.key(name).beginArray();
        for (const auto& t : *tests) w.str(t);
        w.endArray();
    }
    if (verdict.onTrial) w.kvRaw("onTrial", toJson(*verdict.onTrial));
    if (verdict.outside) w.kvRaw("outside", toJson(*verdict.outside));
    w.kv("forWorker", verdict.forWorker).endObject();
    return w.take();
}

std::expected<Verdict, std::string> verdictFromJson(std::string_view text)
{
    Verdict v;
    std::string schema, outcome, cls;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {   // unknown fields are the gate's context (item, attempt, kit ...): read by whoever needs them
                const std::string key{json::keyOf(f)};
                if (key == "schema") schema = json::toString(f.value());
                else if (key == "rules") v.rules = json::toString(f.value());
                else if (key == "outcome") outcome = json::toString(f.value());
                else if (key == "class") cls = json::toString(f.value());
                else if (key == "tests") v.tests = static_cast<int>(f.value().get_int64());
                else if (key == "failed") v.failed = static_cast<int>(f.value().get_int64());
                else if (key == "forWorker") v.forWorker = json::toString(f.value());
                else if (key == "findings") { for (auto entry : f.value().get_array()) v.findings.push_back(json::readDiagnostic(entry.get_object())); }
                else if (key == "passing") { for (auto entry : f.value().get_array()) v.passing.push_back(json::toString(entry.value())); }
                else if (key == "unproven") { for (auto entry : f.value().get_array()) v.unproven.push_back(json::toString(entry.value())); }
                else if (key == "failsBefore") { for (auto entry : f.value().get_array()) v.failsBefore.push_back(json::toString(entry.value())); }
                else if (key == "passesBefore") { for (auto entry : f.value().get_array()) v.passesBefore.push_back(json::toString(entry.value())); }
                else if (key == "onTrial") { std::string_view raw = f.value().raw_json(); v.onTrial = ruleOnTrialFromJson(raw); }
                else if (key == "outside") { std::string_view raw = f.value().raw_json(); v.outside = outsideReachFromJson(raw); }
                else if (key == "statements") {
                    for (auto entry : f.value().get_array()) {
                        StatementEvidence e;
                        for (auto field : entry.get_object()) {
                            const std::string name{json::keyOf(field)};
                            if (name == "id") e.id = json::toString(field.value());
                            else if (name == "tests") { for (auto t : field.value().get_array()) e.tests.push_back(json::toString(t.value())); }
                        }
                        v.statements.push_back(std::move(e));
                    }
                }
            }
        });
    } catch (const simdjson::simdjson_error& e) {
        return std::unexpected(std::format("the verdict is not valid JSON of the expected shape: {}", e.what()));
    }
    if (schema != "verdict-1") return std::unexpected(std::format("unsupported verdict schema '{}'", schema));
    if (outcome == "pass") v.outcome = Outcome::pass;
    else if (outcome == "fail") v.outcome = Outcome::fail;
    else if (outcome == "infra") v.outcome = Outcome::infra;
    else return std::unexpected(std::format("unknown verdict outcome '{}'", outcome));
    if (v.outcome != Outcome::pass) {
        const auto parsed = parseFailureClass(cls);
        if (!parsed) return std::unexpected(std::format("unknown failure class '{}'", cls));
        v.cls = *parsed;
    }
    return v;
}

std::string unacceptedSections(const std::string& forkJson)
{
    if (forkJson.find("\"failure\":\"sections-missing\"") == std::string::npos) return {};
    static const std::string key = "sections never accepted: ";
    const auto at = forkJson.find(key);
    if (at == std::string::npos) return {};
    const auto end = forkJson.find_first_of("\"(;", at + key.size());
    std::string names = forkJson.substr(at + key.size(), end == std::string::npos ? std::string::npos : end - at - key.size());
    while (!names.empty() && names.back() == ' ') names.pop_back();
    return names;
}

bool isUnusedConsequence(const std::string& firstError)
{
    for (const char* mark : {"-Wunused", "-Werror=unused", "set but not used", "defined but not used", "unused variable", "unused parameter", "unused function"})
        if (firstError.find(mark) != std::string::npos) return true;
    return false;
}

}  // namespace sub0squad
