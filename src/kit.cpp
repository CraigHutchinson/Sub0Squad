#include "sub0squad/kit.hpp"

#include "json_util.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0platform/file.hpp"
#include "sub0squad/registry_files.hpp"
#include "sub0squad/supplied.hpp"

#include <algorithm>
#include <charconv>
#include <format>
#include <iterator>
#include <set>
#include <sstream>
#include <stdexcept>

namespace sub0squad {

namespace {

namespace fs = std::filesystem;

constexpr std::uintmax_t kMaxKitFile = 1024 * 1024;
constexpr std::string_view kFilesDir = "files/";

[[nodiscard]] bool isName(std::string_view text)
{
    return !text.empty() && std::ranges::all_of(text, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; });
}

/// Why `path` may not be a workspace file of a kit; empty when it may.
[[nodiscard]] std::string badPath(std::string_view path)
{
    if (path.empty()) return "an empty path";
    if (path.starts_with('/')) return "an absolute path";
    if (path.contains('\\') || path.contains(':') || path.contains('\0')) return "a path with '\\', ':' or a NUL";
    for (std::size_t from = 0; from <= path.size();) {
        const auto slash = std::min(path.find('/', from), path.size());
        const std::string_view part = path.substr(from, slash - from);
        if (part.empty() || part == "." || part == "..") return "a path with an empty, '.' or '..' part";
        from = slash + 1;
    }
    return {};
}

void writeStrings(json::Writer& w, std::string_view key, const std::vector<std::string>& values)
{
    w.key(key).beginArray();
    for (const auto& v : values) w.str(v);
    w.endArray();
}

/// What a field of the wrong kind or an unknown field throws; caught in parseKit.
struct ManifestRefusal
{
    std::string why;
};

/// Every file under `dir`, by relative path.
[[nodiscard]] std::expected<FileTree, std::string> readTree(const fs::path& dir)
{
    FileTree tree;
    std::error_code ec;
    for (fs::recursive_directory_iterator it{dir, ec}, end; !ec && it != end; it.increment(ec)) {
        const fs::file_status status = it->symlink_status(ec);
        if (ec) break;
        if (fs::is_directory(status)) continue;
        // A link could bring a file from anywhere into every workspace.
        if (!fs::is_regular_file(status)) return std::unexpected(std::format("{}: not a plain file", it->path().string()));
        const std::uintmax_t size = it->file_size(ec);
        if (ec) break;
        if (size > kMaxKitFile) return std::unexpected(std::format("{}: {} bytes, over the {} a kit file may have", it->path().string(), size, kMaxKitFile));
        auto content = sub0platform::readFile(it->path());
        if (!content) return std::unexpected(std::format("{}: cannot be read", it->path().string()));
        tree.emplace(it->path().lexically_relative(dir).generic_string(), std::move(*content));
    }
    if (ec) return std::unexpected(std::format("{}: {}", dir.string(), ec.message()));
    return tree;
}

/// `{"stub": [paths]}`, applied to `files`; why it may not be, else empty.
[[nodiscard]] std::string applyRoles(std::string_view rolesJson, std::vector<KitFile>& files)
{
    std::vector<std::string> stubs;
    try {
        json::withObject(rolesJson, [&](simdjson::ondemand::object& obj) {
            bool seen = false;
            for (auto f : obj) {
                if (json::keyOf(f) != "stub" || seen) throw ManifestRefusal{"only one field, \"stub\", may be given"};
                seen = true;
                for (auto entry : f.value().get_array()) stubs.push_back(json::toString(entry));
            }
        });
    } catch (const simdjson::simdjson_error& e) {
        return e.what();
    } catch (const ManifestRefusal& refused) {
        return refused.why;
    }
    for (const std::string& path : stubs) {
        const auto file = std::ranges::find(files, path, &KitFile::path);
        if (file == files.end()) return std::format("'{}' is not one of the kit's files", path);
        file->role = KitFile::Role::stub;
    }
    return {};
}

/// The parts a manifest names (`"parts": [...]`); empty when it names none. A field of another shape is left to parseKit to refuse.
[[nodiscard]] std::vector<std::string> partsNamed(std::string_view manifestJson)
{
    std::vector<std::string> parts;
    try {
        json::withObject(manifestJson, [&](simdjson::ondemand::object& obj) {
            for (auto f : obj)
                if (json::keyOf(f) == "parts")
                    for (auto entry : f.value().get_array()) parts.push_back(json::toString(entry));
        });
    } catch (const simdjson::simdjson_error&) {
        parts.clear();
    }
    return parts;
}

/// The manifest fields a part may give: what a language, a page or a helper decides. What a kit is chosen by is the kit's alone.
const std::set<std::string, std::less<>> kPartFields{"runner", "testSuffix", "modulePath", "sourceGlob", "planRules", "importPattern", "moduleFiles",
                                                     "stubFunction", "hostCalls", "lineComment", "stubFailure", "needs", "cannot"};

/// The texts a part adds a paragraph to: its file, and the manifest's field.
constexpr std::array<std::pair<std::string_view, std::string_view>, 4> kPartTexts{{{"brief.md", "brief"}, {"facts.md", "facts"}, {"plan.md", "planBrief"}, {"items.md", "planItems"}}};

/// A kit as its sources are read into it, one JSON object after another.
struct ManifestReading
{
    KitManifest kit;
    std::string schema, id;
    std::map<std::string, std::string> givenBy;   ///< each field, by the part that gave it ("" : the kit)
};

/// A text without its last line breaks: they end the file it was in.
[[nodiscard]] std::string withoutEnd(const std::string& text) { return text.substr(0, text.find_last_not_of('\n') + 1); }

/// Reads one source's fields into `into`: a kit's manifest, or with `part` that part's fields. Why it may not be (" ..." or ", ..." after the file's name), else empty.
[[nodiscard]] std::string readFields(std::string_view manifestJson, const std::map<std::string, std::string>& texts, const std::string& part, ManifestReading& into)
{
    KitManifest& kit = into.kit;
    std::string where = "the manifest";
    try {
        json::withObject(manifestJson, [&](simdjson::ondemand::object& obj) {
            const auto strings = [](simdjson::ondemand::value v, std::vector<std::string>& out) {
                for (auto entry : v.get_array()) out.push_back(json::toString(entry));
            };
            const auto longText = [&](simdjson::ondemand::value v) {
                std::string text = json::toString(v);
                constexpr std::string_view kRef = "@file:";
                if (!text.starts_with(kRef)) return text;
                const auto side = texts.find(text.substr(kRef.size()));
                if (side == texts.end()) throw ManifestRefusal{std::format("'{}' names a file the kit directory does not have", text)};
                return withoutEnd(side->second);
            };
            const auto count = [](simdjson::ondemand::value v, int max) {
                const std::int64_t n = v.get_int64();
                if (n < 0 || n > max) throw ManifestRefusal{std::format("{} is outside 0..{}", n, max)};
                return static_cast<int>(n);
            };
            for (auto f : obj) {
                const std::string key{json::keyOf(f)};
                where = std::format("the field '{}'", key);
                if (!part.empty() && !kPartFields.contains(key)) throw ManifestRefusal{"a part may not give it"};
                const auto entries = [&](simdjson::ondemand::value v, std::vector<std::string>& out) {   // joined, each entry with one source
                    for (auto entry : v.get_array()) {
                        out.push_back(json::toString(entry));
                        if (std::ranges::count(out, out.back()) > 1) throw ManifestRefusal{std::format("'{}' is given twice", out.back())};
                    }
                };
                const bool joins = key == "needs" || key == "cannot";
                if (const auto [at, fresh] = into.givenBy.emplace(key, part); !fresh) {
                    if (at->second == part) throw ManifestRefusal{"given twice"};
                    if (!joins) throw ManifestRefusal{std::format("given twice: part '{}' gives it too", at->second)};
                    at->second = part;
                }
                simdjson::ondemand::value v = f.value();
                if (key == "schema") into.schema = json::toString(v);
                else if (key == "id") into.id = json::toString(v);
                else if (key == "description") kit.description = json::toString(v);
                else if (key == "runner") kit.runner = json::toString(v);
                else if (key == "targets") strings(v, kit.targets);
                else if (key == "children") strings(v, kit.children);
                else if (key == "needs") entries(v, kit.needs);
                else if (key == "cannot") entries(v, kit.cannot);
                else if (key == "testSuffix") kit.testSuffix = json::toString(v);
                else if (key == "sourceGlob") kit.sourceGlob = json::toString(v);
                else if (key == "deliverableStyle") kit.deliverableStyle = json::toString(v);
                else if (key == "brief") kit.brief = longText(v);
                else if (key == "facts") kit.facts = longText(v);
                else if (key == "ownScaffoldBrief") kit.ownScaffoldBrief = longText(v);
                else if (key == "divideBySections") kit.divideBySections = v.get_bool();
                else if (key == "planRules") kit.planRules = json::toString(v);
                else if (key == "modulePath") kit.modulePath = json::toString(v);
                else if (key == "importPattern") kit.importPattern = json::toString(v);
                else if (key == "moduleFiles") strings(v, kit.moduleFiles);
                else if (key == "stubFunction") kit.stubFunction = json::toString(v);
                else if (key == "hostCalls") strings(v, kit.hostCalls);
                else if (key == "lineComment") kit.lineComment = json::toString(v);
                else if (key == "stubFailure") kit.stubFailure = json::toString(v);
                else if (key == "planBrief") kit.planBrief = longText(v);
                else if (key == "planItems") kit.planItems = longText(v);
                else if (key == "requestWords") strings(v, kit.requestWords);
                else if (key == "tasks") strings(v, kit.tasks);
                else if (key == "themes") strings(v, kit.themes);
                else if (key == "authorDiscipline") kit.authorDiscipline = json::toString(v);
                else if (key == "discoveryBrief") kit.discoveryBrief = longText(v);
                else if (key == "parts") {   // resolved by the directory reader (kitFromTree): what they give, not their names, is the kit
                    std::vector<std::string> ignored;
                    strings(v, ignored);
                }
                else if (key == "judge") {
                    std::set<std::string> judged;
                    for (auto jf : v.get_object()) {
                        const std::string jk{json::keyOf(jf)};
                        where = std::format("the field 'judge.{}'", jk);
                        if (!judged.insert(jk).second) throw ManifestRefusal{"given twice"};
                        simdjson::ondemand::value jv = jf.value();
                        constexpr int kMaxTests = 1'000'000;
                        if (jk == "testerRule") throw ManifestRefusal{"testerRule is retired: write \"testRule\": \"intent\" (the test-intent rule is the only rule)"};
                        else if (jk == "testRule") kit.judge.testRule = json::toString(jv);
                        else if (jk == "defaultMinTests") kit.judge.defaultMinTests = count(jv, kMaxTests);
                        else if (jk == "nearPassMinTests") kit.judge.nearPassMinTests = count(jv, kMaxTests);
                        else if (jk == "nearPassMaxFailPercent") kit.judge.nearPassMaxFailPercent = count(jv, 100);
                        else if (jk == "sameFailuresMinTests") kit.judge.sameFailuresMinTests = count(jv, kMaxTests);
                        else if (jk == "sameFailuresMaxFailPercent") kit.judge.sameFailuresMaxFailPercent = count(jv, 100);
                        else if (jk == "countSubtests") kit.judge.countSubtests = jv.get_bool();
                        else throw ManifestRefusal{"unknown"};
                    }
                } else throw ManifestRefusal{"unknown"};
            }
        });
    } catch (const simdjson::simdjson_error& e) {
        return std::format(" is not valid JSON of the expected shape (at {}): {}", where, e.what());
    } catch (const ManifestRefusal& refused) {
        return std::format(", {}: {}", where, refused.why);
    }
    return {};
}

/// The kit of what was read: checked, its files sorted, its content hash taken.
[[nodiscard]] std::expected<KitManifest, std::string> finishKit(ManifestReading reading, std::vector<KitFile> files);

/// The fields of a JSON object, each as its escaped key and its value's JSON text, in order. Throws simdjson::simdjson_error on malformed input.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> rawFields(std::string_view objectJson)
{
    std::vector<std::pair<std::string, std::string>> fields;
    json::withObject(objectJson, [&](simdjson::ondemand::object& obj) {
        for (auto entry : obj) {
            simdjson::ondemand::field f = entry;
            const std::string key{f.escaped_key()};
            std::string_view value = f.value().raw_json();
            while (!value.empty() && std::string_view{" \t\r\n"}.contains(value.back())) value.remove_suffix(1);
            fields.emplace_back(key, std::string{value});
        }
    });
    return fields;
}

/// The object of `fields` without the one at `skip` (none when it is past the end).
[[nodiscard]] std::string objectWithout(const std::vector<std::pair<std::string, std::string>>& fields, std::size_t skip)
{
    std::string text = "{";
    for (std::size_t i = 0; i < fields.size(); ++i)
        if (i != skip) text += std::format("{}\"{}\":{}", text.size() > 1 ? "," : "", fields[i].first, fields[i].second);
    return text + "}";
}

/// A directory's files by what they are: `manifest` (kit.json or part.json), roles applied. Why it may not be one, else empty.
[[nodiscard]] std::string sortTree(const FileTree& tree, std::string_view manifestName, std::string& manifest, std::map<std::string, std::string>& texts, std::vector<KitFile>& files)
{
    for (const auto& [path, content] : tree) {
        if (path.starts_with(kFilesDir)) files.push_back({path.substr(kFilesDir.size()), content});
        else if (path == manifestName) manifest = content;
        else if (path.contains('/')) return std::format("'{}' is outside files/", path);
        else if (path != "roles.json") texts.emplace(path, content);
    }
    return {};
}

/// `text`, then `more` as a paragraph of its own.
void addParagraph(std::string& text, const std::string& more) { text += (text.empty() ? "" : "\n") + more; }

/// The kit a directory's files make, read from disk or embedded: what the parts it names give, then its own fields, texts and files, then the roles.
[[nodiscard]] std::expected<KitManifest, std::string> kitFromTree(const FileTree& tree, const KitParts& parts = kitParts())
{
    std::vector<KitFile> files;
    std::map<std::string, std::string> texts;
    std::string manifest;
    if (const std::string why = sortTree(tree, "kit.json", manifest, texts, files); !why.empty()) return std::unexpected(why);
    if (manifest.empty()) return std::unexpected(std::string{"there is no kit.json"});

    ManifestReading reading;
    std::vector<KitSource> given, paragraphs, laid;
    for (const KitFile& f : files) laid.push_back({std::string{kFilesDir} + f.path, {}, {}});
    std::vector<const std::pair<const std::string, KitPart>*> named;
    for (const std::string& name : partsNamed(manifest)) {
        const auto part = parts.find(name);
        if (part == parts.end()) return std::unexpected(std::format("'{}' is not a kit part (registry/parts)", name));
        if (std::ranges::contains(named, &*part)) return std::unexpected(std::format("part '{}' is named twice", name));
        named.push_back(&*part);
        for (const KitFile& f : part->second.files) {
            if (const auto had = std::ranges::find(files, f.path, &KitFile::path); had != files.end()) {
                const auto by = std::ranges::find(laid, std::string{kFilesDir} + f.path, &KitSource::field);
                return std::unexpected(std::format("part '{}' gives '{}', which {} already has", name, f.path, by->part.empty() ? "the kit" : "part '" + by->part + "'"));
            }
            files.push_back(f);
            laid.push_back({std::string{kFilesDir} + f.path, name, {}});
        }
        if (part->second.fields.empty()) continue;
        if (const std::string why = readFields(part->second.fields, {}, name, reading); !why.empty())
            return std::unexpected(std::format("part '{}', part.json{}", name, why));
        for (auto& [field, value] : rawFields(part->second.fields)) given.push_back({field, name, value});
    }
    if (const std::string why = readFields(manifest, texts, {}, reading); !why.empty()) return std::unexpected("kit.json" + why);

    // A text is the kit's own words, then each part's paragraph: how to use what the part gives.
    KitManifest& kit = reading.kit;
    const std::map<std::string, std::string*, std::less<>> longTexts{{"brief", &kit.brief},           {"facts", &kit.facts},         {"ownScaffoldBrief", &kit.ownScaffoldBrief},
                                                                    {"planBrief", &kit.planBrief},   {"planItems", &kit.planItems}, {"discoveryBrief", &kit.discoveryBrief}};
    for (auto& [field, value] : rawFields(manifest)) {
        if (field == "schema" || field == "parts") continue;
        if (const auto text = longTexts.find(field); text != longTexts.end()) paragraphs.push_back({field, {}, *text->second});
        else given.push_back({field, {}, value});
    }
    for (const auto* part : named)
        for (const auto& [field, paragraph] : part->second.texts) {
            addParagraph(*longTexts.at(field), paragraph);
            paragraphs.push_back({field, part->first, paragraph});
            if (field == "brief" && !kit.ownScaffoldBrief.empty()) addParagraph(kit.ownScaffoldBrief, paragraph);   // it stands in for the brief
        }

    if (const auto roles = tree.find("roles.json"); roles != tree.end())
        if (const std::string why = applyRoles(roles->second, files); !why.empty()) return std::unexpected(std::format("roles.json: {}", why));
    auto resolved = finishKit(std::move(reading), std::move(files));
    if (resolved)
        for (auto* pieces : {&given, &paragraphs, &laid}) std::ranges::move(*pieces, std::back_inserter(resolved->sources));
    return resolved;
}

/// The kit of the directory `<name>` ("family/kind@n"), whose id must be that name.
[[nodiscard]] std::expected<KitManifest, std::string> kitNamed(const std::string& name, const FileTree& tree)
{
    auto kit = kitFromTree(tree);
    if (kit && kit->id.str() != name) return std::unexpected(std::format("its id is {}, not the directory's", kit->id.str()));
    return kit;
}

/// The directories of `dir` in name order, hidden and half-written ones left out.
[[nodiscard]] std::expected<std::vector<fs::path>, std::string> subDirs(const fs::path& dir)
{
    std::vector<fs::path> dirs;
    std::error_code ec;
    for (fs::directory_iterator it{dir, ec}, end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (it->is_directory(ec) && !name.starts_with('.') && !name.ends_with(".new")) dirs.push_back(it->path());
    }
    if (ec) return std::unexpected(std::format("{}: {}", dir.string(), ec.message()));
    std::ranges::sort(dirs);
    return dirs;
}

}  // namespace

