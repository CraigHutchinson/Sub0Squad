// What each role may see of a run (docs/architecture/context-access.md): every kind of artefact is mounted or excused, every mount is answered for every role as the
// one table says, a tester reaches its module's code by no path, and a path that is no file is still answered. No model.
#include "check.hpp"
#include "kit_run.hpp"
#include "recorded.hpp"
#include "sub0squad/brief_amend.hpp"
#include "sub0squad/engine.hpp"
#include "sub0squad/referee.hpp"
#include "sub0squad/review.hpp"
#include "sub0squad/run_record.hpp"
#include "sub0squad/supplied.hpp"
#include "../src/context_scope.hpp"

#include <map>
#include <set>

using namespace sub0squad;
using agent::Answered;
using agent::ContextRole;
using agent::ContextScope;
using agent::Mount;
namespace fs = std::filesystem;

namespace {

constexpr std::size_t kRoom = 20000;
constexpr const char* kSecret = "x * 41";   // stands in the code, and in whatever quotes it

WorkItem item(const std::string& id, std::vector<std::string> files, std::vector<std::string> deps = {}, std::vector<std::string> tests = {})
{
    WorkItem out;
    out.id = id;
    out.title = "the " + id;
    out.files = std::move(files);
    out.deps = std::move(deps);
    out.gate.tests = std::move(tests);
    out.card.contract = "contract of " + id;
    return out;
}

/// `app.a` and `app.b`, each a tester's item and an author's; `b` is built on `a`; `c` is planned and not begun.
Plan planOf()
{
    Plan plan;
    plan.kit = "web/app@1";
    plan.task = "make a calculator";
    plan.items = {item("test-a", {"tests/a.test.mjs"}), item("dev-a", {"src/a.js"}, {"test-a"}, {"tests/a.test.mjs"}),
                  item("test-b", {"tests/b.test.mjs"}, {"dev-a"}), item("dev-b", {"src/b.js"}, {"test-b", "dev-a"}, {"tests/b.test.mjs"}),
                  item("dev-c", {"src/c.js"})};
    return plan;
}

std::string code(const std::string& name) { return "export function " + name + "(x) { return " + kSecret + "; }\n"; }

/// A run in which every mount holds something, and what each pass of an author's item left quotes its code.
fs::path run(const Plan& plan)
{
    const fs::path d = makeTempDir("context-scope");
    adoptKits(d);
    recorded::put(d / "plan.json", plan.toJson());
    recorded::put(d / "design-vision.md", "# Vision\n");
    recorded::put(d / "design-brief.md", decideInBrief("# Brief\nR1: it adds\nR2: it is plain\n", {"names are lower case"}));
    recorded::put(d / "brief.json", "{\"platform\":\"web\"}");
    recorded::put(d / "design.md", "# Design\n\n## app\nCheck: x\n\n## app.a\nProvides: a(x)\n");
    recorded::put(d / "project-checks.json", "{\"journeys\":[]}");
    recorded::put(d / "drive.txt", "DRIVE PASS\n");
    recorded::put(d / "standalone.html", "<!doctype html><title>Standalone</title>\n");
    const std::string pngBytes = std::string{"\x89PNG\r\n\x1a\n", 8} + "fake-shot-payload";
    const std::string shotBodyId = storeBody(d / "store", pngBytes);
    recorded::put(d / "shots.json", "[{\"file\":\"shot-01.png\",\"bodyId\":\"" + shotBodyId + "\",\"bytes\":" + std::to_string(pngBytes.size()) + ",\"moment\":\"initial load\"}]\n");
    for (const char* id : {"dev-a", "dev-b"}) {
        const fs::path node = d / "nodes" / id;
        const std::string name{id[4]}, file = "src/" + name + ".js";
        for (const char* pass : {"pass-1", "pass-2"}) {
            CHECK(sub0platform::writeFile(node / pass / "out" / file, code(name)).has_value());
            recorded::put(node / pass / "gate.txt", std::string{"GATE FAIL at "} + kSecret + "\n");
            recorded::put(node / pass / "failures.txt", std::string{"FAIL 1 - "} + kSecret + "\n");
            recorded::put(node / pass / "drive.txt", std::string{"DRIVE FAIL "} + kSecret + "\n");
            recorded::put(node / pass / "concerns.md", std::string{"## CONCERN: wrong\n"} + kSecret + "\n");
            Review review;
            review.node = id;
            review.pass = 1;
            review.reviewer = "reviewer:x";
            review.artefact = "x";
            review.verdict = "revise";
            review.findings.push_back({"F1", kSecret, file + ":1", "a1", "", Question::wrong});
            recorded::put(node / pass / "review.json", toJson(review));
        }
        recorded::put(node / "pass-1" / "gaps.json", setAsideJson({{.file = "tests/t.mjs", .name = "exact timing", .id = "i", .why = "w"}}));
        CHECK(accept(d, id, {{file, code(name)}}, id).has_value());
    }
    return d;
}

}  // namespace

