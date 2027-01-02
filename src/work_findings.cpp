#include "sub0squad/work_findings.hpp"

#include "json_util.hpp"
#include "sub0canvas/content_id.hpp"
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
#include <cctype>
#include <cstdlib>
#include <format>
#include <optional>
#include <set>
#include <sstream>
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

const RefusalStanding& WorkStanding::refusalsOf(std::string_view node) const
{
    static const RefusalStanding none;
    const auto at = refusals.find(node);
    return at == refusals.end() ? none : at->second;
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
    FindingReplay replayed = replayFindings(*history, findingTypes(), telling);
    if (desk) {
        for (const auto& [node, epoch] : replayed.restartEpochs) {
            const std::string factKey = "refusal/restarted/" + node;
            const std::string factVal = std::to_string(epoch);
            if (const auto had = desk->session().facts.find(factKey); had == desk->session().facts.end() || had->second != factVal)
                if (const auto noted = desk->note(factKey, factVal); !noted && out.problem.empty()) out.problem = noted.error();
        }
    }
    out.tests = std::move(replayed.tests);
    out.refusals = std::move(replayed.refusals);
    return out;
}

RefusalStanding refusalStandingOf(const fs::path& workflowDir, std::string_view node)
{
    RefusalStanding out;
    if (workflowDir.empty() || node.empty()) return out;
    const auto desk = FindingDesk::read(workflowDir, kWorkDesk);
    if (!desk) return out;
    int restartEpoch = 0;
    if (const auto it = desk->session().facts.find("refusal/restarted/" + std::string{node}); it != desk->session().facts.end())
        restartEpoch = std::atoi(it->second.c_str());
    for (const FindingRecord& rec : desk->all()) {
        if (rec.type != "refusal" || rec.history.empty() || rec.first().by.node != node) continue;
        std::size_t start = 0;
        for (std::size_t i = 0; i < rec.history.size(); ++i)
            if (!rec.history[i].refusal && rec.history[i].entry.event == FindingEvent::withdraw && rec.history[i].entry.closing == kNotTaken) start = i + 1;
        for (std::size_t i = start; i < rec.history.size(); ++i) {
            const ToldEntry& told = rec.history[i];
            if (told.refusal) continue;
            const FindingEntry& e = told.entry;
            std::string rule, res;
            int pass = 0, epoch = 0;
            for (const std::string& ev : e.evidence) {
                const std::string_view sv{ev};
                if (sv.starts_with("refusal:rule=")) rule = std::string{sv.substr(13)};
                else if (sv.starts_with("refusal:pass=")) pass = std::atoi(ev.c_str() + 13);
                else if (sv.starts_with("refusal:res=")) res = std::string{sv.substr(12)};
                else if (sv.starts_with("refusal:epoch=")) epoch = std::atoi(ev.c_str() + 14);
            }
            if (rule.empty() || pass <= 0 || epoch < restartEpoch) continue;
            if (e.event == FindingEvent::handOff && e.to == Actor{"owner", ""}) {
                ++out.asked[{rule, pass}];
                out.open.insert({rule, pass});
            } else if ((e.event == FindingEvent::rule || e.event == FindingEvent::check || e.event == FindingEvent::giveBack) && e.by == Actor{"owner", ""}) {
                out.open.erase({rule, pass});
                if (!res.empty()) out.resolution[{rule, pass}] = res;
                if (res == "uphold") out.upheld.insert(rule);
            }
        }
    }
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
        if (const auto refusal = desk->tell(fid, std::format("{}/answer/{}", causePrefix, fid), std::move(answered)))
            return std::unexpected(std::format("could not answer review finding '{}': {}", fid, refusal->why));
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
        if (const auto refusal = desk->tell(*id, std::format("{}/take/{}", causePrefix, fp), std::move(hand)); refusal && refusal->invariant == 0)
            return std::unexpected(std::format("could not hand off review finding '{}': {}", *id, refusal->why));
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
        if (const auto refusal = desk->tell(*id, std::format("{}/ask-parent/{}", causePrefix, fp), std::move(hand)); refusal && refusal->invariant == 0)
            return std::unexpected(std::format("could not hand off review finding '{}': {}", *id, refusal->why));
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
            if (const auto refusal = desk->tell(*id, std::format("{}/overturned/{}", causePrefix, fp), std::move(drop)))
                return std::unexpected(std::format("could not withdraw overturned finding '{}': {}", *id, refusal->why));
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
            if (const auto refusal = desk->tell(*id, std::format("{}/ruled/{}", causePrefix, fp), std::move(drop)))
                return std::unexpected(std::format("could not withdraw ruled finding '{}': {}", *id, refusal->why));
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
        if (const auto refusal = desk->tell(fid, std::format("{}/e{}/withdraw/{}", node, epoch, fid), std::move(drop)))
            return std::unexpected(std::format("could not withdraw review finding '{}': {}", fid, refusal->why));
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

namespace {

constexpr std::string_view kVisualJudgedKeysFact = "visual/judged-keys";
constexpr std::string_view kVisualLatestFilePrefix = "visual/latest-file/";
constexpr std::string_view kVisualBatchFact = "visual/batch";
constexpr std::string_view kVisualLastDigestFact = "visual/last-digest";
constexpr std::string_view kValidationJudgedChecksFact = "validation/judged-checks";
constexpr std::string_view kValidationRefusedEditsFact = "validation/refused-edits";

std::expected<FindingDesk, std::string> openValidationDesk(const fs::path& workflowDir)
{
    auto desk = FindingDesk::open(workflowDir, kValidationDesk);
    if (!desk) return std::unexpected(desk.error());
    if (!desk->session().isOpen())
        if (const auto begun = desk->begin({}); !begun) return std::unexpected(begun.error());
    return desk;
}

std::expected<void, std::string> noteIfChanged(FindingDesk& desk, const std::string& key, std::string value)
{
    if (const auto had = desk.session().facts.find(key); had != desk.session().facts.end() && had->second == value) return {};
    return desk.note(key, std::move(value));
}

bool isMinorVisualLine(std::string_view line)
{
    const auto first = line.find('|');
    if (first == std::string_view::npos) return false;
    const auto second = line.find('|', first + 1);
    std::string_view field = line.substr(first + 1, second == std::string_view::npos ? std::string_view::npos : second - first - 1);
    const auto from = field.find_first_not_of(" \t\r`*<>");
    if (from == std::string_view::npos) return false;
    field = field.substr(from, field.find_last_not_of(" \t\r`*<>") - from + 1);
    std::string lowered;
    lowered.reserve(field.size());
    for (const char c : field) lowered += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return lowered == "minor";
}

std::set<std::string> unmetVisualShots(const FindingRecord& rec)
{
    std::set<std::string> out;
    for (const Mark& mark : rec.subjects) {
        if (mark.kind != MarkKind::shot || mark.value.starts_with("dispute/")) continue;
        if (rec.shownMet.contains(toString(mark))) continue;
        const auto hash = mark.value.find('#');
        out.insert(hash == std::string::npos ? mark.value : mark.value.substr(0, hash));
    }
    return out;
}

bool raisedInBatch(const FindingRecord& rec, std::string_view batchTag)
{
    for (auto it = rec.history.rbegin(); it != rec.history.rend(); ++it) {
        if (it->refusal || it->entry.event != FindingEvent::raise) continue;
        return std::ranges::contains(it->entry.evidence, batchTag);
    }
    return false;
}

std::string visualBatchDigest(std::span<const ShotRef> sent, std::span<const VisualShotRecord> findings)
{
    std::vector<std::pair<std::string, std::string>> sortedSent;
    sortedSent.reserve(sent.size());
    for (const ShotRef& s : sent) sortedSent.emplace_back(s.file, s.key);
    std::ranges::sort(sortedSent);
    std::string raw;
    for (const auto& [file, key] : sortedSent) raw += "S:" + file + "\t" + key + "\n";
    for (const VisualShotRecord& f : findings) {
        if (f.finding.empty() || f.shots.empty()) continue;
        raw += "F:";
        for (const std::string& k : f.shots) raw += k + ",";
        raw += "\t" + f.finding + "\n";
    }
    return sub0canvas::contentId(raw);
}

std::set<std::string> splitCsv(std::string_view text)
{
    std::set<std::string> out;
    std::istringstream in{std::string{text}};
    for (std::string part; std::getline(in, part, ',');)
        if (!part.empty()) out.insert(std::move(part));
    return out;
}

std::string joinCsv(const std::set<std::string>& items)
{
    std::string out;
    for (const std::string& item : items) {
        if (!out.empty()) out += ',';
        out += item;
    }
    return out;
}

}  // namespace

std::expected<void, std::string> recordVisualJudgement(const fs::path& workflowDir, std::span<const ShotRef> sent,
                                                       std::span<const VisualShotRecord> findings)
{
    if (workflowDir.empty() || sent.empty()) return {};
    auto desk = openValidationDesk(workflowDir);
    if (!desk) return std::unexpected(desk.error());

    const std::string digest = visualBatchDigest(sent, findings);
    if (const auto last = desk->session().facts.find(std::string{kVisualLastDigestFact}); last != desk->session().facts.end() && last->second == digest) return {};

    int prevBatch = 0;
    if (const auto it = desk->session().facts.find(std::string{kVisualBatchFact}); it != desk->session().facts.end()) prevBatch = std::atoi(it->second.c_str());
    const int batch = prevBatch + 1;
    const std::string batchTag = std::format("visual:batch={}", batch);
    const Grounds grounds{{"work", {std::format("b{}", batch), ""}}};

    std::set<std::string> sentKeys;
    for (const ShotRef& s : sent) sentKeys.insert(s.key);

    // Step 1: close any open visual finding whose unmet shot keys overlap `sentKeys` (skipping findings raised by this batch on crash-restart).
    struct ToClose { std::string fid, shotKey, subject; };
    std::vector<ToClose> toClose;
    for (const FindingRecord& rec : desk->all()) {
        if (rec.type != "visual" || !isOpen(rec) || raisedInBatch(rec, batchTag)) continue;
        for (const Mark& mark : rec.subjects) {
            if (mark.kind != MarkKind::shot || mark.value.starts_with("dispute/")) continue;
            if (rec.shownMet.contains(toString(mark))) continue;
            const auto hash = mark.value.find('#');
            const std::string shotKey = hash == std::string::npos ? mark.value : mark.value.substr(0, hash);
            if (sentKeys.contains(shotKey)) toClose.push_back({rec.id, shotKey, toString(mark)});
        }
    }
    for (const ToClose& c : toClose) {
        FindingEntry closeEntry;
        closeEntry.event = FindingEvent::close;
        closeEntry.by = Actor{"visual-reviewer", ""};
        closeEntry.text = "screenshot re-judged";
        closeEntry.closing = "shot-passed";
        closeEntry.subject = c.subject;
        closeEntry.evidence = {batchTag};
        closeEntry.grounds = grounds;
        if (const auto refusal = desk->tell(c.fid, std::format("visual/b{}/close/{}/{}", batch, c.fid, c.shotKey), std::move(closeEntry)))
            return std::unexpected(std::format("could not close visual finding '{}': {}", c.fid, refusal->why));
    }

    // Step 2: raise each new visual finding for this batch.
    for (const VisualShotRecord& f : findings) {
        if (f.finding.empty() || f.shots.empty()) continue;
        const std::string shotCsv = joinCsv(f.shots);
        const std::string findingHash = sub0canvas::contentId(shotCsv + "\n" + f.finding);
        FindingEntry entry;
        entry.by = Actor{"visual-reviewer", ""};
        entry.text = f.finding;
        entry.disposition = isMinorVisualLine(f.finding) ? Disposition::registered : Disposition::now;
        for (const std::string& shotKey : f.shots) entry.marks.push_back({MarkKind::shot, shotKey + "#" + findingHash});
        entry.evidence = {batchTag};
        entry.grounds = grounds;
        if (const auto id = desk->raise(std::format("visual/b{}/raise/{}", batch, findingHash), std::move(entry)); !id) return std::unexpected(id.error());
    }

    // Step 3: update session facts last so any mid-batch crash restarts with the exact same `batch`.
    std::set<std::string> judgedKeys;
    if (const auto it = desk->session().facts.find(std::string{kVisualJudgedKeysFact}); it != desk->session().facts.end()) judgedKeys = splitCsv(it->second);
    judgedKeys.insert(sentKeys.begin(), sentKeys.end());
    if (const auto ok = noteIfChanged(*desk, std::string{kVisualJudgedKeysFact}, joinCsv(judgedKeys)); !ok) return std::unexpected(ok.error());
    for (const ShotRef& s : sent)
        if (!s.file.empty())
            if (const auto ok = noteIfChanged(*desk, std::string{kVisualLatestFilePrefix} + s.file, s.key); !ok) return std::unexpected(ok.error());
    if (const auto ok = noteIfChanged(*desk, std::string{kVisualLastDigestFact}, digest); !ok) return std::unexpected(ok.error());
    if (const auto ok = noteIfChanged(*desk, std::string{kVisualBatchFact}, std::to_string(batch)); !ok) return std::unexpected(ok.error());
    return {};
}

std::vector<VisualShotRecord> loadVisualJudgements(const fs::path& workflowDir)
{
    std::vector<VisualShotRecord> out;
    if (workflowDir.empty()) return out;
    const auto desk = FindingDesk::read(workflowDir, kValidationDesk);
    if (!desk) return out;
    if (const auto it = desk->session().facts.find(std::string{kVisualJudgedKeysFact}); it != desk->session().facts.end())
        for (const std::string& key : splitCsv(it->second)) out.push_back({{key}, {}});
    for (const FindingRecord& rec : desk->all()) {
        if (rec.type != "visual" || !isOpen(rec) || rec.history.empty()) continue;
        std::set<std::string> shots = unmetVisualShots(rec);
        if (!shots.empty()) out.push_back({std::move(shots), rec.first().text});
    }
    return out;
}

std::expected<void, std::string> recordWithdrawnVisual(const fs::path& workflowDir, std::string_view line, std::string_view reason)
{
    if (workflowDir.empty() || line.empty()) return {};
    auto desk = openValidationDesk(workflowDir);
    if (!desk) return std::unexpected(desk.error());

    const std::string cleanReason = reason.empty() ? std::string{"withdrawn on dispute"} : std::string{reason};
    const std::string keyId = sub0canvas::contentId(std::string{line} + "\n" + cleanReason);
    const std::string prefix = "visual/withdraw/" + keyId;
    const Grounds grounds{{"work", {"dispute:" + keyId, ""}}};

    FindingEntry raiseEntry;
    raiseEntry.by = Actor{"visual-reviewer", ""};
    raiseEntry.text = std::string{line};
    raiseEntry.disposition = Disposition::now;
    raiseEntry.marks = {{MarkKind::shot, "dispute/" + keyId}};
    raiseEntry.evidence = {"visual:withdrawn"};
    raiseEntry.grounds = grounds;
    const auto fid = desk->raise(prefix + "/raise", std::move(raiseEntry));
    if (!fid) return std::unexpected(fid.error());

    FindingEntry hand;
    hand.event = FindingEvent::handOff;
    hand.by = Actor{"harness", ""};
    hand.to = Actor{"author", ""};
    hand.text = "disputed";
    hand.evidence = {"visual:withdrawn"};
    hand.grounds = grounds;
    if (const auto refusal = desk->tell(*fid, prefix + "/handOff", std::move(hand)))
        return std::unexpected(std::format("could not hand off disputed visual finding '{}': {}", *fid, refusal->why));

    FindingEntry ret;
    ret.event = FindingEvent::giveBack;
    ret.by = Actor{"author", ""};
    ret.text = cleanReason;
    ret.evidence = {"visual:withdrawn"};
    ret.grounds = grounds;
    if (const auto refusal = desk->tell(*fid, prefix + "/giveBack", std::move(ret)))
        return std::unexpected(std::format("could not return disputed visual finding '{}': {}", *fid, refusal->why));

    FindingEntry drop;
    drop.event = FindingEvent::withdraw;
    drop.by = Actor{"visual-reviewer", ""};
    drop.text = cleanReason;
    drop.evidence = {"visual:withdrawn"};
    drop.grounds = grounds;
    if (const auto refusal = desk->tell(*fid, prefix + "/withdraw", std::move(drop)))
        return std::unexpected(std::format("could not withdraw disputed visual finding '{}': {}", *fid, refusal->why));
    return {};
}

std::vector<WithdrawnVisual> withdrawnVisualFindings(const fs::path& workflowDir)
{
    std::vector<WithdrawnVisual> out;
    if (workflowDir.empty()) return out;
    const auto desk = FindingDesk::read(workflowDir, kValidationDesk);
    if (!desk) return out;
    for (const FindingRecord& rec : desk->all()) {
        if (rec.type != "visual" || rec.state != sub0canvas::ItemState::dropped || rec.history.empty()) continue;
        for (auto it = rec.history.rbegin(); it != rec.history.rend(); ++it) {
            if (!it->refusal && it->entry.event == FindingEvent::withdraw && it->entry.by.role == "visual-reviewer") {
                out.push_back({rec.first().text, it->entry.text});
                break;
            }
        }
    }
    return out;
}

std::string openVisualFindings(const fs::path& workflowDir)
{
    if (workflowDir.empty()) return {};
    const auto desk = FindingDesk::read(workflowDir, kValidationDesk);
    if (!desk) return {};
    std::set<std::string> activeKeys;
    for (const auto& [k, v] : desk->session().facts)
        if (std::string_view{k}.starts_with(kVisualLatestFilePrefix) && !v.empty()) activeKeys.insert(v);
    std::string out;
    std::set<std::string> seen;
    for (const FindingRecord& rec : desk->all()) {
        if (rec.type != "visual" || !isOpen(rec) || rec.history.empty()) continue;
        const std::set<std::string> shots = unmetVisualShots(rec);
        if (shots.empty()) continue;
        if (!activeKeys.empty() && !std::ranges::includes(activeKeys, shots)) continue;
        if (seen.insert(rec.first().text).second) out += rec.first().text + "\n";
    }
    return out;
}

namespace {

std::size_t raiseCount(const FindingRecord& rec)
{
    return static_cast<std::size_t>(std::ranges::count_if(rec.history, [](const ToldEntry& t) {
        return !t.refusal && t.entry.event == FindingEvent::raise;
    }));
}

std::string_view latestRaiseText(const FindingRecord& rec)
{
    for (auto it = rec.history.rbegin(); it != rec.history.rend(); ++it)
        if (!it->refusal && it->entry.event == FindingEvent::raise) return it->entry.text;
    return {};
}

const FindingRecord* findBySubject(const FindingDesk& desk, std::string_view typeName, const Mark& mark)
{
    for (const FindingRecord& rec : desk.all())
        if (rec.type == typeName && std::ranges::contains(rec.subjects, mark)) return &rec;
    return nullptr;
}

}  // namespace

std::expected<std::string, std::string> recordValidationIssue(const fs::path& workflowDir, ValidationIssueKind kind,
                                                              std::string_view subject, std::string_view summary, int round,
                                                              std::string_view evidenceKey)
{
    if (workflowDir.empty() || subject.empty()) return std::string{};
    auto desk = openValidationDesk(workflowDir);
    if (!desk) return std::unexpected(desk.error());

    const bool sys = kind == ValidationIssueKind::systemTest;
    const std::string_view typeName = sys ? "system-test" : "journey";
    const Mark mark{sys ? MarkKind::testId : MarkKind::journey, std::string{subject}};
    const std::string text = summary.empty() ? std::string{subject} : std::string{summary};
    const FindingRecord* existing = findBySubject(*desk, typeName, mark);
    if (existing && isOpen(*existing) && latestRaiseText(*existing) == text) return existing->id;

    const std::size_t cycle = existing ? raiseCount(*existing) : 0;
    const std::string ev = evidenceKey.empty() ? std::format("validation/r{}", round) : std::string{evidenceKey};
    const std::string subjectHash = sub0canvas::contentId(subject);
    FindingEntry entry;
    entry.by = Actor{"validator", ""};
    entry.text = text;
    entry.disposition = Disposition::now;
    entry.marks = {mark};
    entry.evidence = {ev};
    entry.grounds = {
        {"observed-values/" + std::string{subject}, {"open:" + sub0canvas::contentId(text), ""}},
        {"work", {std::format("r{}:c{}", round, cycle), ""}},
    };
    return desk->raise(std::format("val/r{}/raise/{}/{}/c{}", round, sys ? "sys" : "journey", subjectHash, cycle), std::move(entry));
}

std::expected<void, std::string> closeValidationIssue(const fs::path& workflowDir, ValidationIssueKind kind,
                                                      std::string_view subject, std::string_view detail, int round,
                                                      std::string_view evidenceKey)
{
    if (workflowDir.empty() || subject.empty()) return {};
    const fs::path segment = RunStoreWriter::segmentPath(workflowDir / "store", "findings-" + std::string{kValidationDesk});
    if (std::error_code ec; !fs::exists(segment, ec)) return {};
    auto desk = openValidationDesk(workflowDir);
    if (!desk) return std::unexpected(desk.error());

    const bool sys = kind == ValidationIssueKind::systemTest;
    const std::string_view typeName = sys ? "system-test" : "journey";
    const Mark mark{sys ? MarkKind::testId : MarkKind::journey, std::string{subject}};
    const std::string ev = evidenceKey.empty() ? std::format("validation/r{}", round) : std::string{evidenceKey};
    const std::string subjectStr = toString(mark);
    const std::string subjectHash = sub0canvas::contentId(subject);
    struct Target { std::string fid; std::size_t raises = 0; };
    std::vector<Target> targets;
    for (const FindingRecord& rec : desk->all())
        if (rec.type == typeName && isOpen(rec) && std::ranges::contains(rec.subjects, mark)) targets.push_back({rec.id, raiseCount(rec)});
    for (const Target& t : targets) {
        FindingEntry closeEntry;
        closeEntry.event = FindingEvent::close;
        closeEntry.by = sys ? Actor{"gate", "validator"} : Actor{"validator", ""};
        closeEntry.text = detail.empty() ? std::string{"passed"} : std::string{detail};
        closeEntry.closing = sys ? "test-passed" : "journey-passed";
        closeEntry.subject = subjectStr;
        closeEntry.evidence = {ev};
        closeEntry.grounds = {
            {"observed-values/" + std::string{subject}, {"closed:" + sub0canvas::contentId("passed"), ""}},
            {"work", {std::format("r{}:c{}", round, t.raises), ""}},
        };
        if (const auto refusal = desk->tell(t.fid, std::format("val/r{}/close/{}/{}/{}/c{}", round, sys ? "sys" : "journey", t.fid, subjectHash, t.raises), std::move(closeEntry)))
            return std::unexpected(std::format("could not close {} finding '{}': {}", typeName, t.fid, refusal->why));
    }
    return {};
}

std::expected<void, std::string> closeOpenValidationIssues(const fs::path& workflowDir, ValidationIssueKind kind,
                                                           std::string_view detail, int round, std::string_view evidenceKey)
{
    if (workflowDir.empty()) return {};
    const fs::path segment = RunStoreWriter::segmentPath(workflowDir / "store", "findings-" + std::string{kValidationDesk});
    if (std::error_code ec; !fs::exists(segment, ec)) return {};
    auto desk = openValidationDesk(workflowDir);
    if (!desk) return std::unexpected(desk.error());

    const bool sys = kind == ValidationIssueKind::systemTest;
    const std::string_view typeName = sys ? "system-test" : "journey";
    const MarkKind mk = sys ? MarkKind::testId : MarkKind::journey;
    const std::string ev = evidenceKey.empty() ? std::format("validation/r{}", round) : std::string{evidenceKey};
    struct Target { std::string fid, subjectValue, subjectStr; std::size_t raises = 0; };
    std::vector<Target> targets;
    for (const FindingRecord& rec : desk->all()) {
        if (rec.type != typeName || !isOpen(rec)) continue;
        const std::size_t raises = raiseCount(rec);
        for (const Mark& m : rec.subjects)
            if (m.kind == mk && !rec.shownMet.contains(toString(m))) targets.push_back({rec.id, m.value, toString(m), raises});
    }
    for (const Target& t : targets) {
        FindingEntry closeEntry;
        closeEntry.event = FindingEvent::close;
        closeEntry.by = sys ? Actor{"gate", "validator"} : Actor{"validator", ""};
        closeEntry.text = detail.empty() ? std::string{"passed"} : std::string{detail};
        closeEntry.closing = sys ? "test-passed" : "journey-passed";
        closeEntry.subject = t.subjectStr;
        closeEntry.evidence = {ev};
        closeEntry.grounds = {
            {"observed-values/" + t.subjectValue, {"closed:" + sub0canvas::contentId("passed"), ""}},
            {"work", {std::format("r{}:c{}", round, t.raises), ""}},
        };
        if (const auto refusal = desk->tell(t.fid, std::format("val/r{}/close/{}/{}/{}/c{}", round, sys ? "sys" : "journey", t.fid, sub0canvas::contentId(t.subjectValue), t.raises), std::move(closeEntry)))
            return std::unexpected(std::format("could not close {} finding '{}': {}", typeName, t.fid, refusal->why));
    }
    return {};
}

std::expected<std::string, std::string> recordHarnessFinding(const fs::path& workflowDir, std::string_view faultKey,
                                                             std::string_view detail, std::string_view evidenceKey,
                                                             std::string_view raisedByRole)
{
    if (workflowDir.empty() || faultKey.empty()) return std::string{};
    auto desk = openValidationDesk(workflowDir);
    if (!desk) return std::unexpected(desk.error());

    const Mark mark{MarkKind::harnessFault, std::string{faultKey}};
    const std::string text = detail.empty() ? std::string{faultKey} : std::string{detail};
    const FindingRecord* existing = findBySubject(*desk, "harness", mark);
    if (existing && isOpen(*existing) && latestRaiseText(*existing) == text) return existing->id;

    const std::size_t cycle = existing ? raiseCount(*existing) : 0;
    const std::string role = raisedByRole == "harness" ? "harness" : "validator";
    const std::string ev = evidenceKey.empty() ? std::format("harness/{}", faultKey) : std::string{evidenceKey};
    FindingEntry entry;
    entry.by = Actor{role, ""};
    entry.text = text;
    entry.disposition = Disposition::now;
    entry.marks = {mark};
    entry.evidence = {ev};
    entry.grounds = {{"observed-values/" + std::string{faultKey}, {"open:" + sub0canvas::contentId(text), ""}}};
    return desk->raise(std::format("harness/raise/{}/{}/c{}", sub0canvas::contentId(faultKey), sub0canvas::contentId(text), cycle), std::move(entry));
}

std::expected<void, std::string> closeHarnessFinding(const fs::path& workflowDir, std::string_view faultKey,
                                                     std::string_view detail, std::string_view evidenceKey)
{
    if (workflowDir.empty() || faultKey.empty()) return {};
    const fs::path segment = RunStoreWriter::segmentPath(workflowDir / "store", "findings-" + std::string{kValidationDesk});
    if (std::error_code ec; !fs::exists(segment, ec)) return {};
    auto desk = openValidationDesk(workflowDir);
    if (!desk) return std::unexpected(desk.error());

    const Mark mark{MarkKind::harnessFault, std::string{faultKey}};
    const std::string subjectStr = toString(mark);
    const std::string text = detail.empty() ? std::string{"cleared"} : std::string{detail};
    const std::string ev = evidenceKey.empty() ? std::format("harness/{}", faultKey) : std::string{evidenceKey};
    struct Target { std::string fid; std::size_t raises = 0; };
    std::vector<Target> targets;
    for (const FindingRecord& rec : desk->all())
        if (rec.type == "harness" && isOpen(rec) && std::ranges::contains(rec.subjects, mark)) targets.push_back({rec.id, raiseCount(rec)});
    for (const Target& t : targets) {
        FindingEntry closeEntry;
        closeEntry.event = FindingEvent::close;
        closeEntry.by = Actor{"harness", ""};
        closeEntry.text = text;
        closeEntry.closing = "harness-cleared";
        closeEntry.subject = subjectStr;
        closeEntry.evidence = {ev};
        closeEntry.grounds = {{"observed-values/" + std::string{faultKey}, {"closed:" + sub0canvas::contentId("cleared"), ""}}};
        if (const auto refusal = desk->tell(t.fid, std::format("harness/close/{}/{}/{}/c{}", t.fid, sub0canvas::contentId(faultKey), sub0canvas::contentId(text), t.raises), std::move(closeEntry)))
            return std::unexpected(std::format("could not close harness finding '{}': {}", t.fid, refusal->why));
    }
    return {};
}

JudgedChecks loadJudgedChecks(const fs::path& workflowDir)
{
    JudgedChecks out;
    if (workflowDir.empty()) return out;
    const auto desk = FindingDesk::read(workflowDir, kValidationDesk);
    if (!desk) return out;
    const auto it = desk->session().facts.find(std::string{kValidationJudgedChecksFact});
    if (it == desk->session().facts.end() || it->second.empty()) return out;
    try {
        json::withObject(it->second, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                const std::string_view key = json::keyOf(field);
                if (key == "journeys")
                    for (auto item : field.value().get_array()) out.journeys.insert(json::toString(item.value()));
                else if (key == "files")
                    for (auto item : field.value().get_array()) out.files.insert(json::toString(item.value()));
                else if (key == "corrections") out.corrections = json::toString(field.value());
            }
        });
    } catch (const simdjson::simdjson_error&) {}
    return out;
}

