#include "sub0squad/work_findings.hpp"

#include "sub0squad/finding_desk.hpp"
#include "sub0squad/last_verdict.hpp"
#include "sub0squad/machine_paths.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_history.hpp"
#include "sub0squad/workflow.hpp"
#include "sub0squad/workflow_jobs.hpp"

#include <algorithm>
#include <format>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

/// The report of the failing pass that whoever is asked can act on: the latest up to `pass` that ran the tests as they are now and saw some fail. The pass that
/// led to it may have failed before its tests ran, and tests written again since are not the ones it is about.
std::string failuresOf(const ItemVerdicts& verdicts, int pass)
{
    for (int n = pass; n >= 1; --n)
        if (const GateVerdict said = verdicts.at(n); said.current() && (said.text.contains(" tests failed") || said.text.contains("\nFAIL "))) return std::format("From pass {}:\n{}", n, said.text);
    return {};
}

/// What a review of the failing item concluded, on whichever pass: whoever writes the tests cannot see what the product did (calc-12: the cause, the test's own
/// helper, was diagnosed two passes before the send-back and never reached the tester).
std::string concludedOf(const fs::path& dir, const ItemVerdicts& verdicts, const std::string& node, int pass)
{
    for (int n = pass; n >= 1; --n)
        if (verdicts.at(n).current())
            if (std::string said = readArtefact(dir, artefact::repairGuidance, {node, n}); !said.empty()) return said;
    return {};
}

/// The words of `handing`, whole: what its holder is told, now and if its pass is run again.
std::string wordsOf(const fs::path& dir, const WorkflowRecord& workflow, const Handing& handing)
{
    const bool asked = handing.how.name == kAsked.name, tests = handing.how.name == kTestsSentBack.name;
    std::string failures, concluded, answers;
    std::vector<std::string> said, ids;
    if (tests) {
        const ItemVerdicts verdicts{dir, handing.from};
        failures = failuresOf(verdicts, handing.pass);
        concluded = concludedOf(dir, verdicts, handing.from, handing.pass);
        answers = answersGivenTo(workflow, handing.from);
    } else if (!asked) failures = readArtefact(dir, artefact::gateText, {handing.from, handing.pass});
    if (const WorkItem* from = workflow.plan && handing.from != handing.to.node ? workflow.plan->find(handing.from) : nullptr)   // whoever is told has its own card
        for (std::string* text : {&failures, &concluded, &answers}) *text = namingStatements(*text, *from);
    const Actor author{"author", handing.from};
    for (const FindingRecord* record : handing.findings) {
        if (workflow.spec.process.findings.showsIds()) ids.push_back(std::format("{}: {}", record->id, record->first().text));
        if (!tests) continue;   // what the developer said while it tried (calc-haiku-1: "the test needs serveStatic, which serve.mjs does not export")
        for (const ToldEntry& told : record->history)
            if (told.entry.event == FindingEvent::raise && told.entry.by == author && !std::ranges::contains(said, told.entry.text)) said.push_back(told.entry.text);
    }
    if (const WorkItem* from = workflow.plan ? workflow.plan->find(handing.from) : nullptr) for (std::string& one : said) one = namingStatements(one, *from);
    const bool deepEqual = failures.contains("not to be strictly deep-equal") || failures.contains("not to be deep-equal"), floats = failures.contains("Float32Array") || failures.contains("element[");
    return withoutMachinePaths(renderPrompt("worker/asked", {{"asked", asked}, {"tests", tests}, {"parts", !asked && !tests}, {"from", handing.from}, {"by", handing.by}, {"note", handing.note},
        {"failures", failures}, {"concluded", concluded}, {"answers", answers}, {"said", said}, {"showIds", !ids.empty()}, {"ids", ids}, {"deepEqual", deepEqual}, {"floats", floats},
        {"leftover", failures.contains("run on its own this test PASSES")}}), dir);
}

