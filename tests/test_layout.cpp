// The layout of a workflow's directories and the format marker (docs/architecture/concepts.md, C1 and C2): one unit builds every path, and state of an older layout is
// refused with a message naming the replacement, never read and never converted.
#include "check.hpp"
#include "sub0squad/paths.hpp"

#include <fstream>

namespace fs = std::filesystem;
using namespace sub0squad;

namespace {
void put(const fs::path& file, const std::string& text)
{
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}
bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }
}  // namespace

int main()
{
    {   // the names
        const WorkflowLayout l{fs::path{"/w"}};
        CHECK_EQ(l.nodesDir().generic_string(), std::string{"/w/nodes"});
        CHECK_EQ(l.nodeDir("a.b").generic_string(), std::string{"/w/nodes/a.b"});
        CHECK_EQ(l.nodeDir("").generic_string(), std::string{"/w/root"});
        CHECK_EQ(l.passDir("a", 3).generic_string(), std::string{"/w/nodes/a/pass-3"});
        CHECK_EQ(l.passDir("", 1).generic_string(), std::string{"/w/root/pass-1"});
        CHECK_EQ(l.acceptedDir("a").generic_string(), std::string{"/w/nodes/a/accepted"});
        CHECK_EQ(l.productDir().generic_string(), std::string{"/w/product"});
        CHECK_EQ(l.kitsDir().generic_string(), std::string{"/w/kits"});
        CHECK_EQ(WorkflowLayout::productRel("src/x.js"), std::string{"product/src/x.js"});
        CHECK_EQ(WorkflowLayout::productRel(), std::string{"product/"});
        CHECK_EQ(WorkflowLayout::nodeRelPrefix("a"), std::string{"nodes/a/"});
        CHECK_EQ(WorkflowLayout::passRelDir("a", 2), std::string{"nodes/a/pass-2"});
    }
    {   // a pass directory name and its number
        CHECK_EQ(WorkflowLayout::passDirName(12), std::string{"pass-12"});
        CHECK_EQ(WorkflowLayout::passOfDirName("pass-12"), 12);
        CHECK(WorkflowLayout::isPassDirName("pass-1"));
        CHECK(!WorkflowLayout::isPassDirName("pass-"));
        CHECK(!WorkflowLayout::isPassDirName("pass-1x"));
        CHECK(!WorkflowLayout::isPassDirName("pass-0"));
        CHECK(!WorkflowLayout::isPassDirName("attempt-1"));   // the old name is no pass
        CHECK(!WorkflowLayout::isPassDirName("accepted"));
    }
    const fs::path tmp = makeTempDir("layout");
    {   // a state directory: fresh is stamped, marked is accepted, an older one is refused before anything is created
        RuntimePaths fresh;
        fresh.stateDir = tmp / "fresh" / "state";
        fresh.runtimeDir = tmp / "fresh" / "run";
        CHECK(fresh.checkFormat().empty());
        CHECK(fresh.ensureDirectories().empty());
        CHECK(fs::is_regular_file(fresh.formatFile()));
        CHECK(fresh.checkFormat().empty());
        CHECK(fresh.ensureDirectories().empty());   // again: still fine

        RuntimePaths old;
        old.stateDir = tmp / "old" / "state";
        old.runtimeDir = tmp / "old" / "run";
        put(old.workflowsDir() / "w-000001" / "items" / "a" / "attempt-1" / "gate.txt", "GATE PASS\n");
        const std::string refused = old.checkFormat();
        CHECK(has(refused, "layout-2") && has(refused, old.stateDir.string()) && has(refused, "nodes/<id>/pass-N/") && has(refused, "move it aside"));
        CHECK_EQ(old.ensureDirectories(), refused);
        CHECK(!fs::exists(old.formatFile()));          // nothing was stamped over it
        CHECK(!fs::exists(old.journalDir()));          // and nothing was created

        RuntimePaths other;
        other.stateDir = tmp / "other" / "state";
        other.runtimeDir = tmp / "other" / "run";
        put(other.formatFile(), "layout-9\n");
        CHECK(has(other.checkFormat(), "another layout"));
    }
    {   // a workflow directory: empty and current are read, an older one is refused, a tree is searched for them
        const WorkflowLayout fresh{tmp / "wf-fresh"};
        CHECK(fresh.checkFormat().empty());
        CHECK(fresh.stampFormat().empty());
        CHECK(fresh.checkFormat().empty());
        put(fresh.nodeDir("a") / "pass-1" / "gate.txt", "x");
        CHECK(fresh.checkFormat().empty());

        const WorkflowLayout old{tmp / "runs" / "one"};
        put(old.dir / "plan.json", "{}");
        put(old.dir / "items" / "a" / "attempt-1" / "gate.txt", "GATE PASS\n");
        const std::string refused = old.checkFormat();
        CHECK(has(refused, "layout-2") && has(refused, old.dir.string()) && has(refused, "not converted"));
        CHECK(has(WorkflowLayout::checkTree(tmp / "runs"), old.dir.string()));
        CHECK(WorkflowLayout::checkTree(tmp / "wf-fresh").empty());

        put(tmp / "wf-newer" / "format", "layout-3\n");
        CHECK(has(WorkflowLayout{tmp / "wf-newer"}.checkFormat(), "another layout"));
    }
    removeTree(tmp);
    return finish();
}
