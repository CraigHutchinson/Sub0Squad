#include "sub0squad/part.hpp"

#include "part_detail.hpp"
#include "sub0platform/file.hpp"
#include "sub0squad/kit.hpp"

#include <algorithm>
#include <random>

namespace sub0squad {
namespace fs = std::filesystem;
using parts::require;

namespace {
std::string lower(std::string s)
{
    for (char& c : s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return s;
}

void validateName(std::string_view s)
{
    require(!s.empty() && s.front() != '.' && s.back() != '.' &&
            s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_.") == s.npos, "invalid part name, version or project: " + std::string(s));
}

void validatePath(const std::string& path)
{
    require(!path.empty() && path.front() != '/' && !path.contains("//") && path.find_first_of("\\:*?\"<>|") == path.npos &&
            std::ranges::none_of(path, [](unsigned char c) { return c < 32; }), "unsafe part path: " + path);
    for (const auto& entry : fs::path(path)) {
        const auto s = lower(entry.string());
        const auto stem = s.substr(0, s.find('.'));
        const bool device = stem == "nul" || stem == "aux" || stem == "prn" || stem == "con" ||
            ((stem.starts_with("com") || stem.starts_with("lpt")) && stem.size() == 4 && stem[3] >= '0' && stem[3] <= '9');
        require(!s.empty() && !device && s != ".git" && !s.ends_with('.') && !s.ends_with(' '), "unsafe part path: " + path);
    }
}

void noLinks(const fs::path& path)
{
    for (fs::path p = path; !p.empty() && p != p.root_path(); p = p.parent_path())
        require(!fs::is_symlink(fs::symlink_status(p)), "link in part path: " + p.string());
}

bool isDigest(std::string_view s)
{
    return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == s.npos;
}

void save(const fs::path& path, const std::string& data)
{
    require(sub0platform::writeFile(path, data).has_value(), "cannot write part file " + path.string());
}

PartRevision parseManifest(const std::string& text)
{
    PartRevision p;
    parts::fields(text, [&](const std::string& k, auto&& v) {
        if (k == "ref") p.ref = PartRef::parse(json::toString(v));
        else if (k == "purpose") p.purpose = json::toString(v);
        else if (k == "contract") p.contract = json::toString(v);
        else if (k == "kit") p.kit = json::toString(v);
        else if (k == "kitHash") p.kitHash = json::toString(v);
        else if (k == "licence") p.licence = json::toString(v);
        else if (k == "origin") p.origin = json::toString(v);
        else if (k == "change") {
            for (auto entry : v.get_object()) {
                const auto key = json::keyOf(entry);
                auto value = json::toString(entry.value());
                if (key == "mode") p.change.mode = value;
                else if (key == "parent") p.change.parent = value;
                else if (key == "sha256") p.change.sha256 = value;
                else if (key == "reason") p.change.reason = value;
                else if (key == "migration") p.change.migration = value;
            }
        }
        else if (k == "tests") p.tests = static_cast<int>(v.get_int64().value());
        else if (k == "tasks") p.tasks = parts::strings(v);
        else if (k == "themes") p.themes = parts::strings(v);
        else if (k == "targets") p.targets = parts::strings(v);
        else if (k == "examples") p.examples = parts::strings(v);
        else if (k == "acceptance") p.acceptance = parts::strings(v);
        else if (k == "limits") p.limits = parts::strings(v);
        else if (k == "dependencies") {
            for (auto dep : v.get_object()) {
                const auto ref = PartRef::parse(json::keyOf(dep));
                auto id = json::toString(dep.value());
                require(isDigest(id), "invalid dependency digest");
                p.dependencies.emplace(ref.str(), id);
            }
        } else if (k == "files") {
            for (auto file : v.get_array()) {
                std::string path = json::toString(file["path"]);
                validatePath(path);
                auto role = json::toString(file["role"]);
                auto id = json::toString(file["sha256"]);
                auto bytes = file["bytes"].get_int64().value();
                require(isDigest(id) && bytes >= 0, "invalid file metadata: " + path);
                p.files.emplace(path, PartFile{role, id, bytes});
            }
        }
    });
    if (!p.change.mode.empty()) p.change.validate(p.ref);
    require(!p.files.empty() && !p.contract.empty() && p.manifest() == text, "invalid or noncanonical part-1 manifest");
    return p;
}
} // namespace

std::string parts::read(const fs::path& root, const std::string& path)
{
    validatePath(path);
    const auto file = root / path;
    noLinks(file);
    require(fs::is_regular_file(file) && fs::hard_link_count(file) == 1, "missing or linked part file: " + path);
    auto bytes = sub0platform::readFile(file);
    require(bytes && bytes->size() == fs::file_size(file), "cannot read part file: " + path);
    return std::move(*bytes);
}

PartRef PartRef::parse(std::string_view ref)
{
    const auto slash = ref.find('/');
    std::string owner = "local", version = "1";
    if (slash != ref.npos) {
        owner = ref.substr(0, slash);
        ref.remove_prefix(slash + 1);
    }
    const auto at = ref.find('@');
    if (at != ref.npos) {
        version = ref.substr(at + 1);
        ref = ref.substr(0, at);
    }
    validateName(owner);
    validateName(ref);
    validateName(version);
    return {owner, std::string(ref), version};
}

std::string PartRef::str() const { return owner + "/" + name + "@" + version; }

void PartChange::validate(const PartRef& output) const
{
    require(reason.find_first_not_of(" \n\r\t") != reason.npos, "part work needs a change request");
    if (mode == "create") {
        require(parent.empty() && sha256.empty() && migration.empty(), "a new part has no predecessor");
        return;
    }
    const bool refine = mode == "refine" || mode == "improve";
    require(refine || mode == "extend" || mode == "fork" || mode == "replace", "unknown part development mode");
    const auto previous = PartRef::parse(parent);
    require(previous.str() == parent && isDigest(sha256), "part work needs an exact predecessor");
    const bool same = output.owner == previous.owner && output.name == previous.name;
    require(refine ? same && output.version != previous.version : !same,
            refine ? "refinement needs a new version of the same part" : "a derivative needs a new qualified name");
}

std::string PartRevision::manifest() const
{
    json::Writer w;
    w.beginObject().kv("schema", "part-1").kv("kind", "project").kv("ref", ref.str()).kv("purpose", purpose)
     .kv("contract", contract).kv("kit", kit).kv("kitHash", kitHash).kv("licence", licence).kv("origin", origin).kv("tests", tests);
    if (!change.mode.empty()) {
        w.key("change").beginObject().kv("mode", change.mode).kv("reason", change.reason);
        if (!change.parent.empty()) w.kv("parent", change.parent).kv("sha256", change.sha256);
        if (!change.migration.empty()) w.kv("migration", change.migration);
        w.endObject();
    }
    const auto array = [&](std::string_view key, const auto& values) {
        w.key(key).beginArray();
        for (const auto& value : values) w.str(value);
        w.endArray();
    };
    array("tasks", tasks);
    array("themes", themes);
    array("targets", targets);
    array("examples", examples);
    array("acceptance", acceptance);
    array("limits", limits);
    w.key("dependencies").beginObject();
    for (const auto& [name, pin] : dependencies) w.kv(name, pin);
    w.endObject().key("files").beginArray();
    for (const auto& [path, f] : files)
        w.beginObject().kv("path", path).kv("role", f.role).kv("sha256", f.sha256).kv("bytes", f.bytes).endObject();
    return w.endArray().endObject().take();
}

std::string PartRevision::digest() const { return partDigest(manifest()); }

void PartPackage::add(std::string path, std::string role, std::string bytes)
{
    validatePath(path);
    const auto folded = lower(path);
    for (const auto& [key, _] : revision.files) {
        auto other = lower(key);
        require(folded != other && !folded.starts_with(other + "/") && !other.starts_with(folded + "/"), "duplicate or colliding path: " + path);
    }
    revision.files.emplace(path, PartFile{std::move(role), partDigest(bytes), static_cast<std::int64_t>(bytes.size())});
    contents.emplace(std::move(path), std::move(bytes));
}

bool PartQuery::matches(const PartRevision& p) const
{
    const auto has = [](const auto& values, const auto& key) {
        return key.empty() || std::ranges::any_of(values, [&](const auto& value) { return lower(value) == lower(key); });
    };
    return (kit.empty() || kit == p.kit) && has(p.tasks, task) && has(p.themes, theme) && has(p.targets, target) &&
           lower(p.ref.str() + " " + p.purpose + " " + p.contract).contains(lower(text));
}

PartStage::PartStage(const fs::path& parent)
{
    noLinks(parent);
    fs::create_directories(parent);
    std::random_device random;
    do {
        path = parent / (".stage-" + std::to_string(random()) + "-" + std::to_string(random()));
    } while (!fs::create_directory(path));
}

PartStage::~PartStage() { if (!path.empty()) (void)sub0platform::removeTree(path); }

void PartStage::publish(const fs::path& destination)
{
    noLinks(destination);
    fs::create_directories(destination.parent_path());
    fs::rename(path, destination);
    path.clear();
}

LocalParts::LocalParts(fs::path root, std::string_view project, bool drafts) : root_(std::move(root)), drafts_(drafts)
{
    if (!project.empty()) {
        validateName(project);
        validatePath(std::string(project));
    }
    scope_ = project.empty() ? root_ / "personal" : root_ / "projects" / std::string(project);
    scope_ /= drafts ? "drafts" : "releases";
}

LocalParts::Pins LocalParts::bindings() const
{
    Pins pins;
    noLinks(scope_ / "refs.json");
    if (fs::exists(scope_ / "refs.json")) {
        parts::fields(parts::read(scope_, "refs.json"), [&](const std::string& name, auto&& v) {
            auto id = json::toString(v);
            require(PartRef::parse(name).str() == name && isDigest(id), "invalid part binding: " + name);
            pins.emplace(name, std::move(id));
        });
    }
    return pins;
}

// Scope membership is one atomic write, even when a promotion introduces multiple dependencies.
void LocalParts::bind(const Pins& pins) const
{
    noLinks(scope_ / "refs.lock");
    fs::create_directories(scope_);
    auto lock = sub0platform::FileLock::tryExclusive(scope_ / "refs.lock");
    require(lock && *lock, "catalogue busy or unavailable, retry");
    auto current = bindings();
    const auto before = current.size();
    for (const auto& [name, id] : pins)
        require(current.emplace(name, id).first->second == id, "version already bound to different bytes: " + name);
    if (current.size() == before) return;
    json::Writer w;
    w.beginObject();
    for (const auto& [name, id] : current) w.kv(name, id);
    require(sub0platform::writeFileAtomic(scope_ / "refs.json", w.endObject().take(), true).has_value(), "cannot publish part bindings");
}

bool LocalParts::probe() const { return !bindings().empty(); }

PartRevision LocalParts::readRevision(const std::string& name, const std::string& id) const
{
    const auto text = parts::read(root_ / "objects" / id, "manifest.json");
    require(partDigest(text) == id, "manifest digest mismatch for " + name);
    auto p = parseManifest(text);
    require(p.ref.str() == name && (drafts_ || p.tests > 0), "incorrect part binding for " + name);
    return p;
}

PartRevision LocalParts::inspect(const PartRef& ref) const
{
    const auto pins = bindings();
    require(pins.contains(ref.str()), "unknown part: " + ref.str());
    return readRevision(ref.str(), pins.at(ref.str()));
}

std::vector<PartRevision> LocalParts::search(const PartQuery& query) const
{
    std::vector<PartRevision> result;
    for (const auto& [name, id] : bindings()) {
        auto p = readRevision(name, id);
        if (query.matches(p)) result.push_back(std::move(p));
    }
    return result;
}

PartPackage LocalParts::fetch(const PartRef& ref) const
{
    Pins closure;
    return verified(ref, closure, bindings());
}

PartPackage LocalParts::fetchPinned(const PartRef& ref, const Pins& approved) const
{
    const auto pins = bindings();
    for (const auto& [name, digest] : approved)
        require(pins.contains(name) && pins.at(name) == digest, "project release does not match approval");
    Pins closure;
    return verified(ref, closure, approved);
}

PartPackage LocalParts::verified(const PartRef& ref, Pins& seen, const Pins& pins) const
{
    PartPackage out;
    const auto visit = [&](auto& self, const PartRef& key, const std::string& pin) -> void {
        const auto name = key.str();
        if (auto it = seen.find(name); it != seen.end()) {
            require(!it->second.empty() && it->second == pin, "cyclic or inconsistent dependency: " + name);
            return;
        }
        seen[name] = {};
        require(pins.contains(name), "unknown part: " + name);
        const auto& id = pins.at(name);
        require(pin.empty() || id == pin, "dependency digest mismatch: " + name);
        auto p = readRevision(name, id);
        for (const auto& [dep, digest] : p.dependencies) self(self, PartRef::parse(dep), digest);
        for (const auto& [path, file] : p.files) {
            auto bytes = parts::read(root_ / "objects" / id / "files", path);
            require(file.bytes == static_cast<std::int64_t>(bytes.size()) && partDigest(bytes) == file.sha256, "part digest mismatch: " + path);
            if (pin.empty()) out.contents.emplace(path, std::move(bytes));
        }
        seen[name] = id;
        if (pin.empty()) out.revision = std::move(p);
    };
    visit(visit, ref, {});
    return out;
}

void LocalParts::retain(const PartPackage& part) const
{
    const auto& p = part.revision;
    const auto id = p.digest();
    const auto dest = root_ / "objects" / id;
    noLinks(dest);
    require(drafts_ || p.tests > 0, "unproven part");
    (void)parseManifest(p.manifest());
    require(part.contents.size() == p.files.size() && !p.files.empty(), "incomplete part");
    for (const auto& [name, pin] : p.dependencies)
        require(fetch(PartRef::parse(name)).revision.digest() == pin, "missing dependency: " + name);
    if (!fs::exists(dest)) {
        PartStage tmp(root_);
        save(tmp.path / "manifest.json", p.manifest());
        for (const auto& [path, bytes] : part.contents) {
            validatePath(path);
            require(partDigest(bytes) == p.files.at(path).sha256, "invalid payload: " + path);
            save(tmp.path / "files" / path, bytes);
        }
        try { tmp.publish(dest); }
        catch (const fs::filesystem_error&) {
            if (!fs::exists(dest)) throw; // a concurrent writer may have published the same object
        }
    }
    require(parts::read(dest, "manifest.json") == p.manifest(), "corrupt existing object");
    for (const auto& [path, file] : p.files) {
        auto bytes = parts::read(dest / "files", path);
        require(static_cast<std::int64_t>(bytes.size()) == file.bytes && partDigest(bytes) == file.sha256, "corrupt existing payload: " + path);
    }
    bind({{p.ref.str(), id}});
}

void LocalParts::promote(const PartRef& ref) const
{
    require(!drafts_, "cannot promote an unproven draft");
    Pins closure;
    (void)verified(ref, closure, bindings());
    LocalParts(root_, {}).bind(closure);
}

PartPackage importPart(const fs::path& dir)
{
    PartPackage out;
    auto& p = out.revision;
    p.origin = "in-house";
    std::vector<std::string> sources, tests;
    parts::fields(parts::read(dir, "part.json"), [&](const std::string& k, auto&& v) {
        if (k == "ref") p.ref = PartRef::parse(json::toString(v));
        else if (k == "purpose") p.purpose = json::toString(v);
        else if (k == "contract") p.contract = json::toString(v);
        else if (k == "kit") p.kit = json::toString(v);
        else if (k == "licence") p.licence = json::toString(v);
        else if (k == "sources") sources = parts::strings(v);
        else if (k == "tests") tests = parts::strings(v);
        else throw std::runtime_error("unexpected import field: " + k);
    });
    require(!p.ref.name.empty() && !p.purpose.empty() && !p.contract.empty() && !p.licence.empty() &&
            !sources.empty() && !tests.empty(), "descriptor needs ref, purpose, contract, licence, sources and tests");
    const auto* kit = builtinKits().find(p.kit);
    require(kit != nullptr, "import requires a built-in kit");
    p.targets = kit->targets;
    p.tasks = kit->tasks;
    p.themes = kit->themes;
    p.limits = kit->cannot;
    p.kitHash = kit->contentHash;
    for (const auto& file : sources) {
        require(file.starts_with("src/"), "source must be under src/");
        out.add(file, "source", parts::read(dir, file));
    }
    for (const auto& file : tests) {
        require(file.starts_with("tests/") && file.ends_with(kit->testSuffix) && !kit->file(file), "invalid test path " + file);
        out.add(file, "test", parts::read(dir, file));
    }
    return out;
}

} // namespace sub0squad
