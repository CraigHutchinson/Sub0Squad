// Architect jobs: the dedicated roles of the escalation ladder (OPTIMIZATION.md (archived: docs/archive.md)). `decompose` asks the model to divide a failing work
// item into smaller work packages (a plan-3 fragment); `rearchitect` rewrites the item's work card, shorter and focused on the failures; `answer` is the
// planner answering what a tester asked for: it changes the card or declines with a reason.
// Each is an ordinary job and counts as an attempt. The mock versions are deterministic stand-ins for tests.
#include "agent_impl.hpp"
#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0squad/attempt_failure.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/division.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0squad/stance.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/review.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

using files::slurp;
using files::writeFile;
std::string arg(const std::vector<std::string>& a, const std::string& key, const std::string& d = {})
{
    for (std::size_t i = 0; i + 1 < a.size(); ++i) if (a[i] == "--" + key) return a[i + 1];
    return d;
}

// The most recent failure text for an item: the gate output of its highest attempt that has one.
std::string latestFailure(const fs::path& dir, const std::string& item, int beforeAttempt)
{
    for (int n = beforeAttempt - 1; n >= 1; --n) {
        const std::string g = slurp(dir / "items" / item / ("attempt-" + std::to_string(n)) / "gate.txt");
        if (!g.empty() && g.rfind("GATE PASS", 0) != 0) return g.size() > 1500 ? g.substr(0, 1500) : g;
    }
    return {};
}

// Why each earlier attempt failed, one entry each: the attempt's record (which an attempt that never reached a gate has too), else its gate's first line.
std::string failureHistory(const fs::path& dir, const std::string& item, int beforeAttempt)
{
    std::string out;
    for (int n = 1; n < beforeAttempt; ++n) {
        const fs::path attempt = dir / "items" / item / ("attempt-" + std::to_string(n));
        std::string why;
        if (const std::string record = attemptFailureJson(attempt); !record.empty()) {
            try {
                json::withObject(record, [&](simdjson::ondemand::object& obj) { for (auto f : obj) if (json::keyOf(f) == "reason") why = json::toString(f.value()); });
            } catch (const simdjson::simdjson_error&) { why.clear(); }
        }
        if (why.empty()) {
            const std::string gate = slurp(attempt / "gate.txt");
            if (gate.rfind("GATE FAIL", 0) == 0) why = gate.substr(0, gate.find('\n'));
        }
        if (why.size() > 300) { std::size_t k = 300; while (k > 0 && (static_cast<unsigned char>(why[k]) & 0xC0) == 0x80) --k; why.resize(k); }
        if (!why.empty()) out += "attempt " + std::to_string(n) + ": " + why + "\n";
    }
    return out;
}

bool oneOf(const std::string& v, std::initializer_list<const char*> allowed)
{
    return std::ranges::any_of(allowed, [&](const char* a) { return v == a; });
}

std::string cardText(const WorkItem& it)
{
    std::ostringstream o;
    o << "Item '" << it.id << "' (" << workWord(workOf(it)) << "): " << it.goal << "\nFiles: ";
    for (std::size_t i = 0; i < it.files.size(); ++i) o << (i ? ", " : "") << it.files[i];
    o << "\nContext: " << it.card.context << "\nContract:\n" << it.card.contract << "\nAcceptance:\n";
    for (const auto& a : it.card.acceptance) o << "- " << a << "\n";
    return o.str();
}

// First balanced-looking JSON object in a reply (the model may add prose or fences around it).
std::string extractJson(const std::string& reply)
{
    const auto a = reply.find('{');
    const auto b = reply.rfind('}');
    return a == std::string::npos || b == std::string::npos || b < a ? std::string{} : reply.substr(a, b - a + 1);
}

std::string clipped(const std::string& s, std::size_t most)
{
    std::size_t n = std::min(s.size(), most);
    while (n > 0 && n < s.size() && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
    return s.substr(0, n);
}

std::string examplesText(const WorkCard& c)
{
    std::string out;
    for (const auto& e : c.examples) out += "- " + e + "\n";
    return out.empty() ? out : "Worked examples:\n" + out;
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

bool parseCard(const std::string& text, WorkCard& card)
{
    try {
        bool any = false;
        json::withObject(text, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj) {
                const std::string_view k = f.unescaped_key();
                auto v = f.value();
                if (k == "context") { card.context = json::toString(v); any = true; }
                else if (k == "contract") { card.contract = json::toString(v); any = true; }
                else if (k == "acceptance") { for (auto x : v.get_array()) card.acceptance.push_back(json::toString(x.value())); }
                else if (k == "notes") { for (auto x : v.get_array()) card.notes.push_back(json::toString(x.value())); }
            }
        });
        return any && !card.contract.empty();
    } catch (const simdjson::simdjson_error&) { return false; }
}

