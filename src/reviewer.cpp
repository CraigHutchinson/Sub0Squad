// The reviewer job (docs/architecture/loop-core.md B8): a fresh context that is given the contract, the pass's files and the harness's evidence, and nothing the
// author said. What it reads is listed in `reviewPrompt` and nowhere else: the author's conversation, replies and reasoning are not among them, which a test asserts by
// content. The mock version is `mock-reviewer` (sandbox.cpp).
#include "agent_impl.hpp"
#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/reviewer.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0squad/verdict.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <sstream>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

using files::slurp;

constexpr std::size_t kFileClip = 7000, kTotalClip = 28000, kGateClip = 2500, kMaxPassing = 60;

std::string clipped(const std::string& s, std::size_t most)
{
    std::size_t n = std::min(s.size(), most);
    while (n > 0 && n < s.size() && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
    return n == s.size() ? s : s.substr(0, n) + "\n... (cut)";
}

const char* const kSystem =
    "You are the reviewer on a small software squad. An author wrote the files of one node; a harness already ran the node's tests. You read the contract, the files and "
    "the harness's evidence, in a context of your own: you were not shown how the author worked, and you must not guess at it. Judge the work against the contract only.\n"
    "Raise a finding only for what the work lacks or gets wrong, one per line, and say which of six questions it answers: gap (a statement is not met), depth (met "
    "thinly), more (something the request wants that no statement names), constraint (a constraint is broken), wrong (something is incorrect), evidence (a claim has no "
    "test behind it). Say what it traces to: a statement id (a1), a clause of the request (R1), contract, or extra when nothing asked for it. Propose now (fix it in the "
    "next pass), register (worth keeping for later) or decline.\n"
    "Reply with lines of this form and nothing else:\n"
    "VERDICT: accept   (or revise: there is at least one finding to take now)\n"
    "STATEMENT | a1 | met | test:NAME OF A PASSING TEST   (or unmet; one line for every statement)\n"
    "SCOPE | a1 | same   (or different: only when asked, one line per statement of the author's scope)\n"
    "FINDING | question | trace | value 1 to 3 | cost S, M or L | now, register or decline | file:line or empty | what is wrong, in one line\n"
    "Only a test named in the harness's evidence is evidence that a statement is met; say so by `test:` and its name, or leave the evidence empty.";

/// Everything the reviewer is shown. Nothing here comes from the author's conversation: the card, the files, the verdict and the scope the author wrote down.
std::string reviewPrompt(const fs::path& dir, const Plan& plan, const WorkItem& item, int pass, const std::string& scopeMode)
{
    const fs::path passDir = passDirectory(dir, item.id, pass);
    std::ostringstream o;
    o << "# The request\n" << plan.task << "\n";
    const auto clauses = rootClauseIds(plan);
    if (!clauses.empty()) { o << "\nWhat the whole request must satisfy:\n"; for (std::size_t i = 0; i < clauses.size(); ++i) o << "- " << clauses[i] << ": " << plan.acceptance[i] << "\n"; }
    if (const auto constraints = constraintsOf(plan, item.id); !constraints.empty()) { o << "\nConstraints:\n"; for (const auto& c : constraints) o << "- " << c << "\n"; }
    o << "\n# The node `" << item.id << "` (contract revision " << item.rev << ")\n" << item.title << ": " << item.goal << "\n";
    if (!item.card.context.empty()) o << "\nContext: " << item.card.context << "\n";
    o << "\nContract:\n" << clipped(item.card.contract, 2500) << "\n";
    const auto ids = statementIds(item);
    if (!ids.empty()) { o << "\nStatements it must meet:\n"; for (std::size_t i = 0; i < ids.size(); ++i) o << "- " << ids[i] << ": " << item.card.acceptance[i] << "\n"; }
    if (!item.card.examples.empty()) { o << "\nWorked examples:\n"; for (const auto& e : item.card.examples) o << "- " << e << "\n"; }

    o << "\n# The files of this pass\n";
    std::size_t total = 0;
    std::error_code ec;
    std::vector<std::string> names;
    if (fs::exists(passDir / "out", ec)) names = files::filesUnder(passDir / "out");
    std::ranges::sort(names);
    for (const auto& name : names) {
        const std::string text = slurp(passDir / "out" / name);
        if (total >= kTotalClip) { o << "(" << name << " not shown: the files are over the size shown)\n"; continue; }
        const std::string shown = clipped(text, std::min(kFileClip, kTotalClip - total));
        total += shown.size();
        o << "=== FILE: " << name << " ===\n" << shown << "\n=== END FILE ===\n";
    }
    if (names.empty()) o << "(the pass wrote no files)\n";

    o << "\n# What the harness found\n" << clipped(slurp(passDir / "gate.txt"), kGateClip) << "\n";
    if (const auto verdict = verdictFromJson(slurp(passDir / "verdict.json"))) {
        o << "The harness ran " << verdict->tests << " test(s); " << verdict->failed << " failed.\n";
        if (!verdict->passing.empty()) {
            o << "Passing tests (the only evidence that a statement is met):\n";
            for (std::size_t i = 0; i < verdict->passing.size() && i < kMaxPassing; ++i) o << "- " << verdict->passing[i] << "\n";
        }
        for (const auto& s : verdict->statements) {
            o << "Covered by passing tests: " << s.id << " by";
            for (const auto& t : s.tests) o << " test:" << t;
            o << "\n";
        }
    }
    if (scopeMode != "off") {
        if (const auto scope = latestScope(dir, item.id, pass)) {
            o << "\n# What the author said it understood\n";
            for (const auto& [id, own] : scope->statements) o << "- " << id << ": " << own << "\n";
            for (const auto& x : scope->assumptions) o << "- assumes: " << x << "\n";
            for (const auto& x : scope->exclusions) o << "- will not do: " << x << "\n";
            if (scopeMode == "reviewed") o << "Answer one SCOPE line per statement above: does the author read it the way its words in the contract mean it (same) or not (different)?\n";
        }
    }
    o << "\nReview the pass.";
    return o.str();
}

std::vector<std::string> splitBars(const std::string& line, std::size_t most)
{
    std::vector<std::string> parts;
    std::size_t from = 0;
    while (parts.size() + 1 < most) {
        const auto bar = line.find('|', from);
        if (bar == std::string::npos) break;
        parts.push_back(line.substr(from, bar - from));
        from = bar + 1;
    }
    parts.push_back(line.substr(from));
    for (auto& p : parts) {
        p.erase(0, p.find_first_not_of(" \t"));
        while (!p.empty() && (p.back() == ' ' || p.back() == '\t' || p.back() == '\r')) p.pop_back();
    }
    return parts;
}

/// The reply as a review (identity fields are the caller's), or what is wrong with it.
std::expected<Review, std::string> readReply(const std::string& reply, const Plan& plan, const WorkItem& item, bool wantScope)
{
    Review r;
    bool haveVerdict = false;
    std::istringstream in(reply);
    for (std::string line; std::getline(in, line);) {
        line.erase(0, line.find_first_not_of(" \t`*-"));
        if (line.starts_with("VERDICT:")) {
            std::string v = line.substr(8);
            v.erase(0, v.find_first_not_of(" \t"));
            v = v.substr(0, v.find_first_of(" \t\r(."));
            if (v != "accept" && v != "revise") return std::unexpected("the VERDICT line must say accept or revise");
            r.verdict = v;
            haveVerdict = true;
        } else if (line.starts_with("STATEMENT")) {
            const auto p = splitBars(line, 4);
            if (p.size() < 3 || (p[2] != "met" && p[2] != "unmet")) return std::unexpected("a STATEMENT line is `STATEMENT | a1 | met | evidence` (or unmet)");
            r.statements.push_back({p[1], p[2] == "met", p.size() > 3 ? p[3] : std::string{}, {}});
        } else if (line.starts_with("SCOPE")) {
            const auto p = splitBars(line, 3);
            if (p.size() < 3 || (p[2] != "same" && p[2] != "different")) return std::unexpected("a SCOPE line is `SCOPE | a1 | same` (or different)");
            r.scope.push_back({p[1], p[2] == "same"});
        } else if (line.starts_with("FINDING")) {
            const auto p = splitBars(line, 8);
            if (p.size() < 8) return std::unexpected("a FINDING line has eight parts: `FINDING | question | trace | value | cost | proposed | anchor | text`");
            Finding f;
            f.id = "f" + std::to_string(r.findings.size() + 1);
            bool known = false;
            for (const Question q : {Question::gap, Question::depth, Question::more, Question::constraint, Question::wrong, Question::evidence})
                if (toString(q) == p[1]) { f.question = q; known = true; }
            if (!known) return std::unexpected("finding " + f.id + ": '" + p[1] + "' is not one of gap, depth, more, constraint, wrong, evidence");
            f.trace = p[2];
            const bool statement = f.trace.size() >= 2 && (f.trace[0] == 'a' || f.trace[0] == 'R') && std::ranges::all_of(f.trace.substr(1), [](char c) { return c >= '0' && c <= '9'; });
            if (!statement && f.trace != "contract" && f.trace != "extra") return std::unexpected("finding " + f.id + ": the trace '" + f.trace + "' must be a statement (a1), a clause (R1), contract or extra");
            if (p[3].size() != 1 || p[3][0] < '1' || p[3][0] > '3') return std::unexpected("finding " + f.id + ": the value must be 1, 2 or 3");
            f.value = p[3][0] - '0';
            if (p[4] != "S" && p[4] != "M" && p[4] != "L") return std::unexpected("finding " + f.id + ": the cost must be S, M or L");
            f.cost = p[4][0];
            if (p[5] != "now" && p[5] != "register" && p[5] != "decline") return std::unexpected("finding " + f.id + ": the proposal must be now, register or decline");
            f.proposed = p[5] == "now" ? Disposition::now : p[5] == "register" ? Disposition::registered : Disposition::declined;
            f.anchor = p[6];
            f.text = p[7];
            if (f.text.empty()) return std::unexpected("finding " + f.id + " has no text");
            f.fingerprint = fingerprintOf(f.text, f.anchor);
            if (r.findings.size() >= 20) return std::unexpected("more than 20 findings: keep the 20 that matter");
            r.findings.push_back(std::move(f));
        }
    }
    if (!haveVerdict) return std::unexpected("there is no VERDICT line");
    int now = 0;
    for (const auto& f : r.findings) now += f.proposed == Disposition::now ? 1 : 0;
    if (r.verdict == "revise" && now == 0) return std::unexpected("a revise verdict needs a finding proposed now");
    if (r.verdict == "accept" && now > 0) return std::unexpected("an accept verdict cannot have a finding proposed now: say revise, or propose register");
    const auto ids = statementIds(item);
    std::set<std::string> answered;
    for (const auto& s : r.statements) answered.insert(s.id);
    for (const auto& id : ids)
        if (!answered.contains(id)) return std::unexpected("there is no STATEMENT line for " + id);
    if (wantScope) {
        std::set<std::string> scoped;
        for (const auto& a : r.scope) scoped.insert(a.id);
        for (const auto& id : ids)
            if (!scoped.contains(id)) return std::unexpected("there is no SCOPE line for " + id);
    }
    if (const std::string problem = reviewProblem(plan, item, r); !problem.empty()) return std::unexpected(problem);
    return r;
}

}  // namespace

