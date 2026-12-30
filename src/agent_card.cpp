// Shared parts of the model-driven workers (docs/architecture/components.md cleanup step 4): the fixed system block, the work card, the numbered draft view and the
// parser of whole-file replies. The attempt loop is in llm_agent.cpp, the canvas loop in canvas_agent.cpp, forked sessions in fork_agent.cpp.
#include "job_args.hpp"
#include "agent_impl.hpp"
#include "file_util.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/finding_desk.hpp"
#include "sub0squad/gate_records.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/briefing.hpp"
#include "sub0squad/attempt_failure.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/review.hpp"

#include "json_util.hpp"
#include "sub0squad/outline.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/node.hpp"
#include "sub0platform/file.hpp"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <regex>
#include <print>
#include <sstream>

namespace sub0squad::agent {

namespace fs = std::filesystem;

std::string slurp(const fs::path& p) { return sub0platform::readFileText(p); }
bool writeFile(const fs::path& p, const std::string& text) { return sub0platform::writeFile(p, text).has_value(); }
std::string clip(const std::string& s, std::size_t n) { return fitText(s, n); }

double deliverableTokens(const EngineProfile& engine, const fs::path& out, double tokensOut)
{
    std::string text;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(out, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
        if (it->is_regular_file(ec)) text += slurp(it->path());
    if (text.empty()) return 0.0;
    bool estimated = false;
    return std::min(tokensOut, static_cast<double>(countTokens(engine, text, estimated)));
}

const std::string& fileSyntax()
{
    static const std::string text = renderPrompt("worker/file-syntax");
    return text;
}

std::string systemBlock(Work work, const std::string& brief, const std::string& stance)
{
    // Work-neutral text first (the same for every item, so the server's prompt cache shares it), the stance and the work kind last (stance.hpp).
    return renderPrompt("worker/system", {{"closed", stance == "closed"}, {"brief", brief}, {"stance", stanceText(stance, work, WorkerShape::files)}});
}

// Names of the tests a test file defines: test('name' ... / it("name" ...
std::string testNames(const std::string& source)
{
    std::string out;
    int n = 0;
    for (std::size_t pos = 0; pos < source.size();) {
        std::size_t hit = std::string::npos;
        for (const char* key : {"test(", "it("}) { const auto h = source.find(key, pos); if (h != std::string::npos && h < hit) hit = h; }
        if (hit == std::string::npos) break;
        std::size_t q = source.find_first_of("'\"`", hit);
        if (q == std::string::npos || q - hit > 12) { pos = hit + 3; continue; }
        const auto e = source.find(source[q], q + 1);
        if (e == std::string::npos) break;
        out += "- " + source.substr(q + 1, e - q - 1) + "\n";
        ++n;
        pos = e + 1;
    }
    return n ? out : std::string{};
}

/// The concerns `itemId`'s accepted pass left behind, one line each; "" when it raised none or nothing was accepted.
std::string acceptedConcerns(const fs::path& dir, const std::string& itemId)
{
    int pass = 0;
    try {
        json::withObject(readArtefact(dir, artefact::acceptance, {itemId}), [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) if (json::keyOf(f) == "attempt") pass = static_cast<int>(f.value().get_int64());
        });
    } catch (const simdjson::simdjson_error&) { return {}; }
    if (pass < 1) return {};
    return concernList(readArtefact(dir, artefact::concerns, {itemId, pass}));
}

const std::string& editSyntax()
{
    static const std::string text = renderPrompt("worker/edit-syntax");
    return text;
}

// The work card as the worker reads it: the task, the files, the context, the contract, the acceptance list, the provided tests of accepted dependencies
// (whole, or by name with the `index` treatment) and the notes. Counts the tests it showed.
std::string buildCard(const fs::path& dir, const Plan& plan, const WorkItem& itemRef, const std::string& itemId, const std::string& treatment, long& testCount,
                      std::size_t includeRoom, std::map<std::string, std::string>* folded)
{
    const WorkItem* item = &itemRef;
    std::ostringstream card;
    card << "Task: " << item->goal << "\nFiles to write: ";
    for (std::size_t i = 0; i < item->files.size(); ++i) card << (i ? ", " : "") << item->files[i];
    card << "\n\nContext: " << item->card.context << "\n\nContract:\n" << item->card.contract << "\n";
    if (!item->card.acceptance.empty()) { card << "\nAcceptance:\n"; for (const auto& x : item->card.acceptance) card << "- " << x << "\n"; }
    if (!item->card.examples.empty()) { card << "\nExamples (facts the contract commits to: the tests and the code must both agree with them; if a test or an example looks wrong, say so):\n"; for (const auto& x : item->card.examples) card << "- " << x << "\n"; }
    // The contracts of the developer items this one is built on: the program must know how the library reports an error (the first full clean-slate run: the
    // engine returns NaN for invalid input, the app's card only said "return 1 on error", and no attempt of the app passed its error test).
    for (const auto& depId : item->deps)
        if (const WorkItem* dep = plan.find(depId); dep && writesCode(workOf(*dep)) && !dep->card.contract.empty() && writesCode(workOf(*item)))
            card << "\nYou build on '" << dep->id << "' (files " << (dep->files.empty() ? std::string{} : dep->files[0]) << "). What it promises, which you rely on:\n" << dep->card.contract << "\n";
    // Whatever grades the item is shown with what the card provides: a gate test the card does not include would fail the work on lines it never saw.
    std::vector<std::string> provided = item->card.include;
    for (const auto& test : item->gate.tests)
        if (std::ranges::find(item->files, test) == item->files.end() && std::ranges::find(provided, test) == provided.end()) provided.push_back(test);
    for (const auto& inc : provided) {
        std::string content;
        for (const auto& dep : plan.dependencyClosure(itemId)) if (auto held = acceptedText(dir, dep, inc)) { content = std::move(*held); break; }
        if (content.empty())   // a file of the plan's own scaffold (the project's header) or a test its author gave: shown as it was planned
            for (const auto* list : {&plan.scaffold, &plan.given, &plan.base})
                for (const auto& f : *list) if (content.empty() && f.path == inc) content = f.content;
        if (content.empty() && std::ranges::find(item->gate.tests, inc) != item->gate.tests.end())   // a gate test accepted from an item outside the build
            if (const auto held = acceptedFiles(plan, dir); held.contains(inc)) content = held.at(inc).text;
        if (content.empty()) continue;
        const std::string allNames = testNames(content);
        testCount += std::count(allNames.begin(), allNames.end(), '\n');
        const std::string names = treatment == "index" ? allNames : std::string{};
        if (!names.empty()) card << "\nThe provided tests in " << inc << " are named as follows (the file itself is not shown; implement the contract so tests with these names pass):\n" << names;
        else {
            const bool whole = content.size() <= includeRoom;
            if (!whole && folded) (*folded)[inc] = content;
            card << "\nProvided file " << inc << ":\n=== FILE: " << inc << " ===\n" << (whole ? content : fileView(inc, content, "", includeRoom)) << "\n=== END FILE ===\n";
        }
    }
    // What the author of the tests found unclear in the contract both work to: it was accepted with the question open, and the developer is the first who
    // can meet it. An answer the card has had since is in the contract above.
    if (writesCode(workOf(*item)))
        for (const auto& depId : item->deps)
            if (const WorkItem* dep = plan.find(depId); dep && workOf(*dep) == Work::tests)
                if (const std::string open = acceptedConcerns(dir, depId); !open.empty())
                    card << "\n" << renderPrompt("worker/tester-raised", {{"tester", depId}, {"concerns", open}});
    // What the plan was accepted with, that this module can put right by itself: the tester checks it and the developer meets it, both told the same.
    if (const Work work = workOf(*item); work == Work::tests || writesCode(work)) {
        const std::string tested = work == Work::tests && itemId.starts_with("test-") ? "dev-" + itemId.substr(5) : itemId;
        std::string carried;
        const auto findings = carriedBy(dir, tested);
        if (!findings) std::println(stderr, "work card: the findings the plan was accepted with cannot be read: {}", findings.error());
        for (const FindingRecord& finding : findings.value_or(std::vector<FindingRecord>{})) carried += "- " + shown(findingTypes().at(finding.type), finding) + "\n";
        if (!carried.empty()) card << "\n" << renderPrompt("worker/carried-findings", {{"findings", carried}, {"tests", work == Work::tests}});
    }
    if (!item->card.notes.empty()) { card << "\nNotes:\n"; for (const auto& x : item->card.notes) card << "- " << x << "\n"; }
    if (const std::string said = readArtefact(dir, artefact::ownerRequirements, {itemId}); !said.empty())
        card << "\nThe owner requires, over the contract above:\n" << said;
    return card.str();
}

std::string formatMessagesForStore(const std::vector<ChatMessage>& messages)
{
    std::string out;
    for (const auto& m : messages) {
        out += "=== " + m.role + " ===\n" + m.content + "\n";
    }
    return out;
}

void recordTurnInStore(RunStoreWriter* writer, const fs::path& storeDir, const TurnRecord& tr)
{
    if (!writer) return;
    const std::string keyBase = tr.section.empty()
        ? "call/" + tr.part + "/a" + std::to_string(tr.attempt) + "/t" + std::to_string(tr.turn)
        : "call/" + tr.part + "/a" + std::to_string(tr.attempt) + "/" + tr.section + "/t" + std::to_string(tr.turn);
    const std::string promptId = tr.promptText.empty() ? std::string{} : storeBody(storeDir, tr.promptText);
    const std::string thinkingId = tr.reply.reasoning.empty() ? std::string{} : storeBody(storeDir, tr.reply.reasoning);
    const std::string answerId = storeBody(storeDir, tr.reply.content);
    {
        json::Writer w;
        w.beginObject().kv("part", tr.part).kv("attempt", tr.attempt).kv("turn", tr.turn)
            .kv("engine", tr.engine.name).kv("model", tr.engine.model).kv("seed", static_cast<std::int64_t>(tr.seed))
            .kv("finish", tr.reply.finishReason).kv("status", tr.status)
            .kv("tokensIn", static_cast<std::int64_t>(tr.reply.promptTokens))
            .kv("tokensOut", static_cast<std::int64_t>(tr.reply.completionTokens))
            .kv("cachedTokens", static_cast<std::int64_t>(tr.reply.cachedTokens))
            .kv("promptMs", tr.reply.promptMs).kv("predictedMs", tr.reply.predictedMs);
        if (!tr.section.empty()) w.kv("section", tr.section);
        if (!tr.reason.empty()) w.kv("reason", tr.reason);
        if (!promptId.empty()) w.kv("promptTextId", promptId);
        if (!thinkingId.empty()) w.kv("thinkingTextId", thinkingId);
        if (!answerId.empty()) w.kv("answerTextId", answerId);
        w.endObject();

        sub0canvas::ItemInput item;
        item.item = {"control", 0, "transcript",
                     tr.part + (tr.section.empty() ? "" : "/" + tr.section) + " a" + std::to_string(tr.attempt) +
                         " turn " + std::to_string(tr.turn) + " (" + tr.reply.finishReason + ")",
                     std::to_string(tr.reply.promptTokens) + " in / " + std::to_string(tr.reply.completionTokens) + " out",
                     {}, keyBase};
        item.data = w.take();
        (void)writer->putItem("control", "squad-agent", item);
    }
    {
        json::Writer bw;
        bw.beginObject().kv("part", tr.part).kv("attempt", tr.attempt).kv("turn", tr.turn)
            .kv("engine", tr.engine.name).kv("tokensIn", static_cast<std::int64_t>(tr.reply.promptTokens))
            .kv("tokensOut", static_cast<std::int64_t>(tr.reply.completionTokens))
            .kv("cachedTokens", static_cast<std::int64_t>(tr.reply.cachedTokens))
            .kv("promptMs", tr.reply.promptMs).kv("predictedMs", tr.reply.predictedMs)
            .kvBool("offMachine", tr.engine.leavesMachine());
        if (!tr.section.empty()) bw.kv("section", tr.section);
        bw.endObject();

        sub0canvas::ItemInput bench;
        bench.item = {"bench", 0, "turn-bench",
                      tr.part + (tr.section.empty() ? "" : "/" + tr.section) + " t" + std::to_string(tr.turn),
                      std::to_string(tr.reply.completionTokens) + " out, " + std::to_string(static_cast<long>(tr.reply.predictedMs)) + " ms",
                      {}, "bench/" + keyBase};
        bench.data = bw.take();
        (void)writer->putItem("bench", "squad-agent", bench);
    }
    recordActivityTouch(writer, "agent", tr.part + (tr.section.empty() ? "" : "/" + tr.section), tr.actorRole,
                        tr.part, tr.section, tr.attempt, keyBase, "shown", "served", "", "", 0, 0,
                        tr.part, tr.reason);
}

void recordVerdictInStore(RunStoreWriter* writer, const fs::path& storeDir,
                          const std::string& part, const std::string& section,
                          int attempt, int turn, const std::string& verdict)
{
    if (!writer || verdict.empty()) return;
    static std::atomic<unsigned long long> nextSeq{0};
    const unsigned long long seq = ++nextSeq;
    const std::string key = "verdict/" + part + (section.empty() ? "" : "/" + section) +
                            "/a" + std::to_string(attempt) + "/t" + std::to_string(turn) + "/" + std::to_string(seq);
    const std::string verdictId = storeBody(storeDir, verdict);
    json::Writer w;
    w.beginObject().kv("part", part).kv("attempt", attempt).kv("turn", turn).kv("verdict", verdict);
    if (!section.empty()) w.kv("section", section);
    if (!verdictId.empty()) w.kv("verdictTextId", verdictId);
    w.endObject();

    sub0canvas::ItemInput item;
    item.item = {"control", 0, "verdict",
                 part + (section.empty() ? "" : "/" + section) + " verdict t" + std::to_string(turn),
                 verdict, {}, key};
    item.data = w.take();
    (void)writer->putItem("control", "squad-agent", item);
}

void recordActivityTouch(RunStoreWriter* writer, const std::string& actorKind, const std::string& actorId,
                         const std::string& actorRole, const std::string& part, const std::string& section,
                         int attempt, const std::string& callKey, const std::string& verb,
                         const std::string& outcome, const std::string& targetPath,
                         const std::string& revision, int from, int to,
                         const std::string& targetItem, const std::string& reason)
{
    if (!writer || part.empty() || attempt < 1) return;
    sub0canvas::ActivityTouch touch;
    touch.actor = {actorKind, actorId, actorRole};
    touch.conversation = {part, section, "", attempt};
    touch.part = part;
    touch.section = section;
    touch.call = callKey;
    touch.verb = verb;
    touch.outcome = outcome;
    touch.reason = reason;
    touch.attempt = attempt;
    sub0canvas::ActivityTarget target;
    if (!targetPath.empty()) {
        target.path = targetPath;
        target.revision = revision;
        if (from > 0 && to >= from) { target.from = from; target.to = to; }
    } else if (!targetItem.empty()) {
        target.item = targetItem;
    } else {
        target.item = part;
    }
    touch.targets.push_back(std::move(target));
    (void)writer->emitActivity(touch);
}

DeltaSink combineDeltaSinks(DeltaSink a, DeltaSink b)
{
    if (!a) return b;
    if (!b) return a;
    return [fa = std::move(a), fb = std::move(b)](std::string_view content, std::string_view reasoning) {
        fa(content, reasoning);
        fb(content, reasoning);
    };
}


std::string standingDispute(const fs::path& dir, const std::string& itemId, int attempt)
{
    const RunArtefacts record = RunArtefacts::load(dir, itemId);
    std::vector<int> passes = record.passes(artefact::disputeGiven, itemId);
    std::erase_if(passes, [&](int pass) { return pass > attempt || record.text(artefact::disputeGiven, {itemId, pass}).empty(); });
    if (passes.empty()) return {};
    return renderPrompt("common/standing-dispute", {{"pass", std::to_string(passes.back())}, {"text", record.text(artefact::disputeGiven, {itemId, passes.back()})}}) + "\n";
}

SentBack takeDispute(const fs::path& dir, const std::string& itemId, int attempt)
{
    const auto waiting = RunArtefacts::load(dir, itemId).latest(artefact::dispute, {itemId});
    if (!waiting) {   // the same pass run again (its first job was lost or refused by the engine) is told what that one was
        if (std::string given = readArtefact(dir, artefact::disputeGiven, {itemId, attempt}); !given.empty()) return {std::move(given), true};
        return {standingDispute(dir, itemId, attempt - 1), false};
    }
    const auto given = writeArtefact(dir, artefact::disputeGiven, {itemId, attempt}, waiting->text, "worker", waiting->key);
    if (!given) std::println(stderr, "worker: {}", given.error());
    else if (const auto taken = withdrawArtefact(dir, artefact::dispute, {itemId}, "worker", "given to pass " + std::to_string(attempt)); !taken) std::println(stderr, "worker: {}", taken.error());
    return {waiting->text, true};
}

EarlierDraft earlierDraft(const fs::path& dir, const WorkItem& item, const std::string& itemId, int attempt)
{
    const auto best = [&](const std::string& owner, const std::string& file, GateVerdict& said) {
        const ItemVerdicts verdicts{dir, owner};
        int rank = 1 << 30;
        std::string bestText;
        for (int k = 1; k <= std::max(12, attempt); ++k) {
            const std::string text = slurp(WorkflowLayout{dir}.passDir(owner, k) / "out" / file);
            if (text.empty()) continue;
            const GateVerdict v = verdicts.at(k);
            // The version that passed is what a dispute or a review sends back to be changed; a repair of it that failed since comes after it.
            if (v.passed()) { rank = 1 << 30; bestText = text; said = v; continue; }
            // A draft that did not build ranks below every draft the tests judged (wrong-approach: attempts 6 and 7 once restarted from attempt 1's
            // non-compiling draft because its compiler error said "binding reference of type").
            if (v.rank() <= rank) { rank = v.rank(); bestText = text; said = v; }   // the latest on a tie, and the latest of those that could not be run
        }
        return bestText;
    };
    EarlierDraft out;
    for (const auto& file : item.files) {
        GateVerdict said;
        std::string text = best(itemId, file, said);
        for (std::string from = itemId; text.empty() && from.contains('.');) {   // a part's first attempt: the drafts of the item it was divided from, and of that item's parents
            from.erase(from.rfind('.'));
            text = best(from, file, said);
            if (!text.empty()) out.origin = from;
        }
        if (text.empty()) continue;
        if (said.passed() && out.origin.empty())   // what passed may have been put right since (a judge's ruling, the validator): that is what is changed, or it comes back
            if (auto accepted = acceptedText(dir, itemId, file); accepted && !accepted->empty()) text = std::move(*accepted);
        out.files[file] = std::move(text);
        if (out.verdict.pass == 0) out.verdict = said;
    }
    return out;
}

DraftStart startFrom(const ItemChecks& checks, const fs::path& dir, const std::string& itemId, const GateVerdict& said, const std::map<std::string, std::string>& draft,
                     int attempt, bool guided)
{
    if (said.current()) return {said};
    DraftStart start{checks.judgedNow(said, draft, attempt)};
    if (start.verdict.current()) std::println("pass {} judged again ({}): {}", said.pass, said.changed, start.verdict.passed() ? "passes" : "fails");
    if (start.verdict.current() && start.verdict.passed() && !said.passed() && !guided) {
        const auto reviewed = latestFindings(dir, itemId, attempt);
        start.handsOn = !reviewed || findingsGuidance(reviewed->first).empty();
    }
    if (start.handsOn) return start;
    const fs::path out = WorkflowLayout{dir}.passDir(itemId, attempt) / "out";
    (void)files::resetDir(out);
    return start;
}

void handOn(const fs::path& dir, const std::string& itemId, int from, int attempt)
{
    const WorkflowLayout layout{dir};
    const fs::path into = layout.passDir(itemId, attempt), built = layout.passDir(itemId, from);
    std::map<std::string, std::string> maker;
    bool offMachine = false;
    for (const char* name : {"agent.json", "fork.json"}) {
        const std::string text = slurp(built / name);
        if (text.empty()) continue;
        try {
            json::withObject(text, [&](simdjson::ondemand::object& obj) {
                for (auto f : obj) {
                    const std::string key{json::keyOf(f)};
                    if (key == "offMachine") offMachine = offMachine || f.value().get_bool();
                    else if (key == "engine" || key == "model" || key == "tier") maker[key] = json::toString(f.value());
                }
            });
        } catch (const simdjson::simdjson_error&) { continue; }
    }
    json::Writer w;
    w.beginObject();
    for (const auto& [key, value] : maker) w.kv(key, value);
    w.kvBool("offMachine", offMachine).kv("concerns", 0).kv("tokensIn", 0).kv("tokensOut", 0).kv("turns", 0).kvBool("selfcheck", true).kv("draftOf", from).endObject();
    (void)writeFile(into / "agent.json", w.take());
    clearAttemptFailure(into);
    events::note("the draft of attempt " + std::to_string(from) + " passes the changed tests: handed on, no model asked");
    events::metric("agent.turns", 0.0);
    events::metric("agent.selfcheck_passed", 1.0);
    events::progress(1, 1, "written");
}

std::string reviewFindingsFor(const fs::path& dir, const std::string& itemId, int attempt)
{
    std::string feedback;
    if (const std::string guidance = readArtefact(dir, artefact::repairGuidance, {itemId, attempt - 1}); !guidance.empty()) {
        // The guidance was read off that pass's verdict: it holds as long as the verdict does.
        const GateVerdict judged = ItemVerdicts{dir, itemId}.at(attempt - 1);
        feedback = (judged.current() ? std::string{} : renderPrompt("worker/superseded-verdict", {{"pass", std::to_string(judged.pass)}, {"changed", judged.changed}}) + "\n") +
                   "Adaptive repair review guidance:\n" + guidance;
    }
    if (const auto latest = latestFindings(dir, itemId, attempt))
        if (const std::string findings = findingsGuidance(latest->first); !findings.empty()) feedback += (feedback.empty() ? "" : "\n") + findings;
    return feedback;
}

std::map<std::string, std::string> passFiles(const fs::path& dir, const std::string& itemId, int pass)
{
    std::map<std::string, std::string> files;
    const fs::path out = WorkflowLayout{dir}.passDir(itemId, pass) / "out";
    std::error_code ec;
    for (fs::recursive_directory_iterator it(out, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec)) files[it->path().lexically_relative(out).generic_string()] = slurp(it->path());
    return files;
}

std::optional<Review> findingsOf(const RunArtefacts& record, const std::string& itemId, int pass)
{
    for (const ArtefactKind& kind : {artefact::settledReview, artefact::review})
        if (auto review = reviewFromJson(record.text(kind, {itemId, pass}))) return std::move(*review);
    return std::nullopt;
}

std::optional<std::pair<Review, std::map<std::string, std::string>>> latestFindings(const fs::path& dir, const std::string& itemId, int attempt)
{
    const RunArtefacts record = RunArtefacts::load(dir, itemId);
    for (int n = attempt - 1; n >= 1; --n) {
        if (record.text(artefact::review, {itemId, n}).empty() && record.text(artefact::settledReview, {itemId, n}).empty()) continue;
        auto review = findingsOf(record, itemId, n);
        if (!review) return std::nullopt;
        return std::pair{std::move(*review), passFiles(dir, itemId, n)};
    }
    return std::nullopt;
}

}  // namespace sub0squad::agent