std::string cardJson(const WorkCard& c)
{
    json::Writer w;
    w.beginObject().kv("context", c.context).kv("contract", c.contract).key("acceptance").beginArray();
    for (const auto& a : c.acceptance) w.str(a);
    w.endArray().key("notes").beginArray();
    for (const auto& a : c.notes) w.str(a);
    w.endArray().endObject();
    return w.take();
}


/// "" or why `changes` do not make a valid revision of `itemId` in `plan`: they are applied with `revisedItem` (the one way a contract changes), the item replaced in the
/// plan and the result validated, as the daemon will, so a revision that would be refused there is sent back here.
std::string revisionProblem(const Plan& plan, const fs::path& dir, const std::string& itemId, const std::map<std::string, FieldChange>& changes)
{
    const WorkItem* before = plan.find(itemId);
    if (!before) return "the plan has no item '" + itemId + "'";
    auto revised = revisedItem(*before, changes);
    if (!revised) return revised.error();
    Plan candidate = plan;
    for (auto& item : candidate.items) if (item.id == itemId) item = *revised;
    if (const auto ok = candidate.validate(); !ok) return ok.error();
    if (const auto held = validateAgainstSnapshot(candidate, dir); !held) return held.error();
    return {};
}

/// The request a revise job answers: `--request`, else what the node's pass raised (its concerns).
std::string requestText(const std::vector<std::string>& args, const fs::path& dir, const std::string& itemId, int pass)
{
    if (const std::string given = arg(args, "request"); !given.empty()) return given;
    return slurp(passDirectory(dir, itemId, pass) / "concerns.md");
}

/// The evidence an arbitrator reads about a pass: both reviews as written, the author's concerns (which are evidence, not conversation), the gate's text and why the
/// earlier passes failed.
std::string arbitrationEvidence(const fs::path& dir, const std::string& itemId, int pass)
{
    const fs::path passDir = passDirectory(dir, itemId, pass);
    std::string out;
    for (const char* name : {"review.json", "review-2.json"})
        if (const std::string text = slurp(passDir / name); !text.empty()) out += std::string{"The review "} + name + ":\n" + clipped(text, 4000) + "\n";
    if (const std::string concerns = slurp(passDir / "concerns.md"); !concerns.empty()) out += "What the author objected to:\n" + clipped(concerns, 2000) + "\n";
    if (const std::string gate = slurp(passDir / "gate.txt"); !gate.empty()) out += "The harness's text for this pass:\n" + clipped(gate, 1500) + "\n";
    if (const std::string history = failureHistory(dir, itemId, pass); !history.empty()) out += "Why earlier passes failed:\n" + history;
    return out;
}

}  // namespace

bool readCardOverride(const fs::path& file, WorkCard& card)
{
    const std::string text = slurp(file);
    if (text.empty()) return false;
    WorkCard parsed;
    if (!parseCard(text, parsed)) return false;
    card.context = parsed.context; card.contract = parsed.contract; card.acceptance = parsed.acceptance; card.notes = parsed.notes;
    return true;
}