std::string KitId::str() const
{
    return std::format("{}/{}@{}", family, kind, version);
}

std::expected<KitId, std::string> KitId::parse(std::string_view text)
{
    const auto refuse = [&] { return std::unexpected(std::format("'{}' is not a kit id (family/kind@version, for example web/app@1)", text)); };
    const auto slash = text.find('/');
    const auto at = text.find('@');
    if (slash == std::string_view::npos || at == std::string_view::npos || at < slash) return refuse();
    const std::string_view family = text.substr(0, slash), kind = text.substr(slash + 1, at - slash - 1), number = text.substr(at + 1);
    int version = 0;
    const auto [end, error] = std::from_chars(number.data(), number.data() + number.size(), version);
    if (!isName(family) || !isName(kind) || error != std::errc{} || end != number.data() + number.size() || version < 1 || number.starts_with('0')) return refuse();
    return KitId{std::string{family}, std::string{kind}, version};
}

std::string JudgeRules::id() const
{
    return std::format("{};min={};np={}/{};sf={}/{};sub={}", testRule, defaultMinTests, nearPassMinTests, nearPassMaxFailPercent, sameFailuresMinTests,
                       sameFailuresMaxFailPercent, countSubtests ? 1 : 0);
}

const KitFile* KitManifest::file(std::string_view path) const
{
    const auto it = std::ranges::find(files, path, &KitFile::path);
    return it == files.end() ? nullptr : &*it;
}

