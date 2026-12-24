#include "sub0squad/fixtures.hpp"

#include "json_util.hpp"

#include <algorithm>
#include <format>
#include <set>
#include <stdexcept>

namespace sub0squad {

namespace {

constexpr std::string_view kFilesDir = "files/";
constexpr std::string_view kStubsDir = "stubs/";

/// What a wrong field throws; caught in parseFixture.
struct FixtureRefusal
{
    std::string why;
};

[[nodiscard]] FixtureBug parseBug(simdjson::ondemand::object obj)
{
    FixtureBug bug;
    std::set<std::string> seen;
    for (auto f : obj) {
        const std::string key{json::keyOf(f)};
        if (!seen.insert(key).second) throw FixtureRefusal{std::format("a defect gives '{}' twice", key)};
        std::string* into = key == "item" ? &bug.item : key == "file" ? &bug.file : key == "from" ? &bug.from : key == "to" ? &bug.to : nullptr;
        if (into == nullptr) throw FixtureRefusal{std::format("a defect has the unknown field '{}'", key)};
        *into = json::toString(f.value());
    }
    if (bug.item.empty() || bug.file.empty() || bug.from.empty()) throw FixtureRefusal{"a defect needs item, file and from"};
    return bug;
}

[[nodiscard]] AcceptanceRun parseRun(simdjson::ondemand::object obj)
{
    AcceptanceRun run;
    std::set<std::string> seen;
    for (auto f : obj) {
        const std::string key{json::keyOf(f)};
        if (!seen.insert(key).second) throw FixtureRefusal{std::format("an acceptance run gives '{}' twice", key)};
        simdjson::ondemand::value v = f.value();
        if (key == "args")
            for (auto a : v.get_array()) run.args.push_back(json::toString(a.value()));
        else if (key == "contains") run.contains = json::toString(v);
        else if (key == "capture") run.capture = v.get_bool();
        else throw FixtureRefusal{std::format("an acceptance run has the unknown field '{}'", key)};
    }
    if (run.args.empty() || (run.contains.empty() && !run.capture)) throw FixtureRefusal{"an acceptance run needs args, and contains or capture"};
    return run;
}

}  // namespace

std::string KitFixture::file(std::string_view path, bool buggy) const
{
    const auto it = files.find(std::string{path});
    if (it == files.end()) return {};
    std::string text = it->second;
    if (buggy)
        if (const auto bug = std::ranges::find(bugs, path, &FixtureBug::file); bug != bugs.end()) {
            const auto at = text.find(bug->from);
            if (at == std::string::npos) return {};   // the defect no longer matches (parseFixture refuses this for an embedded one)
            text.replace(at, bug->from.size(), bug->to);
        }
    return text;
}

std::string KitFixture::bugTarget(std::string_view item) const
{
    const auto bug = std::ranges::find(bugs, item, &FixtureBug::item);
    return bug == bugs.end() ? std::string{} : bug->file;
}

std::expected<KitFixture, std::string> parseFixture(std::string_view name, const FileTree& tree)
{
    const auto refuse = [&](const std::string& why) { return std::unexpected(std::format("fixture {}: {}", name, why)); };
    KitFixture fixture;
    fixture.name = name;
    const std::string* manifest = nullptr;
    for (const auto& [path, content] : tree) {
        if (path.starts_with(kFilesDir)) fixture.files.emplace(path.substr(kFilesDir.size()), content);
        else if (path.starts_with(kStubsDir)) fixture.stubs.emplace(path.substr(kStubsDir.size()), content);
        else if (path == "plan.json") fixture.plan = content;
        else if (path == "fixture.json") manifest = &content;
        else if (path == "brief.md") fixture.brief = content.ends_with('\n') ? content.substr(0, content.size() - 1) : content;
        else return refuse(std::format("'{}' is neither under files/ or stubs/ nor plan.json, fixture.json or brief.md", path));
    }
    if (manifest == nullptr || fixture.plan.empty()) return refuse("there is no fixture.json or no plan.json");
    std::string schema, kit;
    try {
        json::withObject(*manifest, [&](simdjson::ondemand::object& obj) {
            std::set<std::string> seen;
            for (auto f : obj) {
                const std::string key{json::keyOf(f)};
                if (!seen.insert(key).second) throw FixtureRefusal{std::format("'{}' is given twice", key)};
                simdjson::ondemand::value v = f.value();
                if (key == "schema") schema = json::toString(v);
                else if (key == "kit") kit = json::toString(v);
                else if (key == "default") fixture.isDefault = v.get_bool();
                else if (key == "bugs")
                    for (auto entry : v.get_array()) fixture.bugs.push_back(parseBug(entry.get_object()));
                else if (key == "acceptance")
                    for (auto entry : v.get_array()) fixture.acceptance.push_back(parseRun(entry.get_object()));
                else throw FixtureRefusal{std::format("unknown field '{}'", key)};
            }
        });
    } catch (const simdjson::simdjson_error& e) {
        return refuse(std::format("fixture.json: {}", e.what()));
    } catch (const FixtureRefusal& refused) {
        return refuse("fixture.json: " + refused.why);
    }
    if (schema != "fixture-1") return refuse(std::format("unsupported schema '{}' (fixture-1 is the only one)", schema));
    const auto id = KitId::parse(kit);
    if (!id) return refuse(id.error());
    fixture.kit = *id;
    std::set<std::string_view> items, defected;
    for (const FixtureBug& bug : fixture.bugs) {
        const auto file = fixture.files.find(bug.file);
        if (file == fixture.files.end() || !file->second.contains(bug.from)) return refuse(std::format("the defect of '{}' no longer matches '{}'", bug.item, bug.file));
        if (!items.insert(bug.item).second || !defected.insert(bug.file).second) return refuse(std::format("a second defect for '{}' or '{}'", bug.item, bug.file));
    }
    return fixture;
}

std::span<const KitFixture> builtinFixtures()
{
    static const std::vector<KitFixture> fixtures = [] {
        std::vector<KitFixture> all;
        std::set<KitId> defaults;
        for (const auto& [name, tree] : embeddedDirs("fixtures", 1)) {
            auto fixture = parseFixture(name, tree);
            if (!fixture) throw std::runtime_error(fixture.error());
            if (fixture->isDefault && !defaults.insert(fixture->kit).second) throw std::runtime_error(std::format("{} has two default fixtures", fixture->kit.str()));
            all.push_back(std::move(*fixture));
        }
        return all;
    }();
    return fixtures;
}

const KitFixture* findFixture(std::string_view name)
{
    for (const KitFixture& fixture : builtinFixtures())
        if (fixture.name == name) return &fixture;
    return nullptr;
}

const KitFixture& defaultFixture(std::string_view kitId)
{
    for (const KitFixture& fixture : builtinFixtures())
        if (fixture.isDefault && fixture.kit.str() == kitId) return fixture;
    throw std::runtime_error(std::format("the kit '{}' has no default fixture", kitId));
}

const KitFixture* mockFixture(std::string_view task, std::string_view kitId)
{
    if (const KitFixture* own = findFixture(task); own && own->kit.str() == kitId) return own;
    for (const KitFixture& fixture : builtinFixtures())
        if (fixture.isDefault && fixture.kit.str() == kitId) return &fixture;
    return nullptr;
}

}  // namespace sub0squad