int runMockArchitect(const std::vector<std::string>& args)
{
    const std::string mode = arg(args, "mode"), itemId = arg(args, "item");
    const fs::path dir = arg(args, "workflow-dir");
    const int attempt = std::atoi(arg(args, "attempt", "1").c_str());
    if (mode == "arbitrate") return runMockArbitrator(args);   // one scripted arbitrator, whoever the job is run as
    auto plan = Plan::fromJson(slurp(dir / "plan.json"));
    if (!plan || !plan->find(itemId)) { std::fprintf(stderr, "mock-architect: cannot load the plan or item\n"); return 1; }
    const WorkItem& it = *plan->find(itemId);
    events::progress(0, 1, mode);
    if (mode == "revise") {   // the loop script's revision for this node and pass, else a decline
        const auto script = readLoopScript(dir);
        if (!script) { std::fprintf(stderr, "mock-architect: %s\n", script.error().c_str()); return 1; }
        ContractChange change;
        change.node = itemId;
        change.pass = attempt;
        if (const auto* scripted = script->revision(itemId, attempt)) {
            if (const std::string problem = revisionProblem(*plan, dir, itemId, *scripted); !problem.empty()) { std::fprintf(stderr, "mock-architect: the scripted revision is no revision: %s\n", problem.c_str()); return 1; }
            change.decision = "revised";
            change.changes = *scripted;
            change.answer = "(mock parent) the contract is revised";
        } else {
            change.decision = "declined";
            change.answer = "(mock parent) do what the contract says";
        }
        if (!writeFile(passDirectory(dir, itemId, attempt) / "contract.json", toJson(change))) return 1;
        if (!publishDecision(change.decision, change.answer)) return 1;
        std::printf("mock parent %s the request of '%s'\n", change.decision.c_str(), itemId.c_str());
        return 0;
    }
    if (mode == "decompose") {  // deterministic stand-in: it cannot divide (a real division needs tests per part), so the ladder moves on
        std::printf("mock architect declines to divide '%s'\n", itemId.c_str());
        return 3;
    }
    if (mode == "answer") {
        const fs::path attemptDir = dir / "items" / itemId / ("attempt-" + std::to_string(attempt));
        std::error_code ec;
        fs::create_directories(attemptDir, ec);
        if (!publishAnswer(attemptDir, "declined", "(mock planner) do what the card says and test only what it states")) return 1;
        std::printf("mock planner answered '%s'\n", itemId.c_str());
        return 0;
    }
    if (mode == "rearchitect") {
        WorkCard c = it.card;
        const std::string failure = latestFailure(dir, itemId, attempt);
        c.notes.push_back("Rewritten after failed attempts" + std::string{failure.empty() ? "" : ": " + failure.substr(0, 300)});
        const fs::path overridePath = dir / "items" / itemId / "card-override.json";
        archiveExistingFile(overridePath, "card-override-prev-");
        if (!writeFile(overridePath, cardJson(c))) return 1;
        events::progress(1, 1, "rewritten");
        std::printf("rewrote the card of '%s'\n", itemId.c_str());
        return 0;
    }
    std::fprintf(stderr, "mock-architect: unknown mode '%s'\n", mode.c_str());
    return 64;
}