/// What `node` was told, oldest first, each with whether it still has it to answer.
struct Told { std::uint64_t at = 0; std::string text; bool held = false; };
std::vector<Told> toldTo(const fs::path& dir, std::string_view node)
{
    std::vector<Told> out;
    const auto desk = FindingDesk::read(dir, kWorkDesk);
    if (!desk) return out;
    for (const FindingRecord& record : desk->all())
        for (const ToldEntry& told : record.history) {
            const FindingEntry& given = told.entry;
            if (told.refusal || given.event != FindingEvent::handOff || !given.to || given.to->node != node) continue;
            if (std::ranges::any_of(kHow, [&](const How& how) { return how.name == given.text; })) continue;   // beside the one that has the words
            const bool last = std::ranges::none_of(record.history, [&](const ToldEntry& later) { return !later.refusal && later.entry.event == FindingEvent::handOff && later.entry.at > given.at; });
            out.push_back({given.at, given.text, last && record.holder == given.to});
        }
    std::ranges::sort(out, {}, &Told::at);
    return out;
}

}  // namespace

const TestsStanding& WorkStanding::of(std::string_view node) const
{
    static const TestsStanding none;
    const auto at = tests.find(node);
    return at == tests.end() ? none : at->second;
}

WorkStanding tellWork(const WorkflowRecord& workflow, std::span<const JournalRecord> journal)
{
    WorkStanding out;
    const fs::path dir{workflow.spec.sandboxDir};
    const auto history = readHistory(dir, workflow, journal);
    if (!history) { out.problem = history.error(); return out; }
    std::optional<FindingDesk> desk;
    if (std::error_code ec; fs::is_directory(dir, ec)) {
        auto opened = FindingDesk::open(dir, kWorkDesk);
        if (!opened) { out.problem = opened.error(); return out; }
        desk = std::move(*opened);
        if (!desk->session().isOpen())
            if (const auto begun = desk->begin({}); !begun) { out.problem = begun.error(); desk.reset(); }
    }
    FindingTelling telling;
    telling.record = [&](const std::string& cause, const std::string& about, FindingEntry entry, const Handing* handing) {
        if (desk)
            if (const FindingEntry* had = desk->entryOf(cause)) return *had;
        if (handing) entry.text = wordsOf(dir, workflow, *handing);
        if (!desk) return entry;
        if (about.empty()) {
            if (const auto id = desk->raise(cause, entry); !id && out.problem.empty()) out.problem = id.error();
        } else if (desk->find(about)) (void)desk->tell(about, cause, entry);   // refused: the replay's core says the same of it
        const FindingEntry* kept = desk->entryOf(cause);
        return kept ? *kept : entry;
    };
    out.tests = replayFindings(*history, findingTypes(), telling).tests;
    return out;
}

std::vector<Gap> setAsideTests(const fs::path& workflowDir)
{
    std::vector<Gap> out;
    const auto desk = FindingDesk::read(workflowDir, kWorkDesk);
    if (!desk) return out;
    std::set<std::string> records;   // what the entries name as their evidence
    for (const FindingRecord& record : desk->all())
        for (const ToldEntry& told : record.history)
            if (const FindingEntry& given = told.entry; !told.refusal && given.event == FindingEvent::handOff && given.to && given.to->role == "owner" && given.text.starts_with(kSetAside.name))
                records.insert(given.evidence.begin(), given.evidence.end());
    if (records.empty()) return out;
    for (const ArtefactRevision& held : RunArtefacts::load(workflowDir).everything(artefact::gaps))
        if (records.contains(held.key))
            for (SetAside& test : setAsideIn(held.text))
                if (std::ranges::none_of(out, [&](const Gap& had) { return had.node == held.place.node && had.test.file == test.file && had.test.name == test.name; })) out.push_back({held.place.node, std::move(test)});
    return out;
}

std::vector<SetAside> openGaps(const fs::path& workflowDir, const Plan& plan, std::string_view item)
{
    std::vector<SetAside> out;
    for (Gap& gap : setAsideTests(workflowDir)) if (gap.node == item && stillAside(workflowDir, plan, gap.test)) out.push_back(std::move(gap.test));
    return out;
}

SentBack askedOf(const fs::path& workflowDir, std::string_view node)
{
    SentBack out;
    for (const Told& told : toldTo(workflowDir, node))
        if (told.held) out.text += (out.text.empty() ? "" : "\n") + told.text;
    out.now = !out.text.empty();
    if (!out.now) out.text = asBackground(workflowDir, node);
    return out;
}

std::string asBackground(const fs::path& workflowDir, std::string_view node)
{
    const std::vector<Told> all = toldTo(workflowDir, node);
    return all.empty() ? std::string{} : renderPrompt("common/standing-dispute", {{"text", all.back().text}}) + "\n";
}

}  // namespace sub0squad
