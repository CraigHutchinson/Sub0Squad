// The kit as data (docs/architecture/kit-core.md): ids, the manifest, what parseKit refuses, the canonical text and the content hash; kit directories,
// the catalogue and the fixtures; and that the binary embeds exactly the bytes under registry/.
#include "check.hpp"
#include "sub0platform/file.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/plan_checks.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/supplied.hpp"
#include "sub0squad/test_source.hpp"
#include "sub0squad/triage.hpp"
#include "sub0squad/verdict.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <set>
#include <sstream>

using namespace sub0squad;

namespace {
/// The paths of a kit's instrument files, in the manifest's order.
std::vector<std::string> instruments(const KitManifest& kit)
{
    std::vector<std::string> paths;
    for (const auto& f : kit.files)
        if (f.role == KitFile::Role::instrument) paths.push_back(f.path);
    return paths;
}
}  // namespace
namespace fs = std::filesystem;

namespace {

/// A manifest with every field, long texts from side files.
const char* kFull = R"J({"schema":"kit-1","id":"web/app@1","description":"A browser application","runner":"node-test","targets":["browser"],
"children":["web/library"],"needs":["node","chrome"],"cannot":["reach the internet"],"testSuffix":".test.mjs","sourceGlob":"**/*.js",
"deliverableStyle":"plain ES module","brief":"@file:brief.md","facts":"@file:facts.md","ownScaffoldBrief":"inline \"quoted\"\ntext","divideBySections":true,
"requestWords":["html","browser"],"judge":{"testRule":"intent","defaultMinTests":2,"nearPassMinTests":11,"nearPassMaxFailPercent":16,
"sameFailuresMinTests":6,"sameFailuresMaxFailPercent":41,"countSubtests":false}})J";

const std::map<std::string, std::string> kTexts = {{"brief.md", "Build it.\n"}, {"facts.md", "Facts.\n"}};

std::vector<KitFile> files()
{
    return {{"tests/helpers/dom-stub.mjs", "export {}\n"}, {"index.html", "<!doctype html>\n", KitFile::Role::stub}, {"package.json", "{}\n"}};
}

std::string minimal(const std::string& extra = {}, const std::string& id = "web/app@1")
{
    return R"J({"schema":"kit-1","id":")J" + id + R"J(","runner":"node-test")J" + extra + "}";
}

/// parseKit refuses, and the message says `why`.
void refused(const std::string& manifest, std::string_view why, std::vector<KitFile> with = {})
{
    const auto kit = parseKit(manifest, std::move(with));
    CHECK(!kit.has_value());
    if (kit) return;
    if (!kit.error().contains(why)) std::fprintf(stderr, "refusal '%s' does not say '%s'\n", kit.error().c_str(), std::string{why}.c_str());
    CHECK(kit.error().contains(why));
}

void put(const fs::path& path, std::string_view text)
{
    CHECK(sub0platform::writeFile(path, text).has_value());
}

/// readKitDir (or a catalogue load) refuses, and the message says `why`.
template <class T>
void refusedWith(const std::expected<T, std::string>& got, std::string_view why)
{
    CHECK(!got.has_value());
    if (got) return;
    if (!got.error().contains(why)) std::fprintf(stderr, "refusal '%s' does not say '%s'\n", got.error().c_str(), std::string{why}.c_str());
    CHECK(got.error().contains(why));
}

void checkEmbedded()
{
    // What is compiled in is what is on disk, byte for byte, and nothing more or less.
    const fs::path registry = fs::path{SUB0SQUAD_SOURCE_DIR} / "registry";
    std::map<std::string, std::string> disk;
    for (const char* root : {"kits", "parts", "fixtures", "prompts", "findings"})
        for (const auto& e : fs::recursive_directory_iterator(registry / root))
            if (e.is_regular_file()) disk[e.path().lexically_relative(registry).generic_string()] = sub0platform::readFileText(e.path());
    for (const auto& e : fs::directory_iterator(registry / "processes"))
        if (e.is_regular_file()) disk[e.path().lexically_relative(registry).generic_string()] = sub0platform::readFileText(e.path());
    for (const char* table : {"mends.json", "diagnostics.json"}) disk[table] = sub0platform::readFileText(registry / table);   // the one copy of the mends and diagnostics tables
    const auto embedded = embeddedRegistryFiles();
    CHECK_EQ(embedded.size(), disk.size());
    std::string_view previous;
    for (const EmbeddedFile& f : embedded) {
        CHECK(previous < f.path);
        previous = f.path;
        const auto it = disk.find(std::string{f.path});
        const bool same = it != disk.end() && it->second == f.content;
        if (!same) std::fprintf(stderr, "embedded '%s' differs from the file (or the file is gone)\n", std::string{f.path}.c_str());
        CHECK(same);
        CHECK(!f.content.contains('\r'));
    }
}

void checkBuiltins()
{
    const KitCatalogue& kits = builtinKits();
    std::vector<std::string> ids;
    for (const KitManifest& kit : kits.all()) ids.push_back(kit.id.str());
    CHECK_EQ(ids, (std::vector<std::string>{"3d/mesh@1", "cpp/app@1", "cpp/qt-app@1", "kit/designer@1", "py/app@1", "web/3d@1", "web/app@1", "web/library@1"}));
    const auto web3d = kits.query({.task = "3D game", .theme = "ThreeJS", .runner = "node-test"});
    CHECK_EQ(web3d.size(), std::size_t{1});
    if (web3d.size() == 1) CHECK_EQ(web3d.front()->id.str(), std::string{"web/3d@1"});
    const auto mesh = kits.query({.task = "mesh authoring", .theme = "capsule", .runner = "blender-mesh"});
    CHECK_EQ(mesh.size(), std::size_t{1});
    if (mesh.size() == 1) CHECK_EQ(mesh.front()->id.str(), std::string{"3d/mesh@1"});
    const auto matches = kits.query({.task = "VISUALIZATION", .theme = "SVG", .target = "browser", .runner = "node-test",
                                     .text = "Inline SVG"});
    CHECK_EQ(matches.size(), std::size_t{1});
    if (matches.size() == 1) CHECK_EQ(matches.front()->id.str(), std::string{"web/app@1"});
    CHECK(kits.query({.task = "visualization", .theme = "svg", .target = "node"}).empty());
    CHECK(kits.query({.text = "image generation"}).empty());
    CHECK(kits.query({.text = "third-party packages"}).empty());
    CHECK(kits.query({.text = "node-test xyzzy"}).empty());
    const auto tied = kits.query({.text = "node-test"});
    CHECK_EQ(tied.size(), std::size_t{4});
    if (tied.size() == 4) {
        CHECK_EQ(tied[0]->id.str(), std::string{"kit/designer@1"});
        CHECK_EQ(tied[1]->id.str(), std::string{"web/3d@1"});
        CHECK_EQ(tied[2]->id.str(), std::string{"web/app@1"});
        CHECK_EQ(tied[3]->id.str(), std::string{"web/library@1"});
    }
    const auto designers = kits.query({.task = "kit authoring", .runner = "node-test"});   // the kit that designs kits, found by what it produces
    CHECK_EQ(designers.size(), std::size_t{1});
    if (designers.size() == 1) CHECK(designers.front()->cannot.size() >= 1 && designers.front()->children.empty());
    const auto all = kits.query();
    CHECK_EQ(all.size(), ids.size());
    CHECK(kitIndexPage(all, 2).contains("Page is outside 1-1"));
    const std::vector<const KitManifest*> many(13, &builtinKit("web/app@1"));
    CHECK(kitIndexPage(many).contains("Page 1 of 2 (13 matching kits)"));
    CHECK(kitIndexPage(many, 2).contains("Page 2 of 2 (13 matching kits)"));
    CHECK(kitDetail(builtinKit("web/app@1"), true).contains("\"children\":[\"web/library\"]"));
    for (std::size_t i = 0; i < all.size(); ++i) CHECK_EQ(all[i]->id.str(), ids[i]);
    CHECK(kits.find("web/app@2") == nullptr);
    CHECK(kits.find("not an id") == nullptr);
    CHECK_EQ(builtinKit("web/app@1").runner, std::string{"node-test"});
    CHECK_EQ(builtinKit("cpp/app@1").runner, std::string{"ctest"});
    CHECK_EQ(builtinKit("py/app@1").runner, std::string{"unittest"});
    for (const KitManifest& kit : kits.all()) {
        CHECK(!kit.brief.empty() && !kit.facts.empty() && !kit.brief.starts_with("@file:") && !kit.facts.starts_with("@file:"));
        CHECK(!kit.files.empty() && !kit.needs.empty() && !kit.testSuffix.empty() && !kit.requestWords.empty());
        CHECK_EQ(kit.judge.id(), std::string{"intent;min=1;np=3/15;sf=5/40;sub=1"});
    }
    const KitManifest& web = builtinKit("web/app@1");
    CHECK(web.file("index.html") != nullptr && web.file("index.html")->role == KitFile::Role::stub);
    CHECK_EQ(instruments(web), (std::vector<std::string>{"package.json", "serve.mjs", "tests/helpers/browser.mjs", "tests/helpers/dom-stub.mjs", "tests/helpers/net-guard.mjs"}));
    // A library has no page and no browser helper: the instruments of a suite run in Node, and nothing else.
    const KitManifest& library = builtinKit("web/library@1");
    CHECK_EQ(library.runner, std::string{"node-test"});
    CHECK_EQ(instruments(library), (std::vector<std::string>{"package.json", "tests/helpers/dom-stub.mjs", "tests/helpers/net-guard.mjs"}));
    CHECK_EQ(library.files.size(), std::size_t{3});
    for (const char* shared : {"tests/helpers/dom-stub.mjs", "tests/helpers/net-guard.mjs"}) CHECK(library.file(shared)->content == web.file(shared)->content);   // one instrument, two kits
    // One brief serves a plan with a scaffold and one without (the calculator fixture's own brief names its stubs): it names the kit's helpers.
    CHECK(builtinKit("cpp/app@1").ownScaffoldBrief.empty() && builtinKit("cpp/app@1").brief.contains("helpers/app.hpp"));
    bool threw = false;
    try { (void)builtinKit("web/none@1"); } catch (const std::exception&) { threw = true; }
    CHECK(threw);
}

