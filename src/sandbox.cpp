#include "sub0squad/base_product.hpp"
#include "sub0squad/design.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/sandbox.hpp"

#include "file_util.hpp"
#include "job_args.hpp"
#include "json_util.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/item_checks.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/node.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/run_artefacts.hpp"
#include "sub0squad/stance.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/proc.hpp"

#include <algorithm>
#include <chrono>
#include <print>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <thread>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

std::optional<Plan> loadPlan(const fs::path& dir, std::string& error)
{
    auto plan = Plan::fromJson(readArtefact(dir, artefact::plan, {}));
    if (!plan) { error = "cannot load plan.json: " + plan.error(); return std::nullopt; }
    return std::move(*plan);
}

/// The plan and the item a role job is about (`""`: the root, which has no item), or why it cannot be: the message is printed by the caller.
struct RoleTarget
{
    fs::path dir;
    std::string node;
    int pass = 1;
    std::optional<Plan> plan;
    const WorkItem* item = nullptr;   ///< into `plan`, which this struct owns and never moves again
    RoleTarget() = default;
    RoleTarget(const RoleTarget&) = delete;
    RoleTarget& operator=(const RoleTarget&) = delete;
};

/// Reads the arguments every role tool takes (`--workflow-dir`, `--item`, `--attempt`) and loads the plan. Returns the exit code to stop with, or -1 to go on.
int openRoleTarget(const char* tool, const std::vector<std::string>& args, bool rootAllowed, RoleTarget& target)
{
    target.dir = jobArg(args, "workflow-dir");
    target.node = jobArg(args, "item");
    target.pass = std::atoi(jobArg(args, "attempt", "1").c_str());
    if (target.dir.empty() || target.pass < 1) { std::println(stderr, "{}: --workflow-dir and --attempt (1 or more) are required", tool); return 64; }
    if (target.node.empty() && !rootAllowed) { std::println(stderr, "{}: --item is required", tool); return 64; }
    std::string error;
    target.plan = loadPlan(target.dir, error);
    if (!target.plan) { std::println(stderr, "{}: {}", tool, error); return 1; }
    if (!target.node.empty()) {
        target.item = target.plan->find(target.node);
        if (!target.item) { std::println(stderr, "{}: no item '{}' in the plan", tool, target.node); return 1; }
    }
    return -1;
}

bool oneOf(std::string_view v, std::initializer_list<std::string_view> allowed) { return std::ranges::find(allowed, v) != allowed.end(); }

bool writeRecord(const fs::path& file, const std::string& text) { return sub0platform::writeFileAtomic(file, text).has_value(); }

}  // namespace

std::expected<LoopScript, std::string> readLoopScript(const fs::path& workflowDir)
{
    const fs::path file = workflowDir / kLoopScriptFile;
    std::error_code ec;
    if (!fs::exists(file, ec)) return LoopScript{};
    auto script = loopScriptFromJson(sub0platform::readFileText(file));
    if (!script) return std::unexpected(std::string{kLoopScriptFile} + ": " + script.error());
    return std::move(*script);
}

fs::path passDirectory(const fs::path& workflowDir, std::string_view node, int pass)
{
    return WorkflowLayout{workflowDir}.passDir(node, pass);
}

std::string outputTreeId(const fs::path& outDir)
{
    std::vector<std::string> names;
    std::error_code ec;
    if (fs::exists(outDir, ec))
        for (const auto& e : fs::recursive_directory_iterator(outDir, ec))
            if (e.is_regular_file()) names.push_back(fs::relative(e.path(), outDir).generic_string());
    std::ranges::sort(names);
    std::string all;
    for (const auto& name : names) all += name + " " + sub0canvas::contentId(files::slurp(outDir / name)) + "\n";
    return sub0canvas::contentId(all);
}

std::optional<Scope> latestScope(const fs::path& workflowDir, std::string_view node, int pass)
{
    for (int n = pass; n >= 1; --n) {
        const std::string text = files::slurp(passDirectory(workflowDir, node, n) / "scope.json");
        if (text.empty()) continue;
        if (auto scope = scopeFromJson(text)) return std::move(*scope);
    }
    return std::nullopt;
}

