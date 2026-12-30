#include "sub0squad/work_findings.hpp"

#include "json_util.hpp"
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
#include <cstdlib>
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

namespace {

constexpr std::size_t kMaxSettledFindings = 20;

Question questionFromText(std::string_view name)
{
    for (const Question q : {Question::gap, Question::depth, Question::more, Question::constraint, Question::wrong, Question::evidence})
        if (toString(q) == name) return q;
    return Question::gap;
}

std::string fingerprintFor(const Finding& f) { return f.fingerprint.empty() ? fingerprintOf(f.text, f.anchor) : f.fingerprint; }

std::vector<Mark> marksFor(const std::string& node, int epoch, const std::string& fp)
{
    return {{MarkKind::fingerprint, std::format("{}|e{}|{}", node, epoch, fp)}};
}

std::vector<std::string> evidenceFor(const std::string& passTag, const Finding& f, const std::string& fp)
{
    std::vector<std::string> ev{
        passTag,
        "finding:id=" + f.id,
        "finding:q=" + std::string{toString(f.question)},
        "finding:trace=" + f.trace,
        "finding:value=" + std::to_string(f.value),
        "finding:cost=" + std::string(1, f.cost),
        "finding:fp=" + fp,
    };
    if (!f.anchor.empty()) ev.push_back("finding:anchor=" + f.anchor);
    return ev;
}

Finding findingFromEntry(const FindingEntry& entry)
{
    Finding out;
    out.text = entry.text;
    out.proposed = Disposition::now;
    for (const std::string& item : entry.evidence) {
        const std::string_view sv{item};
        if (sv.starts_with("finding:id=")) out.id = std::string{sv.substr(11)};
        else if (sv.starts_with("finding:q=")) out.question = questionFromText(sv.substr(10));
        else if (sv.starts_with("finding:trace=")) out.trace = std::string{sv.substr(14)};
        else if (sv.starts_with("finding:value=")) out.value = std::clamp(std::atoi(item.c_str() + 14), 1, 3);
        else if (sv.starts_with("finding:cost=") && sv.size() > 13) out.cost = sv[13];
        else if (sv.starts_with("finding:fp=")) out.fingerprint = std::string{sv.substr(11)};
        else if (sv.starts_with("finding:anchor=")) out.anchor = std::string{sv.substr(15)};
    }
    if (out.fingerprint.empty()) out.fingerprint = fingerprintOf(out.text, out.anchor);
    return out;
}

int reviewEpochOf(const FindingDesk& desk, std::string_view node)
{
    const auto it = desk.session().facts.find("epoch/" + std::string{node});
    return it == desk.session().facts.end() ? 0 : std::atoi(it->second.c_str());
}

std::string reviewPassTag(std::string_view node, int epoch, int pass) { return std::format("review/{}/e{}/p{}", node, epoch, pass); }
std::string reviewSettledFact(std::string_view node, int epoch, int pass) { return std::format("settled/{}/e{}/p{}", node, epoch, pass); }

int passFromTag(std::string_view node, int epoch, const std::vector<std::string>& evidence)
{
    const std::string prefix = std::format("review/{}/e{}/p", node, epoch);
    for (const std::string& item : evidence)
        if (item.starts_with(prefix)) return std::atoi(item.c_str() + prefix.size());
    return 0;
}

}  // namespace