int runLlmReviewer(const std::vector<std::string>& args)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    using agent::arg;
    const fs::path dir = arg(args, "workflow-dir");
    const std::string itemId = arg(args, "item"), independence = arg(args, "independence", "other-engine"), scopeMode = arg(args, "scope", "off");
    const int attempt = std::atoi(arg(args, "attempt", "1").c_str()), panel = std::atoi(arg(args, "panel", "1").c_str());
    const int timeoutSec = std::atoi(arg(args, "timeout", "1700").c_str()), maxTokens = std::atoi(arg(args, "max-tokens", "2500").c_str());
    if (dir.empty() || itemId.empty() || attempt < 1 || (panel != 1 && panel != 2) || (independence != "other-engine" && independence != "fresh-context") ||
        (scopeMode != "off" && scopeMode != "echo" && scopeMode != "reviewed")) {
        std::fprintf(stderr, "llm-reviewer: --workflow-dir, --item, --attempt and --engine are required; --independence is other-engine or fresh-context, --panel 1 or 2, --scope off, echo or reviewed\n");
        return 64;
    }
    auto engine = EngineProfile::parse(arg(args, "engine"));
    if (!engine) { std::fprintf(stderr, "llm-reviewer: %s\n", engine.error().c_str()); return 64; }
    auto plan = Plan::fromJson(slurp(dir / "plan.json"));
    if (!plan || !plan->find(itemId)) { std::fprintf(stderr, "llm-reviewer: cannot load the plan or item\n"); return 1; }
    const WorkItem& item = *plan->find(itemId);
    const fs::path passDir = passDirectory(dir, itemId, attempt);
    if (!fs::exists(passDir / "out")) { std::fprintf(stderr, "llm-reviewer: pass %d of '%s' has no output to review\n", attempt, itemId.c_str()); return 1; }
    if (const char* slot = std::getenv("SUB0SQUAD_LEASE_INDEX"); slot && *slot) events::metric("engine.slot", static_cast<double>(std::atoi(slot)));

    EngineProfile ep = *engine;
    ep.temperature = 0.2;
    const fs::path storeDir = dir / "store";
    const std::string docName = dir.filename().string(), part = "reviewer-" + std::to_string(panel);
    std::unique_ptr<RunStoreWriter> runStore;
    if (storeEnabled()) {
        const std::string writerName = "reviewer-" + itemId + "-a" + std::to_string(attempt) + "-p" + std::to_string(panel);
        runStore = std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(storeDir, writerName), docName, writerName);
    }
    std::vector<ChatMessage> convo = {{"system", kSystem}, {"user", reviewPrompt(dir, *plan, item, attempt, scopeMode)}};
    constexpr int kTurns = 2;
    double tokensIn = 0, tokensOut = 0;
    std::string lastError = "no reply";
    for (int turn = 0; turn < kTurns; ++turn) {
        events::progress(turn, kTurns + 1, turn == 0 ? "waiting for the engine" : "repairing");
        const std::string callKey = "call/" + itemId + "/a" + std::to_string(attempt) + "/" + part + "/t" + std::to_string(turn);
        std::unique_ptr<LiveFeedWriter> feed;
        if (runStore) feed = std::make_unique<LiveFeedWriter>(storeDir, callKey, itemId + " review t" + std::to_string(turn), "control/" + callKey, maxTokens);
        auto reply = chatCompleteMessages(ep, convo, maxTokens, timeoutSec, feed ? feed->deltaSink() : DeltaSink{});
        if (feed) feed->finish(docName, "control", callKey, reply ? reply->promptTokens + reply->completionTokens : 0);
        if (!reply) {
            agent::recordVerdictInStore(runStore.get(), storeDir, itemId, part, attempt, turn, "the engine call failed: " + reply.error());
            std::fprintf(stderr, "llm-reviewer: engine call failed: %s\n", reply.error().c_str());
            return 2;
        }
        agent::recordTurnInStore(runStore.get(), storeDir, {docName, itemId, part, "", "reviewer", attempt, turn, ep, ep.seed, agent::formatMessagesForStore(convo), *reply, reply->finishReason, ""});
        tokensIn += reply->promptTokens; tokensOut += reply->completionTokens;
        events::metric("tokens.in", tokensIn);
        events::metric("tokens.out", tokensOut);
        auto review = readReply(reply->content, *plan, item, scopeMode == "reviewed" && latestScope(dir, itemId, attempt).has_value());
        if (review) {
            review->node = itemId;
            review->pass = attempt;
            review->reviewer = "reviewer:" + engine->name;
            review->independence = independence;
            review->scripted = false;
            review->contractRev = item.rev;
            review->artefact = outputTreeId(passDir / "out");
            if (!files::writeFile(passDir / (panel == 2 ? "review-2.json" : "review.json"), toJson(*review))) return 1;
            agent::recordVerdictInStore(runStore.get(), storeDir, itemId, part, attempt, turn, "accepted: " + review->verdict + " with " + std::to_string(review->findings.size()) + " finding(s)");
            if (!publishResult(reviewSummary(*review))) return 1;
            events::progress(kTurns, kTurns, "reviewed");
            std::printf("reviewed '%s' pass %d: %s (%zu finding(s), %s)\n", itemId.c_str(), attempt, review->verdict.c_str(), review->findings.size(), independence.c_str());
            return 0;
        }
        lastError = review.error();
        agent::recordRefusalInStore(runStore.get(), storeDir, docName, itemId, part, attempt, turn, "review-refused", lastError, reply->content);
        agent::recordVerdictInStore(runStore.get(), storeDir, itemId, part, attempt, turn, "rejected: " + lastError + (turn + 1 < kTurns ? "\n(sent back for a correction)" : "\n(no corrections left)"));
        std::printf("turn %d rejected: %s\n", turn, lastError.c_str());
        convo.push_back({"assistant", reply->content});
        convo.push_back({"user", "Your reply was rejected: " + lastError + ". Reply again with the corrected lines only."});
    }
    std::printf("DECLINED: %s\n", lastError.c_str());
    return 3;
}

}  // namespace sub0squad
