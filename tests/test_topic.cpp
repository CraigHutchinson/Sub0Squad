// The topic test (GW10, docs/sessions/generic-harness.md): the squad's code names no project of its own. A request about a calculator, a page or an operating
// system is the owner's; the harness, the planner and the ladder do not assume any of them. Today some files still name the calculator (the proving ladder's
// fixtures, the first harness's templates); `tests/data/topic-allowlist.txt` lists each with the number of mentions it is allowed, and the list can only SHRINK:
//   * a mention in a file that is not on the list fails (a new assumption),
//   * a file with more mentions than its allowance fails,
//   * a file with FEWER mentions than its allowance fails too, until the allowance is lowered to the count (so a mend is recorded and cannot be undone).
// The retired-engine guard (docs/architecture/loop-core.md step 9) is the same kind of list for the words of the old engine: `src/` and `include/` name none of them. A
// node's work is derived from its files (`workOf`, node.hpp), the ladder is `chooseMove` over a process's moves, and a card changes only by a contract revision.
#include "check.hpp"
#include "sub0squad/run_artefacts.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <set>
#include <string>

namespace fs = std::filesystem;

namespace {

std::string slurp(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

/// How many times `word` occurs in `text`, ignoring case.
std::size_t occurrences(std::string text, std::string word)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::transform(word.begin(), word.end(), word.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::size_t n = 0;
    for (auto at = text.find(word); at != std::string::npos; at = text.find(word, at + word.size())) {
        // The catalogue's "personal" scope is a distinct word. Still catch personaId and other compound identifiers.
        const auto identifier = [&](std::size_t i) {
            return i < text.size() && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_');
        };
        if (word == "persona" && text.compare(at, 8, "personal") == 0 &&
            (at == 0 || !identifier(at - 1)) && !identifier(at + 8)) continue;
        ++n;
    }
    return n;
}

}  // namespace

int main()
{
    const fs::path root{SUB0SQUAD_SOURCE_DIR};
    std::map<std::string, std::size_t> allowed;
    {
        std::istringstream in(slurp(root / "tests" / "data" / "topic-allowlist.txt"));
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            const auto sp = line.rfind(' ');
            CHECK(sp != std::string::npos);
            if (sp == std::string::npos) continue;
            allowed[line.substr(0, sp)] = static_cast<std::size_t>(std::stoul(line.substr(sp + 1)));
        }
    }
    CHECK(!allowed.empty());
    std::map<std::string, std::size_t> found;
    for (const char* dir : {"src", "include"})
        for (const auto& e : fs::recursive_directory_iterator(root / dir)) {
            if (!e.is_regular_file()) continue;
            const std::string ext = e.path().extension().string();
            if (ext != ".cpp" && ext != ".hpp" && ext != ".h" && ext != ".js" && ext != ".mjs") continue;
            if (const auto n = occurrences(slurp(e.path()), "calculator"); n > 0) found[fs::relative(e.path(), root).generic_string()] = n;
        }
    for (const auto& [path, n] : found) {
        const auto it = allowed.find(path);
        if (it == allowed.end()) { std::fprintf(stderr, "topic: %s names the calculator %zu time(s) and is not on the allowlist: the squad's code assumes no project\n", path.c_str(), n); CHECK(false); }
        else if (n > it->second) { std::fprintf(stderr, "topic: %s names the calculator %zu time(s), %zu allowed\n", path.c_str(), n, it->second); CHECK(false); }
        else if (n < it->second) { std::fprintf(stderr, "topic: %s names the calculator %zu time(s), %zu allowed: lower its allowance to %zu in tests/data/topic-allowlist.txt\n", path.c_str(), n, it->second, n); CHECK(false); }
    }
    for (const auto& [path, n] : allowed)
        if (!found.count(path)) { std::fprintf(stderr, "topic: %s no longer names the calculator: remove it from tests/data/topic-allowlist.txt (it allowed %zu)\n", path.c_str(), n); CHECK(false); }
    {   // the retired-engine guard: the words of the engine step 9 deleted appear nowhere in src/ or include/
        CHECK(occurrences("--personal Personal", "persona") == 0);
        CHECK(occurrences("Persona personaId setPersona personaList", "persona") == 4);
        const std::vector<std::pair<std::string, std::string>> retired = {
            {"persona", "ask workOf(item) (node.hpp) and route by engineRoleOf"},
            {"StageKind", "a process is a LoopProcess (loop_process.hpp)"},
            {"RulePolicy", "the ladder is chooseMove over a process's moves (moves.hpp)"},
            {"AscentParams", "a branch's round trips are budget.passes.branch (loop_process.hpp)"},
            {"card-override", "a rewritten card is a contract revision (reviseContract)"},
            {"share-70", "the one test rule is intent (verdict.hpp)"},
            {"process-1", "a process is process-2 (loop_process.hpp)"}};
        for (const char* dir : {"src", "include"})
            for (const auto& e : fs::recursive_directory_iterator(root / dir)) {
                if (!e.is_regular_file()) continue;
                const std::string ext = e.path().extension().string();
                if (ext != ".cpp" && ext != ".hpp" && ext != ".h") continue;
                const std::string text = slurp(e.path());
                for (const auto& [word, instead] : retired)
                    if (occurrences(text, word) > 0) { std::fprintf(stderr, "retired: %s names '%s': %s\n", fs::relative(e.path(), root).generic_string().c_str(), word.c_str(), instead.c_str()); CHECK(false); }
            }
    }
    {   // the layout guard (docs/architecture/concept-review.md C1): the names of a workflow's directories are decided in WorkflowLayout (paths.cpp) and nowhere else
        const std::vector<std::pair<std::string, std::string>> layout = {
            {"/ \"items\"", "WorkflowLayout::nodeDir / nodesDir"},   {"\"items/", "WorkflowLayout::nodeRelPrefix"},
            {"\"attempt-", "WorkflowLayout::passDir / passDirName / isPassDirName"}, {"/ \"project\"", "WorkflowLayout::productDir"},
            {"\"project/", "WorkflowLayout::productRel"},          {"/ \"root\"", "WorkflowLayout::nodeDir with an empty id"}};
        const std::set<std::string> flags = {"\"attempt-wall\"", "\\\"attempt-failure-1\\\""};   // a CLI flag and a record schema: names, not paths
        for (const char* dir : {"src", "include"})
            for (const auto& e : fs::recursive_directory_iterator(root / dir)) {
                if (!e.is_regular_file() || e.path().filename() == "paths.cpp") continue;
                const std::string ext = e.path().extension().string();
                if (ext != ".cpp" && ext != ".hpp" && ext != ".h") continue;
                std::string text = slurp(e.path());
                for (const auto& flag : flags)
                    for (std::size_t at = text.find(flag); at != std::string::npos; at = text.find(flag, at)) text.erase(at, flag.size());
                for (const auto& [literal, instead] : layout)
                    if (occurrences(text, literal) > 0) { std::fprintf(stderr, "layout: %s spells the path literal %s: use %s (paths.hpp)\n", fs::relative(e.path(), root).generic_string().c_str(), literal.c_str(), instead.c_str()); CHECK(false); }
            }
    }
    {   // the record guard: what roles hand each other is read and written through run_artefacts.hpp; its files are
        // working copies, so a path to one is spelled in that table alone. A reader left on a file is how the layout and its readers drifted apart.
        struct Allowed { const char *file, *name, *why; };
        const std::vector<Allowed> allowed = {
            {"src/paths.cpp", "plan.json", "tells a workflow's directory from another"},
            {"src/kit_replay.cpp", "plan.json", "tells a workflow's directory from another"},
            {"src/blocks.cpp", "plan.json", "names the plan the mock planner records"},
            {"src/daemon_workflow.cpp", "plan.json", "a plan the owner hands over with --start-from, recorded there"},
            {"src/planner.cpp", "plan.json", "a plan the owner supplied, recorded there"},
            {"src/validator.cpp", "project-checks.json", "the product's own copy, which its repairs edit and its runner runs"},
            {"src/project_checks.cpp", "project-checks.json", "the copy in the workspace a runner is given"},
            {"src/portal_work.cpp", "verdict.json", "a proving tool's own verdict, not a gate's"}};
        for (const char* dir : {"src", "include"})
            for (const auto& e : fs::recursive_directory_iterator(root / dir)) {
                const std::string rel = fs::relative(e.path(), root).generic_string();
                if (!e.is_regular_file() || rel == "include/sub0squad/run_artefacts.hpp") continue;
                const std::string text = slurp(e.path());
                for (const auto& kind : sub0squad::artefact::all) {
                    const std::string name{kind.file};
                    if (occurrences(text, "/ \"" + name + "\"") == 0 || std::ranges::any_of(allowed, [&](const Allowed& a) { return rel == a.file && name == a.name; })) continue;
                    std::fprintf(stderr, "record: %s spells the path of %s: use readArtefact / writeArtefact (run_artefacts.hpp)\n", rel.c_str(), name.c_str());
                    CHECK(false);
                }
            }
    }
    return finish();
}