std::vector<std::string> KitManifest::instrumentPaths() const
{
    std::vector<std::string> paths;
    for (const auto& f : files)
        if (f.role == KitFile::Role::instrument) paths.push_back(f.path);
    return paths;
}

std::string toJson(const KitManifest& kit)
{
    json::Writer w;
    w.beginObject().kv("schema", "kit-1").kv("id", kit.id.str()).kv("description", kit.description).kv("runner", kit.runner);
    writeStrings(w, "targets", kit.targets);
    writeStrings(w, "children", kit.children);
    writeStrings(w, "needs", kit.needs);
    writeStrings(w, "cannot", kit.cannot);
    w.kv("testSuffix", kit.testSuffix).kv("sourceGlob", kit.sourceGlob).kv("deliverableStyle", kit.deliverableStyle).kv("brief", kit.brief)
        .kv("facts", kit.facts).kv("ownScaffoldBrief", kit.ownScaffoldBrief).kvBool("divideBySections", kit.divideBySections).kv("planRules", kit.planRules)
        .kv("planBrief", kit.planBrief);
    if (!kit.planItems.empty()) w.kv("planItems", kit.planItems);
    if (!kit.modulePath.empty()) w.kv("modulePath", kit.modulePath);
    if (!kit.importPattern.empty()) w.kv("importPattern", kit.importPattern);
    if (!kit.moduleFiles.empty()) {
        w.key("moduleFiles").beginArray();
        for (const auto& file : kit.moduleFiles) w.str(file);
        w.endArray();
    }
    if (!kit.stubFunction.empty()) w.kv("stubFunction", kit.stubFunction);
    if (!kit.hostCalls.empty()) writeStrings(w, "hostCalls", kit.hostCalls);
    if (!kit.lineComment.empty()) w.kv("lineComment", kit.lineComment).kv("stubFailure", kit.stubFailure);
    writeStrings(w, "requestWords", kit.requestWords);
    if (!kit.tasks.empty()) writeStrings(w, "tasks", kit.tasks);
    if (!kit.themes.empty()) writeStrings(w, "themes", kit.themes);
    if (!kit.authorDiscipline.empty()) w.kv("authorDiscipline", kit.authorDiscipline);
    if (!kit.discoveryBrief.empty()) w.kv("discoveryBrief", kit.discoveryBrief);
    const JudgeRules& j = kit.judge;
    w.key("judge").beginObject().kv("testRule", j.testRule).kv("defaultMinTests", j.defaultMinTests).kv("nearPassMinTests", j.nearPassMinTests)
        .kv("nearPassMaxFailPercent", j.nearPassMaxFailPercent).kv("sameFailuresMinTests", j.sameFailuresMinTests)
        .kv("sameFailuresMaxFailPercent", j.sameFailuresMaxFailPercent).kvBool("countSubtests", j.countSubtests).endObject();
    w.endObject();
    return w.take();
}