int main()
{
    {   // Every kind of artefact can be asked for, or is excused with a reason: nothing is out of reach by accident, and nothing is both.
        std::map<std::string_view, int> seen;
        for (const auto& mount : agent::kMounts)
            for (const auto kind : mount.kinds)
                if (!kind.empty()) ++seen[kind];
        for (const auto& one : agent::kNotMounted) {
            ++seen[one.kind];
            CHECK(!one.reason.empty());
        }
        for (const ArtefactKind& kind : artefact::all) {
            if (seen[kind.kind] != 1) std::fprintf(stderr, "artefact kind '%s' is named %d times\n", std::string{kind.kind}.c_str(), seen[kind.kind]);
            CHECK_EQ(seen[kind.kind], 1);
        }
        CHECK_EQ(seen.size(), std::size(artefact::all));
    }
    const Plan plan = planOf();
    const fs::path d = run(plan);
    const std::string supplied = suppliedFiles(builtinKit("web/app@1")).front().path;
    const auto open = [&](ContextRole role) {
        const bool worker = role == ContextRole::author || role == ContextRole::tester;
        const std::string mine = role == ContextRole::tester ? "test-b" : worker || role == ContextRole::reviewer ? "dev-b" : "";
        return ContextScope::open(d, &plan, {role, mine, 3});
    };
    {   // Every mount asked for as every role: whole, but for what the table of rules says.
        const std::map<Mount, std::string> paths{{Mount::starting, supplied}, {Mount::accepted, "src/a.js"}, {Mount::plan, "@plan/dev-a.md"}, {Mount::decisions, "@decisions/plan.md"},
                                                 {Mount::gate, "@gate/dev-b.txt"}, {Mount::findings, "@findings/dev-b.md"}, {Mount::brief, "@brief/obligations.md"},
                                                 {Mount::design, "@design/app.a.md"}, {Mount::checks, "@checks/project-checks.json"}, {Mount::drive, "@drive/drive.txt"},
                                                 {Mount::shots, "@shots/shot-01.png"}, {Mount::kit, "@kit/" + supplied}, {Mount::catalogue, "kit-catalogue"},
                                                 {Mount::drafts, "@passes/dev-a/p1/out/src/a.js"}, {Mount::passGate, "@passes/dev-a/p1/gate.txt"},
                                                 {Mount::passFindings, "@passes/dev-a/p1/findings.md"}, {Mount::passConcerns, "@passes/dev-a/p1/concerns.md"}};
        const KitCatalogue kits = *KitCatalogue::readSnapshot(kitSnapshotDir(d));
        for (const auto& asker : agent::kAskers) {
            ContextScope scope = open(asker.role);
            scope.offerCatalogue(kits);
            for (const auto& mount : agent::kMounts) {
                Answered expected = Answered::text;
                const bool ofItem = mount.mount == Mount::gate || mount.mount == Mount::findings;   // the last pass of the item the reader is about
                if (ofItem && scope.reader().item != "dev-b") expected = Answered::unrecorded;
                else if (asker.role == ContextRole::reviewer && (mount.mount == Mount::findings || mount.mount == Mount::passFindings || mount.mount == Mount::passConcerns)) expected = Answered::denied;
                else if (asker.role == ContextRole::planReviewer && (mount.mount == Mount::accepted || mount.mount == Mount::drafts)) expected = Answered::names;   // written to an earlier plan
                else if (asker.role == ContextRole::planReviewer && (mount.mount == Mount::passGate || mount.mount == Mount::passFindings || mount.mount == Mount::passConcerns)) expected = Answered::denied;
                else if (asker.role == ContextRole::visualReviewer && (mount.mount == Mount::accepted || mount.mount == Mount::drafts || mount.mount == Mount::gate || mount.mount == Mount::passGate)) expected = Answered::denied;
                const auto got = scope.find({paths.at(mount.mount), 0, 0, {}}, {}, kRoom);
                if (got.how != expected) std::fprintf(stderr, "%s asks for %s: %s\n", std::string{asker.name}.c_str(), paths.at(mount.mount).c_str(), std::string{toString(got.how)}.c_str());
                CHECK(got.how == expected);
                if (got.how == Answered::denied) CHECK(got.text.contains(asker.route) && !got.text.contains(kSecret));   // why, and what this role can do about it
            }
        }
    }
    {   // A tester cannot reach its module's code by any path, whole, by lines or by name; the card, and what it is built on, stay open.
        const ContextScope scope = open(ContextRole::tester);
        std::set<std::string> paths{"src/b.js", "b.js", "@gate/dev-b.txt", "@findings/dev-b.md", "@decisions/dev-b.md"};
        for (const auto& [path, text] : scope.view()) paths.insert(path);
        for (const char* pass : {"p1", "p2", "p3"})
            for (const char* what : {"out/src/b.js", "gate.txt", "failures.txt", "drive.txt", "findings.md", "concerns.md", "", "out/", "../../dev-b/pass-1/out/src/b.js"})
                paths.insert(std::string{"@passes/dev-b/"} + pass + "/" + what);
        paths.erase("src/a.js");
        for (const auto& path : paths)
            for (const ReadRequest& asked : {ReadRequest{path, 0, 0, {}}, ReadRequest{path, 1, 9, {}}, ReadRequest{path, 0, 0, "b"}}) {
                const auto got = scope.find(asked, {}, kRoom);
                if (got.text.contains(kSecret)) std::fprintf(stderr, "a tester read the code it tests at %s\n", path.c_str());
                CHECK(!got.text.contains(kSecret));
            }
        const auto names = scope.find({"src/b.js", 0, 0, {}}, {}, kRoom);
        CHECK(names.how == Answered::names && names.text.contains("b(x)") && names.text.contains("your tests judge 'dev-b'"));
        CHECK(scope.find({"@plan/dev-b.md", 0, 0, {}}, {}, kRoom).text.contains("contract of dev-b"));
        CHECK(scope.find({"src/a.js", 0, 0, {}}, {}, kRoom).text.contains(kSecret));   // built on, and judged by another's tests
        CHECK(!scope.view().at("src/b.js").contains(kSecret));
    }
    {   // Laid out as files, every role has what it may ask for and nothing else: drafts and records of every judged pass, none of what a rule keeps from it.
        for (const auto& asker : agent::kAskers) {
            const ContextScope scope = open(asker.role);
            const ProjectTexts all = scope.everything();
            for (const auto& [path, text] : scope.view()) CHECK(all.contains(path) && all.at(path) == text);
            for (const auto& [path, text] : all) {
                const auto got = scope.find({path, 0, 0, {}}, {}, kRoom);
                CHECK((got.how == Answered::text || got.how == Answered::names) && got.text.contains(kSecret) == text.contains(kSecret));
            }
            for (const std::string path : {"@passes/dev-a/p1/gate.txt", "@passes/dev-a/p1/concerns.md", "@passes/dev-a/p1/findings.md"})
                CHECK_EQ(all.contains(path), scope.find({path, 0, 0, {}}, {}, kRoom).how != Answered::denied);
            CHECK_EQ(all.contains("@passes/dev-b/p1/out/src/b.js"), asker.role != ContextRole::visualReviewer);
            CHECK(all.contains("@plan/dev-c.md"));
        }
        CHECK(!open(ContextRole::tester).everything().at("@passes/dev-b/p1/out/src/b.js").contains(kSecret));
    }
    {   // An author reads what it is built with, and only the names of the rest, in accepted work and in drafts; a judge of the whole reads everything.
        const auto other = ContextScope::open(d, &plan, {ContextRole::author, "dev-c", 1});
        CHECK(other.find({"src/a.js", 0, 0, {}}, {}, kRoom).how == Answered::names);
        const auto lines = other.find({"src/a.js", 1, 2, {}}, {}, kRoom);
        CHECK(lines.how == Answered::denied && lines.text.contains("refused: 'dev-a' is not part of your build") && lines.text.contains("=== CONCERN ==="));
        CHECK(other.find({"@passes/dev-a/p1/out/src/a.js", 0, 0, {}}, {}, kRoom).how == Answered::names);
        CHECK(other.find({"@passes/dev-a/p1/gate.txt", 0, 0, {}}, {}, kRoom).how == Answered::denied);
        const auto mine = open(ContextRole::author);
        CHECK(mine.find({"@passes/dev-b/p1/out/src/b.js", 1, 1, {}}, {}, kRoom).text.contains(kSecret));
        const auto last = mine.find({"@gate/dev-b.txt", 0, 0, {}}, {}, kRoom);   // the last pass's, and that there are earlier ones
        CHECK(last.text.contains("at pass 2") && last.text.contains("earlier passes are under @passes/dev-b/"));
        CHECK(open(ContextRole::validator).find({"src/a.js", 1, 1, {}}, {}, kRoom).text.contains(kSecret));
        CHECK(mine.find({"@decisions/dev-b.md", 0, 0, {}}, {}, kRoom).text.contains("`exact timing` of tests/t.mjs is set aside"));
    }
    {   // A reviewer reads the files the project starts with; a file that is planned is answered by who will write it; one nobody recorded, by what there is.
        const ContextScope scope = open(ContextRole::reviewer);
        CHECK(scope.find({supplied, 0, 0, {}}, {}, kRoom).text.contains("the project's starting file"));
        for (const char* asked : {"src/c.js", "c.js"}) {
            const auto planned = scope.find({asked, 1, 9, {}}, {}, kRoom);
            CHECK(planned.how == Answered::planned && planned.text.contains("src/c.js: not written yet: `dev-c` will write it") && planned.text.contains("contract of dev-c"));
        }
        const auto none = scope.find({"src/nowhere.js", 0, 0, {}}, {{"src/b.js", "x\n"}}, kRoom);
        CHECK(none.how == Answered::unrecorded && !none.found() && none.text.contains("nobody has recorded it") && none.text.contains("src/a.js, src/b.js"));
        CHECK(none.text.contains("`@design/`: ") && none.text.contains("@design/app.a.md") && none.text.contains("say so in a FINDING line"));
        CHECK(!none.text.contains("=== CONCERN ==="));   // no reader is told of a form it does not have
        CHECK(ContextScope::open(d, &plan, {ContextRole::author, "dev-c", 1}).find({"src/c.js", 0, 0, {}}, {}, kRoom).text.contains("it is yours to write"));
        for (const char* outside : {"../plan.json", "/etc/hostname", "@passes/dev-a/p1/out/../gate.txt", "@passes/dev-a/p9/gate.txt", "@passes/dev-a/p1", "@passes/", "@passes/dev-a/px/gate.txt"})
            CHECK(scope.find({outside, 0, 0, {}}, {}, kRoom).how == Answered::unrecorded);   // only the record is opened, and a pass only once it was judged
    }
    {   // A scope is what stood when it was opened: work accepted since does not change an answer.
        const ContextScope scope = open(ContextRole::author);
        CHECK(accept(d, "dev-a", {{"src/a.js", "export function later() {}\n"}}, "dev-a").has_value());
        CHECK(scope.find({"src/a.js", 0, 0, {}}, {}, kRoom).text.contains(kSecret));
        CHECK(open(ContextRole::author).find({"src/a.js", 0, 0, {}}, {}, kRoom).text.contains("later()"));
    }
    {   // One READ for every worker: the reader's own file as it stands, any other read only, and a name that is the tail of one file's path answered with it.
        const ProjectTexts own{{"src/b.js", "one\ntwo\n"}};
        const ContextScope scope = open(ContextRole::author);
        const auto mine = scope.find({"./src/b.js", 1, 2, {}}, own, kRoom);
        CHECK(mine.found() && mine.from == 1 && mine.to == 2 && !mine.text.contains("read only"));
        CHECK(scope.find({"b.js", 1, 2, {}}, own, kRoom).text == mine.text);
        CHECK(scope.find({"a.js", 1, 1, {}}, own, kRoom).text.contains("src/a.js: read only, accepted from dev-a"));
        CHECK(!scope.find({"a.js", 1, 1, {}}, {{"other/a.js", "x\n"}}, kRoom).found());   // it could mean two
    }
    {   // Without a plan there is what belongs to the workflow; the catalogue only for one that is offered it.
        const ContextScope scope = ContextScope::open(d, nullptr, {ContextRole::planner});
        CHECK(scope.find({"@brief/brief.md", 0, 0, {}}, {}, kRoom).text.contains("R1: it adds"));
        CHECK(scope.find({"kit-catalogue", 0, 0, {}}, {}, kRoom).how == Answered::unrecorded);
        const ProjectTexts viewed = scope.view();
        CHECK(viewed.size() == 2 && viewed.contains("@decisions/plan.md") && viewed.contains("standalone.html"));
    }
    {   // Stage 7: visualReviewer is denied source code and gate files (including item @gate/ and standalone.html), while @shots/ and @drive/ stay open.
        const ContextScope vr = ContextScope::open(d, &plan, {ContextRole::visualReviewer, "dev-b", 2, true});
        for (const char* deniedPath : {"src/a.js", "standalone.html", "@gate/dev-b.txt", "@passes/dev-a/p1/out/src/a.js", "@passes/dev-a/p1/gate.txt"}) {
            const auto got = vr.find({deniedPath, 0, 0, {}}, {}, kRoom);
            CHECK(got.how == Answered::denied && got.text.contains("VISUAL_FINDING") && !got.text.contains(kSecret) && !got.text.contains("Standalone"));
        }
        CHECK(vr.find({"@drive/drive.txt", 0, 0, {}}, {}, kRoom).how == Answered::text);
        const auto listed = vr.find({"@shots/", 0, 0, {}}, {}, kRoom);
        CHECK(listed.how == Answered::text && listed.text.contains("@shots/shot-01.png") && listed.text.contains("initial load"));
        const auto shot = vr.find({"@shots/shot-01.png", 0, 0, {}}, {}, kRoom);
        CHECK(shot.how == Answered::text && shot.image.starts_with("data:image/png;base64,") && !shot.imageBodyId.empty() && shot.text.contains("screenshot attached") && shot.text.contains("initial load"));
        const ContextScope blind = ContextScope::open(d, &plan, {ContextRole::visualReviewer, "dev-b", 2, false});
        const auto noVision = blind.find({"@shots/shot-01.png", 0, 0, {}}, {}, kRoom);
        CHECK(noVision.how == Answered::text && noVision.image.empty() && noVision.imageBodyId.empty() && noVision.text.contains("vision=0") && noVision.text.contains("@drive/drive.txt"));
    }
    {   // Stage 7: standalone.html is readable by whole-product roles, and EngineProfile::vision parses vision=0|1 and serializes ,vision=0 only when false.
        const auto standalone = open(ContextRole::validator).find({"standalone.html", 0, 0, {}}, {}, kRoom);
        CHECK(standalone.how == Answered::text && standalone.text.contains("<title>Standalone</title>"));
        const auto craftStandalone = open(ContextRole::craftCritic).find({"standalone.html", 0, 0, {}}, {}, kRoom);
        CHECK(craftStandalone.how == Answered::text && craftStandalone.text.contains("<title>Standalone</title>"));
        const auto def = EngineProfile::parse("e=http://127.0.0.1:1/v1,model=m");
        CHECK(def && def->vision && !def->toArg().contains("vision="));
        const auto off = EngineProfile::parse("e=http://127.0.0.1:1/v1,model=m,vision=0");
        CHECK(off && !off->vision && off->toArg().contains(",vision=0"));
        const auto on = EngineProfile::parse("e=http://127.0.0.1:1/v1,model=m,vision=1");
        CHECK(on && on->vision && !on->toArg().contains("vision="));
        CHECK(!EngineProfile::parse("e=http://127.0.0.1:1/v1,model=m,vision=maybe").has_value());
    }
    {   // Stage 7: designer resolves @kit/ even when plan is null, from either the request or design-brief.md.
        const ContextScope fromRequest = ContextScope::open(d, nullptr, {ContextRole::designer}, "make a calculator web page");
        const auto kitFromRequest = fromRequest.find({"@kit/" + supplied, 0, 0, {}}, {}, kRoom);
        CHECK(kitFromRequest.how == Answered::text && kitFromRequest.text.contains("supplied by web/app@1"));
        const fs::path briefOnly = makeTempDir("context-scope-designer");
        recorded::put(briefOnly / "design-brief.md", "# Brief\nKit: web/app@1\n");
        const ContextScope fromBrief = ContextScope::open(briefOnly, nullptr, {ContextRole::designer});
        const auto kitFromBrief = fromBrief.find({"@kit/" + supplied, 0, 0, {}}, {}, kRoom);
        CHECK(kitFromBrief.how == Answered::text && kitFromBrief.text.contains("supplied by web/app@1"));
        removeTree(briefOnly);
    }
    fs::remove_all(d);
    return finish();
}
