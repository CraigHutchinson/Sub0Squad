#include "sub0squad/kit.hpp"

#include "json_util.hpp"
#include "sub0canvas/content_id.hpp"

#include <algorithm>
#include <charconv>
#include <format>
#include <set>

namespace sub0squad {

namespace {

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
struct Refusal
{
    std::string why;
};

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
    return std::format("{};min={};np={}/{};sf={}/{};sub={}", testerRule, defaultMinTests, nearPassMinTests, nearPassMaxFailPercent, sameFailuresMinTests,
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
        .kv("facts", kit.facts).kv("ownScaffoldBrief", kit.ownScaffoldBrief).kvBool("divideBySections", kit.divideBySections);
    writeStrings(w, "requestWords", kit.requestWords);
    const JudgeRules& j = kit.judge;
    w.key("judge").beginObject().kv("testerRule", j.testerRule).kv("defaultMinTests", j.defaultMinTests).kv("nearPassMinTests", j.nearPassMinTests)
        .kv("nearPassMaxFailPercent", j.nearPassMaxFailPercent).kv("sameFailuresMinTests", j.sameFailuresMinTests)
        .kv("sameFailuresMaxFailPercent", j.sameFailuresMaxFailPercent).kvBool("countSubtests", j.countSubtests).endObject();
    w.endObject();
    return w.take();
}

std::expected<KitManifest, std::string> parseKit(std::string_view manifestJson, std::vector<KitFile> files, const std::map<std::string, std::string>& texts)
{
    KitManifest kit;
    std::string schema, id, where = "the manifest";
    try {
        json::withObject(manifestJson, [&](simdjson::ondemand::object& obj) {
            std::set<std::string> seen;
            const auto strings = [](simdjson::ondemand::value v, std::vector<std::string>& out) {
                for (auto entry : v.get_array()) out.push_back(json::toString(entry));
            };
            const auto longText = [&](simdjson::ondemand::value v) {
                std::string text = json::toString(v);
                constexpr std::string_view kRef = "@file:";
                if (!text.starts_with(kRef)) return text;
                const auto side = texts.find(text.substr(kRef.size()));
                if (side == texts.end()) throw Refusal{std::format("'{}' names a file the kit directory does not have", text)};
                return side->second;
            };
            const auto count = [](simdjson::ondemand::value v, int max) {
                const std::int64_t n = v.get_int64();
                if (n < 0 || n > max) throw Refusal{std::format("{} is outside 0..{}", n, max)};
                return static_cast<int>(n);
            };
            for (auto f : obj) {
                const std::string key{json::keyOf(f)};
                where = std::format("the field '{}'", key);
                if (!seen.insert(key).second) throw Refusal{"given twice"};
                simdjson::ondemand::value v = f.value();
                if (key == "schema") schema = json::toString(v);
                else if (key == "id") id = json::toString(v);
                else if (key == "description") kit.description = json::toString(v);
                else if (key == "runner") kit.runner = json::toString(v);
                else if (key == "targets") strings(v, kit.targets);
                else if (key == "children") strings(v, kit.children);
                else if (key == "needs") strings(v, kit.needs);
                else if (key == "cannot") strings(v, kit.cannot);
                else if (key == "testSuffix") kit.testSuffix = json::toString(v);
                else if (key == "sourceGlob") kit.sourceGlob = json::toString(v);
                else if (key == "deliverableStyle") kit.deliverableStyle = json::toString(v);
                else if (key == "brief") kit.brief = longText(v);
                else if (key == "facts") kit.facts = longText(v);
                else if (key == "ownScaffoldBrief") kit.ownScaffoldBrief = longText(v);
                else if (key == "divideBySections") kit.divideBySections = v.get_bool();
                else if (key == "requestWords") strings(v, kit.requestWords);
                else if (key == "judge") {
                    std::set<std::string> judged;
                    for (auto jf : v.get_object()) {
                        const std::string jk{json::keyOf(jf)};
                        where = std::format("the field 'judge.{}'", jk);
                        if (!judged.insert(jk).second) throw Refusal{"given twice"};
                        simdjson::ondemand::value jv = jf.value();
                        constexpr int kMaxTests = 1'000'000;
                        if (jk == "testerRule") kit.judge.testerRule = json::toString(jv);
                        else if (jk == "defaultMinTests") kit.judge.defaultMinTests = count(jv, kMaxTests);
                        else if (jk == "nearPassMinTests") kit.judge.nearPassMinTests = count(jv, kMaxTests);
                        else if (jk == "nearPassMaxFailPercent") kit.judge.nearPassMaxFailPercent = count(jv, 100);
                        else if (jk == "sameFailuresMinTests") kit.judge.sameFailuresMinTests = count(jv, kMaxTests);
                        else if (jk == "sameFailuresMaxFailPercent") kit.judge.sameFailuresMaxFailPercent = count(jv, 100);
                        else if (jk == "countSubtests") kit.judge.countSubtests = jv.get_bool();
                        else throw Refusal{"unknown"};
                    }
                } else throw Refusal{"unknown"};
            }
        });
    } catch (const simdjson::simdjson_error& e) {
        return std::unexpected(std::format("kit.json is not valid JSON of the expected shape (at {}): {}", where, e.what()));
    } catch (const Refusal& refused) {
        return std::unexpected(std::format("kit.json, {}: {}", where, refused.why));
    }
    if (schema != "kit-1") return std::unexpected(std::format("unsupported kit schema '{}' (kit-1 is the only one)", schema));
    auto parsed = KitId::parse(id);
    if (!parsed) return std::unexpected(std::format("kit.json: {}", parsed.error()));
    kit.id = std::move(*parsed);
    if (kit.runner.empty()) return std::unexpected(std::format("kit {}: no runner is named", kit.id.str()));
    if (kit.judge.testerRule != "share-70" && kit.judge.testerRule != "justified")
        return std::unexpected(std::format("kit {}: unknown tester rule '{}' (share-70 or justified)", kit.id.str(), kit.judge.testerRule));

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

}  // namespace sub0squad