/// A rule has one home: no built-in manifest restates a value the kit has without it (the judge's rules and `divideBySections` live in the code,
/// one source for defaults), and the check names what does.
void checkOneSource()
{
    std::size_t kits = 0;
    std::set<std::string> used;
    for (const auto& [name, tree] : embeddedDirs("kits", 2)) {
        for (const KitSource& piece : builtinKit(name).sources) used.insert(piece.part);
        ++kits;
        for (const std::string& field : restatedFields(tree)) {
            std::fprintf(stderr, "kit %s: its field '%s' restates what the kit has without it: delete it\n", name.c_str(), field.c_str());
            CHECK(false);
        }
    }
    CHECK(kits == builtinKits().all().size());
    for (const auto& [name, part] : kitParts()) {
        if (!used.contains(name)) std::fprintf(stderr, "part %s: no kit names it\n", name.c_str());
        CHECK(used.contains(name));
    }
    const FileTree restating = {{"kit.json", minimal(R"J(,"divideBySections":false,"children":[],"judge":{"defaultMinTests":1,"nearPassMinTests":4}})J")}};
    CHECK((restatedFields(restating) == std::vector<std::string>{"divideBySections", "children", "judge.defaultMinTests"}));
    CHECK(restatedFields({{"kit.json", minimal(R"J(,"divideBySections":true)J")}}).empty());
    CHECK(restatedFields({{"kit.json", "not json"}}).empty());
}

/// The clauses of a text: cut at sentence punctuation and line ends, with case, spacing and marks folded away.
std::set<std::string> clausesOf(std::string_view text)
{
    std::set<std::string> out;
    std::string clause;
    const auto end = [&] {
        while (clause.ends_with(' ')) clause.pop_back();
        if (!clause.empty()) out.insert(clause);
        clause.clear();
    };
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        const bool last = i + 1 == text.size() || std::isspace(static_cast<unsigned char>(text[i + 1]));
        if (c == '\n' || ((c == '.' || c == ';' || c == ':') && last)) end();
        else if (std::isalnum(c)) clause += static_cast<char>(std::tolower(c));
        else if (!clause.empty() && !clause.ends_with(' ')) clause += ' ';
    }
    end();
    return out;
}

/// What two kits both say is a part's to say: no clause of one kit's or part's words is another's. Exact, so there is no likeness to tune; a copy that has
/// begun to drift still shares the clauses that have not. Files, fields and texts each have their guard (checkKitDirs, checkOneSource, here).
void checkSaidOnce()
{
    std::map<std::string, std::pair<std::string, std::string>> said;   // clause: who says it, and in which text
    std::size_t clauses = 0;
    const auto say = [&](const std::string& owner, const std::string& where, std::string_view text) {
        for (const std::string& clause : clausesOf(text)) {
            ++clauses;
            const auto [at, fresh] = said.try_emplace(clause, owner, where);
            if (fresh || at->second.first == owner) continue;
            std::fprintf(stderr, "%s and %s both say \"%s\": make it a part's paragraph (registry/parts)\n", at->second.second.c_str(), where.c_str(), clause.c_str());
            CHECK(false);
        }
    };
    // Read as resolved, piece by piece, so a text inline in a manifest is held as one in a file is.
    static const std::set<std::string, std::less<>> kProse{"description", "deliverableStyle", "stubFailure", "brief", "facts", "ownScaffoldBrief", "planBrief", "planItems", "discoveryBrief"};
    for (const KitManifest& kit : builtinKits().all())
        for (const KitSource& piece : kit.sources) {
            const std::string owner = piece.part.empty() ? "kit " + kit.id.str() : "part " + piece.part;
            if (kProse.contains(piece.field)) say(owner, owner + " (" + piece.field + ")", piece.value);
        }
    CHECK(clauses > 150);
    CHECK((clausesOf("`add` takes a tag; see tests/a.mjs: ok.\n- ADD takes a  tag") == std::set<std::string>{"add takes a tag", "see tests a mjs", "ok"}));
}

/// The parts the kit designer is told of are the parts there are, with what each gives: its lint runs in a workspace that has no registry.
void checkDesignerKnowsParts()
{
    const KitFile* lint = builtinKit("kit/designer@1").file("tests/helpers/kit-lint.mjs");
    CHECK(lint != nullptr);
    if (!lint) return;
    std::string expected = "export const PARTS = {\n";
    for (const auto& [name, part] : kitParts()) {
        std::set<std::string> gives;
        std::string runner;
        for (const KitManifest& kit : builtinKits().all())
            for (const KitSource& piece : kit.sources) {
                if (piece.part != name || piece.value.empty() || part.texts.contains(piece.field)) continue;
                gives.insert(piece.field);
                if (piece.field == "runner") runner = "runner: '" + kit.runner + "', ";
            }
        std::string list;
        for (const auto& field : gives) list += (list.empty() ? "'" : ", '") + field + "'";
        expected += "  '" + name + "': { " + runner + "gives: [" + list + "] },\n";
    }
    expected += "};\n";
    if (!lint->content.contains(expected)) std::fprintf(stderr, "kit-lint.mjs should hold:\n%s", expected.c_str());
    CHECK(lint->content.contains(expected));
}

