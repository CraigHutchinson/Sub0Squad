#include "sub0squad/run_record.hpp"

#include "file_util.hpp"
#include "sub0squad/paths.hpp"
#include "sub0canvas/body_store.hpp"
#include "sub0canvas/canvas_events.hpp"
#include "sub0canvas/content_id.hpp"

#include <sstream>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

/// The bodies of a run store as the canvas library reads them.
class RunBodies final : public sub0canvas::BodyStore
{
public:
    explicit RunBodies(fs::path storeDir) : dir_(std::move(storeDir)) {}
    [[nodiscard]] std::expected<std::string, std::string> put(std::string_view body) override
    {
        std::string id = storeBody(dir_, body);
        if (id.empty()) return std::unexpected("cannot write a body under '" + dir_.generic_string() + "'");
        return id;
    }
    [[nodiscard]] std::optional<std::string> get(std::string_view id) const override { return readBody(dir_, id); }

private:
    fs::path dir_;
};

/// One `canvas.edit@1` event for the change from `before` to `after`; the log is history, so a text it cannot hold (not UTF-8) is left to the record.
void logEdit(RunStoreWriter& writer, const fs::path& storeDir, const std::string& path, const std::optional<std::string>& before, const std::string& after,
             const std::string& by)
{
    RunBodies bodies(storeDir);
    if (const auto edit = sub0canvas::recordEdit(path, before, after, by, bodies))
        (void)writer.store().emit(std::string{sub0canvas::kCanvasEditKind}, path, sub0canvas::canvasEditJson(*edit));
}

/// The list of a node's accepted files: path to content id.
std::map<std::string, std::string> readList(const fs::path& file)
{
    std::map<std::string, std::string> out;
    std::istringstream in(files::slurp(file));
    for (std::string line; std::getline(in, line);)
        if (const auto tab = line.find('\t'); tab != std::string::npos) out.emplace(line.substr(tab + 1), line.substr(0, tab));
    return out;
}

/// A run recorded before 2026-12-24 keeps its accepted work as a folder: it is taken into the record the first time it is read, so the run can go on.
void importFolder(const fs::path& dir, std::string_view node)
{
    const fs::path folder = WorkflowLayout{dir}.nodeDir(node) / "accepted";
    std::error_code ec;
    if (!fs::is_directory(folder, ec) || fs::exists(acceptedList(dir, node), ec)) return;
    ProjectTexts texts;
    for (const std::string& path : files::filesUnder(folder)) texts[path] = files::slurp(folder / path);
    if (accept(dir, node, texts, std::string{node})) fs::remove_all(folder, ec);
}

}  // namespace

fs::path acceptedList(const fs::path& dir, std::string_view node) { return WorkflowLayout{dir}.nodeDir(node) / "accepted.files"; }

bool hasAccepted(const fs::path& dir, std::string_view node)
{
    importFolder(dir, node);
    std::error_code ec;
    return fs::exists(acceptedList(dir, node), ec);
}

ProjectTexts acceptedTexts(const fs::path& dir, std::string_view node)
{
    importFolder(dir, node);
    ProjectTexts out;
    for (const auto& [path, id] : readList(acceptedList(dir, node)))
        if (auto text = readBody(dir / "store", id)) out.emplace(path, std::move(*text));
    return out;
}

std::optional<std::string> acceptedText(const fs::path& dir, std::string_view node, std::string_view path)
{
    importFolder(dir, node);
    const auto list = readList(acceptedList(dir, node));
    const auto at = list.find(std::string{path});
    return at == list.end() ? std::nullopt : readBody(dir / "store", at->second);
}

std::expected<void, std::string> accept(const fs::path& dir, std::string_view node, const ProjectTexts& texts, const std::string& by)
{
    const fs::path storeDir = dir / "store", list = acceptedList(dir, node);
    const auto before = readList(list);
    std::string lines;
    for (const auto& [path, text] : texts) {
        const std::string id = storeBody(storeDir, text);
        if (id.empty()) return std::unexpected("cannot store the accepted '" + path + "' of '" + std::string{node} + "'");
        lines += id + "\t" + path + "\n";
    }
    std::error_code ec;
    fs::create_directories(list.parent_path(), ec);
    if (!sub0platform::writeFileAtomic(list, lines)) return std::unexpected("cannot write '" + list.generic_string() + "'");
    const std::string writerName = "accept-" + std::string{node};
    RunStoreWriter writer(RunStoreWriter::segmentPath(storeDir, writerName), dir.filename().string(), writerName);
    for (const auto& [path, text] : texts) {
        const auto had = before.find(path);
        if (had != before.end() && had->second == sub0canvas::contentId(text)) continue;
        logEdit(writer, storeDir, path, had == before.end() ? std::nullopt : readBody(storeDir, had->second), text, by);
    }
    return {};
}

