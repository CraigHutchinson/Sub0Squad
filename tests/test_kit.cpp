// The kit as data (docs/architecture/kit-core.md): ids, the manifest, what parseKit refuses, the canonical text and the content hash; kit directories,
// the catalogue and the fixtures; and that the binary embeds exactly the bytes under registry/.
#include "check.hpp"
#include "sub0platform/file.hpp"
#include "sub0squad/fixtures.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/kit_snapshot.hpp"
#include "sub0squad/triage.hpp"

using namespace sub0squad;
namespace fs = std::filesystem;

namespace {

/// A manifest with every field, long texts from side files.
const char* kFull = R"J({"schema":"kit-1","id":"web/app@1","description":"A browser application","runner":"node-test","targets":["browser"],
"children":["web/library"],"needs":["node","chrome"],"cannot":["reach the internet"],"testSuffix":".test.mjs","sourceGlob":"**/*.js",
"deliverableStyle":"plain ES module","brief":"@file:brief.md","facts":"@file:facts.md","ownScaffoldBrief":"inline \"quoted\"\ntext","divideBySections":true,
"requestWords":["html","browser"],"judge":{"testerRule":"justified","defaultMinTests":2,"nearPassMinTests":11,"nearPassMaxFailPercent":16,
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
    for (const char* root : {"kits", "fixtures", "prompts"})
        for (const auto& e : fs::recursive_directory_iterator(registry / root))
            if (e.is_regular_file()) disk[e.path().lexically_relative(registry).generic_string()] = sub0platform::readFileText(e.path());
    for (const auto& e : fs::directory_iterator(registry / "processes"))   // the process-2 files only: the process-1 files wait for the flip (loop-core.md step 9)
        if (e.is_regular_file() && e.path().filename().string().ends_with("@2.json")) disk[e.path().lexically_relative(registry).generic_string()] = sub0platform::readFileText(e.path());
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
    CHECK_EQ(ids, (std::vector<std::string>{"cpp/app@1", "kit/designer@1", "py/app@1", "web/app@1", "web/library@1"}));
    const auto matches = kits.query({.task = "VISUALIZATION", .theme = "SVG", .target = "browser", .runner = "node-test",
                                     .text = "Inline SVG"});
    CHECK_EQ(matches.size(), std::size_t{1});
    if (matches.size() == 1) CHECK_EQ(matches.front()->id.str(), std::string{"web/app@1"});
    CHECK(kits.query({.task = "visualization", .theme = "svg", .target = "node"}).empty());
    CHECK(kits.query({.text = "image generation"}).empty());
    CHECK(kits.query({.text = "third-party packages"}).empty());
    CHECK(kits.query({.text = "node-test xyzzy"}).empty());
    const auto tied = kits.query({.text = "node-test"});
    CHECK_EQ(tied.size(), std::size_t{3});
    if (tied.size() == 3) {
        CHECK_EQ(tied[0]->id.str(), std::string{"kit/designer@1"});
        CHECK_EQ(tied[1]->id.str(), std::string{"web/app@1"});
        CHECK_EQ(tied[2]->id.str(), std::string{"web/library@1"});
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
        CHECK_EQ(kit.judge.id(), std::string{"share-70;min=1;np=10/15;sf=5/40;sub=1"});
    }
    const KitManifest& web = builtinKit("web/app@1");
    CHECK(web.file("index.html") != nullptr && web.file("index.html")->role == KitFile::Role::stub);
    CHECK_EQ(web.instrumentPaths(), (std::vector<std::string>{"package.json", "serve.mjs", "tests/helpers/browser.mjs", "tests/helpers/dom-stub.mjs", "tests/helpers/net-guard.mjs"}));
    // A library has no page and no browser helper: the instruments of a suite run in Node, and nothing else.
    const KitManifest& library = builtinKit("web/library@1");
    CHECK_EQ(library.runner, std::string{"node-test"});
    CHECK_EQ(library.instrumentPaths(), (std::vector<std::string>{"package.json", "tests/helpers/dom-stub.mjs", "tests/helpers/net-guard.mjs"}));
    CHECK_EQ(library.files.size(), std::size_t{3});
    for (const char* shared : {"tests/helpers/dom-stub.mjs", "tests/helpers/net-guard.mjs"}) CHECK(library.file(shared)->content == web.file(shared)->content);   // one instrument, two kits
    CHECK(!builtinKit("cpp/app@1").ownScaffoldBrief.empty());
    bool threw = false;
    try { (void)builtinKit("web/none@1"); } catch (const std::exception&) { threw = true; }
    CHECK(threw);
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
            CHECK_EQ(kit->brief, std::string{"Mine.\n"});
            CHECK_EQ(kit->instrumentPaths(), std::vector<std::string>{"lib/helper.mjs"});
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
    CHECK_EQ(names.size(), 7u);
    for (const char* ladder : {"hello-cpp", "hello-cpp-fn", "os-mini-web"}) CHECK(findFixture(ladder) != nullptr);
    for (const KitManifest& kit : builtinKits().all())
        if (kit.id.kind == "app") CHECK_EQ(defaultFixture(kit.id.str()).kit.str(), kit.id.str());   // the mock project of every kit a whole project is built with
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

int main()
{
    registerBuiltinRunners();
    checkRetiredPathGone();
    checkEmbedded();
    checkBuiltins();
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
        CHECK_EQ(kit->brief, std::string{"Build it.\n"});
        CHECK_EQ(kit->facts, std::string{"Facts.\n"});
        CHECK_EQ(kit->ownScaffoldBrief, std::string{"inline \"quoted\"\ntext"});
        CHECK(kit->divideBySections);
        CHECK_EQ(kit->children, std::vector<std::string>{"web/library"});
        CHECK_EQ(kit->needs.size(), 2u);
        CHECK_EQ(kit->requestWords.size(), 2u);
        CHECK_EQ(kit->judge.id(), std::string{"justified;min=2;np=11/16;sf=6/41;sub=0"});
        CHECK_EQ(kit->files.size(), 3u);
        CHECK_EQ(kit->files[0].path, std::string{"index.html"});
        CHECK(kit->file("package.json") != nullptr && kit->file("package.json")->content == "{}\n");
        CHECK(kit->file("absent") == nullptr);
        CHECK_EQ(kit->instrumentPaths(), (std::vector<std::string>{"package.json", "tests/helpers/dom-stub.mjs"}));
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
            if (change == 3) texts["brief.md"] += "more";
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
        if (kit) CHECK_EQ(kit->judge.id(), std::string{"share-70;min=1;np=10/15;sf=5/40;sub=1"});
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
        CHECK_EQ(legacy->contentHash, std::string{"50104c15daa090abfc4b1aade4dbce58dbcff1ef"});
        CHECK(!toJson(*legacy).contains("discoveryBrief") && !toJson(*legacy).contains("\"themes\""));
    }
    refused(minimal(R"J(,"tasks":"drawing")J"), "the field 'tasks'");
    refused(minimal(R"J(,"targets":"browser")J"), "the field 'targets'");
    refused(minimal(R"J(,"divideBySections":"yes")J"), "divideBySections");
    refused(minimal(R"J(,"judge":{"testerRule":"none-fails"})J"), "unknown tester rule");
    for (const auto rule : kTesterRules) CHECK(parseKit(minimal(",\"judge\":{\"testerRule\":\"" + std::string{rule} + "\"}"), {}).has_value());
    refused(minimal(R"J(,"planRules":"make-it-up")J"), "unknown plan rules");
    refused(minimal(R"J(,"judge":{"nearPassMaxFailPercent":101})J"), "outside");
    refused(minimal(R"J(,"judge":{"defaultMinTests":-1})J"), "outside");
    refused(minimal(R"J(,"brief":"@file:absent.md")J"), "absent.md");

    for (const char* path : {"", "/etc/passwd", "../x", "a/../b", "a/./b", "a//b", "a/", "C:/x", "a\\b"})
        refused(minimal(), "file '", {{path, "x"}});
    refused(minimal(), "given twice", {{"a.js", "1"}, {"b.js", "2"}, {"a.js", "3"}});

    return finish();
}