/// The judge's test rule has one statement (describeTestRule): no text or manifest of a kit or part words it, and every worker of a kit whose tests can carry
/// a comment is told it exactly once. Four wordings of it had drifted apart, one asking for stubs that fail by a crash.
void checkTestRule()
{
    std::size_t texts = 0, told = 0;
    for (const EmbeddedFile& f : embeddedRegistryFiles()) {
        if (!(f.path.starts_with("kits/") || f.path.starts_with("parts/")) || f.path.contains("/files/")) continue;
        ++texts;
        for (const char* worded : {"intent:", "new behaviour fail", "`undefined`"})
            if (f.content.contains(worded)) {
                std::fprintf(stderr, "%s says '%s': the test rule is the judge's to state (describeTestRule)\n", std::string{f.path}.c_str(), worded);
                CHECK(false);
            }
    }
    CHECK(texts > 20);
    for (const KitManifest& kit : builtinKits().all()) {
        const std::string rule = describeTestRule(kit);
        CHECK(rule.empty() == (kit.id.str() == "3d/mesh@1"));   // a mesh contract is JSON: it holds no comment
        if (rule.empty()) continue;
        ++told;
        CHECK(rule.contains("`" + kit.lineComment + " intent: guard: <reason>`") && rule.contains(kit.stubFailure));
        Plan own;
        own.scaffold.push_back({"src/x", "x"});
        for (const std::string& brief : {workerBrief(kit, Plan{}), workerBrief(kit, own), workerBrief(kit, own, SuppliedSeen::inView), kitBrief(kit)}) {
            const auto at = brief.find(rule);
            CHECK(at != std::string::npos && brief.find("intent:") == brief.find("intent:", at) && brief.find("intent:", at + rule.size()) == std::string::npos);
        }
        // The kit's files are said to be there once, by the harness: listed for a worker told them, one line for one that sees them.
        const std::string seen = workerBrief(kit, own, SuppliedSeen::inView);
        CHECK(seen.contains("The kit's files are in the workspace: do not recreate them.") && workerBrief(kit, own).contains("do not recreate them"));
        CHECK(!describeKit(kit).contains("intent:"));   // a role choosing a kit writes no test
    }
    CHECK(told == 7);
    refused(minimal(R"J(,"lineComment":"//")J"), "both or neither");
}

void checkKitDirs()
{
    const fs::path dir = makeTempDir("kit-dirs");

    // Every built-in written out and read back is the same kit: what a workflow's snapshot relies on.
    for (const KitManifest& kit : builtinKits().all()) {
        const fs::path at = dir / "snapshot" / kit.id.family / "kit";
        CHECK(writeKitDir(kit, at).has_value());
        CHECK(writeKitDir(kit, at).has_value());   // over itself
        const auto back = readKitDir(at);
        CHECK(back.has_value());
        if (back) CHECK_EQ(back->contentHash, kit.contentHash);
        else std::fprintf(stderr, "%s\n", back.error().c_str());
        CHECK(!fs::exists(fs::path{at.string() + ".new"}));
    }
    KitManifest escaping = builtinKit("web/app@1");
    escaping.files.push_back({"../outside", "x"});
    refusedWith(writeKitDir(escaping, dir / "escaping"), "'..'");
    CHECK(!fs::exists(dir / "outside"));

    // A user's kit: a data directory is enough. A long text may be a file beside kit.json.
    const fs::path user = dir / "user";
    const fs::path mine = user / "web" / "mine@2";
    put(mine / "kit.json", minimal(R"J(,"brief":"@file:brief.md","themes":["cartography"],"tasks":["map drawing"])J", "web/mine@2"));
    put(mine / "brief.md", "Mine.\n");
    put(mine / "files" / "lib" / "helper.mjs", "export {}\n");
    put(mine / "files" / "page.html", "<p>\n");
    put(mine / "roles.json", R"J({"stub":["page.html"]})J");
    put(user / "NOTES.txt", "not a kit");
    const auto loaded = KitCatalogue::load(user);
    CHECK(loaded.has_value());
    if (loaded) {
        const auto hits = loaded->query({.theme = "cartography", .text = "map drawing"});
        CHECK_EQ(hits.size(), std::size_t{1});
        if (hits.size() == 1) CHECK(hits.front() == loaded->find("web/mine@2"));
        CHECK_EQ(loaded->all().size(), builtinKits().all().size() + 1);
        const KitManifest* kit = loaded->find("web/mine@2");
        CHECK(kit != nullptr);
        if (kit) {
            CHECK_EQ(kit->brief, std::string{"Mine."});   // the last line break ends the file, not the text
            CHECK_EQ(instruments(*kit), std::vector<std::string>{"lib/helper.mjs"});
            CHECK(kit->file("page.html") != nullptr && kit->file("page.html")->role == KitFile::Role::stub);
        }
        CHECK_EQ(triage("map drawing", *loaded).projectType, triage("map drawing", builtinKits()).projectType);
        const auto saved = snapshotKits(*loaded, dir / "workflow");
        CHECK(saved.has_value());
        put(mine / "kit.json", minimal(R"J(,"description":"Satellite mosaics")J", "web/mine@2"));
        const auto changed = KitCatalogue::load(user);
        CHECK(changed && changed->query({.theme = "cartography"}).empty());
        CHECK(changed && changed->query({.text = "satellite mosaics"}).size() == 1);
        const auto frozen = KitCatalogue::readSnapshot(kitSnapshotDir(dir / "workflow"));
        CHECK(frozen && frozen->query({.text = "satellite mosaics"}).empty());
        CHECK(frozen && frozen->query({.theme = "cartography"}).size() == 1);
        if (frozen && kit) {
            const auto* pinned = frozen->find("web/mine@2");
            CHECK(pinned && pinned->contentHash == kit->contentHash);
        }
        CHECK(loaded->find("web/app@1") != nullptr);
    } else {
        std::fprintf(stderr, "%s\n", loaded.error().c_str());
    }
    for (const fs::path& none : {fs::path{}, dir / "absent"}) {
        const auto builtinsOnly = KitCatalogue::load(none);
        CHECK(builtinsOnly.has_value() && builtinsOnly->all().size() == builtinKits().all().size());
    }

    put(mine / "roles.json", R"J({"stub":["absent.html"]})J");
    refusedWith(readKitDir(mine), "absent.html");
    put(mine / "roles.json", R"J({"instrument":["page.html"]})J");
    refusedWith(readKitDir(mine), "roles.json");
    put(mine / "roles.json", R"J({"stub":[]})J");
    put(mine / "extra" / "x", "x");
    refusedWith(readKitDir(mine), "outside files/");
    fs::remove_all(mine / "extra");
    put(mine / "files" / "big", std::string(1024 * 1024 + 1, 'x'));
    refusedWith(readKitDir(mine), "over the");
    fs::remove(mine / "files" / "big");
    std::error_code ec;
    fs::create_symlink(mine / "kit.json", mine / "files" / "link", ec);   // not every Windows account may make one
    if (!ec) {
        refusedWith(readKitDir(mine), "not a plain file");
        fs::remove(mine / "files" / "link");
    }
    CHECK(readKitDir(mine).has_value());
    refusedWith(readKitDir(dir / "absent"), "absent");

    // A kit may name shared parts: their files are laid at their paths beside its own, a role may name one, and the kit is its files thereafter.
    CHECK(kitParts().contains("dom-stub") && kitParts().contains("node-test"));
    put(mine / "kit.json", R"J({"schema":"kit-1","id":"web/mine@2","brief":"@file:brief.md","cannot":["fly"],"parts":["dom-stub","node-test"]})J");
    put(mine / "roles.json", R"J({"stub":["page.html"]})J");
    if (const auto parted = readKitDir(mine); parted) {
        const KitFile* stub = parted->file("tests/helpers/dom-stub.mjs");
        CHECK(stub && stub->content == kitParts().at("dom-stub").files.front().content && stub->role == KitFile::Role::instrument);
        CHECK(parted->file("tests/helpers/net-guard.mjs") != nullptr && parted->file("lib/helper.mjs") != nullptr);
        // A part's fields are the kit's, its entries join the kit's own (a part's first), and its paragraph follows the kit's words: how to use what it gives.
        CHECK(parted->runner == "node-test" && parted->testSuffix == ".test.mjs" && parted->lineComment == "//");
        CHECK((parted->cannot == std::vector<std::string>{"reach the internet", "fly"}));
        CHECK_EQ(parted->brief, "Mine.\n" + kitParts().at("dom-stub").texts.at("brief"));
        CHECK(parted->brief.contains("sets no globals"));
        const std::string sources = kitSources(*parted);
        for (const char* line : {"runner                             part node-test\n    \"node-test\"", "brief                              the kit\n    Mine.",
                                 "brief                              part dom-stub\n", "files/tests/helpers/dom-stub.mjs   part dom-stub", "files/lib/helper.mjs               the kit"})
            CHECK(sources.contains(line));
        CHECK(!toJson(*parted).contains("parts"));   // written out, the directory holds the files themselves
        const fs::path out = dir / "parted";
        CHECK(writeKitDir(*parted, out).has_value());
        const auto back = readKitDir(out);
        CHECK(back && back->contentHash == parted->contentHash && fs::exists(out / "files" / "tests" / "helpers" / "dom-stub.mjs"));
    } else {
        std::fprintf(stderr, "%s\n", parted.error().c_str());
        CHECK(false);
    }
    put(mine / "kit.json", minimal(R"J(,"parts":["no-such-part"])J", "web/mine@2"));
    refusedWith(readKitDir(mine), "not a kit part");
    put(mine / "kit.json", minimal(R"J(,"parts":["dom-stub"])J", "web/mine@2"));
    put(mine / "files" / "tests" / "helpers" / "dom-stub.mjs", "export {}\n");
    refusedWith(readKitDir(mine), "already has");
    // There is no override: what two sources give is refused, naming the part. Parts are named by a manifest, not by its fields' values.
    put(mine / "kit.json", minimal(R"J(,"parts":["node-test"])J", "web/mine@2"));
    refusedWith(readKitDir(mine), "the field 'runner': given twice: part 'node-test' gives it too");
    put(mine / "kit.json", R"J({"schema":"kit-1","id":"web/mine@2","needs":["node"],"parts":["node-test"]})J");
    refusedWith(readKitDir(mine), "'node' is given twice");
    put(mine / "kit.json", R"J({"schema":"kit-1","id":"web/mine@2","parts":["node-test","node-test"]})J");
    refusedWith(readKitDir(mine), "named twice");
    fs::remove_all(mine / "files" / "tests");
    put(mine / "kit.json", minimal({}, "web/mine@2"));
    // A file two kits ship is kept once, as a part: no two files under registry/kits or registry/parts have the same bytes.
    std::map<std::string_view, std::string_view> seenBytes;
    for (const EmbeddedFile& f : embeddedRegistryFiles()) {
        if (!(f.path.starts_with("kits/") || f.path.starts_with("parts/")) || !f.path.contains("/files/")) continue;
        const auto [at, fresh] = seenBytes.emplace(f.content, f.path);
        if (!fresh) std::fprintf(stderr, "%s is a copy of %s: make it a part (registry/parts)\n", std::string{f.path}.c_str(), std::string{at->second}.c_str());
        CHECK(fresh);
    }
    CHECK(builtinKit("web/3d@1").file("tests/helpers/browser.mjs") != nullptr && builtinKit("kit/designer@1").file("tests/helpers/net-guard.mjs") != nullptr);

    // One bad kit fails the load: a wrong id for its directory, or a built-in's name.
    put(user / "web" / "other@1" / "kit.json", minimal({}, "web/mine@2"));
    refusedWith(KitCatalogue::load(user), "not the directory's");
    fs::remove_all(user / "web" / "other@1");
    put(user / "web" / "app@1" / "kit.json", minimal());
    refusedWith(KitCatalogue::load(user), "may not be replaced");
    removeTree(dir);
}

void checkFixtures()
{
    std::vector<std::string> names;
    for (const KitFixture& fixture : builtinFixtures()) {
        names.push_back(fixture.name);
        CHECK(builtinKits().find(fixture.kit) != nullptr);
        const auto plan = Plan::fromJson(fixture.plan);
        CHECK(plan.has_value());
        if (!plan) { std::fprintf(stderr, "%s: %s\n", fixture.name.c_str(), plan.error().c_str()); continue; }
        CHECK_EQ(plan->task, fixture.name);
        // Every file an item writes has a reference, and every defect changes its file.
        for (const WorkItem& item : plan->items)
            for (const std::string& file : item.files) CHECK(!fixture.file(file, false).empty());
        for (const FixtureBug& bug : fixture.bugs) {
            CHECK(plan->find(bug.item) != nullptr);
            CHECK_EQ(fixture.bugTarget(bug.item), bug.file);
            const std::string broken = fixture.file(bug.file, true);
            CHECK(!broken.empty() && broken != fixture.file(bug.file, false));
        }
        CHECK(fixture.file("absent", false).empty() && fixture.file("absent", true).empty() && fixture.bugTarget("absent").empty());
        // The ladder's fixtures (loop-core.md section 10): every item that writes files has a defect for the loop script's `bug`, and none is the kit's default.
        if (fixture.name == "hello-cpp" || fixture.name == "hello-cpp-fn" || fixture.name == "os-mini-web") {
            CHECK(!fixture.isDefault);
            for (const WorkItem& item : plan->items) CHECK(item.files.empty() || !fixture.bugTarget(item.id).empty());
        }
    }
    CHECK_EQ(names.size(), 8u);
    for (const char* ladder : {"hello-cpp", "hello-cpp-fn", "os-mini-web"}) CHECK(findFixture(ladder) != nullptr);
    for (const KitManifest& kit : builtinKits().all())
        if (kit.id.kind == "app" || kit.id.kind.ends_with("-app")) CHECK_EQ(defaultFixture(kit.id.str()).kit.str(), kit.id.str());   // the mock project of every kit a whole project is built with
    CHECK(findFixture("absent") == nullptr);

    const std::string manifest = R"J({"schema":"fixture-1","kit":"web/app@1","bugs":[{"item":"i","file":"a","from":"x","to":"y"}]})J";
    const FileTree good = {{"fixture.json", manifest}, {"plan.json", "{}"}, {"files/a", "x"}};
    const auto parsed = parseFixture("f", good);
    CHECK(parsed.has_value() && !parsed->isDefault && parsed->file("a", true) == "y");
    const auto with = [&](const std::string& path, std::optional<std::string> content) {
        FileTree tree = good;
        if (content) tree[path] = *content;
        else tree.erase(path);
        return parseFixture("f", tree);
    };
    refusedWith(with("plan.json", std::nullopt), "no plan.json");
    refusedWith(with("fixture.json", std::nullopt), "no fixture.json");
    refusedWith(with("files/a", "z"), "no longer matches");
    refusedWith(with("files/a", std::nullopt), "no longer matches");
    refusedWith(with("other/a", "x"), "neither");
    refusedWith(with("fixture.json", "nonsense"), "fixture.json");
    refusedWith(with("fixture.json", R"J({"schema":"fixture-2","kit":"web/app@1"})J"), "unsupported schema");
    refusedWith(with("fixture.json", R"J({"schema":"fixture-1","kit":"web"})J"), "not a kit id");
    refusedWith(with("fixture.json", R"J({"schema":"fixture-1","kit":"web/app@1","run":"rm"})J"), "unknown field");
    // Acceptance runs: what a fixture's integrated project must do. Each needs arguments and something to check.
    const auto accepting = [&](const std::string& runs) {
        return with("fixture.json", R"J({"schema":"fixture-1","kit":"web/app@1","acceptance":)J" + runs + "}");
    };
    const auto run = accepting(R"J([{"args":["1"],"contains":"2"},{"args":["--screen"],"capture":true}])J");
    CHECK(run.has_value() && run->acceptance.size() == 2 && run->acceptance[0].contains == "2" && run->acceptance[1].capture);
    refusedWith(accepting(R"J([{"contains":"2"}])J"), "needs args");
    refusedWith(accepting(R"J([{"args":["1"]}])J"), "contains or capture");
    refusedWith(accepting(R"J([{"args":["1"],"contains":"2","shell":"x"}])J"), "unknown field");
    refusedWith(with("fixture.json", R"J({"schema":"fixture-1","kit":"web/app@1","bugs":[{"item":"i","file":"a","from":""}]})J"), "needs item");
    refusedWith(with("fixture.json", R"J({"schema":"fixture-1","kit":"web/app@1","bugs":[{"item":"i","file":"a","from":"x"},{"item":"j","file":"a","from":"x"}]})J"), "second defect");
}

}  // namespace

/// The kit core is the only path (design section 13 step 9): no source names a project type by the retired harness ids, looks a harness up, or reads a
/// gate's outcome from its exit code.
void checkRetiredPathGone()
{
    std::size_t files = 0;
    for (const char* top : {"src", "include"})
        for (const auto& entry : fs::recursive_directory_iterator(fs::path{SUB0SQUAD_SOURCE_DIR} / top)) {
            if (!entry.is_regular_file()) continue;
            ++files;
            const std::string source = sub0platform::readFileText(entry.path());
            for (const char* gone : {"web-static", "cpp-cmake", "py-unittest", "findHarness", "exitJson.find(\"\\\"code\\\":"})
                if (source.contains(gone)) {
                    std::fprintf(stderr, "%s names '%s'\n", entry.path().string().c_str(), gone);
                    CHECK(false);
                }
        }
    CHECK(files > 50);
}

/// Every word of `text` that names a file: it ends in a known extension. A leading "./" or "/" is dropped.
std::vector<std::string> pathsIn(std::string_view text)
{
    static constexpr std::array<std::string_view, 11> kExtensions{".cpp", ".hpp", ".h", ".py", ".mjs", ".js", ".json", ".html", ".txt", ".md", ".css"};
    const auto inPath = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || std::string_view{"/._-<>@*"}.contains(c); };
    std::vector<std::string> out;
    for (std::size_t i = 0; i < text.size();) {
        if (!inPath(text[i])) { ++i; continue; }
        std::size_t j = i;
        while (j < text.size() && inPath(text[j])) ++j;
        std::string word{text.substr(i, j - i)};
        while (!word.empty() && (word.back() == '.' || word.back() == '-')) word.pop_back();
        while (word.starts_with("./") || word.starts_with("/")) word.erase(0, word.starts_with("./") ? 2 : 1);
        if (std::ranges::any_of(kExtensions, [&](std::string_view e) { return word.size() > e.size() && word.ends_with(e); })) out.push_back(word);
        i = j;
    }
    return out;
}