std::expected<void, std::string> recordSettledReview(const fs::path& workflowDir, const ReviewSettlement& settlement)
{
    if (workflowDir.empty() || settlement.node.empty() || settlement.pass < 1) return {};
    auto desk = FindingDesk::open(workflowDir, kReviewDesk);
    if (!desk) return std::unexpected(desk.error());
    if (!desk->session().isOpen())
        if (const auto begun = desk->begin({}); !begun) return std::unexpected(begun.error());

    const int epoch = reviewEpochOf(*desk, settlement.node);
    const std::string passTag = reviewPassTag(settlement.node, epoch, settlement.pass);
    const std::string causePrefix = std::format("{}/e{}/p{}", settlement.node, epoch, settlement.pass);
    const std::string groundKey = "work/" + settlement.node;
    const Grounds grounds{{groundKey, {std::format("e{}:p{}:{}", epoch, settlement.pass, settlement.artefact), ""}}};
    const Actor author{"author", settlement.node};

    // Any finding handed off to this node's author in an earlier pass of this epoch has now been answered by this pass's draft.
    std::vector<std::string> priorHeld;
    for (const FindingRecord& rec : desk->all()) {
        if (rec.holder != author) continue;
        int heldPass = 0;
        for (const ToldEntry& t : rec.history)
            if (!t.refusal && t.entry.event == FindingEvent::handOff && t.entry.to == author) heldPass = std::max(heldPass, passFromTag(settlement.node, epoch, t.entry.evidence));
        if (heldPass > 0 && heldPass < settlement.pass) priorHeld.push_back(rec.id);
    }
    for (const std::string& fid : priorHeld) {
        FindingEntry answered;
        answered.event = FindingEvent::check;
        answered.by = author;
        answered.text = std::format("pass {} revised the work", settlement.pass);
        answered.evidence = {passTag};
        (void)desk->tell(fid, std::format("{}/answer/{}", causePrefix, fid), std::move(answered));
    }

    const auto raiseOne = [&](const std::string& stepKind, const Finding& f, Disposition disp) -> std::expected<std::string, std::string> {
        const std::string fp = fingerprintFor(f);
        FindingEntry entry;
        entry.by = Actor{"reviewer", settlement.node};
        entry.text = f.text;
        entry.disposition = disp;
        entry.marks = marksFor(settlement.node, epoch, fp);
        entry.evidence = evidenceFor(passTag, f, fp);
        entry.grounds = grounds;
        return desk->raise(std::format("{}/{}/{}", causePrefix, stepKind, fp), std::move(entry));
    };

    std::vector<Finding> taken = settlement.taken;
    std::ranges::stable_sort(taken, std::ranges::greater{}, &Finding::value);
    if (taken.size() > kMaxSettledFindings) taken.resize(kMaxSettledFindings);
    for (const Finding& f : taken) {
        const std::string fp = fingerprintFor(f);
        const auto id = raiseOne("raise", f, Disposition::now);
        if (!id) return std::unexpected(id.error());
        FindingEntry hand;
        hand.event = FindingEvent::handOff;
        hand.by = Actor{"harness", ""};
        hand.to = author;
        hand.text = "taken";
        hand.evidence = {passTag};
        hand.grounds = grounds;
        (void)desk->tell(*id, std::format("{}/take/{}", causePrefix, fp), std::move(hand));
    }
    for (const Finding& f : settlement.registered) {
        if (const auto id = raiseOne("register", f, Disposition::registered); !id) return std::unexpected(id.error());
    }
    for (const Finding& f : settlement.declined) {
        if (const auto id = raiseOne("decline", f, Disposition::declined); !id) return std::unexpected(id.error());
    }
    for (const Finding& f : settlement.askParent) {
        const std::string fp = fingerprintFor(f);
        const auto id = raiseOne("ask-parent-raise", f, Disposition::askParent);
        if (!id) return std::unexpected(id.error());
        FindingEntry hand;
        hand.event = FindingEvent::handOff;
        hand.by = Actor{"harness", ""};
        hand.to = Actor{"contract-owner", settlement.node};
        hand.text = "ask-parent";
        hand.evidence = {passTag};
        hand.grounds = grounds;
        (void)desk->tell(*id, std::format("{}/ask-parent/{}", causePrefix, fp), std::move(hand));
    }
    for (const Finding& f : settlement.overturned) {
        const std::string fp = fingerprintFor(f);
        const auto id = raiseOne("overturned-raise", f, Disposition::now);
        if (!id) return std::unexpected(id.error());
        if (const FindingRecord* rec = desk->find(*id); rec && isOpen(*rec)) {
            const bool overturnedBefore = std::ranges::any_of(rec->history, [](const ToldEntry& t) {
                return !t.refusal && t.entry.event == FindingEvent::withdraw && t.entry.by.role == "arbitrator";
            });
            FindingEntry drop;
            drop.event = FindingEvent::withdraw;
            drop.by = overturnedBefore ? Actor{"harness", ""} : Actor{"arbitrator", ""};
            if (overturnedBefore) drop.closing = std::string{kFixedByHarness};
            drop.text = overturnedBefore ? "already overturned by an earlier arbitration" : "overturned by the arbitrator";
            drop.evidence = {passTag};
            drop.grounds = grounds;
            (void)desk->tell(*id, std::format("{}/overturned/{}", causePrefix, fp), std::move(drop));
        }
    }
    for (const Finding& f : settlement.ruled) {
        const std::string fp = fingerprintFor(f);
        const auto id = raiseOne("ruled-raise", f, Disposition::now);
        if (!id) return std::unexpected(id.error());
        if (const FindingRecord* rec = desk->find(*id); rec && isOpen(*rec)) {
            FindingEntry drop;
            drop.event = FindingEvent::withdraw;
            drop.by = Actor{"harness", ""};
            drop.closing = std::string{kFixedByHarness};
            drop.text = "settled by a judge between the card and the tests";
            drop.evidence = {passTag};
            drop.grounds = grounds;
            (void)desk->tell(*id, std::format("{}/ruled/{}", causePrefix, fp), std::move(drop));
        }
    }

    json::Writer w;
    w.beginObject()
        .kv("verdict", taken.empty() ? "accept" : "revise")
        .kv("artefact", settlement.artefact)
        .kv("reviewer", settlement.reviewer)
        .kv("independence", settlement.independence)
        .endObject();
    const std::string factKey = reviewSettledFact(settlement.node, epoch, settlement.pass);
    const std::string factVal = w.take();
    if (const auto had = desk->session().facts.find(factKey); had == desk->session().facts.end() || had->second != factVal)
        if (const auto noted = desk->note(factKey, factVal); !noted) return std::unexpected(noted.error());
    return {};
}