bool publishResult(std::string_view json)
{
    const auto runDir = sub0platform::getEnvironment("SUB0SQUAD_RUN_DIR");
    if (!runDir || runDir->empty()) return true;
    return sub0platform::writeFileAtomic(fs::path{*runDir} / "result.json", std::string{json} + "\n").has_value();
}

// ---- planner --------------------------------------------------------------------------------------------------------
int runMockPlanner(const std::vector<std::string>& args)
{
    const std::string task = jobArg(args, "task"), file = jobArg(args, "plan"), out = jobArg(args, "out");
    if (task.empty() == file.empty() || out.empty()) { std::println(stderr, "mock-planner: --out and one of --task and --plan are required"); return 64; }
    events::progress(0, 1, "planning");
    const KitFixture* fixture = file.empty() ? findFixture(task) : nullptr;
    if (fixture || !file.empty()) {
        // The hand-written blueprint, or the plan in a file, stands in for a frontier architect: validated like any other plan.
        auto parsed = Plan::fromJson(fixture ? fixture->plan : sub0platform::readFileText(file));
        if (!parsed) { std::println(stderr, "mock-planner: the plan is refused: {}", parsed.error()); return 1; }
        events::metric("plan.items", static_cast<double>(parsed->items.size()));
        const fs::path plan{out};   // the workflow's plan: recorded in its run store, plan.json written from the record
        if (plan.filename() != artefact::plan.file) { std::println(stderr, "mock-planner: --out must name a workflow's {}, not {}", artefact::plan.file, out); return 64; }
        if (const auto written = writeArtefact(plan.parent_path(), artefact::plan, {}, parsed->toJson(), "mock-planner"); !written) { std::println(stderr, "mock-planner: {}", written.error()); return 1; }
        events::progress(1, 1, "planned");
        std::println("planned {} item(s) from {}", parsed->items.size(), fixture ? "the blueprint of " + task : file);
        return 0;
    }
    std::string known;
    for (const KitFixture& fixture : builtinFixtures()) known += (known.empty() ? "" : ", ") + fixture.name;
    std::println(stderr, "mock-planner: no blueprint for task '{}' (known: {})", task, known);
    return 3;
}

// ---- designer -------------------------------------------------------------------------------------------------------
int runMockDesigner(const std::vector<std::string>& args)
{
    const fs::path dir = jobArg(args, "workflow-dir"), file = jobArg(args, "design-file");
    if (dir.empty() || file.empty()) { std::println(stderr, "mock-designer: --workflow-dir and --design-file are required"); return 64; }
    const std::string text = sub0platform::readFileText(file);
    const auto design = projectDesign(text, {}, baseModules(dir));
    if (!design) { std::println(stderr, "mock-designer: {}", design.error()); return 1; }
    if (!keepArtefact(dir, artefact::design, {}, text, "mock-designer")) return 1;
    for (const auto& d : design->deficiencies) std::println("deficiency: {}", d);
    std::println("designed {} module(s)", design->modules.size());
    return 0;
}