/// `path` is one of `files` (whole, or the end of one after a '/': "helpers/check.hpp" is tests/helpers/check.hpp).
bool namesOneOf(const std::string& path, const std::vector<std::pair<std::string, std::string>>& files)
{
    return std::ranges::any_of(files, [&](const auto& f) { return f.first == path || f.first.ends_with("/" + path); });
}

/// What a text calls, by kind: MACRO(, ns::name(, name( and page.member (the browser helper's page object).
struct Calls
{
    std::set<std::string> macros, qualified, functions, pageMembers;
};

Calls callsIn(std::string_view text)
{
    static const std::set<std::string, std::less<>> kNotHelpers{"test", "before", "after", "describe", "it", "import", "require"};   // node:test and the language
    const auto ident = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
    Calls c;
    for (std::size_t p = text.find('('); p != std::string_view::npos; p = text.find('(', p + 1)) {
        std::size_t b = p;
        while (b > 0 && ident(text[b - 1])) --b;
        const std::string name{text.substr(b, p - b)};
        if (name.empty() || std::isdigit(static_cast<unsigned char>(name[0]))) continue;
        if (b >= 2 && text.substr(b - 2, 2) == "::") {
            std::size_t n = b - 2;
            while (n > 0 && ident(text[n - 1])) --n;
            if (const std::string ns{text.substr(n, b - 2 - n)}; ns != "std") c.qualified.insert(ns + "::" + name);
        } else if (b >= 1 && text[b - 1] == '.') {
            continue;   // a method: page's are taken below, the rest (assert.equal, unittest.main) are the language's
        } else if (name.size() > 1 && std::ranges::all_of(name, [](char x) { return std::isupper(static_cast<unsigned char>(x)) || x == '_'; })) {
            c.macros.insert(name);
        } else if (!kNotHelpers.contains(name)) {
            c.functions.insert(name);
        }
    }
    for (std::size_t p = text.find("page."); p != std::string_view::npos; p = text.find("page.", p + 1)) {
        if (p > 0 && ident(text[p - 1])) continue;
        std::size_t e = p + 5;
        while (e < text.size() && ident(text[e])) ++e;
        if (e > p + 5) c.pageMembers.insert(std::string{text.substr(p + 5, e - p - 5)});
    }
    return c;
}

