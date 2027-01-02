// Architect jobs: the dedicated roles of the escalation ladder (OPTIMIZATION.md (archived: docs/archive.md)). `decompose` asks the model to divide a failing work
// item into smaller work packages (a plan-4 fragment); `rearchitect` rewrites the item's work card, shorter and focused on the failures; `answer` is the
// planner answering what a tester asked for: it changes the card or declines with a reason.
// Each is an ordinary job and counts as an attempt. The mock versions are deterministic stand-ins for tests.
#include "job_args.hpp"
#include "agent_impl.hpp"
#include "ask_context.hpp"
#include "evidence.hpp"
#include "model_calls.hpp"
#include "sub0squad/context_policy.hpp"
#include "sub0squad/supplied.hpp"
#include "sub0squad/brief_amend.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/paths.hpp"
#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0squad/attempt_failure.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/harness_diagnostics.hpp"
#include "sub0squad/division.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/part_workflow.hpp"
#include "sub0squad/last_verdict.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/plan_scaffold.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/verdict.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/review.hpp"

#include <algorithm>
#include <map>
#include <optional>
#include <regex>
#include <set>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>
#include <utility>
#include <print>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

using files::slurp;
using files::writeFile;

// The most recent failure of an item that a gate reported, as it stands under the tests as they are now.
std::string latestFailure(const fs::path& dir, const std::string& item, int beforeAttempt)
{
    return ItemVerdicts{dir, item}.last(beforeAttempt, true).told();
}

// Why each earlier attempt failed, one entry each: the attempt's record (which an attempt that never reached a gate has too), else its gate's first line.
std::string failureHistory(const fs::path& dir, const std::string& item, int beforeAttempt)
{
    std::string out;
    const ItemVerdicts verdicts{dir, item};
    for (int n = 1; n < beforeAttempt; ++n) {
        std::string why = attemptFailureReason(WorkflowLayout{dir}.passDir(item, n));
        const GateVerdict said = verdicts.at(n);
        if (why.empty() && said.text.starts_with("GATE FAIL")) why = said.text.substr(0, said.text.find('\n'));
        if (why.size() > 300) { std::size_t k = 300; while (k > 0 && (static_cast<unsigned char>(why[k]) & 0xC0) == 0x80) --k; why.resize(k); }
        if (!why.empty()) out += "attempt " + std::to_string(n) + (said.current() ? "" : " (under earlier tests: " + said.changed + ")") + ": " + why + "\n";
    }
    return out;
}

bool oneOf(const std::string& v, std::initializer_list<const char*> allowed)
{
    return std::ranges::any_of(allowed, [&](const char* a) { return v == a; });
}

std::string joinedNames(const std::vector<std::string>& names)
{
    std::string out;
    for (const auto& name : names) out += (out.empty() ? "" : ", ") + name;
    return out;
}

std::string examplesText(const WorkCard& c)
{
    std::string out;
    for (const auto& e : c.examples) out += "- " + e + "\n";
    return out.empty() ? out : "Examples:\n" + out;
}

/// The item's whole card, so that whoever may replace a field has read it.
std::string cardText(const WorkItem& it)
{
    std::ostringstream o;
    o << "Item '" << it.id << "' (" << toString(workOf(it)) << "): " << it.goal << "\nFiles: ";
    for (std::size_t i = 0; i < it.files.size(); ++i) o << (i ? ", " : "") << it.files[i];
    o << "\nContext: " << it.card.context << "\nContract:\n" << it.card.contract << "\nAcceptance:\n";
    for (const auto& a : it.card.acceptance) o << "- " << a << "\n";
    o << "Notes:\n";
    for (const auto& note : it.card.notes) o << "- " << note << "\n";
    if (it.card.notes.empty()) o << "(none)\n";
    o << examplesText(it.card);
    return o.str();
}

/// The job's result, carried into the journal by the shim: what the workflow engine hands the tester.
bool publishDecision(const std::string& decision, const std::string& answer)
{
    json::Writer w;
    w.beginObject().kv("decision", decision).kv("answer", answer).endObject();
    return publishResult(w.take());
}

bool publishAnswer(const fs::path& attemptDir, const std::string& decision, const std::string& answer)
{
    json::Writer w;
    w.beginObject().kv("decision", decision).kv("answer", answer).endObject();
    return writeFile(attemptDir / "answer.json", w.take()) && publishDecision(decision, answer);
}

/// The card fields a reply gives, as the changes they are. A field it leaves out is no change; an empty list clears one. nullopt when a field is not of its
/// kind, the contract is given empty, or nothing is given at all.
std::optional<std::map<std::string, FieldChange>> cardChangesIn(const std::string& text)
{
    std::map<std::string, FieldChange> changes;
    try {
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string path = "card." + std::string{json::keyOf(f)};
                auto v = f.value();
                if (path != "card.context" && path != "card.contract" && path != "card.acceptance" && path != "card.notes") continue;
                if (v.type().value() == simdjson::ondemand::json_type::null) continue;
                FieldChange change;
                change.list = revisableKind(path) == "list";
                if (change.list) { for (auto x : v.get_array()) change.values.push_back(json::toString(x.value())); }
                else change.values = {json::toString(v)};
                changes[path] = std::move(change);
            }
        });
    } catch (const simdjson::simdjson_error&) { return std::nullopt; }
    if (const auto contract = changes.find("card.contract"); contract != changes.end() && contract->second.values.front().empty()) return std::nullopt;
    if (changes.empty()) return std::nullopt;
    return changes;
}

/// "" or why `changes` do not make a valid revision of `itemId` in `plan`: they are made with `revisedPlan` (the one way a contract changes)
/// and the result validated, as the daemon will, so a revision that would be refused there is sent back here.
std::string revisionProblem(const Plan& plan, const fs::path& dir, const std::string& itemId, const std::map<std::string, FieldChange>& changes)
{
    const auto candidate = revisedPlan(plan, itemId, {.changes = changes});
    if (!candidate) return candidate.error();
    const WorkItem* revised = candidate->find(itemId);
    if (changes.contains("card.acceptance"))
        for (const std::string& line : revised->card.acceptance)
            if (const WorkItem* owner = demandOnTests(plan, itemId, line))
                return "the acceptance line \"" + line + "\" is about a test file that '" + itemId + "' may not change; '" + owner->id + "' writes it. Leave the line out, or say what '" + itemId + "' itself must do";
    if (const auto ok = candidate->validate(); !ok) return ok.error().text;
    if (const std::string script = unloadedScript(*candidate, *revised); !script.empty()) return unloadedScriptText(script, itemId);
    if (const auto held = validateAgainstSnapshot(*candidate, dir); !held) return held.error();
    return {};
}

/// The request a revise job answers: `--request`, else what the node's pass raised (its concerns).
std::string requestText(const std::vector<std::string>& args, const fs::path& dir, const std::string& itemId, int pass)
{
    if (const std::string given = jobArg(args, "request"); !given.empty()) return given;
    return readArtefact(dir, artefact::concerns, {itemId, pass});
}

