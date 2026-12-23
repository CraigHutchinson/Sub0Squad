#include "sub0squad/validator.hpp"

#include "sub0squad/canvas.hpp"
#include "sub0canvas/canvas.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/event_channel.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/paths.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/prompts.hpp"
#include "sub0squad/run_store.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/test_report.hpp"
#include "agent_impl.hpp"
#include "file_util.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace sub0squad {

namespace {

namespace fs = std::filesystem;
using std::chrono::milliseconds;
using std::chrono::seconds;

[[nodiscard]] std::string arg(const std::vector<std::string>& a, const std::string& key, const std::string& d = {})
{
    for (std::size_t i = 0; i + 1 < a.size(); ++i)
        if (a[i] == "--" + key) return a[i + 1];
    return d;
}

[[nodiscard]] bool safeRelPath(const std::string& rel)
{
    if (rel.empty() || rel.front() == '/' || rel.front() == '\\' || rel.find("..") != std::string::npos) return false;
    return true;
}

struct ParsedFile
{
    std::string path;
    std::string content;
};

[[nodiscard]] std::vector<ParsedFile> extractFileBlocks(const std::string& text)
{
    std::vector<ParsedFile> out;
    std::size_t pos = 0;
    const std::string startMark = "=== FILE: ";
    const std::string endMark = "=== END FILE ===";
    while ((pos = text.find(startMark, pos)) != std::string::npos) {
        const std::size_t nameStart = pos + startMark.size();
        const std::size_t headerEnd = text.find(" ===", nameStart);
        if (headerEnd == std::string::npos) break;
        std::string path = text.substr(nameStart, headerEnd - nameStart);
        while (!path.empty() && (path.front() == ' ' || path.front() == '\t')) path.erase(0, 1);
        while (!path.empty() && (path.back() == ' ' || path.back() == '\t' || path.back() == '\r')) path.pop_back();
        std::size_t bodyStart = headerEnd + 4;
        if (bodyStart < text.size() && text[bodyStart] == '\r') ++bodyStart;
        if (bodyStart < text.size() && text[bodyStart] == '\n') ++bodyStart;
        const std::size_t bodyEnd = text.find(endMark, bodyStart);
        if (bodyEnd == std::string::npos) break;
        std::string body = text.substr(bodyStart, bodyEnd - bodyStart);
        if (safeRelPath(path)) out.push_back({std::move(path), std::move(body)});
        pos = bodyEnd + endMark.size();
    }
    return out;
}

[[nodiscard]] std::string answerCanvasReads(const std::string& reply, const fs::path& project, std::set<std::string>& seenReads)
{
    std::ostringstream out;
    std::istringstream in(reply);
    int answered = 0;
    std::error_code ec;
    for (std::string line; std::getline(in, line);) {
        if (!line.starts_with("=== READ: ")) continue;
        // The prompt offers LINES, SYMBOL and a bare path; only line ranges are read here, so anything else is shown from the top, and said so: never dropped.
        std::string path = line.substr(10);
        if (const auto close = path.find(" ==="); close != std::string::npos) path.erase(close);
        const std::size_t linesPos = path.find(" LINES "), symbolPos = path.find(" SYMBOL ");
        const std::string range = linesPos == std::string::npos ? std::string{} : path.substr(linesPos + 7);
        path.erase(std::min({linesPos, symbolPos, path.size()}));
        while (!path.empty() && path.back() == ' ') path.pop_back();
        if (!safeRelPath(path) || !fs::exists(project / path, ec)) {
            if (seenReads.insert("missing:" + path).second) out << "=== READ RESULT: " << path << ": no such file ===\n\n";
            continue;
        }
        int from = 1, to = 241;
        if (!range.empty() && std::sscanf(range.c_str(), "%d-%d", &from, &to) != 2) { from = 1; to = 241; }
        from = std::max(1, from);
        to = std::min(from + 240, std::max(from, to));
        const std::string key = std::format("{}:{}-{}", path, from, to);
        if (!seenReads.insert(key).second) continue;
        const std::string body = files::slurp(project / path);
        std::istringstream fIn(body);
        out << "=== READ RESULT: " << path << " LINES " << from << "-" << to << " ===\n";
        int ln = 0;
        for (std::string fl; std::getline(fIn, fl);) {
            ++ln;
            if (ln >= from && ln <= to) out << std::format("{:4d}| {}\n", ln, fl);
        }
        out << "=== END READ ===\n\n";
        if (++answered >= 12) break;
    }
    return out.str();
}

/// Select only L1 unit test files potentially affected by the edited source files (for fast intermediate ratchet checks).
[[nodiscard]] std::vector<std::string> selectAffectedL1(const std::vector<std::string>& l1List, const std::vector<ParsedFile>& edits, const fs::path& project)
{
    std::vector<std::string> editedNames;
    for (const auto& e : edits) {
        if (e.path == "index.html" || e.path == "project-checks.json") return l1List;
        const fs::path p(e.path);
        editedNames.push_back(p.filename().string());
        editedNames.push_back(p.stem().string());
    }
    std::vector<std::string> affected;
    for (const auto& t : l1List) {
        const std::string tStem = fs::path(t).stem().string();
        bool hit = false;
        for (const auto& name : editedNames) {
            if (!name.empty() && tStem.find(name) != std::string::npos) { hit = true; break; }
        }
        if (!hit) {
            const std::string body = files::slurp(project / t);
            for (const auto& name : editedNames) {
                if (name.size() >= 4 && body.find(name) != std::string::npos) { hit = true; break; }
            }
        }
        if (hit) affected.push_back(t);
    }
    return affected.empty() ? l1List : affected;
}

[[nodiscard]] std::vector<std::string> listTests(const fs::path& project, const std::string& suffix)
{
    std::vector<std::string> out;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(project, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const std::string rel = fs::relative(it->path(), project, ec).generic_string();
        if (rel.starts_with(".s0q/") || rel.starts_with("node_modules/")) continue;
        if (!suffix.empty() && rel.ends_with(suffix)) out.push_back(rel);
    }
    std::ranges::sort(out);
    return out;
}

[[nodiscard]] std::map<std::string, std::string> readProductSources(const fs::path& project, const std::string& testSuffix)
{
    std::map<std::string, std::string> out;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(project, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const std::string rel = fs::relative(it->path(), project, ec).generic_string();
        if (rel.starts_with(".s0q/") || rel.starts_with("node_modules/") || rel.starts_with("vendor/") || rel == "standalone.html" || rel == "drive.png") continue;
        if (rel.starts_with("tests/helpers/") || (!testSuffix.empty() && rel.ends_with(testSuffix))) continue;
        const std::string ext = it->path().extension().string();
        if (ext == ".js" || ext == ".mjs" || ext == ".html" || ext == ".css" || ext == ".py" || ext == ".cpp" || ext == ".hpp" || ext == ".h" || ext == ".c") {
            out[rel] = files::slurp(it->path());
        }
    }
    return out;
}

/// Every text file of the product a repair reply may name (the unit tests too, so a refusal says which file it was).
[[nodiscard]] std::map<std::string, std::string> readRepairFiles(const fs::path& project)
{
    std::map<std::string, std::string> out;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(project, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string rel = fs::relative(it->path(), project, ec).generic_string();
        if (rel.starts_with(".") || rel.starts_with("node_modules") || rel.starts_with("vendor")) continue;
        if (it->is_regular_file(ec) && it->file_size(ec) <= 1024 * 1024 && it->path().extension() != ".png") out[rel] = files::slurp(it->path());
    }
    return out;
}

/// Prioritize files mentioned in diagnostics/drive output plus entry/orchestration/UI/rendering modules so the most relevant sources always fit within budget.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> prioritizedSources(const std::map<std::string, std::string>& sources, const std::string& hint)
{
    auto score = [&](const std::string& path) {
        int s = 0;
        const std::string base = fs::path(path).filename().string();
        if (!hint.empty() && (hint.find(path) != std::string::npos || hint.find(base) != std::string::npos)) s += 100;
        if (path == "index.html" || base.find("orchestrator") != std::string::npos || base.find("main") != std::string::npos) s += 50;
        if (base.find("renderer") != std::string::npos || base.find("menu") != std::string::npos || base.find("hud") != std::string::npos ||
            base.find("core") != std::string::npos || base.find("state") != std::string::npos || base.find("camera") != std::string::npos ||
            base.find("scene") != std::string::npos || base.find("shader") != std::string::npos)
            s += 25;
        return s;
    };
    std::vector<std::pair<std::string, std::string>> ordered(sources.begin(), sources.end());
    std::stable_sort(ordered.begin(), ordered.end(), [&](const auto& a, const auto& b) { return score(a.first) > score(b.first); });
    return ordered;
}

/// Fold a source file using Sub0Canvas's tree-sitter skeleton/draftView so untouched modules stay compact and focused modules zoom in on error sites.
[[nodiscard]] std::string canvasFoldFile(const std::string& path, const std::string& body, const std::string& focus, std::size_t budget)
{
    if (body.size() <= budget) return body;
    return agent::draftView(path, body, focus, budget);
}

[[nodiscard]] bool isZoomedSource(const std::string& path, const std::string& body, const std::string& focus)
{
    if (body.size() <= 4000) return true;
    const std::string base = fs::path(path).filename().string();
    if (!focus.empty() && (focus.find(path) != std::string::npos || focus.find(base) != std::string::npos)) return true;
    return path == "index.html" || base == "app-game.js" || base == "app-renderer.js" ||
           base.find("orchestrator") != std::string::npos || base == "main.js" || base == "app.js";
}

/// Extract compact exported symbol/function signatures via Sub0Canvas folding for files omitted due to prompt budget.
[[nodiscard]] std::string extractExportSignatures(const std::string& body, const std::string& path = "module.js")
{
    return agent::draftView(path, body, "", 1600);
}

[[nodiscard]] std::string formatFailureSummary(const RunReport& report)
{
    std::ostringstream os;
    os << report.leafFailed() << " of " << report.leafCount() << " tests failed";
    if (!report.complete) os << " (incomplete run)";
    os << "\n";
    for (const auto& e : report.loadErrors) os << "- LOAD ERROR: " << e.file << ": " << e.message << "\n";
    for (const auto& e : report.buildErrors) os << "- BUILD ERROR: " << e.file << ": " << e.message << "\n";
    int shown = 0;
    for (const auto* t : report.leaves()) {
        if (t->outcome != TestOutcome::failed) continue;
        if (++shown > 25) break;
        os << "- FAIL: " << t->name;
        if (!t->file.empty()) os << " (" << t->file << (t->line > 0 ? ":" + std::to_string(t->line) : std::string{}) << ")";
        if (!t->message.empty()) os << "\n  " << t->message;
        os << "\n";
    }
    if (shown == 0 && !report.note.empty()) {
        os << report.note.substr(0, std::min<std::size_t>(report.note.size(), 2500)) << "\n";
    }
    return os.str();
}

[[nodiscard]] std::vector<std::string> checkDriveDefects(const std::string& driven)
{
    std::vector<std::string> defects;
    if (driven.empty() || driven.find("drive: not checked:") != std::string::npos) return defects;
    if (const auto pos = driven.find("drive: errors: "); pos != std::string::npos) {
        const int errs = std::atoi(driven.c_str() + pos + 15);
        if (errs > 0) defects.push_back(std::format("{} runtime browser error(s)", errs));
    }
    const bool hasProjectChecks = driven.find("\ncheck ") != std::string::npos || driven.starts_with("check ");
    if (driven.find("WARNING: low-resolution") != std::string::npos)
        defects.push_back("visible <canvas> rendered at low backing-buffer resolution relative to CSS layout");
    if (!hasProjectChecks && driven.find("WARNING: canvas obscured") != std::string::npos)
        defects.push_back("visible <canvas> remains obscured by an interactive overlay after clicking start/mode buttons");
    if (driven.find("WARNING: canvas blank/monochrome") != std::string::npos)
        defects.push_back("visible <canvas> rendered blank/monochrome (no multi-colour scene geometry)");
    if (const auto pos = driven.find("WARNING: unreachable/dead modules: "); pos != std::string::npos) {
        const auto eol = driven.find('\n', pos);
        defects.push_back(driven.substr(pos, eol == std::string::npos ? std::string::npos : eol - pos));
    }
    {
        std::istringstream din(driven);
        for (std::string line; std::getline(din, line);) {
            if (line.starts_with("check ") && line.find(": FAIL") != std::string::npos)
                defects.push_back("project check failed: " + line);
            if (line.starts_with("measured major: "))
                defects.push_back(line);
        }
    }
    const bool anyChanged = driven.find(": changed") != std::string::npos;
    const bool anyNeverChanged = driven.find(": never changed") != std::string::npos;
    const bool domUnchanged = driven.find("domChanged: false") != std::string::npos;
    if (anyNeverChanged && !anyChanged && domUnchanged)
        defects.push_back("interactive page remained completely static (no post-start canvas pixel change and no DOM text change after driving buttons/keys)");
    return defects;
}

[[nodiscard]] std::vector<std::pair<std::string, std::string>> collectDriveImages(const fs::path& project)
{
    std::vector<std::pair<std::string, std::string>> out;
    std::error_code ec;
    const auto addPng = [&](const fs::path& p) {
        if (!fs::is_regular_file(p, ec)) return;
        const std::string uri = encodeImageDataUri(p);
        if (!uri.empty()) out.emplace_back(p.filename().string(), uri);
    };
    addPng(project / "drive.png");
    std::vector<fs::path> extras;
    for (fs::directory_iterator it(project, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string fn = it->path().filename().string();
        if (fn.starts_with("drive-") && fn.ends_with(".png")) extras.push_back(it->path());
    }
    std::ranges::sort(extras);
    for (std::size_t i = 0; i < extras.size() && out.size() < 4; ++i) addPng(extras[i]);
    return out;
}

struct VisualReviewOutcome
{
    bool ran = false;
    bool passed = true;
    int severityScore = 0;   // blocking = 3, major = 1 so visual progress (blocking -> major -> pass) ratchets forward
    std::string findings;
    std::string raw;
};

}  // namespace

RepairEdits applyRepairReply(const std::string& reply, const std::map<std::string, std::string>& files, const std::set<std::string>& protectedFiles)
{
    RepairEdits out;
    const sub0canvas::CanvasReply parsed = sub0canvas::parseCanvasReply(reply, {}, files);
    if (!parsed.error.empty()) {
        out.hasEdits = true;
        out.problems.push_back(parsed.error);
        return out;
    }
    out.hasEdits = parsed.hasEdits();
    if (!out.hasEdits) return out;
    sub0canvas::Canvas canvas;
    std::set<std::string> allowed;
    for (const auto& [path, text] : files) {
        canvas.addFile(path, text);
        if (!protectedFiles.contains(path)) allowed.insert(path);
    }
    for (const auto& [path, text] : parsed.wholeFiles)
        if (safeRelPath(path) && !protectedFiles.contains(path)) allowed.insert(path);   // a new file is written whole
    const auto applied = sub0canvas::applyReply(canvas, parsed, {allowed, "validator", true});
    if (!applied) {
        out.problems.push_back(applied.error());
        return out;
    }
    out.problems = applied->skipped;
    for (const auto& [path, text] : canvas.files()) {
        const auto before = files.find(path);
        if (before != files.end() && before->second == text) continue;
        // A wrong check is corrected, never emptied: a repair that leaves a check file with less to fail is refused.
        if (isCheckFile(path) && before != files.end() && checkCount(text) < checkCount(before->second)) {
            out.problems.push_back(path + ": refused, it removes assertions or expectations; correct the wrong value and keep every check");
            continue;
        }
        out.changed.emplace(path, text);
    }
    return out;
}

bool isCheckFile(const std::string& path)
{
    return path == "project-checks.json" || std::filesystem::path(path).filename().string().starts_with("sys-");
}

std::size_t checkCount(std::string_view text)
{
    // What a check file holds that can fail: assertions in a test file, expectations in a project-checks file.
    static constexpr std::string_view kMarks[] = {"assert", "expect(", "CHECK", "REQUIRE", "test(", "\"domTextContains\"", "\"mustShow\"", "\"mustHide\"", "\"canvas", "\"maxErrors\""};
    std::size_t n = 0;
    for (const std::string_view mark : kMarks)
        for (auto at = text.find(mark); at != std::string_view::npos; at = text.find(mark, at + mark.size())) ++n;
    return n;
}

std::string visualFindingSeverity(const std::string& line)
{
    const auto first = line.find('|');
    if (first == std::string::npos) return {};
    const auto second = line.find('|', first + 1);
    std::string field = line.substr(first + 1, second == std::string::npos ? std::string::npos : second - first - 1);
    const auto from = field.find_first_not_of(" \t\r`*<>");
    if (from == std::string::npos) return {};
    field = field.substr(from, field.find_last_not_of(" \t\r`*<>") - from + 1);
    for (auto& c : field) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return field == "blocking" || field == "major" || field == "minor" ? field : std::string{};
}

int runLlmValidator(const std::vector<std::string>& args)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const fs::path dir = arg(args, "workflow-dir");
    const std::string request = arg(args, "request");
    if (dir.empty() || request.empty()) {
        std::fprintf(stderr, "llm-validate: --workflow-dir and --request are required\n");
        return 64;
    }
    auto engine = EngineProfile::parse(arg(args, "engine"));
    if (!engine) {
        std::fprintf(stderr, "llm-validate: %s\n", engine.error().c_str());
        return 64;
    }
    const int validationRounds = std::max(0, std::atoi(arg(args, "validation-rounds", "2").c_str()));
    const int repairAttempts = std::max(1, std::atoi(arg(args, "repair-attempts", "3").c_str()));
    const int maxTokens = std::atoi(arg(args, "max-tokens", "0").c_str()) > 0 ? std::atoi(arg(args, "max-tokens", "0").c_str()) : 12000;
    const int timeoutSec = std::atoi(arg(args, "timeout", "1800").c_str());
    const bool driveStrict = arg(args, "drive-strict", "1") == "1";