/// Each call of `text` is defined by one of `files` (the kit's helpers, and a fixture's stubs for its brief); names what is not.
std::vector<std::string> undefinedCalls(std::string_view text, const std::vector<std::pair<std::string, std::string>>& files)
{
    const auto anyFile = [&](auto&& pred) { return std::ranges::any_of(files, [&](const auto& f) { return pred(f.first, f.second); }); };
    const auto native = [](const std::string& path) { return path.ends_with(".hpp") || path.ends_with(".h") || path.ends_with(".cpp"); };
    std::vector<std::string> missing;
    const Calls c = callsIn(text);
    for (const auto& m : c.macros)
        if (!anyFile([&](const std::string&, const std::string& s) { return s.contains("#define " + m + "("); })) missing.push_back(m);
    for (const auto& q : c.qualified) {
        const std::string ns = q.substr(0, q.find("::")), name = q.substr(q.find("::") + 2);
        if (!anyFile([&](const std::string& p, const std::string& s) { return native(p) && s.contains("namespace " + ns) && s.contains(" " + name + "("); })) missing.push_back(q);
    }
    for (const auto& f : c.functions)
        if (!anyFile([&](const std::string& p, const std::string& s) {
                return s.contains("function " + f + "(") || s.contains("def " + f + "(") || (native(p) && s.contains(" " + f + "("));
            }))
            missing.push_back(f);
    for (const auto& m : c.pageMembers)
        if (!anyFile([&](const std::string&, const std::string& s) {
                const auto at = s.find("const page = {");
                return s.contains("page." + m + " =") || (at != std::string::npos && s.substr(at, s.find('\n', at) - at).contains(" " + m + ","));
            }))
            missing.push_back("page." + m);
    return missing;
}

/// The texts of a kit that a model reads, by field, and the most tokens (bytes / 4) each may take: the sizes after the prompt review
/// (docs/proving/prompt-review.md) plus a margin. A text that outgrows its budget is a reason to divide it, not to raise the number.
struct KitText
{
    const char* field;
    std::string text;
    std::size_t budget;
};

std::vector<KitText> kitTexts(const KitManifest& kit)
{
    return {{"description", kit.description, 80}, {"brief", kit.brief, 800}, {"facts", kit.facts, 450}, {"ownScaffoldBrief", kit.ownScaffoldBrief, 800},
            {"planBrief", kit.planBrief, 200}, {"planItems", kit.planItems, 160}, {"discoveryBrief", kit.discoveryBrief, 160}};
}

/// What every built-in kit tells a model is true of the kit (docs/proving/prompt-review.md section 3): every file a text names is shipped by the kit, is
/// a placeholder, or is declared here as written by the plan or the harness; every helper a text calls is defined by the kit's files; each text keeps to
/// its token budget; and no text names a fixture's domain. A fixture's brief names only its stubs and the kit's files, and calls only what they define.
void checkKitTexts()
{
    // Files a kit text may name that the kit does not ship: the plan writes them (its program's stub, a Python package's modules, a candidate kit's
    // files) or the harness does (the integrator's captured screen, the one-file copy of a page).
    const std::map<std::string, std::set<std::string>, std::less<>> writtenByPlanOrHarness{
        {"3d/mesh@1", {"src/asset.mesh.json", "src/grip.texture.json"}},
        {"cpp/app@1", {"src/main.cpp", "capture.txt"}},
        {"cpp/qt-app@1", {"src/main.cpp", "cmake/packages.cmake"}},
        {"py/app@1", {"__init__.py", "__main__.py", "capture.txt"}},
        {"kit/designer@1", {"kit.json", "tool-notes.md", "runner-request.md", "expect.json"}},
        {"web/app@1", {"standalone.html"}},
        {"web/3d@1", {"standalone.html"}},
    };
    const auto placeholder = [](const std::string& p) { return p.contains('<') || p.contains('*') || p.contains("NAME") || p.contains("PACKAGE"); };
    std::size_t kitsSeen = 0, pathsSeen = 0, callsSeen = 0;
    for (const KitManifest& kit : builtinKits().all()) {
        ++kitsSeen;
        std::vector<std::pair<std::string, std::string>> shipped;
        for (const KitFile& f : kit.files) shipped.emplace_back(f.path, f.content);
        const auto declared = writtenByPlanOrHarness.find(kit.id.str());
        // One fact, one statement: the harness assembles the one-file page, so no kit text asks for the modules' code inside it (row 214 changed the
        // brief and left the plan brief and the plan check saying "embedded ... loads no module": calc-haiku-5's unsatisfiable plan).
        for (const KitText& t : kitTexts(kit))
            CHECK(!t.text.contains("loads no module") && !t.text.contains("script embedded") && !t.text.contains("cannot load paths"));
        std::size_t total = 0;
        for (const KitText& t : kitTexts(kit)) {
            const std::size_t tokens = (t.text.size() + 3) / 4;
            total += tokens;
            if (tokens > t.budget) std::fprintf(stderr, "kit %s: %s is %zu tokens, over its budget of %zu\n", kit.id.str().c_str(), t.field, tokens, t.budget);
            CHECK(tokens <= t.budget);
            std::string lower = t.text;
            std::ranges::transform(lower, lower.begin(), [](unsigned char x) { return static_cast<char>(std::tolower(x)); });
            if (lower.contains("calc")) std::fprintf(stderr, "kit %s: %s names the calculator fixture\n", kit.id.str().c_str(), t.field);
            CHECK(!lower.contains("calc"));
            for (const std::string& path : pathsIn(t.text)) {
                ++pathsSeen;
                const bool known = placeholder(path) || namesOneOf(path, shipped) || (declared != writtenByPlanOrHarness.end() && declared->second.contains(path));
                if (!known) std::fprintf(stderr, "kit %s: %s names '%s', which the kit does not ship\n", kit.id.str().c_str(), t.field, path.c_str());
                CHECK(known);
            }
            const Calls calls = callsIn(t.text);
            callsSeen += calls.macros.size() + calls.qualified.size() + calls.functions.size() + calls.pageMembers.size();
            for (const std::string& name : undefinedCalls(t.text, shipped)) {
                std::fprintf(stderr, "kit %s: %s calls '%s', which no helper of the kit defines\n", kit.id.str().c_str(), t.field, name.c_str());
                CHECK(false);
            }
        }
        if (total > 1500) std::fprintf(stderr, "kit %s: its texts are %zu tokens together, over 1500\n", kit.id.str().c_str(), total);
        CHECK(total <= 1500);
    }
    if (callsSeen <= 10) std::fprintf(stderr, "the scans found %zu calls\n", callsSeen);
    CHECK(kitsSeen >= 5 && pathsSeen > 20 && callsSeen > 10);   // the scans found what they look for

    std::size_t briefs = 0;
    for (const KitFixture& fixture : builtinFixtures()) {
        if (fixture.brief.empty()) continue;
        ++briefs;
        CHECK(fixture.isDefault && !fixture.stubs.empty());   // a brief describes the stubs a plan with no scaffold is given
        const KitManifest* kit = builtinKits().find(fixture.kit);
        CHECK(kit != nullptr);
        if (!kit) continue;
        std::vector<std::pair<std::string, std::string>> there;
        for (const KitFile& f : kit->files) there.emplace_back(f.path, f.content);
        for (const auto& [path, content] : fixture.stubs) there.emplace_back(path, content);
        CHECK((fixture.brief.size() + 3) / 4 <= 120);
        for (const std::string& path : pathsIn(fixture.brief)) {
            if (!namesOneOf(path, there)) std::fprintf(stderr, "fixture %s: its brief names '%s', which is not in its stubs or its kit\n", fixture.name.c_str(), path.c_str());
            CHECK(namesOneOf(path, there));
        }
        for (const std::string& name : undefinedCalls(fixture.brief, there)) {
            std::fprintf(stderr, "fixture %s: its brief calls '%s', which its stubs do not define\n", fixture.name.c_str(), name.c_str());
            CHECK(false);
        }
        // A worker is told of the stubs exactly when it is given them: a plan with no scaffold of its own; a plan with one is told only the kit's brief.
        Plan bare, own;
        bare.kit = own.kit = kit->id.str();
        own.scaffold.push_back({"src/x.cpp", "int x;\n"});
        CHECK(workerBrief(*kit, bare).contains(fixture.brief) && workerBrief(*kit, bare).starts_with(kit->brief));
        CHECK(workerBrief(*kit, own).starts_with(kit->ownScaffoldBrief.empty() ? kit->brief : kit->ownScaffoldBrief) && !workerBrief(*kit, own).contains(fixture.brief));
    }
    CHECK(briefs >= 2);   // the C++ and Python calculators

    // What a plan's items wait for is told only where a planner decides it: the per-module path derives items and dependencies from the design, and the card
    // author, told `planBrief` alone, was given a second statement of them (K2, one fact in two texts).
    for (const KitManifest& kit : builtinKits().all()) {
        for (const char* order : {"depends on", "depending on", "comes first, then"}) CHECK(!kit.planBrief.contains(order));
        CHECK(kit.planItems.empty() || describeKit(kit).contains("Its items: " + kit.planItems));
    }
    CHECK(builtinKit("web/app@1").planItems.contains("depends on that item"));

    // The checks refuse what they are for: the brief the C++ kit had before the review, and a helper that does not exist.
    std::vector<std::pair<std::string, std::string>> cppFiles;
    for (const KitFile& f : builtinKits().find("cpp/app@1")->files) cppFiles.emplace_back(f.path, f.content);
    const std::string old = "Already in the workspace: CMakeLists.txt, include/calc/calc.hpp (declares double calc::evaluate(const std::string& expr)), "
                            "tests/helpers/check.hpp (TEST(name){...}, CHECK_NEAR(a,b,tol), CHECK_ALMOST(a,b)).";
    std::vector<std::string> unknownPaths;
    for (const std::string& p : pathsIn(old)) if (!namesOneOf(p, cppFiles)) unknownPaths.push_back(p);
    CHECK(unknownPaths == std::vector<std::string>{"include/calc/calc.hpp"});
    CHECK((undefinedCalls(old, cppFiles) == std::vector<std::string>{"CHECK_ALMOST", "calc::evaluate"}));
    CHECK((undefinedCalls("const page = await openPage(); page.isBlank('c'); page.flyAway(); createDom();", {{"b.mjs", "export async function openPage() {\n  const page = { errors, send, on };\n  page.isBlank = 1;\n}\n"}}) ==
           std::vector<std::string>{"createDom", "page.flyAway"}));
}

