#include "sub0squad/run_artefacts.hpp"

#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0squad/paths.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <format>
#include <functional>
#include <mutex>
#include <print>
#include <set>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view kRecordPrefix = "record-";

/// The `record-` segments of a store, in replay order.
std::vector<fs::path> recordSegments(const fs::path& storeDir)
{
    std::vector<fs::path> out;
    for (const fs::path& file : runStoreEventFiles(storeDir))
        if (file.parent_path().filename() == "segments" && file.filename().string().starts_with(kRecordPrefix)) out.push_back(file);
    return out;
}

std::string nodeName(std::string_view node) { return node.empty() ? std::string{"root"} : std::string{node}; }

/// The key without its revision: what every revision of one artefact shares.
std::string artefactBase(const ArtefactKind& kind, const ArtefactPlace& place)
{
    switch (kind.scope) {
        case ArtefactScope::workflow: return std::format("{}/{}", kind.layer, kind.kind);
        case ArtefactScope::node: return std::format("{}/{}/{}", kind.layer, nodeName(place.node), kind.kind);
        case ArtefactScope::pass: break;
    }
    return std::format("{}/{}/p{}/{}", kind.layer, nodeName(place.node), place.pass, kind.kind);
}

/// What an artefact's item says of its text.
struct Said
{
    std::string bodyId;
    ArtefactPlace place;
    bool withdrawn = false;
};

Said saidBy(const sub0canvas::StoredItem& item)
{
    Said out;
    if (item.data.empty()) return out;
    try {
        json::withObject(item.data, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj) {
                const std::string_view key = json::keyOf(field);
                if (key == "bodyId") out.bodyId = json::toString(field.value());
                else if (key == "node") out.place.node = json::toString(field.value());
                else if (key == "pass") out.place.pass = static_cast<int>(field.value().get_int64());
                else if (key == "withdrawn") out.withdrawn = field.value().get_bool();
            }
        });
    } catch (const simdjson::simdjson_error&) {
        return {};
    }
    return out;
}

/// Whether `text` names a directory of this machine: the workflow's own, or the user's home.
bool namesMachinePath(std::string_view text, const fs::path& workflowDir)
{
    std::error_code ec;
    const std::string dir = fs::absolute(workflowDir, ec).generic_string();
    if (!dir.empty() && text.find(dir) != std::string_view::npos) return true;
    const char* home = std::getenv("HOME");
    return home && std::string_view{home}.size() > 1 && text.find(home) != std::string_view::npos;
}

/// The item of one revision; `withdrawn`, it has no text.
sub0canvas::ItemInput revisionItem(const ArtefactKind& kind, const ArtefactPlace& place, int revision, const std::string& bodyId, std::size_t bytes, bool withdrawn)
{
    std::string where;
    if (kind.scope != ArtefactScope::workflow) where = " of " + nodeName(place.node);
    if (kind.scope == ArtefactScope::pass) where += std::format(", pass {}", place.pass);
    json::Writer data;
    data.beginObject().kv("kind", kind.kind).kv("node", place.node).kv("pass", place.pass).kv("revision", revision).kv("path", artefactPath(kind, place));
    if (withdrawn) data.kvBool("withdrawn", true);
    else data.kv("bodyId", bodyId).kv("bytes", static_cast<std::int64_t>(bytes));
    data.endObject();
    sub0canvas::ItemInput in;
    in.item = {std::string{kind.layer}, 0, std::string{kind.kind}, std::format("{}{} (rev {}{})", kind.kind, where, revision, withdrawn ? ", withdrawn" : ""), {}, {},
               artefactKey(kind, place, revision)};
    in.data = data.take();
    return in;
}

/// One working copy of a run that has no record.
struct Found
{
    const ArtefactKind* kind;
    ArtefactPlace place;
    std::string text;
};

/// Every working copy under `dir`, in the order of the table, node and pass.
std::vector<Found> workingCopies(const fs::path& dir)
{
    std::vector<Found> out;
    std::error_code ec;
    const WorkflowLayout layout{dir};
    std::vector<std::string> nodes;
    if (fs::is_directory(layout.nodeDir(""), ec)) nodes.emplace_back();
    for (const auto& entry : fs::directory_iterator(layout.nodesDir(), ec))
        if (entry.is_directory(ec)) nodes.push_back(entry.path().filename().string());
    std::ranges::sort(nodes);
    const auto take = [&](const ArtefactKind& kind, const ArtefactPlace& place) {
        const fs::path copy = dir / artefactPath(kind, place);
        if (fs::is_regular_file(copy, ec)) out.push_back({&kind, place, files::slurp(copy)});
    };
    for (const ArtefactKind& kind : artefact::all)
        if (kind.scope == ArtefactScope::workflow) take(kind, {});
    for (const std::string& node : nodes) {
        std::vector<int> passes;
        for (const auto& entry : fs::directory_iterator(layout.nodeDir(node), ec))
            if (const int pass = WorkflowLayout::passOfDirName(entry.path().filename().string()); pass > 0) passes.push_back(pass);
        std::ranges::sort(passes);
        for (const ArtefactKind& kind : artefact::all) {
            if (kind.scope == ArtefactScope::node) take(kind, {node, 0});
            else if (kind.scope == ArtefactScope::pass)
                for (const int pass : passes) take(kind, {node, pass});
        }
    }
    return out;
}