/// The evidence an arbitrator reads about a pass: both reviews as written, the author's concerns (which are evidence, not conversation), the gate's text and why the
/// earlier passes failed.
std::string arbitrationEvidence(const fs::path& dir, const std::string& itemId, int pass, std::size_t room, bool asksAll = false)
{
    std::string out;
    const RunArtefacts record = RunArtefacts::load(dir, itemId);
    const ArtefactPlace here{itemId, pass};
    const std::string passPrefix = asksAll && !itemId.empty() ? "@passes/" + itemId + "/p" + std::to_string(pass) + "/" : std::string{};
    for (const ArtefactKind& kind : {artefact::review, artefact::secondReview})
        if (const std::string text = record.text(kind, here); !text.empty())
            out += "The review " + std::string{kind.file} + ":\n" + fitText(text, room, passPrefix.empty() ? std::string{} : passPrefix + "findings.md") + "\n";
    if (const std::string concerns = record.text(artefact::concerns, here); !concerns.empty())
        out += "What the author objected to:\n" + fitText(concerns, room, passPrefix.empty() ? std::string{} : passPrefix + "concerns.md") + "\n";
    if (const std::string gate = ItemVerdicts{dir, itemId}.at(pass).told(); !gate.empty())
        out += "The harness's text for this pass:\n" + fitText(gate, room, passPrefix.empty() ? std::string{} : passPrefix + "gate.txt") + "\n";
    if (const std::string history = failureHistory(dir, itemId, pass); !history.empty()) out += "Why earlier passes failed:\n" + history;
    return out;
}

/// A rewritten card as the contract revision it is: the pass's `contract` artefact (`contract-1`) naming the card fields that change, and no other. The daemon applies it
/// with `revisedItem` when the job ends (`reviseContract`), so a card changes in the one way a contract changes and the revision is journalled.
ContractChange cardRevision(const std::string& itemId, int attempt, std::map<std::string, FieldChange> changes, const std::string& answer)
{
    ContractChange change;
    change.node = itemId;
    change.pass = attempt;
    change.decision = "revised";
    change.answer = answer;
    change.changes = std::move(changes);
    return change;
}

/// "" or why the daemon would not take `change`: read back as it will read it, applied and validated as it will. A card is refused here, with the reason, or
/// it stands: a revision accepted here and dropped there left the old card in force and nobody told.
std::string cardProblem(const Plan& plan, const fs::path& dir, const ContractChange& change)
{
    const auto read = contractChangeFromJson(toJson(change));
    if (!read) return read.error();
    return revisionProblem(plan, dir, change.node, read->changes);
}

/// What a role that rewrites a card is told of its size: the card must hold all it held and what failed, in the room there is.
std::string cardRoom(const Plan& plan, const WorkItem& item)
{
    std::size_t examples = 0;
    const int own = plan.ownCardTokens(item);
    if (own == item.card.estimatedTokens())   // else its examples are its developer's, and counted there
        for (const auto& e : item.card.examples) examples += e.size();
    return "\n" + renderPrompt("architect/card-room", {{"tokens", std::to_string(own)}, {"examples", std::to_string(examples / 4)}, {"limit", std::to_string(plan.cardBudgetOf(item))}}) + "\n";
}

/// The brief and the design with the edits a ruling asks for, which every edit must fit (them or a card), or why the reply is refused.
std::expected<DesignTexts, std::string> amendedDocuments(const fs::path& dir, const Plan& plan, const std::vector<std::string>& edits)
{
    std::string cards;
    for (const auto& item : plan.items) cards += cardText(item) + "\n";
    Ruling ruling = amendByRuling({.brief = readArtefact(dir, artefact::designBrief, {}), .design = readArtefact(dir, artefact::design, {})}, edits, cards);
    if (ruling.refused.empty()) return std::move(ruling.texts);
    std::string why = "an amendment was not made:";
    for (const auto& one : ruling.refused) why += "\n- " + one;
    return std::unexpected(why);
}

/// `amendedDocuments`, recorded. "" when they are, else why the reply is refused.
std::string amendDocuments(const fs::path& dir, const Plan& plan, const std::vector<std::string>& edits)
{
    if (edits.empty()) return {};
    const auto now = amendedDocuments(dir, plan, edits);
    if (!now) return now.error();
    if (now->brief != readArtefact(dir, artefact::designBrief, {}) && !keepArtefact(dir, artefact::designBrief, {}, now->brief, "architect")) return "the amended brief could not be recorded";
    if (now->design != readArtefact(dir, artefact::design, {}) && !keepArtefact(dir, artefact::design, {}, now->design, "architect")) return "the amended design could not be recorded";
    return {};
}

/// The items whose code the tests on trial at `it` grade: `it`, or those built on it when it writes only tests.
std::vector<const WorkItem*> gradedBy(const Plan& plan, const WorkItem& it)
{
    if (workOf(it) != Work::tests) return {&it};
    std::vector<const WorkItem*> out;
    for (const WorkItem& other : plan.items)
        if (writesCode(workOf(other)) && std::ranges::contains(other.deps, it.id)) out.push_back(&other);
    return out;
}

/// The code the tests on trial ran against, by path: the pass's own draft, or the accepted parts of an item that only integrates them. None for a tester's own.
std::vector<std::pair<std::string, std::string>> draftOnTrial(const fs::path& dir, const Plan& plan, const WorkItem& it, int pass)
{
    std::vector<std::pair<std::string, std::string>> out;
    switch (workOf(it)) {
        case Work::tests: break;
        case Work::compose:
            for (const WorkItem& part : plan.items)
                if (part.id.starts_with(it.id + ".") && writesCode(workOf(part)))
                    for (auto& [file, text] : acceptedTexts(dir, part.id)) out.emplace_back(file, std::move(text));
            break;
        case Work::code:
        case Work::mixed:
            for (const auto& file : it.files) out.emplace_back(file, slurp(WorkflowLayout{dir}.passDir(it.id, pass) / "out" / file));
            break;
    }
    return out;
}

/// The other files of the plan that the draft and the tests on trial at `pass` ran with, as the pass's workspace has them, by path: those they use, themselves
/// or through one they use. What a page does as it loads is in these, not in the page.
std::vector<std::pair<std::string, std::string>> loadedOnTrial(const fs::path& dir, const Plan& plan, const WorkItem& it, int pass, const std::vector<TrialCase>& cases)
{
    const fs::path ws = WorkflowLayout{dir}.passDir(it.id, pass) / "ws";
    std::vector<std::string> from, others;
    for (const auto& [file, text] : draftOnTrial(dir, plan, it, pass)) from.push_back(file);
    for (const TrialCase& one : cases)
        if (!std::ranges::contains(from, one.failure.file)) from.push_back(one.failure.file);
    const auto add = [&](const std::string& file) { if (!isTestPath(file) && !std::ranges::contains(from, file) && !std::ranges::contains(others, file)) others.push_back(file); };
    for (const WorkItem& item : plan.items) std::ranges::for_each(item.files, add);
    for (const auto* supplied : {&plan.scaffold, &plan.given}) std::ranges::for_each(*supplied, add, &PlanFile::path);
    std::vector<std::pair<std::string, std::string>> out;
    for (const std::string& file : from)
        for (const std::string& used : filesUsed(ws, file, others))
            if (std::string text = slurp(ws / used); !text.empty() && !std::ranges::contains(out, used, &std::pair<std::string, std::string>::first)) out.emplace_back(used, std::move(text));
    return out;
}

/// The kit's own helpers that the tests on trial use, as the pass's workspace has them. What a test may rely on is in their code, not in their signatures: one that
/// builds a page and does not put it where the product looks fails a right draft (calc-haiku-full-26: `createDom()` sets no global document, and the judge, shown
/// the names alone, ruled against the product).
std::vector<std::pair<std::string, std::string>> helpersOnTrial(const fs::path& dir, const WorkItem& it, int pass, const KitManifest& kit, const std::vector<TrialCase>& cases)
{
    const fs::path ws = WorkflowLayout{dir}.passDir(it.id, pass) / "ws";
    std::vector<std::string> helpers;
    for (const SuppliedFile& file : suppliedFiles(kit)) if (isTestPath(file.path)) helpers.push_back(file.path);
    std::vector<std::pair<std::string, std::string>> out;
    for (const TrialCase& one : cases)
        for (const std::string& used : filesUsed(ws, one.failure.file, helpers))
            if (std::string text = slurp(ws / used); !text.empty() && !std::ranges::contains(out, used, &std::pair<std::string, std::string>::first)) out.emplace_back(used, std::move(text));
    return out;
}