/// What a kit's supplied files provide, read from their code (supplied.hpp): the view each role is shown and the rule that refuses a test relying on more.
void checkSupplied()
{
    const KitManifest& app = builtinKit("web/app@1");
    const auto& files = suppliedFiles(app);
    const auto file = [&](std::string_view path) {
        const auto it = std::ranges::find(files, path, &SuppliedFile::path);
        return it == files.end() ? nullptr : &*it;
    };
    const auto member = [](const std::vector<SuppliedMember>& in, std::string_view name) {
        const auto it = std::ranges::find(in, name, &SuppliedMember::name);
        return it == in.end() ? nullptr : &*it;
    };
    const SuppliedFile* browser = file("tests/helpers/browser.mjs");
    const SuppliedFile* dom = file("tests/helpers/dom-stub.mjs");
    const SuppliedFile* guard = file("tests/helpers/net-guard.mjs");
    const SuppliedFile* serve = file("serve.mjs");
    CHECK(browser && dom && guard && serve && file("index.html") == nullptr);   // the stub page is the plan's to replace, not supplied tooling
    if (!browser || !dom || !guard || !serve) return;
    const SuppliedMember* openPage = member(browser->members, "openPage");
    CHECK(openPage && openPage->signature.contains("html") && !openPage->summary.empty());
    // The page object a test drives: its literal fields, the members assigned to it and their aliases, not what a function inside it returns.
    if (openPage) {
        for (const char* name : {"errors", "eval", "evaluate", "waitFor", "click", "fill", "press", "pixels", "isBlank", "close"})
            CHECK(member(openPage->returns, name) != nullptr);
        CHECK(member(openPage->returns, "data") == nullptr);
        CHECK(member(openPage->returns, "fill") && member(openPage->returns, "fill")->signature == "(selector, text)");
    }
    const SuppliedMember* createDom = member(dom->members, "createDom");
    CHECK(createDom && createDom->returns.size() == 4);   // document, add, and what createWindow gives: window, frame
    if (createDom) {
        CHECK(member(createDom->returns, "add") && member(createDom->returns, "add")->signature.starts_with("(tag, props"));
        // What add() returns is an instance of a class the file does not export: its fields and methods are what a test reads on the element.
        const auto& element = member(createDom->returns, "add")->returns;
        for (const char* name : {"id", "textContent", "children", "classList", "dispatch", "click", "getAttribute", "parentElement"}) CHECK(member(element, name) != nullptr);
        CHECK(member(element, "constructor") == nullptr && member(element, "width") != nullptr);
        CHECK(member(createDom->returns, "frame") && member(createDom->returns, "document") && member(createDom->returns, "document")->returns.size() > 4);
    }
    CHECK(guard->script && guard->members.empty() && guard->purpose.contains("--import"));
    CHECK(serve->members.size() == 1 && serve->members[0].name == "startServer");

    // Every helper a kit authors says what it is for in its opening comment; a vendored library is read as it ships.
    for (const KitManifest& kit : builtinKits().all())
        for (const SuppliedFile& f : suppliedFiles(kit)) {
            const bool code = f.path.ends_with(".mjs") || f.path.ends_with(".js") || f.path.ends_with(".py") || f.path.ends_with(".hpp") || f.path.ends_with(".cpp");
            if (!code || f.path.starts_with("vendor/") || !f.purpose.empty()) continue;
            std::fprintf(stderr, "kit %s: %s does not open with a comment that says what it is for\n", kit.id.str().c_str(), f.path.c_str());
            CHECK(false);
        }
    // C++ helpers offer what a test calls (the macros, app::run), not what the macros use.
    const auto& cpp = suppliedFiles(builtinKit("cpp/app@1"));
    const auto check = std::ranges::find(cpp, std::string_view{"tests/helpers/check.hpp"}, &SuppliedFile::path);
    CHECK(check != cpp.end() && member(check->members, "CHECK_EQ") && !std::ranges::any_of(check->members, [](const auto& m) { return m.name.contains("detail"); }));

    // The views: a worker's fits its room (a large vendored library is folded to a count); a planner's names what exists and nothing else.
    for (const KitManifest& kit : builtinKits().all()) {
        const std::string worker = suppliedView(kit, SuppliedDetail::signatures, kSuppliedRoom);
        CHECK(worker.size() <= kSuppliedRoom);
        CHECK(workerBrief(kit, Plan{}).contains(worker));
        CHECK(worker.empty() || !workerBrief(kit, Plan{}, SuppliedSeen::inView).contains(worker));   // a canvas worker's view shows the files themselves
    }
    const std::string worker = suppliedView(app, SuppliedDetail::signatures, kSuppliedRoom);
    CHECK(worker.contains("add(tag, props = {}, parent = body) -> {tagName, id, ") && worker.contains("fill(selector, text)") && worker.contains("It exports nothing"));
    CHECK(suppliedView(builtinKit("web/3d@1"), SuppliedDetail::signatures, kSuppliedRoom).contains("folded: open the file"));
    const std::string index = suppliedView(builtinKit("web/3d@1"), SuppliedDetail::index);
    CHECK(index.contains("serve.mjs (startServer)") && index.contains("net-guard.mjs (nothing to import)") && index.contains("a library of") && !index.contains("ACESFilmicToneMapping"));
    CHECK(describeKit(app).contains("openPage") && !describeKit(app).contains("serveStatic"));
    // A small data file is shown as it is: package.json cannot say what it is for, and its "type" is what a reviewer asks (calc-haiku-8).
    CHECK(worker.contains("- package.json: it holds {") && worker.contains("\"type\": \"module\""));

    // The gate's rule: a test that relies on something a supplied file does not provide (calc-haiku-1: `serve.serveStatic`; calc-20's kind: a page member).
    const auto refused = [&](const KitManifest& kit, const std::string& path, const std::string& source, std::string_view says) {
        const auto found = unsuppliedUses(kit, path, source);
        if (found.size() != 1 || !found[0].message.contains(says)) {
            std::fprintf(stderr, "%s: expected one refusal saying '%s', got %zu\n", path.c_str(), std::string{says}.c_str(), found.size());
            for (const auto& f : found) std::fprintf(stderr, "  %s\n", f.message.c_str());
        }
        CHECK(found.size() == 1 && found[0].message.contains(says) && found[0].rule == "supplied-uses");
    };
    refused(app, "tests/page.test.mjs", "before(async () => { const serve = await import('../serve.mjs'); if (typeof serve.serveStatic !== 'function') throw 0; });",
            "`serveStatic` of serve.mjs, which provides only: startServer");
    refused(app, "tests/page.test.mjs", "import { serveStatic } from '../serve.mjs';\n", "serveStatic");
    refused(app, "tests/page.test.mjs", "const s = (await import('../serve.mjs')).serveStatic;\n", "serveStatic");
    refused(app, "tests/page.test.mjs", "import { openPage } from './helpers/browser.mjs';\nlet page;\nbefore(async () => { page = await openPage(); });\n"
                                        "test('x', async () => { await page.fill('#a', '1'); await page.fillForm('#a'); assert.deepEqual(page.errors, []); });\n",
            "`page.fillForm`");
    refused(app, "tests/logic.test.mjs", "import { createDom } from './helpers/dom-stub.mjs';\nconst { document, add, body } = createDom();\n", "`body`");
    refused(app, "tests/logic.test.mjs", "import { createDom } from './helpers/dom-stub.mjs';\ntest('x', () => {\n  const { add, frames } = createDom();\n});\n", "`frames`");
    refused(app, "tests/a.test.mjs", "import guard from './helpers/net-guard.mjs';\n", "has none");
    refused(builtinKit("py/app@1"), "tests/app_test.py", "from helpers.cli import run, runner\n", "`runner` of tests/helpers/cli.py");
    {   // A refusal carries its evidence: the line, what was read there, and the rule a worker can name to dispute it.
        const auto found = unsuppliedUses(app, "tests/page.test.mjs", "import { openPage } from './helpers/browser.mjs';\nconst page = await openPage();\n\n  await page.fillForm('#a');\n");
        CHECK(found.size() == 1);
        if (found.size() == 1) {
            CHECK_EQ(found[0].line, 4);
            CHECK_EQ(found[0].match, std::string{"page.fillForm"});
            CHECK_EQ(found[0].excerpt, std::string{"await page.fillForm('#a');"});
            CHECK(describe(found[0]).contains("line 4: await page.fillForm('#a');") && describe(found[0]).contains("(rule supplied-uses)"));
        }
    }
    // A name in a comment, a title or a path is not a read (calc-haiku-4: `app-page.js` taken for `page.js`); code in a template's hole still is.
    CHECK(unsuppliedUses(app, "tests/page.test.mjs",
                         "import { openPage } from './helpers/browser.mjs';\n// does not depend on app-page.js\n/* page.gone */\ntest('src/app-page.js loads', async () => {\n"
                         "  const page = await openPage();\n  assert.equal(src, \"app-page.js\");\n  console.log(`page.lost ${page.errors.length}`);\n});\n")
              .empty());
    refused(app, "tests/page.test.mjs", "import { openPage } from './helpers/browser.mjs';\nconst page = await openPage();\nlog(`at ${page.flyAway()}`);\n", "flyAway");
    // Where code is is read from the syntax tree: a quote inside a regular expression starts no string (calc-haiku-4's test-app-page, passes 1, 3, 5, 6).
    CHECK(unsuppliedUses(app, "tests/page.test.mjs",
                         "import { openPage } from './helpers/browser.mjs';\nconst url = text.match(/http:\\/\\/[^\\s'\"]+\\s/);\ntest('x', async () => {\n"
                         "  const page = await openPage();\n  assert.deepEqual(scripts, [{ src: 'src/app-page.js', type: 'module' }]);\n  assert.equal(page.errors.length, 0);\n});\n")
              .empty());
    refused(app, "tests/page.test.mjs", "import { openPage } from './helpers/browser.mjs';\nconst re = /['\"]/;\nconst page = await openPage();\npage.flyAway();\n", "flyAway");
    // A pattern's default and rest are no keys; a name is the supplied result only where that binding reaches; an import in a comment or a string is none.
    CHECK(unsuppliedUses(app, "tests/logic.test.mjs",
                         "import { createDom } from './helpers/dom-stub.mjs';\nconst { add = null, document: doc, ...rest } = createDom();\n"
                         "const { createDom: make = null } = await import('./helpers/dom-stub.mjs');\n")
              .empty());
    CHECK(unsuppliedUses(app, "tests/page.test.mjs",
                         "import { openPage } from './helpers/browser.mjs';\ntest('a', async () => {\n  const page = await openPage();\n  await page.click('#a');\n});\n"
                         "test('b', () => {\n  const page = { title: 1 };\n  assert.equal(page.title, 1);\n});\n")
              .empty());
    refused(app, "tests/page.test.mjs",
            "import { openPage } from './helpers/browser.mjs';\ntest('a', async () => {\n  const page = await openPage();\n  await page.title();\n});\n"
            "test('b', () => {\n  const page = { title: 1 };\n  assert.equal(page.title, 1);\n});\n",
            "`page.title`");
    CHECK(unsuppliedUses(app, "tests/page.test.mjs",
                         "// import { serveStatic } from '../serve.mjs';\nconst note = \"import netGuard from './helpers/net-guard.mjs'\";\n"
                         "/* const s = (await import('../serve.mjs')).serveStatic; */\n")
              .empty());
    refused(app, "tests/logic.test.mjs", "import { createDom } from './helpers/dom-stub.mjs';\nconst { add = null, frames } = createDom();\n", "`frames`");
    // What the supplied files do provide, and what is not theirs (the project's own modules, node's), is no business of the rule.
    CHECK(unsuppliedUses(app, "tests/page.test.mjs",
                         "import { startServer } from '../serve.mjs';\nimport { openPage as open } from './helpers/browser.mjs';\nimport { thing } from '../src/thing.js';\n"
                         "import assert from 'node:assert/strict';\nconst page = await open({ html: '<p>' });\nawait page.click('#a'); page.errors.length; await page.close();\n"
                         "const { document, add, frame } = (await import('./helpers/dom-stub.mjs')).createDom();\n").empty());
    CHECK(unsuppliedUses(builtinKit("py/app@1"), "tests/app_test.py", "import unittest\nfrom helpers.cli import run\nfrom calc.core import evaluate\n").empty());
    CHECK(unsuppliedUses(builtinKit("cpp/app@1"), "tests/a.test.cpp", "#include \"helpers/check.hpp\"\nTEST(x) { CHECK_FOO(1); }\n").empty());   // the compiler says
}