std::expected<void, std::string> amendAccepted(const fs::path& dir, std::string_view node, const std::string& path, const std::string& text, const std::string& by)
{
    ProjectTexts texts = acceptedTexts(dir, node);
    texts[path] = text;
    return accept(dir, node, texts, by);
}

std::map<std::string, std::string> acceptedBy(const fs::path& dir, std::string_view node)
{
    std::map<std::string, std::string> out;
    const fs::path segment = RunStoreWriter::segmentPath(dir / "store", "accept-" + std::string{node});
    std::error_code ec;
    if (!fs::is_regular_file(segment, ec)) return out;
    const LoadedRunStore loaded = loadRunStoreFiles({segment});
    if (const auto* edits = loaded.store.state().extIf<sub0canvas::CanvasEditsState>())
        for (const auto& edit : edits->edits) out[edit.path] = edit.by;
    return out;
}

std::expected<void, std::string> restoreAccepted(const fs::path& dir, std::string_view node, const fs::path& keptList, const std::string& by)
{
    ProjectTexts texts;
    for (const auto& [path, id] : readList(keptList)) {
        auto text = readBody(dir / "store", id);
        if (!text) return std::unexpected("the text of '" + path + "' it names is not in the run's store");
        texts.emplace(path, std::move(*text));
    }
    return accept(dir, node, texts, by);
}

void withdrawAccepted(const fs::path& dir, std::string_view node)
{
    std::error_code ec;
    fs::remove(acceptedList(dir, node), ec);
    fs::remove_all(WorkflowLayout{dir}.nodeDir(node) / "accepted", ec);
}

std::expected<void, std::string> writeAccepted(const fs::path& dir, std::string_view node, const fs::path& into)
{
    for (const auto& [path, text] : acceptedTexts(dir, node))
        if (!files::writeFile(into / path, text)) return std::unexpected("cannot write '" + (into / path).generic_string() + "'");
    return {};
}

AttemptLog::AttemptLog(const fs::path& dir, std::string_view itemId, int attempt) : storeDir_(dir / "store")
{
    const std::string writerName = "canvas-" + std::string{itemId} + "-a" + std::to_string(attempt);
    const fs::path segment = RunStoreWriter::segmentPath(storeDir_, writerName);
    std::error_code ec;
    fs::remove(segment, ec);   // an attempt run again starts its log again, from the text it starts from
    writer_ = std::make_unique<RunStoreWriter>(segment, dir.filename().string(), writerName);
}

void AttemptLog::record(const Canvas& canvas)
{
    std::map<std::pair<std::string, int>, std::string> by;
    for (const auto& entry : canvas.log()) by[{entry.path, entry.revision}] = entry.by;
    for (const auto& path : canvas.paths()) {
        for (int revision = logged_[path] + 1; revision <= canvas.revision(path); ++revision) {
            const std::string text = canvas.textAt(path, revision);
            const auto who = by.find({path, revision});
            logEdit(*writer_, storeDir_, path, revision == 1 ? std::nullopt : std::optional{last_[path]}, text, who == by.end() ? std::string{"harness"} : who->second);
            last_[path] = text;
        }
        logged_[path] = canvas.revision(path);
    }
}

std::optional<Canvas> replayAttempt(const fs::path& dir, std::string_view itemId, int attempt)
{
    const fs::path storeDir = dir / "store";
    const fs::path segment = RunStoreWriter::segmentPath(storeDir, "canvas-" + std::string{itemId} + "-a" + std::to_string(attempt));
    std::error_code ec;
    if (!fs::is_regular_file(segment, ec)) return std::nullopt;
    const LoadedRunStore loaded = loadRunStoreFiles({segment});
    const auto* edits = loaded.store.state().extIf<sub0canvas::CanvasEditsState>();
    if (!edits || edits->edits.empty()) return std::nullopt;
    Canvas canvas;
    if (!sub0canvas::replayEdits(canvas, *edits, RunBodies{storeDir})) return std::nullopt;
    return canvas;
}

}  // namespace sub0squad