/// `files` under a heading each, `title` and the path, in `room` characters: what a short one leaves goes to those after it.
std::string shownFiles(std::string_view title, const std::vector<std::pair<std::string, std::string>>& files, std::size_t room, std::string_view readPrefix = {})
{
    std::string out;
    for (std::size_t n = 0; n < files.size(); ++n) {
        const std::string readPath = readPrefix.empty() ? std::string{} : (readPrefix == "." ? files[n].first : std::string{readPrefix} + files[n].first);
        const std::string text = fitText(files[n].second, room / (files.size() - n), readPath);
        room -= std::min(room, text.size());
        out += "\n# " + std::string{title} + ": " + files[n].first + "\n" + text + "\n";
    }
    return out;
}

/// What a judge may quote from, with the modules the draft ran with (`loadedOnTrial`) and the helpers of the tests (`helpersOnTrial`): the request, both cards, the kit's facts and what was observed of each case.
std::string trialEvidence(const Plan& plan, const WorkItem& it, const KitManifest& kit, const std::vector<TrialCase>& cases)
{
    std::string out = "# The request\n" + plan.task + "\n";
    for (const WorkItem* code : gradedBy(plan, it)) out += "\n# The card the code is written to\n" + cardText(*code);
    std::set<std::string> shown;
    for (const TrialCase& one : cases)
        if (const WorkItem* tests = plan.find(one.testsItem); tests && shown.insert(tests->id).second) out += "\n# The card the tests are written to\n" + cardText(*tests);
    out += "\n# The kit\n" + kitBrief(kit) + "\n" + kit.facts + "\n" + suppliedView(kit, SuppliedDetail::signatures, kSuppliedRoom) + "\n";
    for (std::size_t n = 0; n < cases.size(); ++n) {
        const FailedTest& f = cases[n].failure;
        out += "\n# Case " + std::to_string(n + 1) + ": observed in " + f.file + (f.line > 0 ? ":" + std::to_string(f.line) : "") + "\n" + f.message + "\n";
        if (!f.expected.empty() || !f.actual.empty()) out += "the test expected " + f.expected + " but the code gave " + f.actual + "\n";
    }
    return out;
}

/// All a judge reads: the evidence, the tests, what the author said (and the reviewer, when both say that card and tests exclude each other), the draft in
/// `room` characters, and the modules it ran with and the tests' helpers in half as many each.
std::string trialText(const fs::path& dir, const Plan& plan, const WorkItem& it, int pass, const KitManifest& kit, const Trial& trial, std::size_t room, bool asksAll = false)
{
    const std::vector<TrialCase>& cases = trial.unjudged;
    std::string out = trialEvidence(plan, it, kit, cases);
    std::set<std::string> shown;
    for (std::size_t n = 0; n < cases.size(); ++n) {
        out += "\n# Case " + std::to_string(n + 1) + ": the test\n";
        if (const std::string setup = cases[n].test.setup(); !setup.empty() && shown.insert(setup).second) out += "What it runs with in its file (imports, helpers, hooks):\n" + setup + "\n";
        out += cases[n].test.text;
    }
    if (const std::string concerns = readArtefact(dir, artefact::concerns, {it.id, pass}); !concerns.empty())
        out += "\n# What the author of the draft said\n" + fitText(concerns, room / 4, asksAll ? "@passes/" + it.id + "/p" + std::to_string(pass) + "/concerns.md" : "") + "\n";
    if (!trial.contradiction.empty())
        if (const auto review = reviewFromJson(readArtefact(dir, artefact::review, {it.id, pass}))) {
            out += "\n# What its reviewer said\n";
            for (const Finding& f : review->findings) out += "- " + f.text + "\n";
        }
    const auto draft = draftOnTrial(dir, plan, it, pass);
    out += draft.empty() ? "\n# The draft\nNone: the tests ran against stubs.\n"
                         : shownFiles("The draft", draft, room, asksAll ? "@passes/" + it.id + "/p" + std::to_string(pass) + "/out/" : "");
    out += shownFiles("Accepted, and loaded with it", loadedOnTrial(dir, plan, it, pass, cases), room / 2, asksAll ? "." : "");
    out += shownFiles("The kit's helper, which the tests use", helpersOnTrial(dir, it, pass, kit, cases), room / 2, asksAll ? "@kit/" : "");
    return out + "\nRule on each case.";
}

/// What the kit's own check finds wrong with `text` as `file` of the item's workspace, one line each.
std::string checkOf(const fs::path& dir, const WorkItem& it, int pass, const std::string& file, const std::string& text)
{
    const fs::path candidate = WorkflowLayout{dir}.passDir(it.id, pass) / "trial";
    std::string out;
    if (writeFile(candidate / file, text)) {
        GateRequest check;
        check.workflowDir = dir;
        check.itemId = it.id;
        check.attempt = pass;
        check.candidateDir = candidate;
        for (const Diagnostic& found : runPrecheck(check)) out += found.message + "\n";
    }
    (void)sub0platform::removeTree(candidate);
    return out;
}

/// "" or why the cards may not be changed by `edits`: the plan must stand with them, a line that names an obligation still name it, and the request's own words stay.
std::string cardEditsProblem(const fs::path& dir, const Plan& plan, const std::vector<std::string>& edits)
{
    if (edits.empty()) return {};
    for (const auto& edit : edits) {
        const std::string from = edit.substr(0, std::min(edit.rfind(" | "), edit.size()));
        if (plan.task.contains(from)) return "the request itself says \"" + from + "\": a card may not say otherwise";
    }
    static const std::regex kObligation{R"(\bR[0-9]+\b)"};
    const auto named = [](const std::string& line) { return std::set<std::string>{std::sregex_token_iterator{line.begin(), line.end(), kObligation}, {}}; };
    Plan amended = plan;
    amendCards(amended, edits);
    bool changed = false;
    for (std::size_t i = 0; i < plan.items.size(); ++i) {
        const WorkCard &was = plan.items[i].card, &now = amended.items[i].card;
        changed = changed || cardText(plan.items[i]) != cardText(amended.items[i]);
        for (std::size_t n = 0; n < was.acceptance.size(); ++n)
            if (named(was.acceptance[n]) != named(now.acceptance[n])) return "an edit drops an `R<n>` of the line \"" + was.acceptance[n] + "\"";
        if (named(was.contract) != named(now.contract)) return "an edit drops an `R<n>` of the contract of '" + plan.items[i].id + "'";
    }
    if (!changed) return "no card holds the words an edit quotes";
    if (const auto ok = amended.validate(); !ok) return ok.error().text;
    if (const auto held = validateAgainstSnapshot(amended, dir); !held) return held.error();
    return {};
}

/// The trial of one pass before its judge, who may take several replies to rule on every case: a ruling that holds stands, and only the others are asked for again.
class Hearing
{
public:
    Hearing(const fs::path& dir, const Plan& plan, const WorkItem& it, int pass, const KitManifest& kit, const Trial& trial, TrialPolicy policy)
        : dir_(dir), plan_(plan), it_(it), pass_(pass), trial_(trial), policy_(std::move(policy)), ruled_(trial.unjudged.size()), asked_(trial.unjudged.size()),
          evidence_(trialEvidence(plan, it, kit, trial.unjudged))
    {
        for (const auto& [file, text] : loadedOnTrial(dir, plan, it, pass, trial.unjudged)) evidence_ += "\n" + text;
        for (const auto& [file, text] : helpersOnTrial(dir, it, pass, kit, trial.unjudged)) evidence_ += "\n" + text;
        for (const auto& [file, text] : draftOnTrial(dir, plan, it, pass)) draft_ += "\n" + text;
    }