std::string describeKit(const KitManifest& kit)
{
    const auto joined = [](const std::vector<std::string>& values, std::string_view between) {
        std::string out;
        for (const auto& v : values) out += (out.empty() ? std::string{} : std::string{between}) + v;
        return out;
    };
    std::string s = std::format("- \"{}\" (test files end in \"{}\"; runs in: {}): {}\n", kit.id.str(), kit.testSuffix, joined(kit.targets, ", "),
                                kit.ownScaffoldBrief.empty() ? kit.brief : kit.ownScaffoldBrief);
    if (!kit.cannot.empty()) s += "  It cannot: " + joined(kit.cannot, "; ") + ".\n";
    if (const std::string supplied = suppliedView(kit, SuppliedDetail::index); !supplied.empty()) s += "  " + supplied + "\n";
    if (!kit.children.empty()) s += "  A project of it may also contain: " + joined(kit.children, ", ") + ".\n";
    if (!kit.planBrief.empty()) s += "  Its plan must supply: " + kit.planBrief + "\n";
    if (!kit.planItems.empty()) s += "  Its items: " + kit.planItems + "\n";
    return s;
}

std::expected<KitManifest, std::string> parseKit(std::string_view manifestJson, std::vector<KitFile> files, const std::map<std::string, std::string>& texts)
{
    ManifestReading reading;
    if (const std::string why = readFields(manifestJson, texts, {}, reading); !why.empty()) return std::unexpected("kit.json" + why);
    return finishKit(std::move(reading), std::move(files));
}