/// The segment that takes the working copies of an older run into the record: complete when it appears (it is moved into place), so two jobs that meet the
/// run at once leave one import.
constexpr std::string_view kImportWriter = "record-import";

std::expected<void, std::string> importOlderRun(const fs::path& dir)
{
    const fs::path storeDir = dir / "store";
    if (!recordSegments(storeDir).empty()) return {};
    const std::vector<Found> found = workingCopies(dir);
    if (found.empty()) return {};
    const fs::path segment = RunStoreWriter::segmentPath(storeDir, kImportWriter);
    fs::path partial = segment;
    partial += std::format(".{}.part", std::hash<std::string>{}(std::format("{}-{}", static_cast<const void*>(&found), std::chrono::steady_clock::now().time_since_epoch().count())));
    {
        RunStoreWriter writer(partial, dir.filename().string(), std::string{kImportWriter});
        for (const Found& f : found) {
            const std::string bodyId = storeBody(storeDir, f.text);
            if (bodyId.empty()) return std::unexpected("cannot store the text of '" + artefactPath(*f.kind, f.place) + "' under '" + storeDir.generic_string() + "'");
            const auto in = revisionItem(*f.kind, f.place, 1, bodyId, f.text.size(), false);
            if (const auto put = writer.putItem(in.item.layer, "import", in); !put) return std::unexpected("cannot import '" + in.item.key + "': " + put.error());
            if (namesMachinePath(f.text, dir)) (void)writer.store().tag(in.item.key, kMachinePathTag, "import");
        }
    }
    std::error_code ec;
    fs::rename(partial, segment, ec);
    if (ec) return std::unexpected("cannot take the run's files into its record: " + ec.message());
    return {};
}

}  // namespace

std::string artefactKey(const ArtefactKind& kind, const ArtefactPlace& place, int revision) { return std::format("{}@r{}", artefactBase(kind, place), revision); }

std::string artefactPath(const ArtefactKind& kind, const ArtefactPlace& place)
{
    const WorkflowLayout relative{fs::path{}};
    switch (kind.scope) {
        case ArtefactScope::workflow: return std::string{kind.file};
        case ArtefactScope::node: return (relative.nodeDir(place.node) / kind.file).generic_string();
        case ArtefactScope::pass: break;
    }
    return (relative.passDir(place.node, place.pass) / kind.file).generic_string();
}

/// Publishes the next revision (`withdrawn`: that the artefact is taken back, `text` the reason) and returns its key; the last one's when it says the same.
std::expected<std::string, std::string> publishRevision(const fs::path& dir, const ArtefactKind& kind, const ArtefactPlace& place, std::string_view text,
                                                       const std::string& actor, const std::string& derivedFrom, bool withdrawn)
{
    static std::mutex publishing;   // a segment has one writer at a time, also among the threads of one job
    std::lock_guard lock{publishing};
    const fs::path storeDir = dir / "store";
    // Only what is recorded is a prior revision: an older run's files are in the record by now, and this artefact's own copy is not one.
    const auto prior = recordSegments(storeDir).empty() ? std::nullopt : RunArtefacts::load(dir, place.node).last(kind, place);
    if (withdrawn && (!prior || prior->withdrawn)) return std::string{};
    if (!withdrawn && prior && !prior->withdrawn && prior->text == text) return prior->key;
    const int revision = prior ? prior->revision + 1 : 1;
    const std::string key = artefactKey(kind, place, revision);
    const std::string bodyId = withdrawn ? std::string{} : storeBody(storeDir, text);
    if (!withdrawn && bodyId.empty()) return std::unexpected("cannot store the text of '" + key + "' under '" + storeDir.generic_string() + "'");
    const std::string writerName = std::string{kRecordPrefix} + actor + "-" + nodeName(place.node);
    RunStoreWriter writer(RunStoreWriter::segmentPath(storeDir, writerName), dir.filename().string(), writerName);
    const auto in = revisionItem(kind, place, revision, bodyId, text.size(), withdrawn);
    if (const auto put = writer.putItem(in.item.layer, actor, in); !put) return std::unexpected("cannot publish '" + key + "': " + put.error());
    if (withdrawn) (void)writer.setState(key, sub0canvas::ItemState::dropped, actor, std::string{text});
    else if (namesMachinePath(text, dir)) (void)writer.store().tag(key, kMachinePathTag, actor);
    if (prior) (void)writer.link(key, "revises", prior->key, actor);
    if (!derivedFrom.empty()) (void)writer.link(key, "derived-from", derivedFrom, actor);
    return key;
}