// ---- agent ----------------------------------------------------------------------------------------------------------
int runMockAgent(const std::vector<std::string>& args)
{
    const fs::path dir = jobArg(args, "workflow-dir");
    const std::string itemId = jobArg(args, "item"), tier = jobArg(args, "tier", "local");
    const int attempt = std::atoi(jobArg(args, "attempt", "1").c_str());
    const int delayMs = std::atoi(jobArg(args, "delay-ms", "120").c_str());
    std::string error;
    auto plan = loadPlan(dir, error);
    if (!plan) { std::println(stderr, "mock-agent: {}", error); return 1; }
    const WorkItem* item = plan->find(itemId);
    if (!item) { std::println(stderr, "mock-agent: no item '{}' in the plan", itemId); return 1; }

    // Failure injection: "item" fails every local attempt, "item:N" the first N attempts; the frontier-stub tier is never broken.
    bool buggy = false;
    if (tier != "frontier-stub")
        for (const std::string& spec : jobArgAll(args, "inject")) {
            const auto colon = spec.find(':');
            const std::string name = spec.substr(0, colon);
            const int limit = colon == std::string::npos ? 1 << 30 : std::atoi(spec.c_str() + colon + 1);
            if (name == itemId && attempt <= limit) buggy = true;
        }
    // The loop script (loop-core.md section 5.5) says per node and pass what the author does, and which concerns it raises; what it does not name is as above.
    const auto script = readLoopScript(dir);
    if (!script) { std::println(stderr, "mock-agent: {}", script.error()); return 1; }
    const std::string* scripted = script->author(itemId, attempt);
    const bool same = scripted && *scripted == "same";
    if (scripted) buggy = *scripted == "bug" && tier != "frontier-stub";
    const fs::path previousOut = passDirectory(dir, itemId, attempt - 1) / "out";
    if (same && (attempt < 2 || !fs::exists(previousOut))) { std::println(stderr, "mock-agent: the script says 'same' for pass {} of '{}', which has no earlier output", attempt, itemId); return 1; }
    const std::string scopeMode = jobArg(args, "scope", "off");
    if (scopeMode != "off" && scopeMode != "echo" && scopeMode != "reviewed") { std::println(stderr, "mock-agent: --scope must be off, echo or reviewed"); return 64; }
    const KitFixture* fixture = mockFixture(plan->task, plan->kit);
    if (!fixture) { std::println(stderr, "mock-agent: the plan's kit '{}' has no mock deliverables", plan->kit); return 1; }
    const std::string bugFile = fixture->bugTarget(itemId);
    const fs::path attemptDir = passDirectory(dir, itemId, attempt);
    const fs::path out = attemptDir / "out";
    std::error_code ec;
    fs::remove_all(out, ec);
    fs::create_directories(out, ec);

    double tokensIn = 200.0 + static_cast<double>(item->goal.size()) / 4.0, tokensOut = 0;
    events::metric("tokens.in", tokensIn);
    long done = 0;
    const long total = static_cast<long>(item->files.size());
    events::progress(0, total, "writing");
    // A test that must find an author job running holds it here while the named file exists, however fast the machine is (the daemon's job timeout bounds it).
    if (const char* hold = std::getenv("SUB0SQUAD_TEST_AUTHOR_HOLD"))
        while (fs::exists(hold, ec)) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    for (const auto& f : item->files) {
        std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
        const bool useBug = buggy && f == bugFile;
        std::string text = same ? files::slurp(previousOut / f) : fixture->file(f, useBug);
        if (text.empty()) { std::println(stderr, "mock-agent: no template for '{}' (or its defect no longer matches)", f); return 1; }
        if (!sub0platform::writeFileAtomic(out / f, text)) { std::println(stderr, "mock-agent: cannot write {}", f); return 1; }
        tokensOut += static_cast<double>(text.size()) / 4.0;
        events::metric("tokens.out", tokensOut);
        events::progress(++done, total, "writing");
        std::println("wrote {} ({} bytes){}", f, text.size(), useBug ? " [injected defect]" : same ? " [as in the pass before]" : "");
    }
    json::Writer w;
    w.beginObject().kv("item", itemId).kv("tier", tier).kv("attempt", attempt).kvBool("injectedDefect", buggy || (same && files::slurp(passDirectory(dir, itemId, attempt - 1) / "agent.json").contains("\"injectedDefect\":true")));
    if (scripted) w.kv("scripted", *scripted);
    w.endObject();
    (void)sub0platform::writeFileAtomic(attemptDir / "agent.json", w.take());   // a note for the reader, not the deliverable
    if (const auto* concerns = script->concern(itemId, attempt)) {   // the scripted author objects as a model does: recorded with the pass, and the job's result
        std::vector<Concern> raised;
        for (const auto& c : *concerns) raised.push_back({c.kind, c.text});
        (void)withdrawArtefact(dir, artefact::concerns, {itemId, attempt}, "worker", "the pass is run again");
        (void)recordConcerns(dir, itemId, attempt, itemId, 0, raised);
        publishConcerns(raised);
    }
    if (scopeMode != "off") {   // asked for once per contract revision: this author reads each statement as it is written
        const auto before = latestScope(dir, itemId, attempt - 1);
        if (!before || before->contractRev != item->rev) {
            Scope scope;
            scope.node = itemId;
            scope.contractRev = item->rev;
            const auto ids = statementIds(*item);
            for (std::size_t i = 0; i < ids.size(); ++i) scope.statements.emplace_back(ids[i], item->card.acceptance[i]);
            if (!writeRecord(attemptDir / "scope.json", toJson(scope))) { std::println(stderr, "mock-agent: cannot write scope.json"); return 1; }
        }
    }
    {   // a mock still reports the metrics the harness KPIs use: all of it is deliverable work, the card is the only input
        double cardTokens = 0;
        cardTokens += static_cast<double>(item->card.estimatedTokens());
        events::metric("tokens.system", 0);
        events::metric("tokens.card", cardTokens);
        events::metric("tokens.feedback", 0);
        events::metric("tokens.work", tokensOut);
        events::metric("tokens.waste", 0);
        events::metric("harness.bytes", static_cast<double>(ItemChecks{dir, *plan, itemId}.scaffoldBytes()));
    }
    return 0;
}