namespace {

std::expected<KitManifest, std::string> finishKit(ManifestReading reading, std::vector<KitFile> files)
{
    KitManifest kit = std::move(reading.kit);
    const std::string &schema = reading.schema, &id = reading.id;
    if (schema != "kit-1") return std::unexpected(std::format("unsupported kit schema '{}' (kit-1 is the only one)", schema));
    auto parsed = KitId::parse(id);
    if (!parsed) return std::unexpected(std::format("kit.json: {}", parsed.error()));
    kit.id = std::move(*parsed);
    if (kit.authorDiscipline.size() > 32 || !std::ranges::all_of(kit.authorDiscipline, [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
        }))
        return std::unexpected("kit authorDiscipline must use lower-case ASCII letters, digits or hyphens");
    if (kit.runner.empty()) return std::unexpected(std::format("kit {}: no runner is named", kit.id.str()));
    if (kit.lineComment.empty() != kit.stubFailure.empty())
        return std::unexpected(std::format("kit {}: lineComment and stubFailure say the test rule together: give both or neither", kit.id.str()));
    if (kit.judge.testRule != kTestRule)
        return std::unexpected(std::format("kit {}: unknown test rule '{}' (intent is the only rule)", kit.id.str(), kit.judge.testRule));

    if (!kit.planRules.empty() && kit.planRules != "cpp-interface" && kit.planRules != "web-modules")
        return std::unexpected(std::format("kit {}: unknown plan rules '{}' (cpp-interface or web-modules)", kit.id.str(), kit.planRules));

    std::ranges::sort(files, {}, &KitFile::path);
    for (std::size_t i = 0; i < files.size(); ++i) {
        if (const std::string why = badPath(files[i].path); !why.empty()) return std::unexpected(std::format("kit {}: file '{}' is {}", kit.id.str(), files[i].path, why));
        if (i > 0 && files[i].path == files[i - 1].path) return std::unexpected(std::format("kit {}: file '{}' is given twice", kit.id.str(), files[i].path));
    }
    kit.files = std::move(files);

    // Every part carries its length, so no two different kits can give the same bytes.
    std::string hashed;
    const auto add = [&](std::string_view part) { hashed += std::format("{}:", part.size()); hashed += part; };
    add(toJson(kit));
    for (const auto& f : kit.files) {
        add(f.path);
        add(f.role == KitFile::Role::stub ? "stub" : "instrument");
        add(f.content);
    }
    kit.contentHash = sub0canvas::contentId(hashed);
    return kit;
}

}  // namespace