std::expected<std::string, std::string> publishArtefact(const fs::path& dir, const ArtefactKind& kind, const ArtefactPlace& place, std::string_view text,
                                                       const std::string& actor, const std::string& derivedFrom)
{
    if (const auto taken = importOlderRun(dir); !taken) return std::unexpected(taken.error());
    return publishRevision(dir, kind, place, text, actor, derivedFrom, false);
}

std::expected<std::string, std::string> writeArtefact(const fs::path& dir, const ArtefactKind& kind, const ArtefactPlace& place, std::string_view text,
                                                     const std::string& actor, const std::string& derivedFrom)
{
    if (const auto taken = importOlderRun(dir); !taken) return std::unexpected(taken.error());   // before the copy that would be taken for the older run's
    // The working copy first: an artefact that cannot be written where its readers look is never recorded as if it had been handed on.
    const fs::path copy = dir / artefactPath(kind, place);
    if (const auto written = sub0platform::writeFile(copy, text); !written)
        return std::unexpected("cannot write '" + copy.generic_string() + "': " + written.error().what());
    return publishRevision(dir, kind, place, text, actor, derivedFrom, false);
}

bool keepArtefact(const fs::path& dir, const ArtefactKind& kind, const ArtefactPlace& place, std::string_view text, const std::string& actor, const std::string& derivedFrom)
{
    const auto done = writeArtefact(dir, kind, place, text, actor, derivedFrom);
    if (!done) std::println(stderr, "{}: {}", actor, done.error());
    return done.has_value();
}

std::string latestKey(const fs::path& dir, const ArtefactKind& kind)
{
    const auto held = RunArtefacts::load(dir, {}).latest(kind, {});
    return held ? held->key : std::string{};
}

bool hasRecord(const fs::path& dir) { return !recordSegments(dir / "store").empty(); }

std::string withoutMachinePaths(std::string text, const fs::path& dir)
{
    std::error_code ec;
    const std::string here = fs::weakly_canonical(dir, ec).generic_string();
    const char* home = std::getenv("HOME");
    const std::pair<std::string, std::string_view> places[] = {{here + "/", ""}, {here, "."}, {home && std::string_view{home}.size() > 1 ? home : "", "~"}};
    for (const auto& [place, word] : places)
        for (std::size_t at = 0; place.size() > 1 && (at = text.find(place, at)) != std::string::npos; at += word.size()) text.replace(at, place.size(), word);
    return text;
}

std::expected<std::string, std::string> appendArtefact(const fs::path& dir, const ArtefactKind& kind, const ArtefactPlace& place, std::string_view text, const std::string& actor)
{
    static std::mutex adding;   // what is read is what is added to
    std::lock_guard lock{adding};
    return writeArtefact(dir, kind, place, readArtefact(dir, kind, place) + std::string{text}, actor);
}

std::expected<void, std::string> withdrawArtefact(const fs::path& dir, const ArtefactKind& kind, const ArtefactPlace& place, const std::string& actor, const std::string& reason)
{
    if (const auto taken = importOlderRun(dir); !taken) return std::unexpected(taken.error());
    if (const auto key = publishRevision(dir, kind, place, reason, actor, {}, true); !key) return std::unexpected(key.error());
    std::error_code ec;
    fs::remove(dir / artefactPath(kind, place), ec);
    return {};
}

std::expected<void, std::string> withdrawNode(const fs::path& dir, const std::string& node, const std::string& actor, const std::string& reason)
{
    const RunArtefacts record = RunArtefacts::load(dir, node);
    for (const ArtefactKind& kind : artefact::all) {
        if (kind.scope == ArtefactScope::workflow || kind.lasting) continue;
        const std::vector<int> passes = kind.scope == ArtefactScope::pass ? record.passes(kind, node) : std::vector<int>{0};
        for (const int pass : passes)
            if (const auto done = withdrawArtefact(dir, kind, {node, pass}, actor, reason); !done) return done;
    }
    return {};
}

std::string readArtefact(const fs::path& dir, const ArtefactKind& kind, const ArtefactPlace& place) { return RunArtefacts::load(dir, place.node).text(kind, place); }