/// Every refusing rule accepts the work recorded runs accepted (docs/sessions/harness-resilience-2026-12-24.md, step 1): `tests/data/corpus/<run>/` holds a
/// run's plan and each file the run accepted (scripts/corpus.py). A rule that refuses any of it is wrong before it costs a paid run, as the supplied-file
/// rule was (calc-haiku-4, row 213). What a run accepted in error is listed in `refused.tsv` with its row, and must stay refused. A new refusing rule of
/// the gate or the plan checks is added here when it lands.
void checkCorpus()
{
    const fs::path corpus = fs::path{SUB0SQUAD_SOURCE_DIR} / "tests/data/corpus";
    std::set<std::string> expected, seen;   // "<run>/<file>" (a plan: "<run>/plan.json") a rule must refuse, and those one did
    {
        std::istringstream lines{sub0platform::readFileText(corpus / "refused.tsv")};
        for (std::string line; std::getline(lines, line);)
            if (!line.empty() && !line.starts_with('#')) expected.insert(line.substr(0, line.find('\t')));
    }
    const auto refusal = [&](const std::string& at, const std::vector<std::string>& why) {
        if (why.empty()) return;
        seen.insert(at);
        if (expected.contains(at)) return;
        std::fprintf(stderr, "corpus: a rule refuses accepted work %s:\n", at.c_str());
        for (const auto& w : why) std::fprintf(stderr, "  %s\n", w.c_str());
        CHECK(false);
    };
    int runs = 0, files = 0;
    for (const auto& run : fs::directory_iterator{corpus}) {
        if (!run.is_directory()) continue;
        ++runs;
        const std::string name = run.path().filename().string();
        const auto plan = Plan::fromJson(sub0platform::readFileText(run.path() / "plan.json"));
        CHECK(plan.has_value());
        if (!plan) { std::fprintf(stderr, "corpus %s: %s\n", name.c_str(), plan.error().c_str()); continue; }
        const KitManifest* kit = builtinKits().find(plan->kit);
        CHECK(kit != nullptr);
        if (!kit) continue;
        std::vector<std::string> said;
        for (const PlanProblem& problem : checkPlan(*plan, kit)) said.push_back(problem.text);
        refusal(name + "/plan.json", said);
        for (const auto& item : plan->items)
            for (const auto& file : item.files) {
                const fs::path path = run.path() / file;
                if (!fs::exists(path) || !file.ends_with(kit->testSuffix)) continue;
                ++files;
                const std::string source = sub0platform::readFileText(path);
                std::vector<std::string> why;
                for (const Refusal& r : unsuppliedUses(*kit, file, source)) why.push_back(describe(r));
                if (const auto page = unpassablePageTest(*plan, file, source)) why.push_back(describe(*page));
                for (const Refusal& r : skippedStepRefusals(file, source)) why.push_back(describe(r));
                refusal(name + "/" + file, why);
            }
    }
    CHECK(runs >= 7 && files >= 20);
    for (const auto& at : expected)
        if (!seen.contains(at)) {
            std::fprintf(stderr, "corpus: %s is listed as refused (refused.tsv) and no rule refuses it\n", at.c_str());
            CHECK(false);
        }
}