std::expected<KitManifest, std::string> readKitDir(const std::filesystem::path& dir)
{
    const auto tree = readTree(dir);
    if (!tree) return std::unexpected(tree.error());
    auto kit = kitFromTree(*tree);
    if (!kit) return std::unexpected(std::format("kit directory {}: {}", dir.string(), kit.error()));
    return kit;
}

std::vector<std::string> restatedFields(const FileTree& kitDir)
{
    const auto whole = kitFromTree(kitDir);
    if (!whole) return {};
    std::vector<std::string> restated;
    // Every field of `object`, taken away in turn: `unchanged` says whether the kit resolved without it is the same.
    const auto tryEach = [&](const std::string& object, const std::string& label, const auto& unchanged) {
        const auto fields = rawFields(object);
        for (std::size_t i = 0; i < fields.size(); ++i) {
            if (unchanged(objectWithout(fields, i))) {
                restated.push_back(label + fields[i].first);
                continue;
            }
            if (!fields[i].second.starts_with('{')) continue;
            // An object (the judge's rules): each of its fields may restate its default while another does not.
            const auto inner = rawFields(fields[i].second);
            for (std::size_t j = 0; j < inner.size(); ++j) {
                auto outer = fields;
                outer[i].second = objectWithout(inner, j);
                if (unchanged(objectWithout(outer, outer.size()))) restated.push_back(label + fields[i].first + "." + inner[j].first);
            }
        }
    };
    const auto same = [&](const std::expected<KitManifest, std::string>& kit) { return kit && kit->contentHash == whole->contentHash; };
    const std::string& manifest = kitDir.at("kit.json");
    tryEach(manifest, "", [&](std::string text) {
        FileTree changed = kitDir;
        changed["kit.json"] = std::move(text);
        return same(kitFromTree(changed));
    });
    for (const std::string& name : partsNamed(manifest))
        if (const std::string& fields = kitParts().at(name).fields; !fields.empty())
            tryEach(fields, "part " + name + ": ", [&](std::string text) {
                KitParts changed = kitParts();
                changed.at(name).fields = std::move(text);
                return same(kitFromTree(kitDir, changed));
            });
    return restated;
}

std::expected<void, std::string> writeKitDir(const KitManifest& kit, const std::filesystem::path& dir)
{
    // A manifest built by hand has not been through parseKit: no path of it may leave the directory.
    for (const KitFile& f : kit.files)
        if (const std::string why = badPath(f.path); !why.empty()) return std::unexpected(std::format("kit {}: file '{}' is {}", kit.id.str(), f.path, why));
    fs::path staging = dir;
    staging += ".new";
    const auto remove = [](const fs::path& p) -> std::expected<void, std::string> {
        if (const auto done = sub0platform::removeTree(p); !done) return std::unexpected(std::format("{}: {}", p.string(), done.error().message));
        return {};
    };
    if (auto gone = remove(staging); !gone) return gone;
    const auto write = [&](const fs::path& path, std::string_view text) -> std::expected<void, std::string> {
        if (const auto done = sub0platform::writeFile(path, text); !done) return std::unexpected(std::format("{}: {}", path.string(), done.error().message));
        return {};
    };
    if (auto done = write(staging / "kit.json", toJson(kit)); !done) return done;
    std::vector<std::string> stubs;
    for (const KitFile& f : kit.files) {
        if (auto done = write(staging / "files" / f.path, f.content); !done) return done;
        if (f.role == KitFile::Role::stub) stubs.push_back(f.path);
    }
    if (!stubs.empty()) {
        json::Writer w;
        w.beginObject();
        writeStrings(w, "stub", stubs);
        w.endObject();
        if (auto done = write(staging / "roles.json", w.take()); !done) return done;
    }
    if (auto gone = remove(dir); !gone) return gone;
    std::error_code ec;
    fs::rename(staging, dir, ec);
    if (ec) return std::unexpected(std::format("{}: {}", dir.string(), ec.message()));
    return {};
}

std::expected<KitCatalogue, std::string> KitCatalogue::load(const std::filesystem::path& userDir)
{
    KitCatalogue catalogue;
    for (const auto& [name, tree] : embeddedDirs("kits", 2)) {
        auto kit = kitNamed(name, tree);
        if (!kit) return std::unexpected(std::format("built-in kit {}: {}", name, kit.error()));
        catalogue.kits_.push_back(std::move(*kit));
    }
    const std::size_t builtins = catalogue.kits_.size();
    auto extra = readSnapshot(userDir);
    if (!extra) return std::unexpected(extra.error());
    for (auto& kit : extra->kits_) {
        for (std::size_t i = 0; i < builtins; ++i)
            if (catalogue.kits_[i].id == kit.id) return std::unexpected(std::format("kit directory {}: {} is a built-in kit and may not be replaced", userDir.string(), kit.id.str()));
        catalogue.kits_.push_back(std::move(kit));
    }
    std::ranges::sort(catalogue.kits_, {}, &KitManifest::id);
    return catalogue;
}