int runLlmArchitect(const std::vector<std::string>& args)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);  // a killed job must not lose what it already printed
    const std::string mode = arg(args, "mode"), itemId = arg(args, "item");
    const fs::path dir = arg(args, "workflow-dir");
    const int attempt = std::atoi(arg(args, "attempt", "1").c_str());
    const int timeoutSec = std::atoi(arg(args, "timeout", "1700").c_str());
    const std::string question = arg(args, "question");
    auto engine = EngineProfile::parse(arg(args, "engine"));
    if (!engine) { std::fprintf(stderr, "llm-architect: %s\n", engine.error().c_str()); return 64; }
    auto plan = Plan::fromJson(slurp(dir / "plan.json"));
    const bool ofRoot = mode == "arbitrate" && itemId.empty();   // the root has no item, no kit and no card
    if (!plan || (!ofRoot && !plan->find(itemId))) { std::fprintf(stderr, "llm-architect: cannot load the plan or item\n"); return 1; }
    const WorkItem noItem;
    const WorkItem* found = plan->find(itemId);
    const WorkItem& it = found ? *found : noItem;
    const std::string failure = latestFailure(dir, itemId, attempt);
    std::expected<KitManifest, std::string> kit = std::unexpected(std::string{"the root has no kit of its own"});
    if (!ofRoot) kit = kitOfItem(dir, *plan, itemId);   // from the workflow's snapshot
    if (!ofRoot && !kit) { std::fprintf(stderr, "llm-architect: %s\n", kit.error().c_str()); return 1; }
    const std::string tsuffix = ofRoot ? std::string{} : kit->testSuffix;
    std::string system, user;
    if (mode == "decompose") {
        system = "You are the architect of a small software squad. Workers are small models: a work item that fails repeatedly is too big. "
                 "Your job is the separation: clean boundaries, exact interfaces and how the parts interact (the whole is checked afterwards by the original tests). "
                 "Divide the failing item into 2 to 4 smaller work packages, test-first, and reply with ONE JSON object and nothing else.\n"
                 "Syntax: {\"schema\":\"plan-3\",\"task\":\"x\",\"kit\":\"" + plan->kit + "\",\"project\":\"x\",\"reasons\":[\"why this division\"],\"items\":[{\"id\":\"dev-name\",\"title\":\"..\",\"persona\":\"tester|developer\",\"goal\":\"one sentence\","
                 "\"files\":[\"paths\"],\"deps\":[\"ids of items in THIS reply only\"],\"complexity\":1,\"card\":{\"context\":\"1-2 sentences\",\"contract\":\"exact interface\",\"acceptance\":[\"checks\"],\"include\":[],\"notes\":[]},"
                 "\"gate\":{\"tests\":[\"tests/x" + tsuffix + "\"],\"minTests\":3}}]}\n"
                 "Ids say role and area: test-NAME for a tester, dev-NAME for a developer, int-NAME for an integrator (NAME is the area, such as lexer or parser), so a node is recognisable by its id. "
                 "Rules: testers write only under tests/; developers never write tests; every file the original item delivered must be delivered by some new item; "
                 "items must not share files; a developer item depends on the tester item whose test file it includes (list it in card.include); keep each card under 300 words. "
                 "Every developer part gets its OWN tester item with a NEW test file (never the original item's test file, which needs all the parts together: it is run on the whole afterwards). "
                 "Because the parts are built independently, each card must state the exact exports and signatures of the other parts it uses.";
        system += "\nThe kit of the item (keep \"kit\" as above; every part is built with the item's kit):\n" + describeKit(*kit);
        user = cardText(it) + (failure.empty() ? "" : "\nFailures so far:\n" + failure + "\n") + "\nDivide this item.";
    } else if (mode == "rearchitect") {
        system = "You rewrite work cards for a small model that keeps failing a task. Make the card shorter, concrete and focused on what failed: exact interface, worked input/output examples, the specific pitfalls. "
                 "Reply with ONE JSON object and nothing else: {\"context\":\"1-2 sentences\",\"contract\":\"exact interface and examples\",\"acceptance\":[\"checks\"],\"notes\":[\"pitfalls\"]}";
        const std::string history = failureHistory(dir, itemId, attempt);
        user = cardText(it) + examplesText(it.card) + (it.card.examples.empty() ? "" : "(The worked examples stay on the card whatever you write: the harness keeps them. Do not write a rule that forbids one.)\n") +
               (history.empty() ? "" : "\nWhy each attempt failed:\n" + history) + (failure.empty() ? "" : "\nThe latest failed check:\n" + failure + "\n") +
               "\nKeep every acceptance line the work still has to meet, as written. Rewrite the card.";
    } else if (mode == "answer") {
        system = "You are the planner of a small software squad: you own every work card. A tester asks for something it needs before it can do its work. Either INCLUDE it (add to the "
                 "contract the smallest exact observable or rule that settles it, keeping everything the contract already says) or DECLINE it with the reason and what the tester "
                 "is to do instead. Never leave the tester to invent a rule. Reply with ONE JSON object and nothing else. To include: {\"decision\":\"included\",\"answer\":\"one or two "
                 "sentences to the tester\",\"context\":\"..\",\"contract\":\"the whole new contract\",\"acceptance\":[\"checks\"],\"notes\":[]}. To decline: {\"decision\":\"declined\","
                 "\"answer\":\"why, and what to do instead\"}";
        WorkCard current = it.card;
        (void)readCardOverride(dir / "items" / itemId / "card-override.json", current);   // an earlier answer already changed it
        WorkItem shown = it;
        shown.card = current;
        const std::string asked = slurp(dir / "items" / itemId / ("attempt-" + std::to_string(attempt - 1)) / "concerns.md");
        if (asked.empty()) { std::fprintf(stderr, "llm-architect: attempt %d of '%s' asked nothing\n", attempt - 1, itemId.c_str()); return 1; }
        user = cardText(shown) + examplesText(it.card) + "\nThe tester asks:\n" + clipped(asked, 3000) + (failure.empty() ? "" : "\nIts latest failed check:\n" + failure + "\n") + "\nAnswer it.";
    } else if (mode == "revise") {
        system = "You are the parent of a small software squad's node: you own its contract. A node asks for its contract to change, because it is wrong, contradictory, "
                 "underspecified or too big for its budget. Either REVISE the contract (change the smallest set of fields that settles the request, and keep everything the "
                 "contract already says) or DECLINE with the reason and what the node is to do instead. Never leave the node to invent a rule. Reply with ONE JSON object and "
                 "nothing else. To revise: {\"decision\":\"revised\",\"answer\":\"one or two sentences to the node\",\"changes\":{\"card.contract\":\"the whole new text\","
                 "\"card.acceptance\":[\"every check, as it is to stand\"]}}. To decline: {\"decision\":\"declined\",\"answer\":\"why, and what to do instead\"}. "
                 "The fields a change may name are: " + [] { std::string l; for (const auto& p : revisablePaths()) l += (l.empty() ? "" : ", ") + p; return l; }() +
                 ". A list field is replaced whole; `constraints` is added to, never replaced.";
        const std::string asked = requestText(args, dir, itemId, attempt);
        if (asked.empty()) { std::fprintf(stderr, "llm-architect: pass %d of '%s' asked nothing\n", attempt, itemId.c_str()); return 1; }
        std::string constraints;
        for (const auto& c : constraintsOf(*plan, itemId)) constraints += "- " + c + "\n";
        user = "The request of the whole project: " + plan->task + "\n" + (constraints.empty() ? "" : "Constraints:\n" + constraints) + cardText(it) + examplesText(it.card) +
               "\nThe node asks:\n" + clipped(asked, 3000) + (failure.empty() ? "" : "\nIts latest failed check:\n" + failure + "\n") + "\nAnswer it.";
    } else if (mode == "arbitrate") {
        if (!oneOf(question, {"conflict", "dispute", "converged", "oscillation", "ceiling", "child-failed"})) { std::fprintf(stderr, "llm-architect: --question must name what is to be decided\n"); return 64; }
        system = "You are the arbitrator of a small software squad. A reviewer and an author, or two reviewers, or the loop's own rules, have reached a point they cannot settle. "
                 "Decide it from the evidence below and the contract only. The question is one of: conflict (two reviews disagree: say which findings stand), dispute (the "
                 "author says a finding is wrong: uphold or overturn each), converged (passes no longer change the result), oscillation (the work flips between two states), "
                 "ceiling (the passes are spent and the work is not done) or child-failed (a part failed). The decision is one of: uphold, overturn, accept-with-deficiencies "
                 "(the work is good enough; the gaps are recorded), divide (split the node), ask-parent (the contract is the problem), continue (one more pass is worth it) or fail. "
                 "Set \"intent\":true only when the decision settles what the owner meant, so that the owner is asked. Reply with ONE JSON object and nothing else: "
                 "{\"decision\":\"...\",\"intent\":false,\"reasons\":[\"...\"],\"findings\":{\"f1\":\"uphold\"}} (findings only for conflict and dispute).";
        user = "Question: " + question + "\n" + (ofRoot ? "The whole project: " + plan->task + "\n" : cardText(it)) + "\n" + arbitrationEvidence(dir, itemId, attempt) + "\nDecide it.";
    } else {
        std::fprintf(stderr, "llm-architect: unknown mode '%s'\n", mode.c_str());
        return 64;
    }
    if (const char* slot = std::getenv("SUB0SQUAD_LEASE_INDEX"); slot && *slot) events::metric("engine.slot", static_cast<double>(std::atoi(slot)));  // so the portal can show this on the node that raised it
    const fs::path attemptDir = passDirectory(dir, itemId, attempt);
    std::error_code made;
    fs::create_directories(attemptDir, made);
    // Iterate: a division with one defect (a part without test files, a part graded by the parent's tests) is sent back with the reason, up to
    // two more times, instead of being thrown away: the same repair loop the workers have, applied to the architect.
    EngineProfile ep = *engine;
    ep.temperature = 0.2;
    const fs::path storeDir = dir / "store";
    const std::string docName = dir.filename().string();
    std::unique_ptr<RunStoreWriter> runStore;
    if (storeEnabled()) {
        const std::string writerName = "architect-" + itemId + "-a" + std::to_string(attempt);
        runStore = std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(storeDir, writerName), docName, writerName);
    }
    std::vector<ChatMessage> convo = {{"system", system}, {"user", user}};
    constexpr int kTurns = 3;
    double tokensIn = 0, tokensOut = 0;
    std::string lastError = "no reply";
    for (int turn = 0; turn < kTurns; ++turn) {
        events::progress(turn, kTurns + 1, turn == 0 ? "waiting for the engine" : "repairing");
        const std::string callKey = "call/" + itemId + "/a" + std::to_string(attempt) + "/architect-" + mode + "/t" + std::to_string(turn);
        std::unique_ptr<LiveFeedWriter> feed;
        if (runStore) feed = std::make_unique<LiveFeedWriter>(storeDir, callKey, itemId + " " + mode + " t" + std::to_string(turn), "control/" + callKey, 4500);
        auto reply = chatCompleteMessages(ep, convo, 4500, timeoutSec, feed ? feed->deltaSink() : DeltaSink{});
        if (feed) feed->finish(docName, "control", callKey, reply ? reply->promptTokens + reply->completionTokens : 0);
        if (!reply) { agent::recordVerdictInStore(runStore.get(), storeDir, itemId, "architect-" + mode, attempt, turn, "the engine call failed: " + reply.error()); std::fprintf(stderr, "llm-architect: engine call failed: %s\n", reply.error().c_str()); return 2; }
        agent::recordTurnInStore(runStore.get(), storeDir,
                                 {docName, itemId, "architect-" + mode, "", "architect", attempt, turn, ep, ep.seed,
                                  agent::formatMessagesForStore(convo), *reply, reply->finishReason, ""});
        tokensIn += reply->promptTokens; tokensOut += reply->completionTokens;
        events::metric("tokens.in", tokensIn);
        events::metric("tokens.out", tokensOut);
        if (reply->predictedMs > 0) events::metric("engine.decode_tps", static_cast<double>(reply->completionTokens) / (reply->predictedMs / 1000.0));
        const std::string json = extractJson(reply->content);
        std::string error;
        if (json.empty()) error = "the reply contained no JSON object";
        else if (mode == "decompose") {
            auto fragment = Plan::fromJson(json);
            if (fragment) {
                const auto completed = completeDivision(*fragment, it, &*kit);
                for (const auto& c : completed) { agent::recordVerdictInStore(runStore.get(), storeDir, itemId, "architect-" + mode, attempt, turn, "the harness completed the division: it forgot " + c); std::printf("completed the division: added a part for %s\n", c.c_str()); }
                if (!completed.empty()) { auto again = Plan::fromJson(fragment->toJson()); if (again) fragment = std::move(again); }   // re-validate with the added parts
            }
            if (!fragment) error = "the proposed division is invalid: " + fragment.error();
            else if (auto merged = Plan::amended(*plan, itemId, *fragment); !merged) error = merged.error();  // would it merge now, so the daemon's later merge is no surprise
            else if (const auto held = validateAgainstSnapshot(*merged, dir); !held) error = held.error();
            else {
                agent::recordVerdictInStore(runStore.get(), storeDir, itemId, "architect-" + mode, attempt, turn, "accepted: a division into " + std::to_string(fragment->items.size()) + " items");
                if (!writeFile(attemptDir / "fragment.json", fragment->toJson())) return 1;
                std::printf("proposed a division of '%s' into %zu items%s\n", itemId.c_str(), fragment->items.size(), turn ? (" (after " + std::to_string(turn) + " correction" + (turn > 1 ? "s" : "") + ")").c_str() : "");
                return 0;
            }
        } else if (mode == "answer") {
            std::string decision, answer;
            try {
                json::withObject(json, [&](simdjson::ondemand::object& obj) {
                    for (auto f : obj) {
                        const std::string_view k = json::keyOf(f);
                        if (k == "decision") decision = json::toString(f.value());
                        else if (k == "answer") answer = json::toString(f.value());
                    }
                });
            } catch (const simdjson::simdjson_error&) { decision.clear(); }
            WorkCard card;
            const bool include = decision == "included";
            if (!include && decision != "declined") error = "\"decision\" must be \"included\" or \"declined\"";
            else if (answer.empty()) error = "\"answer\" is missing: tell the tester what was decided and why";
            else if (include && !parseCard(json, card)) error = "to include, the reply needs the whole new \"contract\"";
            else if (include && card.estimatedTokens() > 1500) error = "the new card is over the token budget";
            else {
                std::string reply = clipped(answer, 1200);
                if (include) {
                    if (card.acceptance.empty()) card.acceptance = it.card.acceptance;
                    const fs::path overridePath = dir / "items" / itemId / "card-override.json";
                    archiveExistingFile(overridePath, "card-override-prev-");
                    if (!writeFile(overridePath, cardJson(card))) return 1;
                    reply += "\nThe contract is now:\n" + clipped(card.contract, 2500);
                }
                agent::recordVerdictInStore(runStore.get(), storeDir, itemId, "architect-" + mode, attempt, turn, "accepted: the request is " + decision);
                if (!publishAnswer(attemptDir, decision, reply)) return 1;
                events::progress(kTurns, kTurns, "answered");
                std::printf("answered '%s': %s\n", itemId.c_str(), decision.c_str());
                return 0;
            }
        } else if (mode == "revise") {
            auto change = contractChangeFromReply(json);
            if (!change) error = change.error();
            else if (const std::string problem = change->decision == "revised" ? revisionProblem(*plan, dir, itemId, change->changes) : std::string{}; !problem.empty()) error = problem;
            else {
                change->node = itemId;
                change->pass = attempt;
                agent::recordVerdictInStore(runStore.get(), storeDir, itemId, "architect-" + mode, attempt, turn, "accepted: the request is " + change->decision);
                if (!writeFile(attemptDir / "contract.json", toJson(*change)) || !publishDecision(change->decision, change->answer)) return 1;
                events::progress(kTurns, kTurns, "answered");
                std::printf("answered '%s': %s\n", itemId.c_str(), change->decision.c_str());
                return 0;
            }
        } else if (mode == "arbitrate") {
            auto decided = arbitrationFromReply(json);
            if (!decided) error = decided.error();
            else {
                decided->node = itemId;
                decided->pass = attempt;
                decided->question = question;
                agent::recordVerdictInStore(runStore.get(), storeDir, itemId, "architect-" + mode, attempt, turn, "accepted: " + decided->decision);
                if (!writeFile(attemptDir / "arbitration.json", toJson(*decided)) || !publishResult(arbitrationSummary(*decided))) return 1;
                events::progress(kTurns, kTurns, "arbitrated");
                std::printf("arbitrated '%s': %s\n", ofRoot ? "root" : itemId.c_str(), decided->decision.c_str());
                return 0;
            }
        } else {
            WorkCard card;
            if (!parseCard(json, card)) error = "the rewritten card is not valid";
            else if (card.estimatedTokens() > 1500) error = "the rewritten card is over the token budget";
            else {
                // What the new card drops is said, not silently lost: the override replaces the acceptance lines.
                std::string dropped;
                for (const auto& line : it.card.acceptance)
                    if (std::find(card.acceptance.begin(), card.acceptance.end(), line) == card.acceptance.end()) dropped += "- " + line + "\n";
                if (!dropped.empty()) {
                    const std::string report = "The new card does not keep these acceptance lines as written:\n" + dropped;
                    if (!writeFile(attemptDir / "card-changes.txt", report)) return 1;
                    agent::recordVerdictInStore(runStore.get(), storeDir, itemId, "architect-" + mode, attempt, turn, report);
                    events::note("the rewritten card of " + itemId + " does not keep every acceptance line as written");
                    std::printf("%s", report.c_str());
                }
                agent::recordVerdictInStore(runStore.get(), storeDir, itemId, "architect-" + mode, attempt, turn, "accepted: the card was rewritten");
                const fs::path overridePath = dir / "items" / itemId / "card-override.json";
                archiveExistingFile(overridePath, "card-override-prev-");
                if (!writeFile(overridePath, cardJson(card))) return 1;
                events::progress(kTurns, kTurns, "rewritten");
                std::printf("rewrote the card of '%s' (about %d tokens)\n", itemId.c_str(), card.estimatedTokens());
                return 0;
            }
        }
        if (turn > 0 && reply->content == convo[convo.size() - 2].content) { lastError = error + " (the correction changed nothing, so it was not asked again)"; agent::recordVerdictInStore(runStore.get(), storeDir, itemId, "architect-" + mode, attempt, turn, "rejected, and identical to the previous reply: " + error); break; }
        agent::recordRefusalInStore(runStore.get(), storeDir, docName, itemId, "architect-" + mode, attempt, turn,
                                    "architect-refused", error, reply->content);
        lastError = error;
        agent::recordVerdictInStore(runStore.get(), storeDir, itemId, "architect-" + mode, attempt, turn, "rejected: " + error + (turn + 1 < kTurns ? "\n(sent back for a correction)" : "\n(no corrections left)"));
        std::printf("turn %d rejected: %s\n", turn, error.c_str());
        convo.push_back({"assistant", reply->content});
        convo.push_back({"user", "Your reply was rejected: " + error + ". Reply again with the corrected JSON object only, changing just what the error names."});
    }
    std::printf("DECLINED: %s\n", lastError.c_str());
    return 3;
}

}  // namespace sub0squad