RunArtefacts RunArtefacts::loadSegments(const fs::path& dir, const std::vector<fs::path>& segments)
{
    RunArtefacts out;
    out.storeDir_ = dir / "store";
    if (!segments.empty() || !recordSegments(out.storeDir_).empty()) {
        out.loaded_ = loadRunStoreFiles(segments);
        return out;
    }
    for (Found& f : workingCopies(dir)) {
        const std::string id = sub0canvas::contentId(f.text);
        const auto in = revisionItem(*f.kind, f.place, 1, id, f.text.size(), false);
        (void)out.loaded_.store.putItem(in.item.layer, "import", in);
        if (namesMachinePath(f.text, dir)) (void)out.loaded_.store.tag(in.item.key, kMachinePathTag, "import");
        out.unstored_.emplace(id, std::move(f.text));
    }
    return out;
}

RunArtefacts RunArtefacts::load(const fs::path& dir) { return loadSegments(dir, recordSegments(dir / "store")); }

RunArtefacts RunArtefacts::load(const fs::path& dir, std::string_view node)
{
    std::vector<fs::path> segments = recordSegments(dir / "store");
    const std::string end = "-" + safeSegmentName(nodeName(node));   // `dev-app` is read with `app`: more than asked for, never less
    std::erase_if(segments, [&](const fs::path& p) { const std::string stem = p.stem().string(); return !stem.ends_with(end) && stem != kImportWriter; });
    return loadSegments(dir, segments);
}

ArtefactRevision RunArtefacts::revisionOfItem(const sub0canvas::StoredItem& item, int revision) const
{
    const Said said = saidBy(item);
    ArtefactRevision out{item.item.key, {}, revision, item.updated.writer.writer, said.place, said.withdrawn};
    if (const auto held = unstored_.find(said.bodyId); held != unstored_.end()) out.text = held->second;
    else if (auto text = said.withdrawn ? std::nullopt : readBody(storeDir_, said.bodyId)) out.text = std::move(*text);
    return out;
}

std::vector<ArtefactRevision> RunArtefacts::history(const ArtefactKind& kind, const ArtefactPlace& place) const
{
    std::vector<ArtefactRevision> out;
    // Revisions are numbered from 1 without a gap, and a key names its revision.
    for (int n = 1;; ++n) {
        const auto* item = loaded_.store.item(artefactKey(kind, place, n));
        if (!item) return out;
        out.push_back(revisionOfItem(*item, n));
    }
}

std::vector<ArtefactRevision> RunArtefacts::everything(const ArtefactKind& kind) const
{
    sub0canvas::Query q;
    q.layers.insert(std::string{kind.layer});
    q.kinds.insert(std::string{kind.kind});
    q.hiddenTagPrefixes.clear();
    std::vector<ArtefactRevision> out;
    for (const auto* item : loaded_.store.items(q)) {
        const std::size_t at = item->item.key.rfind("@r");
        ArtefactRevision found = revisionOfItem(*item, at == std::string::npos ? 0 : std::atoi(item->item.key.c_str() + at + 2));
        if (!found.withdrawn) out.push_back(std::move(found));
    }
    std::ranges::sort(out, {}, &ArtefactRevision::key);
    return out;
}

std::optional<ArtefactRevision> RunArtefacts::last(const ArtefactKind& kind, const ArtefactPlace& place) const
{
    const sub0canvas::StoredItem* found = nullptr;
    int revision = 0;
    while (const auto* item = loaded_.store.item(artefactKey(kind, place, revision + 1))) { found = item; ++revision; }
    if (!found) return std::nullopt;
    return revisionOfItem(*found, revision);
}

std::optional<ArtefactRevision> RunArtefacts::latest(const ArtefactKind& kind, const ArtefactPlace& place) const
{
    auto found = last(kind, place);
    return found && found->withdrawn ? std::nullopt : found;
}

std::string RunArtefacts::text(const ArtefactKind& kind, const ArtefactPlace& place) const
{
    auto found = latest(kind, place);
    return found ? std::move(found->text) : std::string{};
}

std::vector<int> RunArtefacts::passes(const ArtefactKind& kind, std::string_view node) const
{
    const std::string prefix = std::format("{}/{}/p", kind.layer, nodeName(node));
    const std::string suffix = std::format("/{}@r", kind.kind);
    sub0canvas::Query q;
    q.layers.insert(std::string{kind.layer});
    q.kinds.insert(std::string{kind.kind});
    q.hiddenTagPrefixes.clear();   // the run's own roles read every artefact; only what is shown outside the run is filtered
    std::set<int> found;
    for (const auto* item : loaded_.store.items(q)) {
        const std::string_view key = item->item.key;
        if (!key.starts_with(prefix)) continue;
        const std::string_view rest = key.substr(prefix.size());
        const auto slash = rest.find(suffix);
        int pass = 0;
        if (slash != std::string_view::npos && std::from_chars(rest.data(), rest.data() + slash, pass).ptr == rest.data() + slash) found.insert(pass);
    }
    std::erase_if(found, [&](int pass) { return !latest(kind, {std::string{node}, pass}); });
    return {found.begin(), found.end()};
}

}  // namespace sub0squad