std::expected<KitCatalogue, std::string> KitCatalogue::readSnapshot(const std::filesystem::path& dir)
{
    KitCatalogue catalogue;
    std::error_code ec;
    if (dir.empty() || !fs::exists(dir, ec)) return catalogue;
    const auto families = subDirs(dir);
    if (!families) return std::unexpected(families.error());
    for (const fs::path& family : *families) {
        const auto kinds = subDirs(family);
        if (!kinds) return std::unexpected(kinds.error());
        for (const fs::path& kind : *kinds) {
            const std::string name = family.filename().string() + "/" + kind.filename().string();
            const auto tree = readTree(kind);
            if (!tree) return std::unexpected(tree.error());
            auto kit = kitNamed(name, *tree);
            if (!kit) return std::unexpected(std::format("kit directory {}: {}", kind.string(), kit.error()));
            catalogue.kits_.push_back(std::move(*kit));
        }
    }
    std::ranges::sort(catalogue.kits_, {}, &KitManifest::id);
    return catalogue;
}

const KitManifest* KitCatalogue::find(const KitId& id) const
{
    const auto it = std::ranges::find(kits_, id, &KitManifest::id);
    return it == kits_.end() ? nullptr : &*it;
}

const KitManifest* KitCatalogue::find(std::string_view text) const
{
    const auto id = KitId::parse(text);
    return id ? find(*id) : nullptr;
}

namespace {

char asciiLower(char c)
{
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
}

bool sameFacet(std::string_view left, std::string_view right)
{
    return std::ranges::equal(left, right, {}, asciiLower, asciiLower);
}

bool matchesFacet(std::span<const std::string> values, std::string_view filter)
{
    return filter.empty() || std::ranges::any_of(values, [&](std::string_view value) { return sameFacet(value, filter); });
}

void addKitWords(std::set<std::string>& words, std::string_view text)
{
    std::string word;
    for (const char raw : text) {
        const char c = asciiLower(raw);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) word += c;
        else if (!word.empty()) {
            words.insert(word);
            word.clear();
        }
    }
    if (!word.empty()) words.insert(std::move(word));
}

std::set<std::string> kitWords(std::string_view text)
{
    std::set<std::string> words;
    addKitWords(words, text);
    return words;
}

std::string joinedFacets(std::span<const std::string> values)
{
    std::string text;
    for (const auto& value : values) text += (text.empty() ? "" : ", ") + value;
    return text;
}

std::string clipKitSummary(std::string_view text, std::size_t limit)
{
    if (text.size() <= limit) return std::string{text};
    while ((static_cast<unsigned char>(text[limit]) & 0xc0) == 0x80) --limit;
    return std::string{text.substr(0, limit)} + "…";
}

std::string kitPlanningDetail(const KitManifest& kit)
{
    std::string detail = describeKit(kit);
    if (!kit.needs.empty()) detail += "  Needs: " + joinedFacets(kit.needs) + "\n";
    if (!kit.discoveryBrief.empty()) detail += "  Specialist guidance: " + kit.discoveryBrief + "\n";
    return detail;
}

}  // namespace

bool KitQuery::set(std::string_view key, std::string_view value)
{
    for (const auto& [name, field] : {std::pair<std::string_view, std::string_view*>{"task", &task}, {"theme", &theme},
                                    {"target", &target}, {"runner", &runner}, {"query", &text}}) {
        if (key != name) continue;
        if (!field->empty() || value.empty()) return false;
        *field = value;
        return true;
    }
    return false;
}

std::vector<const KitManifest*> KitCatalogue::query(const KitQuery& filters) const
{
    const auto searchWords = kitWords(filters.text);
    const auto requestWords = kitWords(filters.suggestFor);
    std::vector<std::pair<const KitManifest*, std::size_t>> matches;
    for (const auto& kit : kits_) {
        if (!matchesFacet(kit.tasks, filters.task) || !matchesFacet(kit.themes, filters.theme) ||
            !matchesFacet(kit.targets, filters.target) || (!filters.runner.empty() && !sameFacet(kit.runner, filters.runner))) continue;
        if (!filters.text.empty()) {
            auto words = kitWords(kit.id.str());
            addKitWords(words, kit.runner);
            // Legacy kits have only a short description to say what they provide.
            if (kit.tasks.empty() && kit.themes.empty()) addKitWords(words, kit.description);
            for (const auto* facet : {&kit.tasks, &kit.themes, &kit.targets})
                for (const auto& value : *facet) addKitWords(words, value);
            if (searchWords.empty() || !std::ranges::includes(words, searchWords)) continue;
        }
        std::size_t score = 0;
        if (!filters.suggestFor.empty()) {
            if (filters.suggestFor.contains(kit.id.str())) score += 10;
            for (const auto* facet : {&kit.tasks, &kit.themes}) {
                for (const auto& value : *facet) {
                    const auto words = kitWords(value);
                    if (!words.empty() && std::ranges::includes(requestWords, words)) score += words.size();
                }
            }
            if (score == 0) continue;
        }
        matches.emplace_back(&kit, score);
    }
    std::ranges::stable_sort(matches, std::greater<>{}, &std::pair<const KitManifest*, std::size_t>::second);
    std::vector<const KitManifest*> result;
    for (const auto& [kit, score] : matches) result.push_back(kit);
    return result;
}

std::string kitIndex(std::span<const KitManifest* const> kits, bool asJson)
{
    if (asJson) {
        json::Writer w;
        w.beginArray();
        for (const auto* kit : kits) {
            w.beginObject().kv("id", kit->id.str()).kv("description", kit->description).kv("runner", kit->runner);
            writeStrings(w, "tasks", kit->tasks);
            writeStrings(w, "themes", kit->themes);
            writeStrings(w, "targets", kit->targets);
            w.endObject();
        }
        return w.endArray().take();
    }
    if (kits.empty()) return "No matching kits.\n";
    std::string index;
    for (const auto* kit : kits) {
        index += std::format("- {} ({}; {}): {}\n", kit->id.str(), joinedFacets(kit->targets), kit->runner, kit->description);
        if (!kit->tasks.empty()) index += "  Tasks: " + joinedFacets(kit->tasks) + "\n";
        if (!kit->themes.empty()) index += "  Themes: " + joinedFacets(kit->themes) + "\n";
    }
    return index;
}

