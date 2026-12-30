// The reviewer job (docs/architecture/loop-core.md B8): a fresh context that is given the contract, the pass's files and the harness's evidence, and nothing the
// author said. What it reads is listed in `reviewPrompt` and nowhere else: the author's conversation, replies and reasoning are not among them, which a test asserts by
// content. The mock version is `mock-reviewer` (sandbox.cpp).
#include "job_args.hpp"
#include "agent_impl.hpp"
#include "model_calls.hpp"
#include "model_rows.hpp"
#include "view.hpp"
#include "sub0squad/composer.hpp"
#include "sub0squad/prompts.hpp"
#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/reviewer.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/sandbox.hpp"
#include "sub0squad/supplied.hpp"
#include "sub0squad/verdict.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <sstream>
#include <print>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

using files::slurp;

constexpr int kMaxReadReplies = 8;   ///< a runaway guard: each reply of reads must show lines not shown before

/// The lines of `now` that `before` does not hold, as `path:line` focus references: what a change view keeps open.
std::string changedLines(const std::string& path, const std::string& before, const std::string& now)
{
    std::multiset<std::string> old;
    std::istringstream was(before);
    for (std::string line; std::getline(was, line);) old.insert(line);
    std::istringstream is(now);
    std::string out;
    int number = 0;
    for (std::string line; std::getline(is, line);) {
        ++number;
        if (const auto at = old.find(line); at != old.end()) old.erase(at);
        else out += path + ":" + std::to_string(number) + "\n";
    }
    return out;
}

/// Files for a reviewer: whole when they fit `room` characters together; else one change view of them, folded from the changed lines and what `focusText`
/// names, over the project they are built on. `folded` says which it is.
std::string filesShown(const agent::ContextScope& scope, const std::map<std::string, std::string>& texts, std::size_t room, const std::string& focusText, bool& folded)
{
    std::size_t total = 0;
    for (const auto& [name, text] : texts) total += text.size();
    folded = total > room;
    std::string shown;
    if (!folded) {
        for (const auto& [name, text] : texts) shown += "=== FILE: " + name + " ===\n" + text + "\n=== END FILE ===\n";
        return shown;
    }
    agent::ViewInput input;
    std::string focus = focusText + "\n";
    for (const auto& [name, text] : scope.view(false)) {   // what changed is told against accepted work: against a stub, every line would be new
        if (const auto mine = texts.find(name); mine != texts.end()) focus += changedLines(name, text, mine->second);
        else input.project[name] = text;
    }
    input.attempt = texts;
    for (const auto& [name, text] : texts) input.own.push_back(name);
    const agent::TokenScale scale;
    const auto view = agent::renderView(input, {focus, {}}, {0, scale.tokens(std::string(room, ' ')), scale});
    for (const auto& [name, rows] : view.own) shown += "=== FILE: " + name + " (folded) ===\n" + rows + "=== END FILE ===\n";
    return shown;
}

/// The accepted files of the tests the pass is built with: what its passing tests actually check.
std::map<std::string, std::string> testsOf(const fs::path& dir, const Plan& plan, const WorkItem& item)
{
    std::map<std::string, std::string> texts;
    for (const std::string& id : plan.dependencyClosure(item.id))
        if (const WorkItem* tests = plan.find(id); tests && workOf(*tests) == Work::tests)
            texts.merge(acceptedTexts(dir, id));
    return texts;
}

/// What the kit supplies, when a file of the pass names one of its files: a call to a helper can only be judged against what the helper offers. "" else.
std::string suppliedTo(const fs::path& dir, const Plan& plan, const WorkItem& item, const fs::path& out)
{
    const auto kit = kitOfItem(dir, plan, item.id);
    std::error_code ec;
    if (!kit || !fs::exists(out, ec)) return {};
    for (const auto& name : files::filesUnder(out)) {
        const std::string text = slurp(out / name);
        for (const SuppliedFile& f : suppliedFiles(*kit)) {
            const fs::path path{f.path};
            // Python names a module (`from helpers.tap import ...`), every other language a file.
            const std::string named = path.extension() == ".py" ? path.parent_path().filename().string() + "." + path.stem().string() : path.filename().string();
            if (!f.members.empty() && text.contains(named)) return suppliedView(*kit, SuppliedDetail::signatures, kSuppliedRoom) + "\n";
        }
    }
    return {};
}