// ---- reviewer and arbitrator -----------------------------------------------------------------------------------------
int runMockReviewer(const std::vector<std::string>& args)
{
    RoleTarget t;
    if (const int rc = openRoleTarget("mock-reviewer", args, false, t); rc >= 0) return rc;
    const int panel = std::atoi(jobArg(args, "panel", "1").c_str());
    if (panel != 1 && panel != 2) { std::println(stderr, "mock-reviewer: --panel must be 1 or 2"); return 64; }
    const auto script = readLoopScript(t.dir);
    if (!script) { std::println(stderr, "mock-reviewer: {}", script.error()); return 1; }
    events::progress(0, 1, "reviewing");
    const Review* scripted = panel == 2 ? script->secondReview(t.node, t.pass) : script->review(t.node, t.pass);
    Review review;
    if (scripted) review = *scripted;
    else review.independence = jobArg(args, "independence", "other-engine");
    if (review.independence != "other-engine" && review.independence != "fresh-context" && review.independence != "mechanical") {
        std::println(stderr, "mock-reviewer: --independence must be other-engine, fresh-context or mechanical");
        return 64;
    }
    review.node = t.node;
    review.pass = t.pass;
    review.reviewer = "reviewer:mock";
    review.scripted = true;
    review.contractRev = t.item->rev;
    const fs::path passDir = passDirectory(t.dir, t.node, t.pass);
    review.artefact = outputTreeId(passDir / "out");
    if (const std::string problem = reviewProblem(*t.plan, *t.item, review); !problem.empty()) { std::println(stderr, "mock-reviewer: {}", problem); return 1; }
    if (const auto done = writeArtefact(t.dir, panel == 2 ? artefact::secondReview : artefact::review, {t.node, t.pass}, toJson(review), panel == 2 ? "reviewer-2" : "reviewer"); !done) {
        std::println(stderr, "mock-reviewer: {}", done.error());
        return 1;
    }
    if (!publishResult(reviewSummary(review))) return 1;
    events::progress(1, 1, "reviewed");
    std::println("reviewed '{}' pass {}: {} ({} finding(s), {})", t.node, t.pass, review.verdict, review.findings.size(), review.independence);
    return 0;
}