    /// Takes the rulings of `reply` that hold on cases not ruled on yet. Why each of the others is refused, a line each; "" once every case is ruled on. A
    /// `product` that shows no line of the draft is asked for once more, and is then undecided.
    std::string take(const std::string& reply)
    {
        auto given = rulingsFromReply(reply, trial_.unjudged, evidence_, draft_, policy_);
        if (!given) return given.error();
        std::string refused;
        for (std::size_t n = 0; n < ruled_.size(); ++n) {
            if (ruled_[n]) continue;
            auto& ruling = (*given)[n];
            if (!ruling && ruling.error().undecided) {
                if (asked_[n]) ruling = TestRuling{*ruling.error().undecided};
                else asked_[n] = true;
            }
            const std::string why = ruling ? problemOf(trial_.unjudged[n], *ruling) : ruling.error().why;
            if (why.empty()) ruled_[n] = std::move(*ruling);
            else refused += (refused.empty() ? "" : "\n") + ("case " + std::to_string(n + 1) + ": " + why);
        }
        return refused;
    }

    /// Whether any case is ruled on.
    [[nodiscard]] bool ruled() const { return std::ranges::any_of(ruled_, [](const auto& r) { return r.has_value(); }); }

    /// Records the rulings taken (`referee.json`), and the edits of the cards as the contract revision they are. What was ruled, a line a test.
    std::expected<std::string, std::string> record() const
    {
        Judgement judged = judgement();
        for (TestRuling& r : judged.rulings)   // what a test is once all of them are made: one's helper or hook can be another's
            if (const auto source = sourceOf(r.file); !r.test.empty() && source)
                if (const auto file = judged.amended(r.file, *source))
                    if (const auto now = testNamed(*file, r.name)) r.amendedId = now->id;
        std::string said;
        for (const TestRuling& r : judged.rulings) said += "'" + r.name + "': " + r.ruling + ": " + r.why + " (\"" + r.quote + "\")" + (r.draft.empty() ? "" : " in the draft: \"" + r.draft + "\"") + "\n";
        const std::vector<std::string> edits = judged.amends();
        if (const std::string unmade = amendDocuments(dir_, plan_, edits); !unmade.empty()) return std::unexpected(unmade);
        if (!edits.empty()) {
            ContractChange change = cardRevision(it_.id, pass_, {}, fitText(said, 1900));
            change.amends = edits;
            if (!keepArtefact(dir_, artefact::contract, {it_.id, pass_}, toJson(change), "architect")) return std::unexpected("the amended cards could not be recorded");
        }
        if (!keepArtefact(dir_, artefact::referee, {it_.id, pass_}, toJson(judged), "architect")) return std::unexpected("the rulings could not be recorded");
        return said;
    }

private:
    [[nodiscard]] Judgement judgement() const
    {
        Judgement out;
        for (const auto& r : ruled_) if (r) out.rulings.push_back(*r);
        if (std::ranges::any_of(out.rulings, [](const TestRuling& r) { return r.ruling != "product"; })) out.settles = trial_.contradiction;
        return out;
    }

    /// Why what `r` changes cannot be changed so, beside what the rulings already taken change; "" when it can.
    [[nodiscard]] std::string problemOf(const TrialCase& on, const TestRuling& r) const
    {
        Judgement with = judgement();
        with.rulings.push_back(r);
        if (!r.test.empty()) {   // a test that cannot be read would fail every draft: the fault it was given to mend, made worse
            const auto file = with.amended(r.file, on.source);
            if (!file) return file.error();
            if (const std::string wrong = checkOf(dir_, it_, pass_, r.file, *file); !wrong.empty() && checkOf(dir_, it_, pass_, r.file, on.source).empty())
                return "the corrected test cannot be read: " + wrong;
        }
        if (r.amends.empty()) return {};
        if (std::string problem = cardEditsProblem(dir_, plan_, r.amends); !problem.empty()) return problem;
        if (std::string problem = cardEditsProblem(dir_, plan_, with.amends()); !problem.empty()) return problem;
        const auto documents = amendedDocuments(dir_, plan_, with.amends());
        return documents ? std::string{} : documents.error();
    }

    /// The test file `file` as the tests on trial were read from it.
    [[nodiscard]] std::optional<std::string> sourceOf(const std::string& file) const
    {
        const auto on = std::ranges::find_if(trial_.unjudged, [&](const TrialCase& one) { return one.failure.file == file; });
        return on == trial_.unjudged.end() ? std::nullopt : std::optional{on->source};
    }

    const fs::path& dir_;
    const Plan& plan_;
    const WorkItem& it_;
    int pass_;
    const Trial& trial_;
    TrialPolicy policy_;
    std::vector<std::optional<TestRuling>> ruled_;   // by case
    std::vector<bool> asked_;                        // by case: whether a line of the draft was asked for
    std::string draft_;                              // what a ruling `product` must quote too; "" when the tests ran against stubs
    std::string evidence_;                           // what a ruling may quote
};

std::string joined(const std::vector<std::string>& lines)
{
    std::string out;
    for (const auto& line : lines) out += line + "\n";
    return out;
}

}  // namespace

