// Shared parts of the model-driven workers (docs/architecture/components.md cleanup step 4): the fixed system block, the work card, the numbered draft view and the
// parser of whole-file replies. The attempt loop is in llm_agent.cpp, the canvas loop in canvas_agent.cpp, forked sessions in fork_agent.cpp.
#include "job_args.hpp"
#include "agent_impl.hpp"
#include "sub0squad/gate_records.hpp"
#include "sub0squad/base_product.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/briefing.hpp"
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

// An earlier draft as the worker sees it: every line numbered (so an edit can name lines), whole when it fits, else FOLDED: signatures and structure visible,
// long function bodies collapsed to one line that names the folded range, the regions around the lines the gate named left open (src/outline.cpp). The worker
// asks for folded lines with a READ request. Never cut off in the middle of code: a worker cannot edit what it cannot see.
std::string draftView(const std::string& path, const std::string& text, const std::string& gate, std::size_t budget, FoldEchoes* echoes)
{
    std::vector<int> focus;
    static const std::regex ref(R"([\w./+-]+\.[a-z]+:(\d+))");
    for (std::sregex_iterator it(gate.begin(), gate.end(), ref), end; it != end; ++it) focus.push_back(std::atoi((*it)[1].str().c_str()));
    // A failing test names no line, only itself (`FAIL 13 - trailing_operator_throws`): its definition in this file is a focus too, so a tester sees the
    // tests it must correct (tier 0 write-tests).
    static const std::regex failing(R"(FAIL \d+ - (\w+))");
    for (std::sregex_iterator it(gate.begin(), gate.end(), failing), end; it != end; ++it) {
        const std::string name = (*it)[1].str();
        for (const std::string& def : {"TEST(" + name + ")", "def " + name + "("}) {
            const auto at = text.find(def);
            // The line after the definition's own: inside its body, not also "just past the end" of the test before it.
            if (at != std::string::npos) { focus.push_back(2 + static_cast<int>(std::count(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(at), '\n'))); break; }
        }
    }
    // Whole when it fits; else every body folded, the functions holding a focus line open (the nearest to the failure first) while the budget allows.
    FoldSpec spec{FoldLevel::full, {}};
    FoldView view = foldText(path, text, spec);
    if (foldViewCost(view) > budget) {
        spec.level = FoldLevel::declarations;
        spec.autoExpandBodyLines = 2;   // a body of one or two lines is cheaper shown than folded
        view = foldText(path, text, spec);
        for (const int line : focus) {
            FoldSpec wider = spec;
            const int lines[] = {line};
            for (auto& request : openAtLines(path, text, lines)) wider.requests.push_back(std::move(request));
            FoldView shown = foldText(path, text, wider);
            if (foldViewCost(shown) > budget) continue;
            spec = std::move(wider);
            view = std::move(shown);
        }
        view.rows.push_back({FoldRowKind::request,
                             "(folded regions hide their lines: ask for them with  === READ: <path> LINES a-b ===  or  === READ: <path> SYMBOL name ===  )"});
    }
    if (echoes) collectFoldEchoes(view, *echoes);
    return renderFoldView(view);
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

const std::string& editSyntax()
{
    static const std::string text = renderPrompt("worker/edit-syntax");
    return text;
}

// The work card as the worker reads it: the task, the files, the context, the contract, the acceptance list, the provided tests of accepted dependencies
// (whole, or by name with the `index` treatment) and the notes. Counts the tests it showed.
std::string buildCard(const fs::path& dir, const Plan& plan, const WorkItem& itemRef, const std::string& itemId, const std::string& treatment, long& testCount)
{
    const WorkItem* item = &itemRef;
    std::ostringstream card;
    card << "Task: " << item->goal << "\nFiles to write: ";
    for (std::size_t i = 0; i < item->files.size(); ++i) card << (i ? ", " : "") << item->files[i];
    card << "\n\nContext: " << item->card.context << "\n\nContract:\n" << item->card.contract << "\n";
    if (!item->card.acceptance.empty()) { card << "\nAcceptance:\n"; for (const auto& x : item->card.acceptance) card << "- " << x << "\n"; }
    if (!item->card.examples.empty()) { card << "\nWorked examples (facts the contract commits to: the tests and the code must both agree with them; if a test or an example looks wrong, say so):\n"; for (const auto& x : item->card.examples) card << "- " << x << "\n"; }
    // The contracts of the developer items this one is built on: the program must know how the library reports an error (the first full clean-slate run: the
    // engine returns NaN for invalid input, the app's card only said "return 1 on error", and no attempt of the app passed its error test).
    for (const auto& depId : item->deps)
        if (const WorkItem* dep = plan.find(depId); dep && writesCode(workOf(*dep)) && !dep->card.contract.empty() && writesCode(workOf(*item)))
            card << "\nYou build on '" << dep->id << "' (files " << (dep->files.empty() ? std::string{} : dep->files[0]) << "). What it promises, which you rely on:\n" << dep->card.contract << "\n";
    for (const auto& inc : item->card.include) {
        std::string content;
        for (const auto& dep : plan.dependencyClosure(itemId)) { const fs::path f = WorkflowLayout{dir}.acceptedDir(dep) / inc; if (fs::exists(f)) { content = slurp(f); break; } }
        if (content.empty())   // a file of the plan's own scaffold (the project's header) or a test its author gave: shown as it was planned
            for (const auto* list : {&plan.scaffold, &plan.given, &plan.base})
                for (const auto& f : *list) if (content.empty() && f.path == inc) content = f.content;
        if (content.empty()) continue;
        const std::string allNames = testNames(content);
        testCount += std::count(allNames.begin(), allNames.end(), '\n');
        const std::string names = treatment == "index" ? allNames : std::string{};
        if (!names.empty()) card << "\nThe provided tests in " << inc << " are named as follows (the file itself is not shown; implement the contract so tests with these names pass):\n" << names;
        else card << "\nProvided file " << inc << ":\n=== FILE: " << inc << " ===\n" << clip(content, 7000) << "\n=== END FILE ===\n";
    }
    if (!item->card.notes.empty()) { card << "\nNotes:\n"; for (const auto& x : item->card.notes) card << "- " << x << "\n"; }
    if (const std::string said = slurp(WorkflowLayout{dir}.nodeDir(itemId) / "owner-requirements.txt"); !said.empty())
        card << "\nThe owner requires, over the contract above:\n" << said;
    return card.str();
}

namespace {
std::string planCard(const WorkItem& item)
{
    std::ostringstream card;
    card << "# " << item.id << ": " << item.title << "\n\nFiles: ";
    for (std::size_t i = 0; i < item.files.size(); ++i) card << (i ? ", " : "") << item.files[i];
    card << "\n\n## Contract\n" << item.card.contract << "\n";
    if (!item.card.acceptance.empty()) { card << "\n## Acceptance\n"; for (const auto& line : item.card.acceptance) card << "- " << line << "\n"; }
    if (!item.card.examples.empty()) { card << "\n## Worked examples\n"; for (const auto& line : item.card.examples) card << "- " << line << "\n"; }
    return card.str();
}
}  // namespace

std::map<std::string, ProjectFile> projectFiles(const std::map<std::string, std::string>& starting, const Plan& plan, const fs::path& dir, const std::string& forItem)
{
    std::map<std::string, ProjectFile> files;
    for (const auto& [path, text] : starting) files[path] = {text, "the project's starting file"};
    std::set<std::string> built = plan.dependencyClosure(forItem);
    built.insert(forItem);
    for (const auto& [path, file] : acceptedFiles(plan, dir)) {
        if (!plan.find(forItem) || built.contains(file.item)) {
            files[path] = {slurp(file.source), "accepted from " + file.item};
            continue;
        }
        // Accepted, but not part of this item's build (its gate never sees it): its names only, so nothing is written against its insides.
        std::string names;
        for (const auto& signature : publicSignatures(slurp(file.source))) names += signature + "\n";
        files[path] = {names.empty() ? std::string{"(it declares no function)\n"} : names, "accepted from " + file.item + ", which is not built with you: its functions only"};
    }
    // The plan beside the code, read only (canvas-view-adoption.md step 6): what every item promises, by the same READ that reads a file.
    for (const auto& item : plan.items) files["@plan/" + item.id + ".md"] = {planCard(item), "the plan's card for " + item.id};
    return files;
}

std::size_t projectReadRoom(int contextTokens, int maxTokens)
{
    // As many characters as the window has tokens left over after the reply: about a third of what is free, so a read never crowds out the work.
    return static_cast<std::size_t>(std::max(6000, contextTokens - maxTokens));
}

std::string answerProjectRead(const ReadRequest& request, const std::map<std::string, ProjectFile>& project, std::size_t room, bool& found)
{
    const std::string path = request.path.starts_with("./") ? request.path.substr(2) : request.path;
    const auto file = project.find(path);
    found = file != project.end();
    if (!found) {
        std::string names;
        for (const auto& entry : project) names += (names.empty() ? "" : ", ") + entry.first;
        return "=== " + request.path + ": no such file in the project ===\nThe project's files: " + names + "\n";
    }
    std::string answer = "=== " + path + ": read only, " + file->second.origin + " ===\n";
    if (request.from == 0 && request.symbol.empty()) return answer + draftView(path, file->second.text, "", room) + "\n";
    ReadRequest asked = request;
    asked.path = path;
    return answer + answerRead(asked, file->second.text);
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

void recordRefusalInStore(RunStoreWriter* writer, const fs::path& storeDir,
                          const std::string& document, const std::string& part, const std::string& section,
                          int attempt, int turn, const std::string& kind, const std::string& reason,
                          const std::string& attemptedText, const std::string& path)
{
    (void)document;
    if (!writer) return;
    const std::string bodyId = attemptedText.empty() ? std::string{} : storeBody(storeDir, attemptedText);
    const std::string key = "refusal/" + part + (section.empty() ? "" : "/" + section) +
                            "/a" + std::to_string(attempt) + "/t" + std::to_string(turn) + "/" + kind;
    json::Writer w;
    w.beginObject().kv("part", part).kv("attempt", attempt).kv("turn", turn).kv("kind", kind).kv("reason", reason);
    if (!section.empty()) w.kv("section", section);
    if (!path.empty()) w.kv("path", path);
    if (!bodyId.empty()) w.kv("attemptedTextId", bodyId);
    w.endObject();

    sub0canvas::ItemInput item;
    item.item = {"control", 0, "refused-edit",
                 part + (section.empty() ? "" : "/" + section) + ": " + kind,
                 reason, {}, key};
    if (!path.empty()) item.item.anchors.push_back({{}, path, 0, sub0canvas::Anchor::Confidence::none, 0, 0, 0});
    item.data = w.take();
    (void)writer->putItem("control", "squad-agent", item);
    recordActivityTouch(writer, "harness", "squad-harness", "harness", part, section, attempt, key,
                        "refused", "refused", path, "", 0, 0, path.empty() ? part : "", reason);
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


std::string takeDispute(const fs::path& dir, const std::string& itemId, int attempt)
{
    const fs::path itemDir = WorkflowLayout{dir}.nodeDir(itemId), file = itemDir / "dispute.txt";
    std::error_code ec;
    if (!fs::exists(file, ec)) return {};
    std::string text = clip(slurp(file), 1500);
    fs::rename(file, itemDir / ("dispute-used-" + std::to_string(attempt) + ".txt"), ec);
    return text;
}

std::string reviewFindingsFor(const fs::path& dir, const std::string& itemId, int attempt)
{
    const std::string guidance = slurp(WorkflowLayout{dir}.passDir(itemId, attempt - 1) / "repair-guidance.txt");
    std::string feedback = guidance.empty() ? std::string{} : "Adaptive repair review guidance:\n" + guidance;
    for (int n = attempt - 1; n >= 1; --n) {
        const std::string text = slurp(WorkflowLayout{dir}.passDir(itemId, n) / "review.json");
        if (text.empty()) continue;
        const auto review = reviewFromJson(text);
        const std::string findings = review ? findingsGuidance(*review) : std::string{};
        if (!findings.empty()) feedback += (feedback.empty() ? "" : "\n") + findings;
        break;
    }
    return feedback;
}

}  // namespace sub0squad::agent
