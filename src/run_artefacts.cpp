#include "sub0squad/run_artefacts.hpp"

#include "file_util.hpp"
#include "json_util.hpp"
#include "sub0squad/paths.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <format>

namespace sub0squad {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view kRecordPrefix = "record-";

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

/// The revision a key names under `base` (`<base>@r<n>`); 0 when it names none.
int revisionOf(std::string_view key, std::string_view base)
{
    if (!key.starts_with(base) || key.substr(base.size()).substr(0, 2) != "@r") return 0;
    const std::string_view digits = key.substr(base.size() + 2);
    int n = 0;
    const auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), n);
    return ec == std::errc{} && end == digits.data() + digits.size() ? n : 0;
}

/// The content id an item's data names.
std::string bodyIdOf(const sub0canvas::StoredItem& item)
{
    std::string id;
    if (item.data.empty()) return id;
    try {
        json::withObject(item.data, [&](simdjson::ondemand::object& obj) {
            for (auto field : obj)
                if (json::keyOf(field) == "bodyId") id = json::toString(field.value());
        });
    } catch (const simdjson::simdjson_error&) {
        return {};
    }
    return id;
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

std::string title(const ArtefactKind& kind, const ArtefactPlace& place, int revision)
{
    std::string where;
    if (kind.scope != ArtefactScope::workflow) where = " of " + nodeName(place.node);
    if (kind.scope == ArtefactScope::pass) where += std::format(", pass {}", place.pass);
    return std::format("{}{} (rev {})", kind.kind, where, revision);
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

std::vector<fs::path> recordSegments(const fs::path& storeDir)
{
    std::vector<fs::path> out;
    for (const fs::path& file : runStoreEventFiles(storeDir))
        if (file.parent_path().filename() == "segments" && file.filename().string().starts_with(kRecordPrefix)) out.push_back(file);
    return out;
}

std::expected<std::string, std::string> publishArtefact(const fs::path& dir, const ArtefactKind& kind, const ArtefactPlace& place, std::string_view text,
                                                       const std::string& actor, const std::string& derivedFrom)
{
    const fs::path storeDir = dir / "store";
    const auto prior = RunArtefacts::load(dir).latest(kind, place);
    if (prior && prior->text == text) return prior->key;
    const int revision = prior ? prior->revision + 1 : 1;
    const std::string key = artefactKey(kind, place, revision);
    const std::string bodyId = storeBody(storeDir, text);
    if (bodyId.empty()) return std::unexpected("cannot store the text of '" + key + "' under '" + storeDir.generic_string() + "'");
    const std::string writerName = std::string{kRecordPrefix} + actor + "-" + nodeName(place.node);
    RunStoreWriter writer(RunStoreWriter::segmentPath(storeDir, writerName), dir.filename().string(), writerName);
    json::Writer data;
    data.beginObject().kv("kind", kind.kind).kv("node", place.node).kv("pass", place.pass).kv("revision", revision).kv("path", artefactPath(kind, place))
        .kv("bodyId", bodyId).kv("bytes", static_cast<std::int64_t>(text.size())).endObject();
    sub0canvas::ItemInput in;
    in.item = {std::string{kind.layer}, 0, std::string{kind.kind}, title(kind, place, revision), {}, {}, key};
    in.data = data.take();
    if (const auto put = writer.putItem(std::string{kind.layer}, actor, in); !put) return std::unexpected("cannot publish '" + key + "': " + put.error());
    if (namesMachinePath(text, dir)) (void)writer.store().tag(key, kMachinePathTag, actor);
    if (prior) (void)writer.link(key, "revises", prior->key, actor);
    if (!derivedFrom.empty()) (void)writer.link(key, "derived-from", derivedFrom, actor);
    return key;
}

std::expected<std::string, std::string> writeArtefact(const fs::path& dir, const ArtefactKind& kind, const ArtefactPlace& place, std::string_view text,
                                                     const std::string& actor, const std::string& derivedFrom)
{
    // The working copy first: an artefact that cannot be written where its readers look is never recorded as if it had been handed on.
    const fs::path copy = dir / artefactPath(kind, place);
    if (const auto written = sub0platform::writeFile(copy, text); !written)
        return std::unexpected("cannot write '" + copy.generic_string() + "': " + written.error().what());
    return publishArtefact(dir, kind, place, text, actor, derivedFrom);
}

RunArtefacts RunArtefacts::load(const fs::path& dir)
{
    RunArtefacts out;
    out.storeDir_ = dir / "store";
    out.loaded_ = loadRunStoreFiles(recordSegments(out.storeDir_));
    return out;
}

std::vector<ArtefactRevision> RunArtefacts::history(const ArtefactKind& kind, const ArtefactPlace& place) const
{
    const std::string base = artefactBase(kind, place);
    sub0canvas::Query q;
    q.layers.insert(std::string{kind.layer});
    q.kinds.insert(std::string{kind.kind});
    q.hiddenTagPrefixes.clear();   // the run's own roles read every artefact; only what leaves the machine is filtered
    std::vector<std::pair<int, const sub0canvas::StoredItem*>> found;
    for (const auto* item : loaded_.store.items(q))
        if (const int n = revisionOf(item->item.key, base); n > 0) found.emplace_back(n, item);
    std::ranges::sort(found, {}, &std::pair<int, const sub0canvas::StoredItem*>::first);
    std::vector<ArtefactRevision> out;
    for (const auto& [n, item] : found) {
        auto text = readBody(storeDir_, bodyIdOf(*item));
        out.push_back({item->item.key, text ? std::move(*text) : std::string{}, n, item->updated.writer.writer});
    }
    return out;
}

std::optional<ArtefactRevision> RunArtefacts::latest(const ArtefactKind& kind, const ArtefactPlace& place) const
{
    const std::string base = artefactBase(kind, place);
    sub0canvas::Query q;
    q.layers.insert(std::string{kind.layer});
    q.kinds.insert(std::string{kind.kind});
    q.hiddenTagPrefixes.clear();
    const sub0canvas::StoredItem* best = nullptr;
    int bestRevision = 0;
    for (const auto* item : loaded_.store.items(q))
        if (const int n = revisionOf(item->item.key, base); n > bestRevision) { best = item; bestRevision = n; }
    if (!best) return std::nullopt;
    auto text = readBody(storeDir_, bodyIdOf(*best));
    return ArtefactRevision{best->item.key, text ? std::move(*text) : std::string{}, bestRevision, best->updated.writer.writer};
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
    q.hiddenTagPrefixes.clear();
    std::vector<int> out;
    for (const auto* item : loaded_.store.items(q)) {
        const std::string_view key = item->item.key;
        if (!key.starts_with(prefix)) continue;
        const std::string_view rest = key.substr(prefix.size());
        const auto slash = rest.find(suffix);
        int pass = 0;
        if (slash == std::string_view::npos || std::from_chars(rest.data(), rest.data() + slash, pass).ptr != rest.data() + slash) continue;
        if (std::ranges::find(out, pass) == out.end()) out.push_back(pass);
    }
    std::ranges::sort(out);
    return out;
}

}  // namespace sub0squad