int runMockArchitect(const std::vector<std::string>& args)
{
    const std::string mode = jobArg(args, "mode"), itemId = jobArg(args, "item");
    const fs::path dir = jobArg(args, "workflow-dir");
    const int attempt = std::atoi(jobArg(args, "attempt", "1").c_str());
    if (mode == "arbitrate") return runMockArbitrator(args);   // one scripted arbitrator, whoever the job is run as
    auto plan = Plan::fromJson(readArtefact(dir, artefact::plan, {}));
    if (!plan || !plan->find(itemId)) { std::println(stderr, "mock-architect: cannot load the plan or item"); return 1; }
    const WorkItem& it = *plan->find(itemId);
    events::progress(0, 1, mode);
    if (mode == "revise") {   // the loop script's revision for this node and pass, else a decline
        const auto script = readLoopScript(dir);
        if (!script) { std::println(stderr, "mock-architect: {}", script.error()); return 1; }
        ContractChange change;
        change.node = itemId;
        change.pass = attempt;
        if (const auto* scripted = script->revision(itemId, attempt)) {
            if (const std::string problem = revisionProblem(*plan, dir, itemId, *scripted); !problem.empty()) { std::println(stderr, "mock-architect: the scripted revision is no revision: {}", problem); return 1; }
            change.decision = "revised";
            change.changes = *scripted;
            change.answer = "(mock parent) the contract is revised";
        } else {
            change.decision = "declined";
            change.answer = "(mock parent) do what the contract says";
        }
        if (!keepArtefact(dir, artefact::contract, {itemId, attempt}, toJson(change), "architect")) return 1;
        if (!publishDecision(change.decision, change.answer)) return 1;
        std::println("mock parent {} the request of '{}'", change.decision, itemId);
        return 0;
    }
    const auto trialRules = TrialPolicy::fromArg(jobArg(args, "trial"));
    if (!trialRules) { std::println(stderr, "mock-architect: {}", trialRules.error()); return 64; }
    if (mode == "referee") {   // the loop script's ruling, held to what a model's is
        const auto script = readLoopScript(dir);
        const std::string* scripted = script ? script->ruling(itemId, attempt) : nullptr;
        const auto kit = kitOfItem(dir, *plan, itemId);
        if (!scripted || !kit) { std::println(stderr, "mock-architect: {}", !script ? script.error() : !kit ? kit.error() : "no ruling is scripted for '" + itemId + "' pass " + std::to_string(attempt)); return 1; }
        const Trial trial = trialOf(dir, *plan, it, attempt, {});
        Hearing hearing(dir, *plan, it, attempt, *kit, trial, *trialRules);
        const std::string refused = hearing.take(*scripted);
        const auto said = refused.empty() ? hearing.record() : std::unexpected(refused);
        if (!said) { std::println(stderr, "mock-architect: the scripted ruling is refused: {}", said.error()); return 3; }
        std::print("{}", *said);
        return 0;
    }
    if (mode == "repair-review") {
        const std::string offered = jobArg(args, "options");
        const std::string choice = offered.substr(0, offered.find(','));
        if (choice.empty()) return 1;
        json::Writer w;
        w.beginObject().kv("item", itemId).kv("action", choice).kv("evidence", "(mock reviewer) address the remaining failed checks of this item").endObject();
        return publishResult(w.take()) ? 0 : 1;
    }
    if (mode == "decompose") {  // deterministic stand-in: it cannot divide (a real division needs tests per part), so the ladder moves on
        std::println("mock architect declines to divide '{}'", itemId);
        return 3;
    }
    if (mode == "answer") {
        const fs::path attemptDir = WorkflowLayout{dir}.passDir(itemId, attempt);
        std::error_code ec;
        fs::create_directories(attemptDir, ec);
        if (!publishAnswer(attemptDir, "declined", "(mock planner) do what the card says and test only what it states")) return 1;
        std::println("mock planner answered '{}'", itemId);
        return 0;
    }
    if (mode == "rearchitect") {
        std::vector<std::string> notes = it.card.notes;
        const std::string failure = latestFailure(dir, itemId, attempt);
        notes.push_back("Rewritten after failed attempts" + std::string{failure.empty() ? "" : ": " + fitText(failure, 300)});
        const ContractChange change = cardRevision(itemId, attempt, {{"card.notes", FieldChange{notes, true}}}, "(mock architect) the card is rewritten");
        if (!keepArtefact(dir, artefact::contract, {itemId, attempt}, toJson(change), "architect")) return 1;
        events::progress(1, 1, "rewritten");
        std::println("rewrote the card of '{}'", itemId);
        return 0;
    }
    std::println(stderr, "mock-architect: unknown mode '{}'", mode);
    return 64;
}