int runMockArbitrator(const std::vector<std::string>& args)
{
    RoleTarget t;
    if (const int rc = openRoleTarget("mock-arbitrator", args, true, t); rc >= 0) return rc;
    const std::string question = jobArg(args, "question");
    if (!oneOf(question, {"conflict", "dispute", "converged", "oscillation", "ceiling", "child-failed"})) {
        std::println(stderr, "mock-arbitrator: --question must be conflict, dispute, converged, oscillation, ceiling or child-failed");
        return 64;
    }
    const auto script = readLoopScript(t.dir);
    if (!script) { std::println(stderr, "mock-arbitrator: {}", script.error()); return 1; }
    events::progress(0, 1, "arbitrating");
    Arbitration arbitration;
    if (const Arbitration* scripted = script->arbitration(t.node, t.pass)) arbitration = *scripted;
    else { arbitration.decision = "fail"; arbitration.reasons = {"(mock arbitrator) no arbitration is scripted for this node and pass"}; }
    arbitration.node = t.node;
    arbitration.pass = t.pass;
    arbitration.question = question;
    if (const auto done = writeArtefact(t.dir, artefact::arbitration, {t.node, t.pass}, toJson(arbitration), "architect"); !done) { std::println(stderr, "mock-arbitrator: {}", done.error()); return 1; }
    if (!publishResult(arbitrationSummary(arbitration))) return 1;
    events::progress(1, 1, "arbitrated");
    std::println("arbitrated '{}' pass {} ({}): {}", t.node.empty() ? "root" : t.node, t.pass, question, arbitration.decision);
    return 0;
}

/// `mend-apply` (sandbox.hpp): the `silence-unused` mend, applied by the harness with no model. It reads only the attempt before it and writes the next one.
int runMendApply(const std::vector<std::string>& args)
{
    const fs::path dir = jobArg(args, "workflow-dir");
    const std::string itemId = jobArg(args, "item"), action = jobArg(args, "action"), file = jobArg(args, "file"), symbol = jobArg(args, "symbol");
    const int attempt = std::atoi(jobArg(args, "attempt", "0").c_str()), line = std::atoi(jobArg(args, "line", "0").c_str()), column = std::atoi(jobArg(args, "column", "0").c_str());
    if (dir.empty() || itemId.empty() || attempt < 2 || file.empty() || std::filesystem::path{file}.has_root_path() || file.find("..") != std::string::npos) { std::println(stderr, "mend-apply: --workflow-dir D --item I --attempt N (2 or more) --action A --file F --line L --column C --symbol S"); return 64; }
    if (action != "silence-unused") { std::println(stderr, "mend-apply: '{}' is not an action the harness applies without a model (silence-unused is)", action); return 64; }
    const fs::path itemDir = WorkflowLayout{dir}.nodeDir(itemId), before = itemDir / WorkflowLayout::passDirName(attempt - 1), now = itemDir / WorkflowLayout::passDirName(attempt);
    const std::string text = files::slurp(before / "out" / file);
    if (text.empty()) { std::println(stderr, "mend-apply: attempt {} left no {}", attempt - 1, file); return 1; }
    const auto mended = silenceUnused(text, file, line, column, symbol);
    if (!mended) { std::println(stderr, "mend-apply: `{}` is not declared at {}:{} in a way the harness can mark unused", symbol, file, line); return 1; }
    std::error_code ec;
    fs::remove_all(now / "out", ec);
    fs::create_directories(now / "out", ec);
    fs::copy(before / "out", now / "out", fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);   // everything the attempt before wrote is kept
    if (ec || !files::writeFile(now / "out" / file, *mended)) { std::println(stderr, "mend-apply: cannot write attempt {}", attempt); return 1; }
    if (fs::exists(before / "fork.json")) fs::copy_file(before / "fork.json", now / "fork.json", fs::copy_options::overwrite_existing, ec);   // a later fork attempt resumes from here as from the attempt before
    (void)files::writeFile(now / "mend.txt", "silence-unused: `" + symbol + "` at " + file + ":" + std::to_string(line) + " marked [[maybe_unused]] by the harness; nothing else was changed\n");
    std::println("mend silence-unused: `{}` at {}:{} marked [[maybe_unused]]", symbol, file, line);
    return 0;
}

}  // namespace sub0squad