std::string kitIndexPage(std::span<const KitManifest* const> kits, std::size_t page)
{
    constexpr std::size_t pageSize = 12;
    if (kits.empty()) return "No matching kits.\n";
    const auto pages = (kits.size() - 1) / pageSize + 1;
    if (page == 0 || page > pages) return std::format("Page is outside 1-{}.\n", pages);
    const auto offset = (page - 1) * pageSize;
    std::string text = std::format("Page {} of {} ({} matching kits)\n", page, pages, kits.size());
    for (const auto* kit : kits.subspan(offset, std::min(pageSize, kits.size() - offset))) {
        text += std::format("- {}: {} [target={}; runner={}", kit->id.str(), clipKitSummary(kit->description, 160),
                            clipKitSummary(joinedFacets(kit->targets), 36), clipKitSummary(kit->runner, 24));
        if (!kit->tasks.empty()) text += "; task=" + clipKitSummary(joinedFacets(kit->tasks), 42);
        if (!kit->themes.empty()) text += "; theme=" + clipKitSummary(joinedFacets(kit->themes), 64);
        text += "]\n";
    }
    return text;
}

std::string kitDetail(const KitManifest& kit, bool asJson)
{
    if (asJson) {
        json::Writer w;
        w.beginObject().kvRaw("manifest", toJson(kit)).kv("contentHash", kit.contentHash).key("files").beginArray();
        for (const auto& file : kit.files)
            w.beginObject().kv("path", file.path).kv("role", file.role == KitFile::Role::stub ? "stub" : "instrument").endObject();
        return w.endArray().endObject().take();
    }
    const std::array row{&kit};
    std::string detail = kitIndex(row) + kitPlanningDetail(kit) +
                         std::format("runner: {}\ncontent: {}\nfiles:\n", kit.runner, kit.contentHash);
    for (const auto& file : kit.files)
        detail += std::format("  {:<10} {}\n", file.role == KitFile::Role::stub ? "stub" : "instrument", file.path);
    return detail;
}

std::string kitSources(const KitManifest& kit)
{
    std::string out = std::format("{} (content {})\n", kit.id.str(), kit.contentHash);
    for (const KitSource& piece : kit.sources) {
        out += std::format("{:<34} {}\n", piece.field, piece.part.empty() ? "the kit" : "part " + piece.part);
        std::istringstream lines{piece.value};
        for (std::string line; std::getline(lines, line);) out += "    " + line + "\n";
    }
    return out;
}

std::string kitPlanningIndex(const KitCatalogue& kits, std::string_view request)
{
    std::string text = "Kits in this workflow (choose the exact ID that fits; follow any explicitly requested platform):\n";
    text += kitIndexPage(kits.query());
    const auto suggested = kits.query({.suggestFor = request});
    if (!suggested.empty()) {
        text += "\nPossible fits for this request (inspect their constraints before choosing):\n";
        for (const auto* kit : std::span{suggested}.first(std::min<std::size_t>(suggested.size(), 2))) {
            const auto detail = kitPlanningDetail(*kit);
            if (detail.size() <= 2500) text += detail;
            else {
                text += "- " + kit->id.str() + " (inspect the full detail)\n";
                if (!kit->discoveryBrief.empty() && kit->discoveryBrief.size() <= 640)
                    text += "  Specialist guidance: " + kit->discoveryBrief + "\n";
            }
        }
    }
    return text;
}

const KitCatalogue& builtinKits()
{
    static const KitCatalogue catalogue = [] {
        auto loaded = KitCatalogue::load({});
        if (!loaded) throw std::runtime_error(loaded.error());
        return std::move(*loaded);
    }();
    return catalogue;
}

const KitParts& kitParts()
{
    static const KitParts parts = [] {
        KitParts all;
        for (const auto& [name, tree] : embeddedDirs("parts", 1)) {
            const auto refuse = [&](const std::string& why) { throw std::runtime_error(std::format("kit part {}: {}", name, why)); };
            KitPart part;
            std::map<std::string, std::string> texts;
            if (const std::string why = sortTree(tree, "part.json", part.fields, texts, part.files); !why.empty()) refuse(why);
            for (const auto& [file, text] : texts) {
                const auto known = std::ranges::find(kPartTexts, file, &std::pair<std::string_view, std::string_view>::first);
                if (known == kPartTexts.end()) refuse(std::format("'{}' is no text of a part", file));
                part.texts.emplace(known->second, withoutEnd(text));
            }
            if (const auto roles = tree.find("roles.json"); roles != tree.end())
                if (const std::string why = applyRoles(roles->second, part.files); !why.empty()) refuse("roles.json: " + why);
            all.emplace(name, std::move(part));
        }
        return all;
    }();
    return parts;
}

const KitManifest& builtinKit(std::string_view id)
{
    const KitManifest* kit = builtinKits().find(id);
    if (kit == nullptr) throw std::runtime_error(std::format("there is no built-in kit '{}'", id));
    return *kit;
}

}  // namespace sub0squad
