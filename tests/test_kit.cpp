// The kit as data (docs/architecture/kit-core.md): ids, the manifest, what parseKit refuses, the canonical text and the content hash.
#include "check.hpp"
#include "sub0squad/kit.hpp"

using namespace sub0squad;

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

}  // namespace

int main()
{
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
    refused(minimal(R"J(,"targets":"browser")J"), "the field 'targets'");
    refused(minimal(R"J(,"divideBySections":"yes")J"), "divideBySections");
    refused(minimal(R"J(,"judge":{"testerRule":"one-fails"})J"), "unknown tester rule");
    refused(minimal(R"J(,"judge":{"nearPassMaxFailPercent":101})J"), "outside");
    refused(minimal(R"J(,"judge":{"defaultMinTests":-1})J"), "outside");
    refused(minimal(R"J(,"brief":"@file:absent.md")J"), "absent.md");

    for (const char* path : {"", "/etc/passwd", "../x", "a/../b", "a/./b", "a//b", "a/", "C:/x", "a\\b"})
        refused(minimal(), "file '", {{path, "x"}});
    refused(minimal(), "given twice", {{"a.js", "1"}, {"b.js", "2"}, {"a.js", "3"}});

    return finish();
}