    if (validationRounds == 0) {
        std::printf("llm-validate: validation-rounds=0, skipped\n");
        return 0;
    }

    const fs::path project = WorkflowLayout{dir}.productDir();
    std::error_code ec;
    if (!fs::exists(project, ec)) {
        std::fprintf(stderr, "llm-validate: %s does not exist (run kit:integrate first)\n", project.string().c_str());
        return 1;
    }

    const std::string planText = files::slurp(dir / "plan.json");
    const auto plan = Plan::fromJson(planText);
    if (!plan) {
        std::fprintf(stderr, "llm-validate: cannot load plan.json: %s\n", plan.error().c_str());
        return 1;
    }
    const KitManifest kit = builtinKit(plan->kit);
    const IRunner* runner = findRunner(kit.runner);
    if (!runner) {
        std::fprintf(stderr, "llm-validate: no runner registered for '%s'\n", kit.runner.c_str());
        return 1;
    }

    const fs::path storeDir = dir / "store";
    const std::string docName = dir.filename().string();
    auto runStore = std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(storeDir, "validator"), docName, "validator");

    struct Spent
    {
        long in = 0, out = 0;
        ~Spent()
        {
            events::metric("tokens.in", static_cast<double>(in));
            events::metric("tokens.out", static_cast<double>(out));
        }
    } spent;

    // Record L1 unit tests before validation begins: these are strictly protected from modification (exclude any prior sys-* validation tests).
    std::vector<std::string> l1List;
    for (const auto& t : listTests(project, kit.testSuffix))
        if (t.find("sys-") == std::string::npos) l1List.push_back(t);
    const std::set<std::string> l1Tests(l1List.begin(), l1List.end());

    const auto runSuite = [&](const std::vector<std::string>& tests) -> RunReport {
        RunRequest req;
        req.kit = &kit;
        req.ws.root = project;
        req.tests = tests;
        req.deadline = Deadline{seconds{300}};
        req.perStep = seconds{180};
        req.perTest = seconds{45};
        req.perCheck = seconds{30};
        req.network = false;
        return runner->run(req);
    };

    const std::string vision = files::slurp(dir / "design-vision.md");
    const std::string brief = files::slurp(dir / "design-brief.md");
    std::string driveText = files::slurp(dir / "drive.txt");

    std::ostringstream reportMd;
    reportMd << "# Post-Build Integration & System Validation Report\n\n";
    reportMd << "- Kit: `" << kit.id.str() << "`\n";
    reportMd << "- Protected L1 unit test files: " << l1Tests.size() << "\n";
    reportMd << "- Validation rounds configured: " << validationRounds << " (max " << repairAttempts << " repair attempts/round)\n\n";

    int calls = 0;
    int unresolvedCount = 0;
    std::vector<std::string> sysTestsCreated;

    const auto refreshDrive = [&]() {
        // Remove stale per-journey screenshots so visual review only inspects screenshots from this drive run.
        for (fs::directory_iterator it(project, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string fn = it->path().filename().string();
            if (fn.starts_with("drive-") && fn.ends_with(".png")) fs::remove(it->path(), ec);
        }
        RunRequest dReq;
        dReq.kit = &kit;
        dReq.ws.root = project;
        dReq.tests = l1List;
        dReq.deadline = Deadline{seconds{240}};
        dReq.perStep = seconds{150};
        dReq.perTest = seconds{45};
        dReq.perCheck = seconds{30};
        dReq.network = false;
        dReq.drive = true;
        const Delivery done = runner->deliver(dReq);
        if (!done.driven.empty()) {
            driveText = done.driven;
            files::writeFile(dir / "drive.txt", driveText);
        }
        return done;
    };

    const auto runVisualReview = [&](const std::string& tag) -> VisualReviewOutcome {
        VisualReviewOutcome out;
        const auto imgs = collectDriveImages(project);
        if (imgs.empty()) return out;
        std::ostringstream vu;
        vu << "# Request\n" << request << "\n\n";
        if (!vision.empty()) vu << "# Design Vision\n" << fitText(vision, 8000) << "\n\n";
        const std::string pcText = files::slurp(project / "project-checks.json");
        if (!pcText.empty()) vu << "# Project Checks & Visual Rubric (project-checks.json)\n" << fitText(pcText, 8000) << "\n\n";
        if (!driveText.empty()) vu << "# Browser Drive Telemetry (drive.txt)\n" << driveText << "\n\n";
        vu << "# Attached Screenshots (in order)\n";
        std::vector<std::string> uris;
        for (const auto& [fn, uri] : imgs) {
            vu << "- " << fn << "\n";
            uris.push_back(uri);
        }
        ++calls;
        const std::vector<ChatMessage> msgs{
            {"system", renderPrompt("validator/visual-review-system")},
            {"user", vu.str(), uris},
        };
        const std::string vKey = "call/validator/visual/" + tag;
        auto vFeed = std::make_unique<LiveFeedWriter>(storeDir, vKey, "visual reviewer " + tag, "control/" + vKey, 2048);
        const auto reply = chatCompleteMessages(*engine, msgs, 2048, std::min(timeoutSec, 180), vFeed->deltaSink());
        vFeed->finish(docName, "control", vKey, reply ? reply->promptTokens + reply->completionTokens : 0);
        if (!reply) {
            std::fprintf(stderr, "llm-validate: visual review (%s) skipped: %s\n", tag.c_str(), reply.error().c_str());
            return out;
        }
        out.ran = true;
        out.raw = reply->content;
        spent.in += reply->promptTokens;
        spent.out += reply->completionTokens;
        agent::recordTurnInStore(runStore.get(), storeDir,
                                 {docName, "visual-reviewer", tag, "", "reviewer", 1, calls, *engine, engine->seed,
                                  agent::formatMessagesForStore(msgs), *reply, reply->finishReason, ""});
        bool verdictFail = false;
        bool hasMajorOrBlocking = false;
        std::ostringstream fOut;
        std::istringstream in(reply->content);
        for (std::string line; std::getline(in, line);) {
            const auto b = line.find_first_not_of(" \t`*-");
            if (b == std::string::npos) continue;
            line.erase(0, b);
            if (line.starts_with("VISUAL_VERDICT:")) {
                if (line.find("fail") != std::string::npos) verdictFail = true;
            } else if (line.starts_with("VISUAL_FINDING")) {
                fOut << "- " << line << "\n";
                const std::string severity = visualFindingSeverity(line);
                if (severity == "blocking") { hasMajorOrBlocking = true; out.severityScore += 3; }
                else if (severity == "major") { hasMajorOrBlocking = true; out.severityScore += 1; }
            }
        }
        out.findings = fOut.str();
        out.passed = !(verdictFail || hasMajorOrBlocking);
        if (!out.passed && out.severityScore == 0) out.severityScore = 1;
        if (runStore && !out.passed) {
            const std::string vik = "issues/visual-" + tag;
            sub0canvas::ItemInput iss;
            iss.item = {"issues", 0, "visual-defect", "Visual review failure (" + tag + ")", out.findings.substr(0, 400), {}, vik};
            iss.data = std::format("{{\"tag\":\"{}\",\"verdict\":\"fail\"}}", tag);
            (void)runStore->putItem("issues", "visual-reviewer", iss);
            (void)runStore->setState(vik, sub0canvas::ItemState::open, "visual-reviewer", "visual review found blocking/major defects");
        }
        return out;
    };

    // The checks are model-written too: before the product is touched, a failing check is judged against the brief, on its own and with reasoning.
    const auto correctChecks = [&](int round, const std::string& failures) -> std::vector<std::string> {
        std::ostringstream u;
        u << "# Request\n" << request << "\n\n";
        if (!brief.empty()) u << "# Design Brief (what the product must do)\n" << fitText(brief, 24000) << "\n\n";
        u << "# Validation Checks\n";
        for (const auto& t : listTests(project, kit.testSuffix))
            if (!l1Tests.contains(t)) u << "=== FILE: " << t << " ===\n" << files::slurp(project / t) << "\n=== END FILE ===\n\n";
        const std::string checks = files::slurp(project / "project-checks.json");
        if (!checks.empty()) u << "=== FILE: project-checks.json ===\n" << checks << "\n=== END FILE ===\n\n";
        u << "# Failures\n" << failures << "\n";

        EngineProfile judge = *engine;
        judge.thinking = true;
        ++calls;
        const std::vector<ChatMessage> msgs{{"system", renderPrompt("validator/check-system")}, {"user", u.str()}};
        const std::string key = std::format("call/validator/checks/r{}", round);
        auto feed = std::make_unique<LiveFeedWriter>(storeDir, key, std::format("validator checks r{}", round), "control/" + key, maxTokens);
        const auto reply = chatCompleteMessages(judge, msgs, maxTokens, timeoutSec, feed->deltaSink());
        feed->finish(docName, "control", key, reply ? reply->promptTokens + reply->completionTokens : 0);
        if (!reply) {
            std::fprintf(stderr, "llm-validate: check judge r%d: %s\n", round, reply.error().c_str());
            return {};
        }
        spent.in += reply->promptTokens;
        spent.out += reply->completionTokens;
        agent::recordTurnInStore(runStore.get(), storeDir,
                                 {docName, "validator", std::format("checks-r{}", round), "", "validator", 1, calls, *engine, engine->seed,
                                  agent::formatMessagesForStore(msgs), *reply, reply->finishReason, ""});

        std::vector<std::string> corrected;
        for (const auto& [path, content] : applyRepairReply(reply->content, readRepairFiles(project), l1Tests).changed) {
            if (!isCheckFile(path)) continue;
            files::writeFile(project / path, content);
            if (path == "project-checks.json") files::writeFile(dir / path, content);
            corrected.push_back(path);
        }
        return corrected;
    };

    int idleRounds = 0;   // unresolved rounds in a row that improved nothing
    for (int round = 1; round <= validationRounds; ++round) {
        events::progress(round - 1, validationRounds + 1, std::format("integration/system test audit (round {})", round));
        const auto sources = readProductSources(project, kit.testSuffix);
        const auto allTestsNow = listTests(project, kit.testSuffix);

        // If project-checks.json and sys-* tests already exist and existing drive/visual checks already have defects,
        // repair those known defects first before authoring additional tests that could add noise.
        const bool hasExistingSys = listTests(project, kit.testSuffix).size() > l1List.size();
        const bool hasExistingChecks = fs::exists(project / "project-checks.json", ec);
        bool skipAuditThisRound = false;
        if (hasExistingSys && hasExistingChecks) {
            const auto preDefects = driveStrict ? checkDriveDefects(driveText) : std::vector<std::string>{};
            const VisualReviewOutcome preVis = runVisualReview(std::format("r{}-pre", round));
            if (!preDefects.empty() || !preVis.passed) skipAuditThisRound = true;
        }

        std::vector<std::string> roundNewTests;
        bool updatedProjectChecks = false;
        bool convergedAudit = false;
        if (!skipAuditThisRound) {
            const auto orderedSources = prioritizedSources(sources, driveText);
            std::expected<ChatResult, std::string> auditReply = std::unexpected(std::string{"not run"});
            constexpr std::size_t kAuditBudgets[3] = {120000, 80000, 50000};
            for (int netTry = 0; netTry < 3; ++netTry) {
                if (netTry > 0) std::this_thread::sleep_for(seconds{3 * netTry});
                std::ostringstream auditUser;
                auditUser << "# Request\n" << request << "\n\n";
                auditUser << "# Kit\n" << kit.id.str() << " (testSuffix: " << kit.testSuffix << ")\n" << kit.brief << "\n\n";
                if (!vision.empty()) auditUser << "# Feature Vision\n" << fitText(vision, 24000) << "\n\n";
                if (!brief.empty()) auditUser << "# Design Brief\n" << fitText(brief, 24000) << "\n\n";
                if (!driveText.empty()) auditUser << "# Browser Drive Report (drive.txt)\n" << driveText << "\n\n";
                auditUser << "# Existing Test Files\n";
                for (const auto& t : allTestsNow) auditUser << "- " << t << "\n";
                auditUser << "\n# Assembled Product Sources\n";
                std::size_t budget = kAuditBudgets[netTry];
                for (const auto& [path, body] : orderedSources) {
                    if (body.size() <= budget) {
                        auditUser << "=== FILE: " << path << " ===\n" << body << "\n=== END FILE ===\n\n";
                        budget -= body.size();
                    } else {
                        auditUser << "=== FILE EXPORTS (body omitted, " << body.size() << " bytes): " << path << " ===\n"
                                  << extractExportSignatures(body) << "=== END EXPORTS ===\n\n";
                    }
                }
                auditUser << "# Validation Round " << round << "\n";
                ++calls;
                const std::vector<ChatMessage> auditMsgs{{"system", renderPrompt("validator/test-audit-system")}, {"user", auditUser.str()}};
                const std::string auditKey = std::format("call/validator/audit/r{}", round);
                auto feed = std::make_unique<LiveFeedWriter>(storeDir, auditKey, std::format("validator audit r{}", round), "control/" + auditKey, maxTokens);
                auditReply = chatCompleteMessages(*engine, auditMsgs, maxTokens, timeoutSec, feed->deltaSink());
                feed->finish(docName, "control", auditKey, auditReply ? auditReply->promptTokens + auditReply->completionTokens : 0);
                if (auditReply) {
                    spent.in += auditReply->promptTokens;
                    spent.out += auditReply->completionTokens;
                    agent::recordTurnInStore(runStore.get(), storeDir,
                                             {docName, "validator", std::format("audit-r{}", round), "", "validator", 1, calls, *engine, engine->seed,
                                              agent::formatMessagesForStore(auditMsgs), *auditReply, auditReply->finishReason, ""});
                    break;
                }
            }
            if (!auditReply) {
                std::fprintf(stderr, "llm-validate: audit round %d: %s\n", round, auditReply.error().c_str());
                return 2;
            }

            if (runStore) {
                const std::string bodyId = storeBody(storeDir, auditReply->content + "\n");
                sub0canvas::ItemInput in;
                in.item = {"planning", 0, std::format("validation-audit-r{}", round), std::format("Integration/system test audit (round {})", round),
                           "validation-report.md", {}, std::format("planning/validation-audit@r{}", round)};
                in.data = std::format("{{\"kind\":\"validation-audit\",\"round\":{},\"bodyId\":\"{}\",\"bytes\":{}}}", round, bodyId, auditReply->content.size());
                (void)runStore->putItem("planning", "validator", in);
            }

            convergedAudit = (round > 1 && auditReply->content.find("CONVERGED") == 0);
            const auto blocks = convergedAudit ? std::vector<ParsedFile>{} : extractFileBlocks(auditReply->content);
            for (const auto& b : blocks) {
                if (l1Tests.contains(b.path)) continue;   // never overwrite L1 unit tests
                if (b.path == "project-checks.json") {
                    files::writeFile(project / "project-checks.json", b.content);
                    files::writeFile(dir / "project-checks.json", b.content);
                    updatedProjectChecks = true;
                    if (runStore) {
                        const std::string bodyId = storeBody(storeDir, b.content);
                        sub0canvas::ItemInput in;
                        in.item = {"planning", 0, "project-checks", std::format("project-checks (rev {})", round), "project-checks.json", {}, std::format("planning/project-checks@r{}", round)};
                        in.data = std::format("{{\"kind\":\"project-checks\",\"revision\":{},\"bodyId\":\"{}\",\"bytes\":{}}}", round, bodyId, b.content.size());
                        (void)runStore->putItem("planning", "validator", in);
                    }
                    continue;
                }
                if (!kit.testSuffix.empty() && !b.path.ends_with(kit.testSuffix)) continue;
                if (b.path.find("sys-") == std::string::npos) continue;
                files::writeFile(project / b.path, b.content);
                roundNewTests.push_back(b.path);
                if (std::ranges::find(sysTestsCreated, b.path) == sysTestsCreated.end()) sysTestsCreated.push_back(b.path);
            }
        }

        if (updatedProjectChecks) (void)refreshDrive();

        RunReport rep = runSuite(listTests(project, kit.testSuffix));
        const auto clean = [](const RunReport& r) { return r.complete && r.leafFailed() == 0 && r.loadErrors.empty() && r.buildErrors.empty() && r.leafCount() > 0; };
        auto initDriveDefects = driveStrict ? checkDriveDefects(driveText) : std::vector<std::string>{};
        std::vector<std::string> correctedChecks;
        if (!clean(rep) || !initDriveDefects.empty()) {
            std::string failures = formatFailureSummary(rep);
            for (const auto& defect : initDriveDefects) failures += "- " + defect + "\n";
            if (!driveText.empty()) failures += "\n# Browser Drive Report\n" + driveText;
            correctedChecks = correctChecks(round, failures);
            if (!correctedChecks.empty()) {
                (void)refreshDrive();
                rep = runSuite(listTests(project, kit.testSuffix));
                initDriveDefects = driveStrict ? checkDriveDefects(driveText) : std::vector<std::string>{};
            }
        }
        const bool testsPassedInitial = clean(rep);
        VisualReviewOutcome visInit = runVisualReview(std::format("r{}-init", round));
        const bool passedInitial = testsPassedInitial && initDriveDefects.empty() && visInit.passed;

        if (convergedAudit && passedInitial) {
            reportMd << "## Round " << round << "\n- Status: **CONVERGED** (tests, scriptable UI checks, and visual review all PASS).\n\n";
            break;
        }
        if (roundNewTests.empty() && !updatedProjectChecks && passedInitial) {
            reportMd << "## Round " << round << "\n- Status: No new `sys-*` tests or `project-checks.json` authored (all checks PASS).\n\n";
            continue;
        }
        reportMd << "## Round " << round << "\n";
        for (const auto& path : correctedChecks) reportMd << "- Corrected a check that disagreed with the brief: `" << path << "`\n";
        if (updatedProjectChecks) reportMd << "- Updated `project-checks.json` (scriptable UI journeys & visual rubric)\n";
        if (!roundNewTests.empty()) {
            reportMd << "- Authored tests: ";
            for (std::size_t i = 0; i < roundNewTests.size(); ++i) reportMd << (i ? ", " : "") << "`" << roundNewTests[i] << "`";
            reportMd << "\n";
        }
        reportMd << "- Initial run: " << (testsPassedInitial ? "PASS" : "FAIL") << " (" << rep.leafCount() << " tests, " << rep.leafFailed() << " failed)";
        if (!initDriveDefects.empty()) reportMd << "; drive defects: " << initDriveDefects.size();
        if (visInit.ran) reportMd << "; visual review: " << (visInit.passed ? "PASS" : "FAIL");
        reportMd << "\n";
        if (visInit.ran && !visInit.findings.empty()) reportMd << visInit.findings;

        if (passedInitial) {
            reportMd << "\n";
            continue;
        }

        // Open a Canvas issue for the integration/system/visual failures found in this round.
        const std::string issueKey = std::format("issues/val-r{}", round);
        std::string lastSummary = formatFailureSummary(rep);
        if (!initDriveDefects.empty()) {
            lastSummary += "\nDrive defects:\n";
            for (const auto& dd : initDriveDefects) lastSummary += "- " + dd + "\n";
        }
        if (visInit.ran && !visInit.passed && !visInit.findings.empty()) {
            lastSummary += "\nVisual review findings:\n" + visInit.findings;
        }
        if (runStore) {
            sub0canvas::ItemInput iss;
            iss.item = {"issues", 0, std::format("val-r{}", round), std::format("Integration/system validation failure (round {})", round),
                        "validation-report.md", {}, issueKey};
            iss.data = std::format("{{\"round\":{},\"failed\":{},\"tests\":{},\"driveDefects\":{},\"visualPass\":{}}}",
                                   round, rep.leafFailed(), rep.leafCount(), initDriveDefects.size(), visInit.passed ? "true" : "false");
            (void)runStore->putItem("issues", "validator", iss);
            (void)runStore->setState(issueKey, sub0canvas::ItemState::open, "validator", "integration/system/visual validation failure");
        }

        bool fixed = false;
        std::string extraNote;
        // Keep a clean pre-round snapshot and a best-progress ratchet so L1-safe partial fixes are preserved across rounds.
        const auto preRoundSources = readProductSources(project, kit.testSuffix);
        auto bestSources = preRoundSources;
        const int initialFailed = rep.leafFailed() + static_cast<int>(rep.loadErrors.size() + rep.buildErrors.size() + initDriveDefects.size()) + visInit.severityScore;
        int bestFailed = initialFailed;
        std::string zoomedReads;
        std::set<std::string> seenReads;
        int readRoundsUsed = 0;
        for (int attempt = 1; attempt <= repairAttempts && !fixed; ++attempt) {
            events::progress(round - 1, validationRounds + 1, std::format("repairing integration/visual defects (round {}, attempt {})", round, attempt));
            const auto curSources = readProductSources(project, kit.testSuffix);
            const std::string focus = driveText + "\n" + lastSummary + "\n" + extraNote;
            const auto curImgs = collectDriveImages(project);
            std::vector<std::string> repImageUris;
            if (!curImgs.empty()) repImageUris.push_back(curImgs.front().second);   // attach primary drive.png so repair engineer sees current visual state
            std::expected<ChatResult, std::string> repReply = std::unexpected(std::string{"not run"});
            constexpr std::size_t kRepairBudgets[3] = {90000, 60000, 36000};
            for (int netTry = 0; netTry < 3; ++netTry) {
                if (netTry > 0) std::this_thread::sleep_for(seconds{3 * netTry});
                std::ostringstream repUser;
                // Cache-friendly layout: stable prefix FIRST (Request + deterministic alphabetical Sub0Canvas folded project view + test files),
                // volatile diagnostics LAST (project checks, drive report, failing tests, visual findings, attempt note) so KV cache hits across retries.
                repUser << "# Request\n" << request << "\n\n";
                if (!brief.empty()) repUser << "# Design Brief (what the product must do)\n" << fitText(brief, 24000) << "\n\n";
                repUser << "# Product Source Files (Sub0Canvas Folded View)\n";
                std::size_t rBudget = kRepairBudgets[netTry];
                for (const auto& [path, body] : curSources) {
                    const bool zoomed = isZoomedSource(path, body, focus);
                    const std::size_t fileBudget = zoomed ? std::min<std::size_t>(rBudget, 24000) : std::min<std::size_t>(rBudget, 1600);
                    if (fileBudget >= 600) {
                        const std::string view = canvasFoldFile(path, body, zoomed ? focus : std::string{}, fileBudget);
                        repUser << "=== FILE: " << path << (view.size() < body.size() ? " (Sub0Canvas folded)" : "") << " ===\n"
                                << view << (view.empty() || view.back() == '\n' ? "" : "\n") << "=== END FILE ===\n\n";
                        rBudget = (view.size() < rBudget) ? (rBudget - view.size()) : 0;
                    } else {
                        repUser << "=== FILE EXPORTS (folded, " << body.size() << " bytes): " << path << " ===\n"
                                << extractExportSignatures(body, path) << "\n=== END EXPORTS ===\n\n";
                    }
                }
                repUser << "# Validation Test Files\n";
                for (const auto& t : listTests(project, kit.testSuffix)) {
                    if (l1Tests.contains(t)) continue;
                    repUser << "=== FILE: " << t << " ===\n" << files::slurp(project / t) << "\n=== END FILE ===\n\n";
                }
                const std::string pcText = files::slurp(project / "project-checks.json");
                if (!pcText.empty()) repUser << "# Project Checks (project-checks.json)\n" << pcText << "\n\n";
                if (!driveText.empty()) repUser << "# Browser Drive Report (drive.txt)\n" << driveText << "\n\n";
                repUser << "# Failing Tests, Drive & Visual Findings\n" << lastSummary << "\n";
                if (!zoomedReads.empty()) repUser << "# Zoomed-In Source Lines (from your READ requests)\n" << zoomedReads << "\n";
                if (!extraNote.empty()) repUser << "# Previous Attempt Note\n" << extraNote << "\n\n";
                ++calls;
                // Drop attached screenshot on final retry in case a text-only model rejects image_url.
                const std::vector<std::string> tryImgs = (netTry < 2) ? repImageUris : std::vector<std::string>{};
                const std::vector<ChatMessage> repMsgs{{"system", renderPrompt("validator/repair-system")}, {"user", repUser.str(), tryImgs}};
                const std::string repKey = std::format("call/validator/repair/r{}-a{}", round, attempt);
                auto rFeed = std::make_unique<LiveFeedWriter>(storeDir, repKey, std::format("validator repair r{} a{}", round, attempt), "control/" + repKey, maxTokens);
                repReply = chatCompleteMessages(*engine, repMsgs, maxTokens, timeoutSec, rFeed->deltaSink());
                rFeed->finish(docName, "control", repKey, repReply ? repReply->promptTokens + repReply->completionTokens : 0);
                if (repReply) {
                    spent.in += repReply->promptTokens;
                    spent.out += repReply->completionTokens;
                    agent::recordTurnInStore(runStore.get(), storeDir,
                                             {docName, "validator", std::format("repair-r{}-a{}", round, attempt), "", "validator", attempt, calls, *engine, engine->seed,
                                              agent::formatMessagesForStore(repMsgs), *repReply, repReply->finishReason, ""});
                    break;
                }
            }
            if (!repReply) {
                std::fprintf(stderr, "llm-validate: repair r%d a%d: %s\n", round, attempt, repReply.error().c_str());
                for (const auto& [path, body] : bestSources) files::writeFile(project / path, body);
                return 2;
            }

            const RepairEdits repair = applyRepairReply(repReply->content, readRepairFiles(project), l1Tests);
            if (!repair.hasEdits) {
                const std::string readAns = answerCanvasReads(repReply->content, project, seenReads);
                if (!readAns.empty() && readRoundsUsed < 2) {
                    ++readRoundsUsed;
                    zoomedReads += readAns;
                    if (zoomedReads.size() > 32000) zoomedReads.erase(0, zoomedReads.size() - 32000);
                    extraNote = (readRoundsUsed >= 2)
                        ? "Your requested source lines are shown above under 'Zoomed-In Source Lines'. Reads are now closed for this round — reply with surgical === EDIT: <path> === patches now."
                        : "Your requested source lines are shown above under 'Zoomed-In Source Lines'. Now reply with surgical === EDIT: <path> === patches to fix the root causes.";
                    --attempt;   // READ zoom-in does not burn a repair attempt
                    continue;
                }
                extraNote = "Reply contained no === EDIT: ... === or === FILE: ... === blocks (requested lines were already shown above or read budget is exhausted; reply with edits now).";
                continue;
            }

            // Snapshot modified files so we can roll back cleanly on L1 regression or patch mismatch.
            std::map<std::string, std::optional<std::string>> snapshot;
            std::vector<ParsedFile> acceptedEdits;
            for (const auto& [path, content] : repair.changed) acceptedEdits.push_back({path, content});
            if (acceptedEdits.empty()) {
                extraNote = repair.problems.empty() ? "No valid file edits provided." : "Edits failed to apply:\n";
                for (const auto& problem : repair.problems) extraNote += "- " + problem + "\n";
                continue;
            }
            for (const auto& e : acceptedEdits) {
                const fs::path target = project / e.path;
                if (!snapshot.contains(e.path))
                    snapshot[e.path] = fs::exists(target, ec) ? std::optional<std::string>{files::slurp(target)} : std::nullopt;
                files::writeFile(target, e.content);
                if (e.path == "project-checks.json") {
                    files::writeFile(dir / "project-checks.json", e.content);
                    if (runStore) {
                        sub0canvas::ItemInput in;
                        in.item = {"planning", 0, "project-checks", "Scriptable UI journey checks", "project-checks.json", {}, "planning/project-checks"};
                        in.data = e.content;
                        (void)runStore->putItem("planning", "validator", in);
                    }
                }
            }

            // Fast scoped L1 ratchet: run only L1 test files affected by the edited modules first (full L1 verified before accepting `fixed`).
            const auto affectedL1 = selectAffectedL1(l1List, acceptedEdits, project);
            const RunReport l1Rep = runSuite(affectedL1);
            if (!l1Rep.complete || l1Rep.leafFailed() > 0 || !l1Rep.loadErrors.empty() || !l1Rep.buildErrors.empty()) {
                for (const auto& [path, prev] : snapshot) {
                    if (prev) files::writeFile(project / path, *prev);
                    else fs::remove(project / path, ec);
                }
                extraNote = "Rolled back: edit regressed protected L1 unit tests:\n" + formatFailureSummary(l1Rep);
                continue;
            }

            // Run only L2/L3 integration & system tests (avoid re-running all 22 L1 files twice per attempt!).
            std::vector<std::string> l2l3List;
            for (const auto& t : listTests(project, kit.testSuffix)) {
                if (!l1Tests.contains(t)) l2l3List.push_back(t);
            }
            const RunReport fullRep = l2l3List.empty() ? l1Rep : runSuite(l2l3List);
            lastSummary = formatFailureSummary(fullRep);
            extraNote.clear();
            bool testsClean = fullRep.complete && fullRep.leafFailed() == 0 && fullRep.loadErrors.empty() && fullRep.buildErrors.empty() && fullRep.leafCount() > 0;
            // Before declaring testsClean, verify the full L1 suite if we only ran a scoped subset above.
            if (testsClean && affectedL1.size() < l1List.size()) {
                const RunReport fullL1Rep = runSuite(l1List);
                if (!fullL1Rep.complete || fullL1Rep.leafFailed() > 0 || !fullL1Rep.loadErrors.empty() || !fullL1Rep.buildErrors.empty()) {
                    for (const auto& [path, prev] : snapshot) {
                        if (prev) files::writeFile(project / path, *prev);
                        else fs::remove(project / path, ec);
                    }
                    extraNote = "Rolled back: edit regressed full L1 unit suite:\n" + formatFailureSummary(fullL1Rep);
                    continue;
                }
            }
            std::vector<std::string> curDriveDefects = initDriveDefects;
            VisualReviewOutcome curVis = visInit;
            if (testsClean || !initDriveDefects.empty() || !visInit.passed) {
                (void)refreshDrive();
                curDriveDefects = driveStrict ? checkDriveDefects(driveText) : std::vector<std::string>{};
                if (curDriveDefects.empty() || testsClean) curVis = runVisualReview(std::format("r{}-a{}", round, attempt));
                if (!curDriveDefects.empty()) {
                    lastSummary += "\nDrive defects:\n";
                    for (const auto& dd : curDriveDefects) lastSummary += "- " + dd + "\n";
                }
                if (curVis.ran && !curVis.passed && !curVis.findings.empty()) {
                    lastSummary += "\nVisual review findings:\n" + curVis.findings;
                }
            }
            const int curFailed = fullRep.leafFailed() + static_cast<int>(fullRep.loadErrors.size() + fullRep.buildErrors.size() + curDriveDefects.size()) + curVis.severityScore;
            if (fullRep.leafCount() > 0 && fullRep.loadErrors.empty() && fullRep.buildErrors.empty() && curFailed < bestFailed) {
                bestFailed = curFailed;
                bestSources = readProductSources(project, kit.testSuffix);
            }
            if (testsClean && curDriveDefects.empty() && curVis.passed) {
                fixed = true;
                unresolvedCount = 0;   // full suite + scriptable drive + visual review are 100% green
                reportMd << "- Repaired on attempt " << attempt << " (" << fullRep.leafCount() << " total tests passing, 0 failed, drive + visual review PASS).\n\n";
                if (runStore) {
                    (void)runStore->setState(issueKey, sub0canvas::ItemState::verified, "validator",
                                             std::format("resolved on attempt {} ({} tests passing, visual PASS)", attempt, fullRep.leafCount()));
                }
            }
        }

        if (!fixed) {
            for (const auto& [path, body] : bestSources) files::writeFile(project / path, body);
            ++unresolvedCount;
            reportMd << "- **UNRESOLVED** after " << repairAttempts << " repair attempt(s) (best score: " << bestFailed << " remaining, down from " << initialFailed << "):\n```\n" << lastSummary << "```\n\n";
        }
        if (fixed || bestFailed < initialFailed) {
            (void)refreshDrive();
        }
        idleRounds = !fixed && bestFailed >= initialFailed ? idleRounds + 1 : 0;
        if (idleRounds == 2) {
            reportMd << "- Stopped: two rounds in a row improved nothing.\n\n";
            break;
        }
    }

    // Re-deliver (re-assemble standalone.html + fresh Chrome drive check + updated report.md).
    events::progress(validationRounds, validationRounds + 1, "re-delivering validated product");
    RunRequest delivReq;
    delivReq.kit = &kit;
    delivReq.ws.root = project;
    delivReq.tests = (unresolvedCount == 0) ? listTests(project, kit.testSuffix) : l1List;
    delivReq.deadline = Deadline{seconds{300}};
    delivReq.perStep = seconds{180};
    delivReq.perTest = seconds{60};
    delivReq.perCheck = seconds{30};
    delivReq.network = false;
    delivReq.drive = true;
    const Delivery done = runner->deliver(delivReq);
    if (!done.driven.empty()) {
        driveText = done.driven;
        files::writeFile(dir / "drive.txt", driveText);
    }
    if (done.ok) writeReport(*plan, kit, done, dir);

    const auto driveDefects = driveStrict ? checkDriveDefects(driveText) : std::vector<std::string>{};
    if (!driveDefects.empty()) {
        ++unresolvedCount;
        reportMd << "## Final Chrome Drive Validation\n- **FAIL**:\n";
        for (const auto& d : driveDefects) reportMd << "  - " << d << "\n";
        reportMd << "```\n" << driveText << "```\n\n";
    } else if (!driveText.empty()) {
        reportMd << "## Final Chrome Drive Validation\n- **PASS**:\n```\n" << driveText << "```\n\n";
    }

    const VisualReviewOutcome finalVis = runVisualReview("final");
    if (finalVis.ran) {
        reportMd << "## Final Visual Review\n- **" << (finalVis.passed ? "PASS" : "FAIL") << "**\n";
        if (!finalVis.findings.empty()) reportMd << finalVis.findings;
        reportMd << "\n";
        if (!finalVis.passed && driveStrict) ++unresolvedCount;
    }

    files::writeFile(dir / "validation-report.md", reportMd.str());
    if (runStore) {
        sub0canvas::ItemInput vr;
        vr.item = {"planning", 0, "validation-report", "Post-build integration, drive & visual validation report", "validation-report.md", {}, "planning/validation-report"};
        vr.data = reportMd.str();
        (void)runStore->putItem("planning", "validator", vr);
        // Publish assembled/repaired product source files onto the Canvas `code` layer so the Portal and bundle reflect live source state.
        for (const auto& [rel, body] : readProductSources(project, kit.testSuffix)) {
            const auto lines = static_cast<std::size_t>(std::count(body.begin(), body.end(), '\n')) + (body.empty() ? 0 : 1);
            sub0canvas::ItemInput ci;
            ci.item = {"code", 0, rel, std::format("{} ({} lines, {} bytes)", rel, lines, body.size()), "product/" + rel, {}, "code/" + rel};
            ci.data = agent::draftView(rel, body, "", 1600);
            (void)runStore->putItem("code", "validator", ci);
        }
    }

    if (!done.ok || unresolvedCount > 0) {
        std::fprintf(stderr, "VALIDATION FAIL: %d unresolved integration/system issue(s) (see validation-report.md)\n", unresolvedCount + (done.ok ? 0 : 1));
        return 1;
    }
    std::printf("VALIDATION PASS: %zu sys-* test file(s) added, %d total tests passed, %d model call(s)\n",
                sysTestsCreated.size(), done.passed, calls);
    return 0;
}

}  // namespace sub0squad
