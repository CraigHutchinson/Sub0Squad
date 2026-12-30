#include "view.hpp"
#include "agent_impl.hpp"
#include "sub0squad/review.hpp"
#include "sub0canvas/composed_source.hpp"
#include "sub0canvas/memory_source.hpp"
#include "sub0canvas/block_index.hpp"
#include "sub0canvas/resolver.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0canvas/view.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <regex>
#include <sstream>

namespace sub0squad::agent {

namespace fs = std::filesystem;

namespace {

/// The lines a failure names in `path`: `path:line` references, and the definitions of the tests it names (`FAIL 13 - name` names no line, only itself).
std::vector<int> focusLines(const std::string& path, const std::string& text, const std::string& focus)
{
    std::vector<int> lines;
    static const std::regex ref(R"(([\w./+-]+\.[a-z]+):(\d+))");
    for (std::sregex_iterator it(focus.begin(), focus.end(), ref), end; it != end; ++it) {
        const std::string named = (*it)[1].str();
        // A gate names a file by its path or by the tail of it (a workspace prefix, or a bare file name).
        if (named == path || named.ends_with("/" + path) || path.ends_with("/" + named)) lines.push_back(std::atoi((*it)[2].str().c_str()));
    }
    static const std::regex failing(R"(FAIL \d+ - (\w+))");
    for (std::sregex_iterator it(focus.begin(), focus.end(), failing), end; it != end; ++it) {
        const std::string name = (*it)[1].str();
        for (const std::string& def : {"TEST(" + name + ")", "def " + name + "("}) {
            const auto at = text.find(def);
            // The line after the definition's own: inside its body, not also "just past the end" of the test before it.
            if (at != std::string::npos) { lines.push_back(2 + static_cast<int>(std::count(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(at), '\n'))); break; }
        }
    }
    return lines;
}

/// The address without the line that only tells two definitions of one name apart: it moves with every edit above it.
std::string stableTarget(std::string target)
{
    if (const auto at = target.rfind('@'); at != std::string::npos) target.erase(at);
    return target;
}

}  // namespace

std::vector<ViewMark> findingMarks(const Review& review, const std::map<std::string, std::string>& reviewed, const std::map<std::string, std::string>& current)
{
    using namespace sub0canvas;
    std::vector<ViewMark> marks;
    const BlockIndex none;
    for (const Finding& finding : review.findings) {
        const auto colon = finding.anchor.rfind(':');
        if (finding.proposed != Disposition::now || colon == std::string::npos) continue;
        const std::string named = finding.anchor.substr(0, colon);
        const int line = std::atoi(finding.anchor.c_str() + colon + 1);
        const auto seen = std::ranges::find_if(reviewed, [&](const auto& file) { return file.first == named || file.first.ends_with("/" + named); });
        if (seen == reviewed.end() || line < 1 || line > std::count(seen->second.begin(), seen->second.end(), '\n') + 1) continue;
        const auto now = current.find(seen->first);
        if (now == current.end()) continue;
        const std::string revision = contentId(seen->second);
        auto anchor = makeLineAnchor(seen->first, revision, seen->second, line);
        anchor.textId = revision;
        const CanvasDocument document(none, {{seen->first, now->second}}, contentId(now->second));
        AnchorResolver resolver(document);
        const Resolution found = resolver.resolve(anchor);
        if (found.outcome == sub0canvas::Outcome::orphaned || found.line < 1) continue;
        marks.push_back({seen->first, found.line, "      ^ review finding here: " + std::string{toString(finding.question)} + " (listed above)"});
    }
    return marks;
}

std::size_t TokenScale::tokens(std::string_view text) const { return static_cast<std::size_t>(std::ceil(static_cast<double>(text.size()) / charsPerToken)); }
std::size_t TokenScale::chars(std::size_t count) const { return static_cast<std::size_t>(static_cast<double>(count) * charsPerToken); }

TokenScale tokenScale(const EngineProfile& engine, const std::string& sample, const fs::path& keptIn)
{
    if (engine.charsPerToken > 0) return {engine.charsPerToken, false};
    std::string name = engine.name + "--" + engine.model;
    std::ranges::replace_if(name, [](unsigned char c) { return !std::isalnum(c) && c != '.' && c != '_' && c != '-'; }, '_');
    const fs::path kept = keptIn.empty() ? fs::path{} : keptIn / "engine-cpt" / name;
    if (!kept.empty())
        if (const double measured = std::atof(slurp(kept).c_str()); measured > 0) return {measured, false};
    // Unmeasured, a hosted model is assumed to read as densely as its prompts are estimated at (`promptCharsPerToken`), so what is fitted to it fits.
    const TokenScale assumed = engine.leavesMachine() ? TokenScale{promptCharsPerToken(engine), true} : TokenScale{};
    if (engine.isCli() || sample.size() < 200) return assumed;   // too little to measure a ratio from
    bool estimated = false;
    const long counted = countTokens(engine, sample, estimated);
    if (estimated || counted <= 0) return assumed;
    const double ratio = std::clamp(static_cast<double>(sample.size()) / static_cast<double>(counted), 1.0, 8.0);
    if (!kept.empty()) (void)writeFile(kept, std::format("{}\n", ratio));
    return {ratio, false};
}

RenderedView renderView(const ViewInput& input, const ViewOpen& open, const ViewBand& band)
{
    using namespace sub0canvas;
    const MemorySource base(input.project);
    EditedSource::Edits edits;
    for (const auto& [path, text] : input.attempt) edits.emplace(path, text);
    const EditedSource source(base, kWorktreeRevision, std::move(edits));
    const std::set<std::string> own(input.own.begin(), input.own.end());

    FoldSpec spec;
    spec.level = FoldLevel::names;
    spec.autoExpandBodyLines = 2;   // a body of one or two lines is cheaper shown than folded
    spec.textOptions.cost = [scale = band.scale](std::string_view line) { return scale.tokens(line); };
    spec.workspaceBudget = band.maximum;
    spec.floor = std::min(band.floor, band.maximum);
    spec.nearest = input.own;
    spec.nearest.insert(spec.nearest.end(), input.nearest.begin(), input.nearest.end());

    const auto textOf = [&](const std::string& path) -> const std::string* {
        if (const auto at = input.attempt.find(path); at != input.attempt.end()) return &at->second;
        const auto at = input.project.find(path);
        return at == input.project.end() ? nullptr : &at->second;
    };
    // The files being worked on are whole when they fit beside a fifth of the room for the rest; else their shape, with what was read and what the failure
    // names open. Requests asked later are kept longer when the maximum bites.
    std::size_t ownCost = 0;
    for (const auto& path : input.own)
        if (const std::string* text = textOf(path)) ownCost += band.scale.tokens(*text);
    const FoldLevel ownLevel = ownCost <= band.maximum - band.maximum / 5 ? FoldLevel::full : FoldLevel::declarations;
    for (const auto& path : input.own)
        if (textOf(path)) spec.requests.push_back(foldSetting({kWorktreeRevision, path}, "", ownLevel));
    for (const auto& [path, target] : open.kept)
        if (const std::string* text = textOf(path); text && targetExists(path, *text, target)) {
            const std::string names[] = {target};
            for (auto& request : openNamed(path, *text, names)) spec.requests.push_back(std::move(request));
        }
    for (const auto& path : input.own)
        if (const std::string* text = textOf(path))
            for (const int line : focusLines(path, *text, open.focus)) {
                const int lines[] = {line};
                for (auto& request : openAtLines(path, *text, lines)) spec.requests.push_back(std::move(request));
            }

    for (const ViewMark& mark : open.marks)
        if (const std::string* text = textOf(mark.path)) {
            const int lines[] = {mark.line};
            for (auto& request : openAtLines(mark.path, *text, lines)) spec.requests.push_back(std::move(request));
        }

    const FoldProjectView project = foldProject(source, kWorktreeRevision, "", spec);
    RenderedView out;
    out.over = project.over;
    std::map<std::string, FoldView> parts;
    FoldView rest;
    rest.folds = project.view.folds;
    for (std::size_t i = 0; i < project.view.rows.size(); ++i) {
        const FoldRow& row = project.view.rows[i];
        const std::string& path = i < project.rowPath.size() ? project.rowPath[i] : std::string{};
        if (row.kind == FoldRowKind::notice && row.text.starts_with("(workspace view budget")) continue;   // the library's own accounting, not the reader's
        if (!own.contains(path)) { rest.rows.push_back(row); continue; }
        if (row.role == FoldTreeRole::openFile || row.role == FoldTreeRole::file) continue;   // the caller writes the file's own header
        FoldView& part = parts[path];
        if (part.folds.empty()) part.folds = project.view.folds;
        part.rows.push_back(row);
        if (row.kind == FoldRowKind::source)
            for (const ViewMark& mark : open.marks)   // a derived row: a reply that copies it back has it removed
                if (mark.path == path && mark.line == row.number) part.rows.push_back({FoldRowKind::request, mark.note});
        out.folded = out.folded || row.kind == FoldRowKind::fold;
    }
    for (auto& [path, view] : parts) {
        if (std::ranges::any_of(view.rows, [](const FoldRow& row) { return row.kind == FoldRowKind::fold; }))
            view.rows.push_back({FoldRowKind::request,
                                 "(folded regions hide their lines: ask for them with  === READ: <path> LINES a-b ===  or  === READ: <path> SYMBOL name ===  )"});
        collectFoldEchoes(view, out.echoes[path]);
        out.own[path] = renderFoldView(view);
    }
    // An own file the budget left at its name line has no rows of its own: it is shown as one, so it is never silently absent.
    for (const auto& path : input.own)
        if (const std::string* text = textOf(path); text && !out.own.contains(path)) {
            out.own[path] = "      ... (" + std::to_string(std::count(text->begin(), text->end(), '\n')) + " lines not shown: READ " + path + " LINES a-b) ...\n";
            out.folded = true;
        }
    const bool others = std::ranges::any_of(input.project, [&](const auto& entry) { return !own.contains(entry.first); });
    if (others) out.context = renderFoldView(rest);
    std::size_t cost = band.scale.tokens(out.context);
    for (const auto& [path, rows] : out.own) cost += band.scale.tokens(rows);
    out.tokens = cost;
    return out;
}

std::string fileView(const std::string& path, const std::string& text, const std::string& focus, std::size_t room)
{
    ViewInput input;
    input.attempt[path] = text;
    input.own = {path};
    return renderView(input, {focus, {}}, {0, room, {1.0, false}}).own[path];
}

bool ReadAllowance::note(const ReadRequest& request, const Found& shown)
{
    if (shown.from <= 0)
        return others.insert(request.path + " " + request.symbol + " " + std::to_string(request.from) + "-" + std::to_string(request.to)).second;
    bool fresh = false;
    for (int line = shown.from; line <= std::max(shown.from, shown.to); ++line) fresh = lines[request.path].insert(line).second || fresh;
    return fresh;
}

bool ReadAllowance::spend(bool showedNew)
{
    ++replies;
    if (!showedNew) ++redundant;
    return (!showedNew && redundant > 1) || replies > kReadCeiling;
}

std::string keptTarget(std::string_view path, const std::string& text, const ReadRequest& request)
{
    if (!request.symbol.empty()) return targetExists(path, text, request.symbol) ? stableTarget(request.symbol) : std::string{};
    if (request.from <= 0) return {};
    // The innermost function holding the first line asked for: regions nest, so the one that starts last.
    std::string target;
    int first = 0;
    for (const auto& region : sub0canvas::foldRegionsFor(path, std::string{text}, true))
        if (region.first >= first && region.first <= request.from && request.from <= region.bodyTo && !region.name.empty()) {
            first = region.first;
            target = region.name;
        }
    return targetExists(path, text, target) ? target : std::string{};
}

bool targetExists(std::string_view path, const std::string& text, std::string_view target)
{
    const auto outline = symbolOutline(std::string{path}, text);
    return !symbolTargets(outline, path, target).empty();
}

KeptViews::KeptViews(const fs::path& workflowDir, std::string_view role, std::string_view itemId)
    : view_(std::string{role} + "--" + std::string{itemId})
{
    const std::string writerName = "views-" + view_;
    writer_ = std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(workflowDir / "store", writerName), workflowDir.filename().string(), writerName);
    const sub0canvas::LogViewStore views(writer_->store());
    if (const sub0canvas::ViewRecord* record = views.view(view_))
        for (const sub0canvas::HeldFold& fold : record->folds)
            if (const auto hash = fold.target.find('#'); hash != std::string::npos) held_.emplace_back(fold.target.substr(0, hash), fold.target.substr(hash + 1));
}

void KeptViews::keep(const std::string& path, const std::string& target)
{
    if (target.empty() || std::ranges::find(held_, std::pair{path, target}) != held_.end()) return;
    held_.emplace_back(path, target);
    save();
}

std::vector<std::pair<std::string, std::string>> KeptViews::dropOrphans(const std::map<std::string, std::string>& files)
{
    std::vector<std::pair<std::string, std::string>> gone;
    std::erase_if(held_, [&](const std::pair<std::string, std::string>& entry) {
        const auto file = files.find(entry.first);
        if (file != files.end() && targetExists(entry.first, file->second, entry.second)) return false;
        gone.push_back(entry);
        return true;
    });
    if (!gone.empty()) save();
    return gone;
}

void KeptViews::save()
{
    sub0canvas::ViewRecord record;
    record.id = record.session = view_;
    record.owner = writer_->writer();
    record.label = view_;
    for (const auto& [path, target] : held_) {
        sub0canvas::HeldFold fold;
        fold.target = path + "#" + target;
        fold.anchor.path = path;
        record.folds.push_back(std::move(fold));
    }
    sub0canvas::LogViewStore(writer_->store()).putView(record);
}

}  // namespace sub0squad::agent