/// Everything the reviewer is shown. Nothing here comes from the author's conversation: the card, the files, the verdict and the scope the author wrote down.
std::string reviewPrompt(const fs::path& dir, const Plan& plan, const WorkItem& item, int pass, const std::string& scopeMode, std::size_t room, const agent::ContextScope& mayRead)
{
    const fs::path passDir = passDirectory(dir, item.id, pass);
    std::ostringstream o;
    o << "# The request\n" << plan.task << "\n";
    const auto clauses = rootClauseIds(plan);
    if (!clauses.empty()) { o << "\nWhat the whole request must satisfy:\n"; for (std::size_t i = 0; i < clauses.size(); ++i) o << "- " << clauses[i] << ": " << plan.acceptance[i] << "\n"; }
    if (const auto constraints = constraintsOf(plan, item.id); !constraints.empty()) { o << "\nConstraints:\n"; for (const auto& c : constraints) o << "- " << c << "\n"; }
    o << "\n# The node `" << item.id << "` (contract revision " << item.rev << ")\n" << item.title << ": " << item.goal << "\n";
    if (!item.card.context.empty()) o << "\nContext: " << item.card.context << "\n";
    o << "\nContract:\n" << item.card.contract << "\n";
    const auto ids = statementIds(item);
    if (!ids.empty()) { o << "\nStatements it must meet:\n"; for (std::size_t i = 0; i < ids.size(); ++i) o << "- " << ids[i] << ": " << item.card.acceptance[i] << "\n"; }
    if (!item.card.examples.empty()) { o << "\nExamples:\n"; for (const auto& e : item.card.examples) o << "- " << e << "\n"; }

    if (const std::string why = agent::standingDispute(dir, item.id, pass); !why.empty()) o << "\n# Why this work was changed\n" << fitText(why, room / 4) << "\n";

    const std::string gate = readArtefact(dir, artefact::gateText, {item.id, pass});
    bool folded = false;
    std::map<std::string, std::string> written;
    if (std::error_code ec; fs::exists(passDir / "out", ec))
        for (const auto& name : files::filesUnder(passDir / "out")) written[name] = slurp(passDir / "out" / name);
    const std::string shown = written.empty() ? std::string{"(the pass wrote no files)\n"} : filesShown(mayRead, written, room, gate, folded);
    o << "\n# The files of this pass\n" << shown;
    // The tests take what the files left of the room, and never less than a quarter of it.
    if (const auto tests = testsOf(dir, plan, item); !tests.empty()) {
        const std::size_t left = std::max(room / 4, room - std::min(room, shown.size()));
        bool testsFolded = false;
        o << "\n# The tests it is judged by\n" << filesShown(mayRead, tests, left, gate, testsFolded);
    }

    if (const std::string supplied = suppliedTo(dir, plan, item, passDir / "out"); !supplied.empty()) o << "\n# What the project type supplies\n" << supplied;

    o << "\n# What the harness found\n" << fitText(gate, room / 4) << "\n";
    if (const auto verdict = verdictFromJson(readArtefact(dir, artefact::verdict, {item.id, pass}))) {
        o << "The harness ran " << verdict->tests << " test(s); " << verdict->failed << " failed.\n";
        if (!verdict->passing.empty()) {
            o << "Passing tests (the only evidence that a statement is met):\n";
            for (const auto& name : verdict->passing) o << "- " << name << "\n";
        }
        if (!verdict->failsBefore.empty() || !verdict->passesBefore.empty()) {
            o << "Its tests, run before the code exists:\n";
            for (const auto& name : verdict->failsBefore) o << "- " << name << ": fails there, as a new test must\n";
            for (const auto& name : verdict->passesBefore)
                o << "- " << name << (std::ranges::find(verdict->unproven, name) != verdict->unproven.end() ? ": passes there with no stated reason (unproven)\n" : ": passes there, as it says it should\n");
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
            // `extra` says what kind of finding it is, one word early: more than was asked. Refusing the word had the reviewer pick a graver one (calc-haiku-qt-3).
            const bool extra = p[1] == "extra";
            if (extra) f.question = Question::more;
            if (!known && !extra)
                return std::unexpected("finding " + f.id + ": '" + p[1] + "' is not one of gap, depth, more, constraint, wrong, evidence (change that word only: the finding is worth what it was)");
            f.trace = extra && p[5] != "now" ? "extra" : p[2];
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
    // A finding proposed now is work to do, whatever the verdict line says: refusing the disagreement cost a call each time, and the second reply kept the finding
    // and changed only the line (53 of 54 recorded). `revise` with nothing proposed now stays refused: it names no work, and the reviewer must say what.
    if (now > 0) r.verdict = "revise";
    if (r.verdict == "revise" && now == 0) return std::unexpected("a revise verdict needs a finding proposed now");
    const auto ids = statementIds(item);
    const auto unanswered = [&](const std::set<std::string>& given) {   // every one at once: a review has one correction
        std::string out;
        for (const auto& id : ids)
            if (!given.contains(id)) out += (out.empty() ? "" : ", ") + id;
        return out;
    };
    std::set<std::string> answered;
    for (const auto& s : r.statements) answered.insert(s.id);
    if (const std::string none = unanswered(answered); !none.empty()) return std::unexpected("there is no STATEMENT line for " + none);
    if (wantScope) {
        std::set<std::string> scoped;
        for (const auto& a : r.scope) scoped.insert(a.id);
        if (const std::string none = unanswered(scoped); !none.empty()) return std::unexpected("there is no SCOPE line for " + none);
    }
    if (const std::string problem = reviewProblem(plan, item, r); !problem.empty()) return std::unexpected(problem);
    return r;
}

}  // namespace

static int llmReviewer(const std::vector<std::string>& args)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const fs::path dir = jobArg(args, "workflow-dir");
    const std::string itemId = jobArg(args, "item"), independence = jobArg(args, "independence", "other-engine"), scopeMode = jobArg(args, "scope", "off");
    const int attempt = std::atoi(jobArg(args, "attempt", "1").c_str()), panel = std::atoi(jobArg(args, "panel", "1").c_str());
    const int timeoutSec = std::atoi(jobArg(args, "timeout", "1700").c_str()), runCap = std::atoi(jobArg(args, "max-tokens", "0").c_str());
    constexpr int kReviewAnswer = 2500;   // what a review itself takes; its reasoning has the rest of the window (replyBudget)
    if (dir.empty() || itemId.empty() || attempt < 1 || (panel != 1 && panel != 2) || (independence != "other-engine" && independence != "fresh-context") ||
        (scopeMode != "off" && scopeMode != "echo" && scopeMode != "reviewed")) {
        std::println(stderr, "llm-reviewer: --workflow-dir, --item, --attempt and --engine are required; --independence is other-engine or fresh-context, --panel 1 or 2, --scope off, echo or reviewed");
        return 64;
    }
    auto engine = EngineProfile::parse(jobArg(args, "engine"));
    if (!engine) { std::println(stderr, "llm-reviewer: {}", engine.error()); return 64; }
    auto plan = Plan::fromJson(readArtefact(dir, artefact::plan, {}));
    if (!plan || !plan->find(itemId)) { std::println(stderr, "llm-reviewer: cannot load the plan or item"); return 1; }
    const WorkItem& item = *plan->find(itemId);
    const fs::path passDir = passDirectory(dir, itemId, attempt);
    if (!fs::exists(passDir / "out")) { std::println(stderr, "llm-reviewer: pass {} of '{}' has no output to review", attempt, itemId); return 1; }
    EngineProfile ep = *engine;
    ep.temperature = 0.2;
    const std::string part = "reviewer-" + std::to_string(panel);
    agent::ModelCalls calls(dir, "reviewer-" + itemId + "-a" + std::to_string(attempt) + "-p" + std::to_string(panel));
    const auto mayRead = agent::ContextScope::open(dir, &*plan, {agent::ContextRole::reviewer, itemId, attempt});
    std::vector<ChatMessage> convo = {{"system", renderPrompt("reviewer/system")}, {"user", reviewPrompt(dir, *plan, item, attempt, scopeMode, windowRoom(engine->contextTokens, 2), mayRead)}};
    constexpr int kTurns = 2;
    std::string lastError = "no reply";
    std::map<std::string, std::string> passFiles;
    for (const auto& name : files::filesUnder(passDir / "out")) passFiles[name] = slurp(passDir / "out" / name);
    std::set<std::string> asked;
    int readReplies = 0;
    for (int turn = 0; turn < kTurns; ++turn) {
        events::progress(turn, kTurns + 1, turn == 0 ? "waiting for the engine" : "repairing");
        const agent::ModelCall call{"call/" + itemId + "/a" + std::to_string(attempt) + "/" + part + "/t" + std::to_string(turn + readReplies), itemId + " review t" + std::to_string(turn),
                                    itemId, part, "reviewer", attempt, turn};
        const int limit = replyBudget(ep, convo, runCap, kReviewAnswer).tokens;
        const auto answered = calls.ask(ep, convo, call, limit, timeoutSec);
        auto review = answered ? readReply(answered->content, *plan, item, scopeMode == "reviewed" && latestScope(dir, itemId, attempt).has_value())
                            : std::expected<Review, std::string>{std::unexpected(answered.error())};
        // Half a review is none: the job is asked again, or the node is left unreviewed.
        const auto reply = review && verdictStands(answered->finishReason, review->verdict == "accept") ? answered : wholeReply(answered, limit);
        if (!reply) {
            std::println(stderr, "llm-reviewer: engine call failed: {}", reply.error());
            return 2;
        }
        // A reply of reads alone is answered and costs no turn while it asks for something new.
        if (const auto reads = parseReadRequests(reply->content); !reads.empty() && reply->content.find("VERDICT:") == std::string::npos) {
            std::string answer;
            bool fresh = false;
            for (const auto& read : reads) {
                answer += mayRead.find(read, passFiles, agent::projectReadRoom(ep.contextTokens, kReviewAnswer)).text;
                fresh = asked.insert(read.path + " " + read.symbol + " " + std::to_string(read.from) + "-" + std::to_string(read.to)).second || fresh;
            }
            if (fresh && readReplies < kMaxReadReplies) {
                ++readReplies;
                --turn;
                calls.verdict(call, "read request answered");
                convo.push_back({"assistant", reply->content});
                convo.push_back({"user", answer + "\nNow give your review."});
                continue;
            }
        }
        if (review) {
            review->node = itemId;
            review->pass = attempt;
            review->reviewer = "reviewer:" + engine->name;
            review->independence = independence;
            review->scripted = false;
            review->contractRev = item.rev;
            review->artefact = outputTreeId(passDir / "out");
            // The two reviewers of a panel may run at once: each writes as itself.
            if (const auto done = writeArtefact(dir, panel == 2 ? artefact::secondReview : artefact::review, {itemId, attempt}, toJson(*review), panel == 2 ? "reviewer-2" : "reviewer"); !done) {
                std::println(stderr, "llm-reviewer: {}", done.error());
                return 1;
            }
            calls.verdict(call, "accepted: " + review->verdict + " with " + std::to_string(review->findings.size()) + " finding(s)");
            if (!publishResult(reviewSummary(*review))) return 1;
            events::progress(kTurns, kTurns, "reviewed");
            std::println("reviewed '{}' pass {}: {} ({} finding(s), {})", itemId, attempt, review->verdict, review->findings.size(), independence);
            return 0;
        }
        lastError = review.error();
        if (calls.refused(call, {.kind = "review-refused", .reason = lastError, .reply = reply->content}) >= agent::kRefusalsToStop) {   // the same refusal twice running: asking again changes nothing
            calls.verdict(call, "rejected again for the same reason: " + lastError + "\n(not asked again)");
            break;
        }
        calls.verdict(call, "rejected: " + lastError + (turn + 1 < kTurns ? "\n(sent back for a correction)" : "\n(no corrections left)"));
        std::println("turn {} rejected: {}", turn, lastError);
        convo.push_back({"assistant", reply->content});
        convo.push_back({"user", renderPrompt("reviewer/rejected-retry", {{"error", lastError}})});
    }
    std::println("DECLINED: {}", lastError);
    return 3;
}

int runLlmReviewer(const std::vector<std::string>& args)
{
    return agent::providerBound([&] { return llmReviewer(args); });
}

}  // namespace sub0squad
