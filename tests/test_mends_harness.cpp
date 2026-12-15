// The parts of the mends that need the harness layer, with no model and no daemon (the rest is test_mends): the `mend-apply` job the engine starts for
// `silence-unused` (sandbox.hpp: attempt N is attempt N-1's output with the one edit), and the contract of a file read from the kit's own stub (kit_gate.hpp
// `startingFiles`), which is what decides whether an undefined name is mechanically mendable.
#include "check.hpp"
#include "sub0squad/contract.hpp"
#include "sub0squad/kit_gate.hpp"
#include "sub0squad/plan.hpp"
#include "sub0squad/sandbox.hpp"

#include <fstream>
#include <sstream>

using namespace sub0squad;
namespace fs = std::filesystem;

static std::string slurp(const fs::path& p) { std::ifstream in(p, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str(); }
static bool contains(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

int main()
{
    // The contract of a file is what the kit's own stub of it defines, with the header's signature (parameter names, no default arguments).
    {
        const auto cpp = startingFiles(builtinKit("cpp/app@1"), Plan{});
        const auto c = contractIn(cpp, "src/calc.cpp");
        CHECK_EQ(c.size(), static_cast<std::size_t>(1));
        if (c.size() == 1) CHECK(c[0].name == "evaluate" && c[0].scope == "calc" && c[0].signature == "double evaluate(const std::string& expr, bool degrees)");
        CHECK(contractIn(cpp, "src/nothing.cpp").empty() && contractIn({}, "src/calc.cpp").empty());
        const auto py = contractIn(startingFiles(builtinKit("py/app@1"), Plan{}), "calc/engine.py");
        CHECK(!py.empty());
        bool evaluate = false;
        for (const auto& f : py) { evaluate = evaluate || f.name == "evaluate"; CHECK(f.name[0] != '_' && f.signature.rfind("def ", 0) == 0 && f.scope.empty()); }
        CHECK(evaluate);
    }
    // `mend-apply`, the job the engine starts for `silence-unused`: attempt N is attempt N-1's output with the one edit, everything else kept; a place the
    // harness cannot mend fails the job (the ladder then decides), and nothing but silence-unused is applied without a model.
    {
        const fs::path d = makeTempDir("mend-apply");
        const fs::path before = d / "items" / "dev" / "attempt-3" / "out";
        fs::create_directories(before / "src");
        { std::ofstream(before / "src" / "calc.cpp", std::ios::binary) << "static double parseNumber()\n{\n    bool hasExp = false;\n    return 0;\n}\n"; std::ofstream(before / "src" / "other.cpp", std::ios::binary) << "int other;\n"; }
        { std::ofstream(d / "items" / "dev" / "attempt-3" / "fork.json") << "{\"failure\":\"compile\"}\n"; }
        const std::vector<std::string> base = {"--workflow-dir", d.string(), "--item", "dev", "--attempt", "4", "--file", "src/calc.cpp", "--symbol", "hasExp"};
        const auto with = [&](std::vector<std::string> extra) { auto a = base; a.insert(a.end(), extra.begin(), extra.end()); return a; };
        CHECK_EQ(runMendApply(with({"--action", "silence-unused", "--line", "3", "--column", "10"})), 0);
        const fs::path now = d / "items" / "dev" / "attempt-4";
        CHECK_EQ(slurp(now / "out" / "src" / "calc.cpp"), std::string("static double parseNumber()\n{\n    [[maybe_unused]] bool hasExp = false;\n    return 0;\n}\n"));
        CHECK_EQ(slurp(now / "out" / "src" / "other.cpp"), std::string("int other;\n"));                       // the rest of the attempt is carried over untouched
        CHECK(fs::exists(now / "fork.json") && contains(slurp(now / "mend.txt"), "silence-unused: `hasExp` at src/calc.cpp:3"));
        CHECK_EQ(slurp(before / "src" / "calc.cpp").find("maybe_unused"), std::string::npos);                    // the earlier attempt is evidence: not edited
        CHECK_EQ(runMendApply(with({"--action", "silence-unused", "--line", "4", "--column", "1"})), 1);        // the name is not on that line
        CHECK_EQ(runMendApply(with({"--action", "add-section", "--line", "3", "--column", "10"})), 64);         // needs a model: not this command's
        CHECK_EQ(runMendApply({"--workflow-dir", d.string(), "--item", "dev", "--attempt", "4", "--action", "silence-unused", "--file", "../../etc/passwd", "--symbol", "x", "--line", "1"}), 64);
        removeTree(d);
    }
    return finish();
}