std::expected<void, std::string> saveJudgedChecks(const fs::path& workflowDir, const JudgedChecks& checks)
{
    if (workflowDir.empty()) return {};
    auto desk = openValidationDesk(workflowDir);
    if (!desk) return std::unexpected(desk.error());
    json::Writer w;
    w.beginObject().key("journeys").beginArray();
    for (const std::string& j : checks.journeys) w.str(j);
    w.endArray().key("files").beginArray();
    for (const std::string& f : checks.files) w.str(f);
    w.endArray().kv("corrections", checks.corrections).endObject();
    return noteIfChanged(*desk, std::string{kValidationJudgedChecksFact}, w.take());
}

std::vector<RefusedEditRecord> loadRefusedEdits(const fs::path& workflowDir)
{
    std::vector<RefusedEditRecord> out;
    if (workflowDir.empty()) return out;
    const auto desk = FindingDesk::read(workflowDir, kValidationDesk);
    if (!desk) return out;
    const auto it = desk->session().facts.find(std::string{kValidationRefusedEditsFact});
    if (it == desk->session().facts.end() || it->second.empty()) return out;
    try {
        json::withObject(it->second, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                if (json::keyOf(field) != "edits") continue;
                for (auto item : field.value().get_array()) {
                    RefusedEditRecord rec;
                    for (auto part : item.get_object()) {
                        const std::string_view k = json::keyOf(part);
                        if (k == "note") rec.note = json::toString(part.value());
                        else if (k == "checkHashes")
                            for (auto h : part.value().get_object()) rec.checkHashes[std::string{json::keyOf(h)}] = json::toString(h.value());
                    }
                    if (!rec.note.empty()) out.push_back(std::move(rec));
                }
            }
        });
    } catch (const simdjson::simdjson_error&) {}
    return out;
}

std::expected<void, std::string> saveRefusedEdits(const fs::path& workflowDir, std::span<const RefusedEditRecord> edits)
{
    if (workflowDir.empty()) return {};
    auto desk = openValidationDesk(workflowDir);
    if (!desk) return std::unexpected(desk.error());
    json::Writer w;
    w.beginObject().key("edits").beginArray();
    for (const RefusedEditRecord& rec : edits) {
        w.beginObject().kv("note", rec.note).key("checkHashes").beginObject();
        for (const auto& [path, hash] : rec.checkHashes) w.kv(path, hash);
        w.endObject().endObject();
    }
    w.endArray().endObject();
    return noteIfChanged(*desk, std::string{kValidationRefusedEditsFact}, w.take());
}

}  // namespace sub0squad