std::expected<void, std::string> withdrawSettledReviews(const fs::path& workflowDir, std::string_view node)
{
    if (workflowDir.empty() || node.empty()) return {};
    const fs::path segment = RunStoreWriter::segmentPath(workflowDir / "store", "findings-" + std::string{kReviewDesk});
    if (std::error_code ec; !fs::exists(segment, ec)) return {};
    auto desk = FindingDesk::open(workflowDir, kReviewDesk);
    if (!desk) return std::unexpected(desk.error());
    if (!desk->session().isOpen()) return {};

    const int epoch = reviewEpochOf(*desk, node);
    const Actor author{"author", std::string{node}};
    const Actor owner{"contract-owner", std::string{node}};
    const Actor reviewer{"reviewer", std::string{node}};
    std::vector<std::string> openForNode;
    for (const FindingRecord& rec : desk->all())
        if (isOpen(rec) && (rec.holder == author || rec.holder == owner || rec.first().by == reviewer)) openForNode.push_back(rec.id);
    for (const std::string& fid : openForNode) {
        FindingEntry drop;
        drop.event = FindingEvent::withdraw;
        drop.by = Actor{"harness", ""};
        drop.closing = std::string{kNotTaken};
        drop.text = "the node is retried";
        drop.evidence = {std::format("retry/{}/e{}", node, epoch)};
        (void)desk->tell(fid, std::format("{}/e{}/withdraw/{}", node, epoch, fid), std::move(drop));
    }
    if (const auto noted = desk->note("epoch/" + std::string{node}, std::to_string(epoch + 1)); !noted) return std::unexpected(noted.error());
    return {};
}

std::optional<Review> settledReviewOf(const fs::path& workflowDir, std::string_view node, int pass)
{
    if (workflowDir.empty() || node.empty() || pass < 1) return std::nullopt;
    const auto desk = FindingDesk::read(workflowDir, kReviewDesk);
    if (!desk) return std::nullopt;
    const int epoch = reviewEpochOf(*desk, node);
    const auto meta = desk->session().facts.find(reviewSettledFact(node, epoch, pass));
    if (meta == desk->session().facts.end()) return std::nullopt;

    Review out;
    out.node = std::string{node};
    out.pass = pass;
    try {
        json::withObject(meta->second, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                const std::string_view k = json::keyOf(field);
                if (k == "artefact") out.artefact = json::toString(field.value());
                else if (k == "reviewer") out.reviewer = json::toString(field.value());
                else if (k == "independence") out.independence = json::toString(field.value());
            }
        });
    } catch (const simdjson::simdjson_error&) {}

    const std::string passTag = reviewPassTag(node, epoch, pass);
    const Actor author{"author", std::string{node}};
    const std::string authorPrefix = toString(author) + " ";
    for (const FindingRecord& rec : desk->all()) {
        // Match accepted hand-offs for this pass, plus pass-3+ `heardAlready` repeat-handoff refusals for this node's author
        // (so `loop_engine`'s settled `taken` decision still reaches the author while the desk records the repeat refusal),
        // without ever masking cross-node or arbitrary desk refusals.
        const bool handedHere = std::ranges::any_of(rec.history, [&](const ToldEntry& t) {
            if (t.entry.event != FindingEvent::handOff || t.entry.to != author || !std::ranges::contains(t.entry.evidence, passTag)) return false;
            return !t.refusal || (t.refusal->invariant == 1 && t.refusal->why.starts_with(authorPrefix));
        });
        if (!handedHere) continue;
        const FindingEntry* source = nullptr;
        for (const ToldEntry& t : rec.history)
            if (!t.refusal && t.entry.event == FindingEvent::raise && std::ranges::contains(t.entry.evidence, passTag)) source = &t.entry;
        if (!source) source = &rec.first();
        out.findings.push_back(findingFromEntry(*source));
    }
    std::ranges::stable_sort(out.findings, std::ranges::greater{}, &Finding::value);
    if (out.findings.size() > kMaxSettledFindings) out.findings.resize(kMaxSettledFindings);
    out.verdict = out.findings.empty() ? "accept" : "revise";
    return out;
}

}  // namespace sub0squad