static int llmArchitect(const std::vector<std::string>& args)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);  // a killed job must not lose what it already printed
    const std::string mode = jobArg(args, "mode"), itemId = jobArg(args, "item");
    const fs::path dir = jobArg(args, "workflow-dir");
    const int attempt = std::atoi(jobArg(args, "attempt", "1").c_str());
    const int timeoutSec = std::atoi(jobArg(args, "timeout", "1700").c_str());
    const std::string question = jobArg(args, "question");
    const bool flexible = mode == "decompose" && jobArg(args, "flexible-division") == "1";
    auto engine = EngineProfile::parse(jobArg(args, "engine"));
    if (!engine) { std::println(stderr, "llm-architect: {}", engine.error()); return 64; }
    const auto trialRules = TrialPolicy::fromArg(jobArg(args, "trial"));
    if (!trialRules) { std::println(stderr, "llm-architect: {}", trialRules.error()); return 64; }
    const auto context = ContextPolicy::fromArg(jobArg(args, "context"));
    if (!context) { std::println(stderr, "llm-architect: {}", context.error()); return 64; }
    const bool asksAll = context->everyRoleAsks();
    if (engine->isCli()) { std::println(stderr, "llm-architect: engine '{}' is a command-line worker: route the architect to a completion engine", engine->name); return 64; }
    auto plan = Plan::fromJson(readArtefact(dir, artefact::plan, {}));
    const bool ofRoot = mode == "arbitrate" && itemId.empty();   // the root has no item, no kit and no card
    if (!plan || (!ofRoot && !plan->find(itemId))) { std::println(stderr, "llm-architect: cannot load the plan or item"); return 1; }
    const WorkItem noItem;
    const WorkItem* found = plan->find(itemId);
    const WorkItem& it = found ? *found : noItem;
    const auto ruled = [&](const ArtefactKind& kind, const std::string& text) {   // a ruling is recorded, or the job fails
        const auto done = writeArtefact(dir, kind, {itemId, attempt}, text, "architect");
        if (!done) std::println(stderr, "llm-architect: {}", done.error());
        return done.has_value();
    };
    const auto recordTaken = [&](const std::map<std::string, FieldChange>& changes) {   // what of an accepted card is past a limit, within the margin
        const auto now = revisedPlan(*plan, itemId, {.changes = changes});
        std::vector<Plan::OverLimit> over = now ? now->overLimit() : plan->overLimit();
        std::erase_if(over, [&](const Plan::OverLimit& one) { return one.subject != itemId; });
        recordOverLimit(dir, "architect", std::format("{} {} pass {}", mode, itemId, attempt), over);
    };
    const std::string failure = fitText(latestFailure(dir, itemId, attempt), windowRoom(engine->contextTokens, 8),
                                        asksAll && !itemId.empty() ? "@gate/" + itemId + ".txt" : "");
    const std::string repairGuidance = (mode == "decompose" || mode == "rearchitect")
        ? readArtefact(dir, artefact::repairGuidance, {itemId, attempt - 1}) : std::string{};
    std::expected<KitManifest, std::string> kit = std::unexpected(std::string{"the root has no kit of its own"});
    if (!ofRoot) kit = kitOfItem(dir, *plan, itemId);   // from the workflow's snapshot
    if (!ofRoot && !kit) { std::println(stderr, "llm-architect: {}", kit.error()); return 1; }
    const std::string tsuffix = ofRoot ? std::string{} : kit->testSuffix;
    // The accepted modules this item builds on, as they are on disk: the architect sees only cards, and a card's guess at an import is what the worker writes.
    ModuleMap built;
    if (!ofRoot)
        for (const auto& dep : plan->dependencyClosure(itemId))
            for (const auto& [path, text] : acceptedTexts(dir, dep))
                if (path.starts_with("src/") && (path.ends_with(".js") || path.ends_with(".mjs"))) built[path] = exportsOfModule(text);
    const std::string builtText = built.empty() ? std::string{} : "\n" + renderPrompt("architect/accepted-modules", {{"imports", importLines(built)}});
    const auto wrongIn = [&](const WorkCard& card) {
        std::string text = card.context + "\n" + card.contract;
        for (const auto& note : card.notes) text += "\n" + note;
        return wrongImports(text, built);
    };
    // What a ruling on a contract may put right: the documents the plan was written to, shown so the words can be quoted, and every card that repeats them.
    const std::string designBriefText = mode == "answer" || mode == "revise" ? readArtefact(dir, artefact::designBrief, {}) : std::string{};
    const std::string shownBrief = designBriefText.empty() ? std::string{} : "\n# Design Brief\n" + fitText(designBriefText, windowRoom(engine->contextTokens, 4), asksAll ? "@brief/brief.md" : "") + "\n";
    Trial trial;
    std::optional<Hearing> hearing;   // of a trial (`referee`)
    std::string system, user, divisionEvidence;
    if (mode == "repair-review") {
        system = renderPrompt("architect/repair-review-system");
        user = cardText(it) + "\nEligible actions: " + jobArg(args, "options") + "\nFailure history:\n" + failureHistory(dir, itemId, attempt + 1) + builtText;
        const WorkflowLayout layout{dir};
        // Fit causal evidence to the actual configured context, preserving reply room (`windowRoom`, the one conservative sizing of a document).
        const int context = std::min(engine->contextTokens, 65536);
        const int replyRoom = std::min(4500, std::max(512, context / 4));
        const auto charBudget = windowRoom(context - replyRoom - 512, 1);
        const auto appendEvidence = [&](const std::string& label, const std::string& text, std::string_view readPath = {}) {
            const std::string heading = "\n" + label + ":\n";
            if (system.size() + user.size() + heading.size() >= charBudget) return;
            const auto room = charBudget - system.size() - user.size() - heading.size();
            user += heading;
            if (text.empty()) user += "[unavailable]";
            else {
                user += fitText(text, room, asksAll ? readPath : std::string_view{});
            }
        };
        const auto current = layout.passDir(itemId, attempt);
        const ItemVerdicts verdicts{dir, itemId};
        appendEvidence("Latest gate pass " + std::to_string(attempt), verdicts.at(attempt).told(), "@passes/" + itemId + "/p" + std::to_string(attempt) + "/gate.txt");
        // The exact tests the gate ran are causal inputs, not guesses from the work card.
        const auto workspaceFile = [&](const std::string& file) {
            if (const auto observed = slurp(current / "ws" / file); !observed.empty()) return observed;
            for (const auto& owner : plan->items)
                if (std::ranges::find(owner.files, file) != owner.files.end())
                    if (const auto accepted = acceptedText(dir, owner.id, file); accepted && !accepted->empty()) return *accepted;
            for (const auto& given : plan->given) if (given.path == file) return given.content;
            if (const auto* pinned = kit->file(file)) return pinned->content;
            return std::string{};
        };
        std::set<std::string> shown;
        for (const auto& file : it.gate.tests) {
            std::string owner = "pinned or given";
            for (const auto& part : plan->items) if (std::ranges::find(part.files, file) != part.files.end()) { owner = part.id; break; }
            appendEvidence("Gate test " + file + " (owner " + owner + ")", workspaceFile(file), file);
            shown.insert(file);
        }
        int bestPass = 0, bestRank = 1 << 29, latestDraft = 0;
        for (int pass = 1; pass <= attempt; ++pass) {
            const auto base = layout.passDir(itemId, pass);
            if (it.files.empty() || !std::ranges::all_of(it.files, [&](const auto& file) { return !slurp(base / "out" / file).empty(); })) continue;
            latestDraft = pass;
            const GateVerdict said = verdicts.at(pass);
            if (gateTestCounts(said.text).first >= 0 && said.rank() <= bestRank) { bestPass = pass; bestRank = said.rank(); }
        }
        const int selected = bestPass ? bestPass : latestDraft;
        if (selected > 0) {
            if (selected != attempt)
                appendEvidence("Gate for selected draft pass " + std::to_string(selected), verdicts.at(selected).told(), "@passes/" + itemId + "/p" + std::to_string(selected) + "/gate.txt");
            for (const auto& file : it.files) {
                appendEvidence(std::string{bestPass ? "Best judged draft pass " : "Latest coherent draft pass "} + std::to_string(selected) + " (" + file + ")",
                               slurp(layout.passDir(itemId, selected) / "out" / file), "@passes/" + itemId + "/p" + std::to_string(selected) + "/out/" + file);
                shown.insert(file);
            }
            // A revised test can make counts from an older draft incomparable.
            for (const auto& file : it.gate.tests) {
                const auto earlier = slurp(layout.passDir(itemId, selected) / "ws" / file);
                if (!earlier.empty() && earlier != workspaceFile(file))
                    appendEvidence("Gate test used for selected draft " + file, earlier, file);
            }
        }
        for (const auto& file : it.card.include)
            if (shown.insert(file).second) appendEvidence("Declared input " + file, workspaceFile(file), file);
        appendEvidence("Pinned kit brief and instrument facts", kitBrief(*kit) + "\n" + kit->facts + "\n" + suppliedView(*kit, SuppliedDetail::signatures, kSuppliedRoom));
    } else if (mode == "referee") {
        trial = trialOf(dir, *plan, it, attempt, {});
        if (trial.unjudged.empty()) { std::println(stderr, "llm-architect: pass {} of '{}' puts no test on trial", attempt, itemId); return 1; }
        system = renderPrompt("architect/referee-system") + "\n" + renderPrompt(trialRules->mayShare() ? "architect/referee-setup-shared" : "architect/referee-setup-own");
        if (!trial.contradiction.empty()) system += "\n" + renderPrompt("architect/referee-contradiction");
        user = trialText(dir, *plan, it, attempt, *kit, trial, windowRoom(engine->contextTokens, 4), asksAll);
        hearing.emplace(dir, *plan, it, attempt, *kit, trial, *trialRules);
    } else if (mode == "decompose") {
        system = renderPrompt(flexible ? "architect/flexible-decompose-system" : "architect/decompose-system", {{"kit", flexible ? kit->id.str() : plan->kit}, {"testSuffix", tsuffix}, {"kitText", describeKit(*kit)}, {"cardBudget", std::to_string(Plan::kCardBudgetTokens)}});
        user = cardText(it) + (failure.empty() ? "" : "\nFailures so far:\n" + failure + "\n") + builtText;
        if (flexible) {
            const auto evidence = divisionTestEvidence(*plan, itemId, dir);
            if (!evidence) { std::println(stderr, "llm-architect: {}", evidence.error()); return 1; }
            divisionEvidence = *evidence;
            user += "\nParent-wide gate, reserved for integration:\n";
            for (const auto& path : it.gate.tests) user += "- " + path + "\n";
            user += "\nPinned reusable test evidence:\n" + divisionEvidence + "\n";
        }
        user += "\nDivide this item.";
    } else if (mode == "rearchitect") {
        system = renderPrompt("architect/rearchitect-system", {{"statementBytes", std::to_string(Plan::kStatementBytes)}});
        const std::string history = failureHistory(dir, itemId, attempt);
        user = cardText(it) + (it.card.examples.empty() ? "" : "(The worked examples stay on the card whatever you write: the harness keeps them. Do not write a rule that forbids one.)\n") +
               (history.empty() ? "" : "\nWhy each attempt failed:\n" + history) + (failure.empty() ? "" : "\nThe latest failed check:\n" + failure + "\n") +
               builtText + cardRoom(*plan, it) + "\nKeep every acceptance line the work still has to meet, as written. Rewrite the card.";
    } else if (mode == "answer") {
        system = renderPrompt("architect/answer-system", {{"statementBytes", std::to_string(Plan::kStatementBytes)}});
        const std::string asked = readArtefact(dir, artefact::concerns, {itemId, attempt - 1});
        if (asked.empty()) { std::println(stderr, "llm-architect: attempt {} of '{}' asked nothing", attempt - 1, itemId); return 1; }
        user = cardText(it) + "\nThe worker asks:\n" + fitText(asked, windowRoom(engine->contextTokens, 4), asksAll ? "@passes/" + itemId + "/p" + std::to_string(attempt - 1) + "/concerns.md" : "") + (failure.empty() ? "" : "\nIts latest failed check:\n" + failure + "\n") + shownBrief + cardRoom(*plan, it) + "\nAnswer it.";
    } else if (mode == "revise") {
        system = renderPrompt("architect/revise-system", {{"fields", revisablePaths()}, {"statementBytes", std::to_string(Plan::kStatementBytes)}, {"cardBudget", std::to_string(plan->cardBudgetOf(it))}});
        const std::string asked = requestText(args, dir, itemId, attempt);
        if (asked.empty()) { std::println(stderr, "llm-architect: pass {} of '{}' asked nothing", attempt, itemId); return 1; }
        std::string constraints;
        for (const auto& c : constraintsOf(*plan, itemId)) constraints += "- " + c + "\n";
        const std::string askedPath = !asksAll ? std::string{} : jobArg(args, "request").empty() ? "@passes/" + itemId + "/p" + std::to_string(attempt) + "/concerns.md" : "@passes/" + itemId + "/p" + std::to_string(attempt) + "/gate.txt";
        user = "The request of the whole project: " + plan->task + "\n" + (constraints.empty() ? "" : "Constraints:\n" + constraints) + cardText(it) +
               "Complexity: " + std::to_string(it.complexity) + "\nGate: at least " + std::to_string(it.gate.minTests) + " test(s) of " + (it.gate.tests.empty() ? "no file" : joinedNames(it.gate.tests)) + "\n" +
               "\nThe node asks:\n" + fitText(asked, windowRoom(engine->contextTokens, 4), askedPath) + (failure.empty() ? "" : "\nIts latest failed check:\n" + failure + "\n") + shownBrief + "\nAnswer it.";
    } else if (mode == "arbitrate") {
        if (!oneOf(question, {"conflict", "dispute", "converged", "oscillation", "ceiling", "child-failed"})) { std::println(stderr, "llm-architect: --question must name what is to be decided"); return 64; }
        system = renderPrompt("architect/arbitrate-system");
        user = "Question: " + question + "\n" + (ofRoot ? "The whole project: " + plan->task + "\n" : cardText(it)) + "\n" + arbitrationEvidence(dir, itemId, attempt, windowRoom(engine->contextTokens, 8), asksAll) + "\nDecide it.";
    } else {
        std::println(stderr, "llm-architect: unknown mode '{}'", mode);
        return 64;
    }
    if (!repairGuidance.empty()) user += "\nAdaptive repair review guidance:\n" + repairGuidance;
    const fs::path attemptDir = passDirectory(dir, itemId, attempt);
    std::error_code made;
    fs::create_directories(attemptDir, made);
    // Iterate: a division with one defect (a part without test files, a part graded by the parent's tests) is sent back with the reason, up to
    // two more times, instead of being thrown away: the same repair loop the workers have, applied to the architect.
    EngineProfile ep = *engine;
    ep.temperature = 0.2;
    agent::ModelCalls calls(dir, "architect-" + itemId + "-a" + std::to_string(attempt) + (mode == "repair-review" ? "-repair-review" : ""));
    // With `context.ask` = all it may read more of the run before it answers. Both sides of a disagreement are before it: nothing is kept from who rules.
    std::optional<agent::ContextDesk> desk;
    if (asksAll) {
        const agent::ContextRole role = mode == "referee" ? agent::ContextRole::referee : mode == "arbitrate" ? agent::ContextRole::arbitrator : agent::ContextRole::architect;
        desk.emplace(agent::ContextScope::open(dir, &*plan, {role, itemId, attempt, engine->vision}), *calls.store(), calls.storeDir());
        system += "\n" + agent::howToAsk(desk->scope());
    }
    std::vector<ChatMessage> convo = {{"system", system}, {"user", user}};
    constexpr int kTurns = 3;
    const int answerTokens = mode == "repair-review" ? std::min(4500, std::max(512, std::min(ep.contextTokens, 65536) / 4)) : 4500;
    std::string lastError = "no reply";
    for (int turn = 0; turn < kTurns; ++turn) {
        events::progress(turn, kTurns + 1, turn == 0 ? "waiting for the engine" : "repairing");
        agent::ContextCall asked{.engine = ep,
                                 .call = {"call/" + itemId + "/a" + std::to_string(attempt) + "/architect-" + mode + "/t" + std::to_string(turn), itemId + " " + mode + " t" + std::to_string(turn),
                                          itemId, "architect-" + mode, "architect", attempt, turn},
                                 .timeoutSec = timeoutSec,
                                 .limit = [&](const std::vector<ChatMessage>& messages) { return replyBudget(ep, messages, 0, answerTokens).tokens; },
                                 .reply = answerTokens,
                                 .then = "Now give the JSON object you were asked for.",
                                 .answers = [](std::string_view text) { return !jsonObject(text).empty(); }};
        auto reply = agent::askWithContext(calls, desk ? &*desk : nullptr, convo, asked);
        const agent::ModelCall& call = asked.call;
        const int limit = asked.lastLimit;
        if (!reply) {
            std::println(stderr, "llm-architect: engine call failed: {}", reply.error());
            if (hearing && hearing->ruled() && !agent::providerStopped()) break;   // what was ruled before it stands
            return 2;
        }
        const std::string json = jsonObject(reply->content);
        std::string error;
        if (const ReadReply read = readReply(reply->finishReason, ReplyNeeds::ended, limit); !read.usable()) error = read.refusal + ": say less and give the whole object";
        else if (json.empty()) error = "the reply contained no JSON object";
        else if (mode == "repair-review") {
            if (!publishResult(json)) return 1;
            calls.verdict(call, "repair proposal submitted for harness validation");
            return 0;
        }
        else if (mode == "referee") {
            error = hearing->take(json);
            if (error.empty()) {
                calls.verdict(call, "accepted: every case is ruled on");
                break;
            }
        }
        else if (mode == "decompose") {
            auto fragment = Plan::fromJson(json);
            if (fragment && !flexible) {
                const auto completed = completeDivision(*fragment, it, &*kit);
                for (const auto& c : completed) { calls.verdict(call, "the harness completed the division: it forgot " + c); std::println("completed the division: added a part for {}", c); }
                if (!completed.empty()) { auto again = Plan::fromJson(fragment->toJson()); if (again) fragment = std::move(again); }   // re-validate with the added parts
                for (const auto& wait : waitForNamedModules(*fragment)) std::println("mended the division: {}", wait);
            }
            if (!fragment) error = "the proposed division is invalid: " + fragment.error();
            else if (auto merged = flexible ? amendFlexibleDivision(*plan, itemId, *fragment, dir, divisionEvidence) : Plan::amended(*plan, itemId, *fragment); !merged) error = merged.error();  // would it merge now, so the daemon's later merge is no surprise
            else if (const auto held = validateAgainstSnapshot(*merged, dir); !held) error = held.error();
            // A plan with stubs of its own is held to them after a division too: a new module without one is a file its tests can never load.
            else if (const auto view = projectParts(dir, *merged); !view) error = view.error();
            else if (const std::string bad = plan->scaffold.empty() ? std::string{} : toText(checkPlanScaffold(*kit, *view)); !bad.empty())
                error = renderPrompt("architect/division-no-stub", {{"problems", bad}});
            else if (const std::string wrong = [&] { std::string all; for (const auto& part : fragment->items) all += wrongIn(part.card); return all; }(); !wrong.empty())
                error = renderPrompt("architect/wrong-import", {{"problems", wrong}});
            else {
                calls.verdict(call, "accepted: a division into " + std::to_string(fragment->items.size()) + " items");
                if (flexible && !ruled(artefact::divisionEvidence, divisionEvidence)) return 1;
                if (!ruled(artefact::fragment, fragment->toJson())) return 1;
                std::println("proposed a division of '{}' into {} items{}", itemId, fragment->items.size(), turn ? (" (after " + std::to_string(turn) + " correction" + (turn > 1 ? "s" : "") + ")").c_str() : "");
                return 0;
            }
        } else if (mode == "answer") {
            std::string decision, answer;
            std::vector<std::string> amends;
            try {
                json::withObject(json, [&](simdjson::ondemand::object& obj) {
                    for (auto f : obj) {
                        const std::string_view k = json::keyOf(f);
                        if (k == "decision") decision = json::toString(f.value());
                        else if (k == "answer") answer = json::toString(f.value());
                        else if (k == "amend")
                            for (auto one : f.value().get_array()) amends.push_back(json::toString(one.value()));
                    }
                });
            } catch (const simdjson::simdjson_error&) { decision.clear(); }
            const bool include = decision == "included";
            const auto changes = include ? cardChangesIn(json) : std::nullopt;
            ContractChange change = cardRevision(itemId, attempt, changes.value_or(std::map<std::string, FieldChange>{}), fitText(answer, 1900));
            change.amends = amends;
            if (!include && decision != "declined") error = "\"decision\" must be \"included\" or \"declined\"";
            else if (answer.empty()) error = "\"answer\" is missing: tell the tester what was decided and why";
            else if (include && !changes && amends.empty()) error = renderPrompt("architect/include-no-field");
            else if (const std::string problem = include ? cardProblem(*plan, dir, change) : std::string{}; !problem.empty()) error = problem;
            else if (const std::string unmade = amendDocuments(dir, *plan, amends); !unmade.empty()) error = unmade;
            else {
                std::string reply = answer;
                for (const auto& one : amends) reply += "\nAmended (old | new): " + one;
                if (include || !amends.empty()) {
                    if (!ruled(artefact::contract, toJson(change))) return 1;
                    recordTaken(change.changes);
                    if (changes)
                        if (const auto contract = changes->find("card.contract"); contract != changes->end()) reply += "\nThe contract is now:\n" + contract->second.values.front();
                }
                calls.verdict(call, "accepted: the request is " + decision);
                if (!publishAnswer(attemptDir, decision, reply)) return 1;
                events::progress(kTurns, kTurns, "answered");
                std::println("answered '{}': {}", itemId, decision);
                return 0;
            }
        } else if (mode == "revise") {
            auto change = contractChangeFromReply(json);
            if (!change) error = change.error();
            else if (const std::string problem = change->decision == "revised" ? revisionProblem(*plan, dir, itemId, change->changes) : std::string{}; !problem.empty()) error = problem;
            else if (const std::string unmade = amendDocuments(dir, *plan, change->amends); !unmade.empty()) error = unmade;
            else {
                change->node = itemId;
                change->pass = attempt;
                calls.verdict(call, "accepted: the request is " + change->decision);
                if (!ruled(artefact::contract, toJson(*change)) || !publishDecision(change->decision, change->answer)) return 1;
                recordTaken(change->changes);
                events::progress(kTurns, kTurns, "answered");
                std::println("answered '{}': {}", itemId, change->decision);
                return 0;
            }
        } else if (mode == "arbitrate") {
            auto decided = arbitrationFromReply(json);
            const auto overturnsDispute = [&](const Arbitration& a) {
                return question == "dispute" && !ofRoot &&
                       (a.decision == "overturn" || std::ranges::any_of(a.findings, [](const auto& kv) { return kv.second == "overturn"; }));
            };
            const auto quotedWorkOrContract = [&](const Arbitration& a) {
                std::string corpus = cardText(it) + "\n" + readArtefact(dir, artefact::designBrief, {}) + "\n" + readArtefact(dir, artefact::design, {});
                const fs::path outDir = passDirectory(dir, itemId, attempt) / "out";
                if (std::error_code ec; fs::exists(outDir, ec))
                    for (const std::string& path : files::filesUnder(outDir)) corpus += "\n" + slurp(outDir / path);
                for (const std::string& dep : plan->dependencyClosure(itemId))
                    for (const auto& [path, text] : acceptedTexts(dir, dep)) corpus += "\n" + text;
                const Evidence evidence{corpus};
                return std::ranges::any_of(a.reasons, [&](const std::string& reason) { return quotesFrom(reason, evidence, 3); });
            };
            if (!decided) error = decided.error();
            else if (overturnsDispute(*decided) && !quotedWorkOrContract(*decided))
                error = renderPrompt("architect/overturn-needs-quote");
            else {
                decided->node = itemId;
                decided->pass = attempt;
                decided->question = question;
                calls.verdict(call, "accepted: " + decided->decision);
                if (!ruled(artefact::arbitration, toJson(*decided)) || !publishResult(arbitrationSummary(*decided))) return 1;
                events::progress(kTurns, kTurns, "arbitrated");
                std::println("arbitrated '{}': {}", ofRoot ? "root" : itemId, decided->decision);
                return 0;
            }
        } else {
            const auto changes = cardChangesIn(json);
            const ContractChange change = cardRevision(itemId, attempt, changes.value_or(std::map<std::string, FieldChange>{}), "the card was rewritten after failed attempts");
            const auto rewritten = revisedItem(it, change.changes);
            const WorkCard card = rewritten ? rewritten->card : it.card;   // as it will stand, the fields left out as they were
            if (!changes) error = renderPrompt("architect/invalid-card");
            else if (const std::string problem = cardProblem(*plan, dir, change); !problem.empty()) error = problem;
            else if (const std::string wrong = wrongIn(card); !wrong.empty()) error = renderPrompt("architect/wrong-import", {{"problems", wrong}});
            else if (const std::string against = contradictedExample(card.contract + "\n" + joined(card.acceptance) + joined(card.notes), it.card.examples); !against.empty()) error = against;
            else {
                // What the new card drops is said, not silently lost: the revision replaces the acceptance lines.
                std::string dropped;
                for (const auto& line : it.card.acceptance)
                    if (std::find(card.acceptance.begin(), card.acceptance.end(), line) == card.acceptance.end()) dropped += "- " + line + "\n";
                if (!dropped.empty()) {
                    const std::string report = "The new card does not keep these acceptance lines as written:\n" + dropped;
                    calls.verdict(call, report);
                    events::note("the rewritten card of " + itemId + " does not keep every acceptance line as written");
                    std::print("{}", report);
                }
                calls.verdict(call, "accepted: the card was rewritten");
                if (!ruled(artefact::contract, toJson(change))) return 1;
                recordTaken(change.changes);
                events::progress(kTurns, kTurns, "rewritten");
                std::println("rewrote the card of '{}' (about {} tokens)", itemId, card.estimatedTokens());
                return 0;
            }
        }
        lastError = error;
        if (calls.refused(call, {.kind = "architect-refused", .reason = error, .reply = reply->content}) >= agent::kRefusalsToStop) {   // the same refusal twice running: asking again changes nothing
            calls.verdict(call, "rejected again for the same reason: " + error + "\n(not asked again)");
            break;
        }
        calls.verdict(call, "rejected: " + error + (turn + 1 < kTurns ? "\n(sent back for a correction)" : "\n(no corrections left)"));
        std::println("turn {} rejected: {}", turn, error);
        convo.push_back({"assistant", reply->content});
        convo.push_back({"user", renderPrompt("architect/rejected-retry", {{"error", error}})});
    }
    if (hearing && hearing->ruled()) {   // a case no ruling held on is left without one, and costs the others nothing
        const auto said = hearing->record();
        if (said) {
            std::print("{}", *said);
            return 0;
        }
        lastError = said.error();
    }
    std::println("DECLINED: {}", lastError);
    return 3;
}

int runLlmArchitect(const std::vector<std::string>& args)
{
    return agent::providerBound([&] { return llmArchitect(args); });
}

}  // namespace sub0squad