int main()
{
    registerBuiltinRunners();
    checkSupplied();
    checkCorpus();
    checkRetiredPathGone();
    checkKitTexts();
    checkEmbedded();
    checkBuiltins();
    checkOneSource();
    checkTestRule();
    checkSaidOnce();
    checkDesignerKnowsParts();
    checkKitDirs();
    checkFixtures();

    {   // an id is printed and parsed in one spelling
        for (const char* text : {"web/app@1", "cpp/app@12", "web/library@3", "py-x/app-2@1"}) {
            const auto id = KitId::parse(text);
            CHECK(id.has_value());
            if (id) CHECK_EQ(id->str(), std::string{text});
        }
        CHECK(*KitId::parse("web/app@1") == (KitId{"web", "app", 1}));
        CHECK(*KitId::parse("web/app@1") != *KitId::parse("web/app@2"));
        for (const char* text : {"", "web", "web/app", "web/app@", "web/app@0", "web/app@01", "web/app@1x", "web/app@-1", "Web/app@1", "web/@1", "/app@1",
                                 "web/app/x@1", "web@1/app", "web/app@1 ", "../app@1", "web/app@99999999999999999999"})
            CHECK(!KitId::parse(text).has_value());
    }

    {   // every field is read, side files are inlined, files are sorted
        const auto kit = parseKit(kFull, files(), kTexts);
        CHECK(kit.has_value());
        if (!kit) { std::fprintf(stderr, "%s\n", kit.error().c_str()); return finish(); }
        CHECK_EQ(kit->id.str(), std::string{"web/app@1"});
        CHECK_EQ(kit->runner, std::string{"node-test"});
        CHECK_EQ(kit->brief, std::string{"Build it."});
        CHECK_EQ(kit->facts, std::string{"Facts."});
        CHECK_EQ(kit->ownScaffoldBrief, std::string{"inline \"quoted\"\ntext"});
        CHECK(kit->divideBySections);
        CHECK_EQ(kit->children, std::vector<std::string>{"web/library"});
        CHECK_EQ(kit->needs.size(), 2u);
        CHECK_EQ(kit->requestWords.size(), 2u);
        CHECK_EQ(kit->judge.id(), std::string{"intent;min=2;np=11/16;sf=6/41;sub=0"});
        CHECK_EQ(kit->files.size(), 3u);
        CHECK_EQ(kit->files[0].path, std::string{"index.html"});
        CHECK(kit->file("package.json") != nullptr && kit->file("package.json")->content == "{}\n");
        CHECK(kit->file("absent") == nullptr);
        CHECK_EQ(instruments(*kit), (std::vector<std::string>{"package.json", "tests/helpers/dom-stub.mjs"}));
        CHECK_EQ(kit->contentHash.size(), 40u);

        // The canonical text parses back to the same kit: what a snapshot of the kit will write.
        const auto again = parseKit(toJson(*kit), kit->files);
        CHECK(again.has_value());
        if (again) {
            CHECK_EQ(again->contentHash, kit->contentHash);
            CHECK_EQ(toJson(*again), toJson(*kit));
        }

        // The hash follows content, not the order files came in or the layout of the text.
        auto reversed = files();
        std::swap(reversed.front(), reversed.back());
        const auto shuffled = parseKit(kFull, reversed, kTexts);
        CHECK(shuffled.has_value() && shuffled->contentHash == kit->contentHash);
        for (int change = 0; change < 4; ++change) {
            auto changed = files();
            auto texts = kTexts;
            if (change == 0) changed[0].content += " ";
            if (change == 1) changed[0].path += "x";
            if (change == 2) changed[1].role = KitFile::Role::instrument;
            if (change == 3) texts["brief.md"] = "More.\n";
            const auto other = parseKit(kFull, changed, texts);
            CHECK(other.has_value() && other->contentHash != kit->contentHash);
        }
        // Moving bytes from a path to its content is a different kit.
        const auto one = parseKit(minimal(), {{"ab", "c"}}), two = parseKit(minimal(), {{"a", "bc"}});
        CHECK(one.has_value() && two.has_value() && one->contentHash != two->contentHash);
    }

    {   // defaults
        const auto kit = parseKit(minimal(), {});
        CHECK(kit.has_value());
        if (kit) CHECK_EQ(kit->judge.id(), std::string{"intent;min=1;np=3/15;sf=5/40;sub=1"});
    }

    refused("not json", "not valid JSON");
    refused("[]", "not valid JSON");
    refused(R"J({"id":"web/app@1","runner":"node-test"})J", "unsupported kit schema");
    refused(R"J({"schema":"kit-2","id":"web/app@1","runner":"node-test"})J", "unsupported kit schema");
    refused(R"J({"schema":"kit-1","runner":"node-test"})J", "not a kit id");
    refused(minimal({}, "web/app"), "not a kit id");
    refused(R"J({"schema":"kit-1","id":"web/app@1"})J", "no runner");
    refused(minimal(R"J(,"command":"rm -rf")J"), "unknown");
    refused(minimal(R"J(,"judge":{"share":1})J"), "judge.share");
    refused(minimal(R"J(,"runner":"ctest")J"), "given twice");
    refused(minimal(R"J(,"judge":{"countSubtests":true,"countSubtests":false})J"), "given twice");
    const auto legacy = parseKit(minimal(), {});
    const auto emptyDiscovery = parseKit(minimal(R"J(,"tasks":[],"themes":[],"discoveryBrief":"")J"), {});
    CHECK(legacy && emptyDiscovery && toJson(*legacy) == toJson(*emptyDiscovery) && legacy->contentHash == emptyDiscovery->contentHash);
    if (legacy) {
        CHECK_EQ(legacy->contentHash, std::string{"8d5d48955721faed797f7106d179be85d807786c"});   // moved when the near-pass rule's floor did
        CHECK(!toJson(*legacy).contains("discoveryBrief") && !toJson(*legacy).contains("\"themes\""));
    }
    refused(minimal(R"J(,"tasks":"drawing")J"), "the field 'tasks'");
    refused(minimal(R"J(,"targets":"browser")J"), "the field 'targets'");
    refused(minimal(R"J(,"divideBySections":"yes")J"), "divideBySections");
    refused(minimal(R"J(,"judge":{"testRule":"none-fails"})J"), "unknown test rule");
    refused(minimal(R"J(,"judge":{"testerRule":"share-70"})J"), "testerRule is retired: write \"testRule\": \"intent\"");
    CHECK(parseKit(minimal(R"J(,"judge":{"testRule":"intent"})J"), {}).has_value());
    refused(minimal(R"J(,"planRules":"make-it-up")J"), "unknown plan rules");
    refused(minimal(R"J(,"judge":{"nearPassMaxFailPercent":101})J"), "outside");
    refused(minimal(R"J(,"judge":{"defaultMinTests":-1})J"), "outside");
    refused(minimal(R"J(,"brief":"@file:absent.md")J"), "absent.md");

    for (const char* path : {"", "/etc/passwd", "../x", "a/../b", "a/./b", "a//b", "a/", "C:/x", "a\\b"})
        refused(minimal(), "file '", {{path, "x"}});
    refused(minimal(), "given twice", {{"a.js", "1"}, {"b.js", "2"}, {"a.js", "3"}});

    return finish();
}
