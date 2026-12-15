// The self-mending ledger's table and its pure parts (mends.hpp, contract.hpp; catalogue rows 59 to 63), without a model or a daemon. Pinned here:
// the table (registry/mends.json equals the built-in one; every mend's fixture is matched by that mend), the matcher (the FIRST error only, the captured
// name, typographic quotes), the `silence-unused` code edit, and the contract of a file read from the harness's own stub (which is what decides whether an
// undefined name is mechanically mendable). The fixtures undefined-reference.txt, unused-but-set.txt and tests-failed.txt are the gate outputs of the real
// run-v10 (attempts 1, 3 and 6, the workflow path shortened); never-defined.txt is written by hand in GCC's wording.
// That the ENGINE applies a mend at most twice and then lets the ladder go on is in test_workflow; the whole loop through a daemon is in test_heal.
#include "sub0squad/verdict.hpp"
#include "sub0squad/test_report.hpp"
#include "sub0squad/kit_gate.hpp"
#include "check.hpp"
#include "sub0squad/runner.hpp"
#include "sub0squad/contract.hpp"
#include "sub0squad/fork.hpp"
#include "sub0squad/attempt_failure.hpp"
#include "sub0squad/mends.hpp"
#include "sub0squad/outline.hpp"
#include "sub0squad/sandbox.hpp"

#include <fstream>
#include <sstream>

using namespace sub0squad;
namespace fs = std::filesystem;

static std::string slurp(const fs::path& p) { std::ifstream in(p, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str(); }
static bool contains(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }
static std::string errorOf(const std::string& json) { auto t = parseMends(json); return t ? std::string{"(parsed)"} : t.error(); }
static std::string table(const std::string& mend) { return "{\"schema\":\"mends-1\",\"mends\":[" + mend + "]}"; }

int main()
{
    sub0squad::registerBuiltinRunners();   // the registry starts empty: this program is its own composition root
    const fs::path root = SUB0SQUAD_SOURCE_DIR;
    // The table: the file in the registry is the built-in one, byte for byte; it parses; every mend names a fixture that exists and that IT matches.
    CHECK_EQ(slurp(root / "registry" / "mends.json"), builtinMendsJson());
    const auto& mends = builtinMends();
    CHECK_EQ(mends.size(), static_cast<std::size_t>(4));
    for (const Mend& m : mends) {
        const std::string fixture = slurp(root / m.fixture);
        CHECK(!fixture.empty());
        const auto hit = matchMend({m}, fixture);   // two mends may share a pattern (an undefined reference): the gate takes the first whose REQUIREMENT holds
        CHECK(hit.has_value() && hit->name == m.name && hit->action == m.action && hit->maxPerItem == 2);
        if (!hit || hit->name != m.name) std::fprintf(stderr, "mend %s does not match its fixture %s (matched: %s)\n", m.name.c_str(), m.fixture.c_str(), hit ? hit->name.c_str() : "nothing");
    }
    // run-v10 attempt 1: the linker's undefined reference to the contract's entry point. The name is captured without its parameter list.
    {
        const auto m = matchMend(mends, slurp(root / "tests/data/mends/undefined-reference.txt"));
        CHECK(m.has_value());
        if (m) {
            CHECK(m->name == "undefined-contract-symbol" && m->action == "add-section" && m->requires_ == "contract" && m->symbol == "calc::evaluate");
            CHECK(contains(m->error, "undefined reference to 'calc::evaluate("));       // the linker's backtick became a plain quote
            auto back = MendMatch::fromJson(m->toJson());
            CHECK(back.has_value() && back->symbol == m->symbol && back->name == m->name && back->action == m->action && back->error == m->error && back->maxPerItem == 2);
        }
    }
    // run-v10 attempts 3 to 5: one unused-but-set variable, with GCC's typographic quotes; the place is read from the error line.
    {
        const auto m = matchMend(mends, slurp(root / "tests/data/mends/unused-but-set.txt"));
        CHECK(m.has_value());
        if (m) CHECK(m->name == "unused-entity" && m->action == "silence-unused" && m->symbol == "hasExp" && m->file == "src/calc.cpp" && m->line == 321 && m->column == 10);
    }
    // a prototype with no definition: the captured declaration is reduced to the function's name
    {
        const auto m = matchMend(mends, slurp(root / "tests/data/mends/never-defined.txt"));
        CHECK(m.has_value());
        if (m) CHECK(m->name == "helper-never-defined" && m->action == "add-section" && m->requires_ == "prototype" && m->symbol == "parseNumber" && m->line == 14);
    }
    // run-v10 attempt 6: tests fail for semantic reasons. Nothing mechanical: no mend.
    CHECK(!matchMend(mends, slurp(root / "tests/data/mends/tests-failed.txt")).has_value());
    // The FIRST error only: after a syntax error a compiler reports undeclared names that are its own confusion. A mendable text on a LATER line is not matched.
    {
        const std::string later = "GATE FAIL: does not compile: src/calc.cpp\n  src/calc.cpp:9:20: error: missing terminating \" character\n  src/calc.cpp:30:5: error: 'evaluate' was not declared in this scope\n";
        CHECK(!matchMend(mends, later).has_value());
        CHECK(contains(firstErrorLine(later), "missing terminating"));
        const std::string first = "GATE FAIL: does not compile: src/calc.cpp\n  src/calc.cpp:30:5: error: 'evaluate' was not declared in this scope\n  src/calc.cpp:44:1: error: expected '}'\n";
        const auto m = matchMend(mends, first);
        CHECK(m.has_value() && m->name == "undefined-contract-symbol" && m->symbol == "evaluate" && m->line == 30);
        CHECK(firstErrorLine("GATE PASS: dev-engine attempt 1\n").empty() && !matchMend(mends, "").has_value());
        // Python's wording of the same defect, and a parameter
        CHECK(matchMend(mends, "ImportError: cannot import name 'evaluate' from 'calc.engine'\n").value_or(MendMatch{}).symbol == "evaluate");
        const auto p = matchMend(mends, "  src/calc.cpp:7:41: error: unused parameter 'degrees' [-Werror=unused-parameter]\n");
        CHECK(p.has_value() && p->action == "silence-unused" && p->symbol == "degrees" && p->column == 41);
    }
    // Reading a table: what is wrong is named with the mend; a table can add a mend or replace a built-in one, never invent an action.
    {
        const std::string ok = "{\"name\":\"mine\",\"class\":\"M\",\"match\":[\"no member named '(\\\\w+)'\"],\"requires\":\"contract\",\"action\":\"add-section\",\"maxPerItem\":1,\"fixture\":\"x\"}";
        auto mine = parseMends(table(ok));
        CHECK(mine.has_value() && mine->size() == 1 && (*mine)[0].maxPerItem == 1);
        if (mine) {
            const auto merged = mergedMends(mends, *mine);
            CHECK_EQ(merged.size(), mends.size() + 1);
            CHECK(matchMend(merged, "src/a.cpp:3:9: error: no member named 'evaluate' in namespace 'calc'\n").value_or(MendMatch{}).name == "mine");
            Mend replaced = mends[2];
            replaced.maxPerItem = 1;
            CHECK(mergedMends(mends, {replaced}).size() == mends.size() && mergedMends(mends, {replaced})[2].maxPerItem == 1);   // same name: the built-in one is replaced
        }
        CHECK(contains(errorOf("{\"mends\":[]}"), "needs \"schema\": \"mends-1\""));
        CHECK(contains(errorOf("nonsense"), "bad mends table"));
        CHECK(contains(errorOf(table("{\"name\":\"a\",\"match\":[\"x(y)\"],\"requires\":\"contract\",\"action\":\"run-shell\"}")), "mend 'a': action 'run-shell' is not a mend action"));
        CHECK(contains(errorOf(table("{\"name\":\"a\",\"match\":[\"x(y)\"],\"requires\":\"luck\",\"action\":\"add-section\"}")), "requires 'luck' must be contract, declared, prototype or location"));
        CHECK(contains(errorOf(table("{\"name\":\"a\",\"match\":[\"x(y)\"],\"requires\":\"contract\",\"action\":\"silence-unused\"}")), "so it requires location"));
        CHECK(contains(errorOf(table("{\"name\":\"a\",\"match\":[\"x(y\"],\"requires\":\"contract\",\"action\":\"add-section\"}")), "is not a regular expression"));
        CHECK(contains(errorOf(table("{\"name\":\"a\",\"match\":[\"no group\"],\"requires\":\"contract\",\"action\":\"add-section\"}")), "captures no name"));
        CHECK(contains(errorOf(table("{\"name\":\"a\",\"match\":[],\"requires\":\"contract\",\"action\":\"add-section\"}")), "needs at least one pattern"));
        CHECK(contains(errorOf(table("{\"name\":\"a\",\"match\":[\"x(y)\"],\"requires\":\"contract\",\"action\":\"add-section\",\"maxPerItem\":9}")), "maxPerItem must be 1..5"));
        CHECK(contains(errorOf(table("{\"name\":\"Bad Name\",\"match\":[\"x(y)\"],\"requires\":\"contract\",\"action\":\"add-section\"}")), "must be 1 to 40 characters"));
        CHECK(contains(errorOf(table("{\"name\":\"a\",\"match\":[\"x(y)\"],\"requires\":\"contract\",\"action\":\"add-section\",\"shell\":\"rm\"}")), "unknown key 'shell'"));
        CHECK(contains(errorOf(table(ok + "," + ok)), "the name is used twice"));
    }
    // silence-unused: `[[maybe_unused]]` where the name is declared. run-v10's own line first.
    {
        const std::string src = "static double parseNumber(Cursor& c)\n{\n    bool hasExp = false;\n    return 0;\n}\n";
        const auto a = silenceUnused(src, "src/calc.cpp", 3, 10, "hasExp");
        CHECK(a.has_value() && contains(*a, "    [[maybe_unused]] bool hasExp = false;\n") && contains(*a, "static double parseNumber(Cursor& c)\n{\n"));
        if (a) CHECK(!silenceUnused(*a, "src/calc.cpp", 3, 27, "hasExp").has_value());                        // already marked: the same error again is not this mend's
        const auto param = silenceUnused("double evaluate(const std::string& expr, bool degrees)\n{\n", "src/calc.cpp", 1, 47, "degrees");
        CHECK(param.has_value() && contains(*param, "(const std::string& expr, [[maybe_unused]] bool degrees)"));
        const auto firstParam = silenceUnused("double f(std::map<int, int> m, int k)\n", "a.cpp", 1, 29, "m");
        CHECK(firstParam.has_value() && contains(*firstParam, "f([[maybe_unused]] std::map<int, int> m, int k)"));   // the comma inside the template is not a boundary
        const auto loop = silenceUnused("    for (int i = 0; i < n; ++i) {}\n", "a.cpp", 1, 14, "i");
        CHECK(loop.has_value() && contains(*loop, "for ([[maybe_unused]] int i = 0;"));
        const auto wrongColumn = silenceUnused("\tint unused = 1;\n", "a.cpp", 1, 99, "unused");
        CHECK(wrongColumn.has_value() && contains(*wrongColumn, "\t[[maybe_unused]] int unused = 1;"));       // the column is off: the name is found on the line
        CHECK(!silenceUnused("    int a, b;\n", "a.cpp", 1, 12, "b").has_value());                              // a second declarator cannot take the attribute there
        CHECK(!silenceUnused(src, "src/calc.cpp", 3, 10, "other").has_value());                                // the name is not on that line
        CHECK(!silenceUnused(src, "src/calc.cpp", 30, 1, "hasExp").has_value());
        CHECK(!silenceUnused("x = 1\n", "calc/engine.py", 1, 1, "x").has_value());                             // not C or C++: no such mend
        CHECK_EQ(silenceUnused("int x = 1;", "a.cpp", 1, 5, "x").value_or("?"), std::string("[[maybe_unused]] int x = 1;"));   // a file without a final newline keeps none
    }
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
        // a stub with a static helper, a main and two contract functions; the header declares one of them with defaults
        const std::string stub = "#include \"x.hpp\"\nnamespace geo {\nstatic int helper(int)\n{\n    return 0;\n}\ndouble area(double, double)\n{\n    return 0;\n}\nint sides(int)\n{\n    return 0;\n}\n}\nint main()\n{\n    return 0;\n}\n";
        const auto g = contractFunctions("src/geo.cpp", stub, {"namespace geo {\n// area of a rectangle\ndouble area(double width, double height = 1.0);\n}\n"});
        CHECK_EQ(g.size(), static_cast<std::size_t>(2));
        if (g.size() == 2) CHECK(g[0].name == "area" && g[0].signature == "double area(double width, double height)" && g[0].scope == "geo" && g[1].name == "sides" && g[1].signature == "int sides(int)");
        // the skeleton the model declared, without the contract function: the harness declares it inside the namespace; a wrong signature is replaced
        const std::string declared = "#include \"x.hpp\"\n\nnamespace geo {\n\n@@ static double half(double x)\n\n}  // namespace geo\n";
        const std::string with = withContractDeclarations(declared, "src/geo.cpp", g);
        CHECK(contains(with, "@@ static double half(double x)\n") && contains(with, "@@ double area(double width, double height)\n@@ int sides(int)\n}  // namespace geo\n"));
        const std::string wrong = withContractDeclarations("namespace geo {\n@@ float area(float w)\n}\n", "src/geo.cpp", {g[0]});
        CHECK(contains(wrong, "@@ double area(double width, double height)\n") && !contains(wrong, "float"));
        CHECK(contains(withContractDeclarations("@@ static int f()\n", "src/geo.cpp", {g[0]}), "@@ double geo::area(double width, double height)\n"));   // no namespace opened: qualified
        // which contract functions a file lacks; adding one as a stub makes it defined, keeps the rest, and puts restored functions back before it
        const std::string file = "#include \"x.hpp\"\n\nnamespace geo {\n\nint sides(int n)\n{\n    return n;\n}\n\n}  // namespace geo\n";
        const auto missing = undefinedContract(file, "src/geo.cpp", g);
        CHECK(missing.size() == 1 && missing[0].name == "area");
        const std::string added = withStubFunction(file, "src/geo.cpp", g[0].signature, g[0].scope, {"static double half(double x)\n{\n    return x / 2;\n}\n"});
        CHECK(undefinedContract(added, "src/geo.cpp", g).empty());
        CHECK(contains(added, "not implemented: area") && contains(added, "int sides(int n)\n{\n    return n;\n}\n") && contains(added, "#include <stdexcept>"));
        CHECK(added.find("static double half") < added.find("double area(double width, double height)\n") && added.find("not implemented: area") < added.find("}  // namespace geo"));
        const std::string pyAdded = withStubFunction("import math\n\n\ndef other(x):\n    return x\n", "pkg/m.py", "def evaluate(expr, degrees=False)", "");
        CHECK(contains(pyAdded, "def other(x):\n    return x\n") && contains(pyAdded, "def evaluate(expr, degrees=False):\n    raise NotImplementedError(\"not implemented: evaluate\")"));
        // a prototype in the file is the signature of a helper that was declared and never defined
        const std::string protos = "static double parseNumber(Cursor& c);\nstatic int other();\n\nstatic int other()\n{\n    return parseNumber(c);\n}\n";
        CHECK_EQ(prototypeOf(protos, "parseNumber"), std::string("static double parseNumber(Cursor& c)"));
        CHECK(prototypeOf(protos, "missing").empty() && prototypeOf("    return parseNumber(c);\n    parseNumber(c);\n", "parseNumber").empty());
    }
    // Row 71, from run-v11's real files: a class that declares member functions and defines none. Every declared member is found with the signature its
    // out-of-class definition has; the skeleton gets one `@@` line each, which the harness expands to stubs named with their class, so a member
    // `Parser::evaluate` and the contract's free `evaluate` are two sections; the real link error names a member, and the mend's pattern captures it.
    {
        const std::string real = slurp(root / "tests/data/mends/member-skeleton.cpp");   // run-v11 attempt 7, as the gate saw it
        const auto members = memberDeclarations(real, "src/calc.cpp");
        CHECK_EQ(members.size(), static_cast<std::size_t>(18));
        const auto sig = [&](const std::string& q) { for (const auto& m : members) if (m.qualified() == q) return m.signature + " @" + m.scope; return std::string{}; };
        CHECK_EQ(sig("Parser::Parser"), std::string("Parser::Parser(const std::string& expr, bool degrees) @calc"));
        CHECK_EQ(sig("Parser::parse"), std::string("double Parser::parse() @calc"));
        CHECK_EQ(sig("Parser::isEnd"), std::string("bool Parser::isEnd() const @calc"));
        CHECK_EQ(sig("Parser::evaluateFunction"), std::string("double Parser::evaluateFunction(const std::string& name, const std::vector<double>& args) @calc"));
        CHECK_EQ(undefinedMembers(real, "src/calc.cpp").size(), members.size());          // none is defined: `evaluate` is, and it is not a member
        CHECK(overloadedMembers(real, "src/calc.cpp").empty());
        CHECK(memberDeclarations("class A:\n    def f(self): pass\n", "a.py").empty());      // C and C++ only
        // what does not count: a data member, a defaulted or deleted or pure function, an operator, a member defined in the class, a std::function field
        const std::string odd = "struct S {\n    int n = f(2);\n    S() = default;\n    S(const S&) = delete;\n    virtual double area() const = 0;\n    bool operator==(const S& o) const;\n"
                                "    int twice(int x) { return 2 * x; }\n    std::function<double(double)> fn;\n    virtual int size() const override;\n    static S make(int n = 3);\n    int size(int scale);\n};\n";
        const auto oddMembers = memberDeclarations(odd, "s.hpp");
        CHECK_EQ(oddMembers.size(), static_cast<std::size_t>(3));
        if (oddMembers.size() == 3) { CHECK_EQ(oddMembers[0].signature, std::string("int S::size() const")); CHECK_EQ(oddMembers[1].signature, std::string("S S::make(int n)")); }
        CHECK(overloadedMembers(odd, "s.hpp") == std::vector<std::string>{"S::size"});       // two sections cannot share a name: the skeleton check refuses it
        // The skeleton as the model declared it (attempt 3: the class has its own `evaluate`), completed by the harness.
        const std::string declared = slurp(root / "tests/data/mends/member-skeleton-evaluate.cpp");
        const std::string start = declared.substr(0, declared.find("double evaluate(const std::string& expr, bool degrees);")) + "@@ double evaluate(const std::string& expr, bool degrees)\n\n}  // namespace calc\n";
        const std::string withMembers = withMemberDeclarations(start, "src/calc.cpp");
        CHECK(contains(withMembers, "@@ Parser::Parser(const std::string& expr, bool degrees)\n") && contains(withMembers, "@@ double Parser::evaluate()\n") && contains(withMembers, "@@ double Parser::toRad(double x)\n"));
        CHECK(withMembers.find("@@ double Parser::evaluate()") < withMembers.rfind("}  // namespace calc"));     // inside the namespace the class is in
        CHECK(undefinedMembers(withMembers, "src/calc.cpp").empty());                           // an `@@` line counts: the harness will define it
        CHECK_EQ(withMemberDeclarations(withMembers, "src/calc.cpp"), withMembers);             // and it is added once
        const Skeleton sk = expandSkeleton(withMembers, "src/calc.cpp");
        CHECK(sk.error.empty());                                                               // `Parser::evaluate` and `evaluate` are not "declared twice"
        CHECK(contains(sk.text, "double Parser::evaluate()\n{\n    throw std::logic_error(\"not implemented: Parser::evaluate\");\n}\n"));
        CHECK(contains(sk.text, "Parser::Parser(const std::string& expr, bool degrees)\n{\n    (void)expr;\n    (void)degrees;\n    throw std::logic_error(\"not implemented: Parser::Parser\");\n}\n"));
        CHECK(contains(sk.text, "not implemented: evaluate\"") && undefinedMembers(sk.text, "src/calc.cpp").empty());
        // the real gate text of that attempt
        const std::string gate = slurp(root / "tests/data/mends/undefined-member.txt");
        const auto all = matchMend(mends, gate);
        CHECK(all && all->name == "undefined-contract-symbol" && all->symbol == "calc::Parser::Parser");   // by pattern alone it is the first mend; its requirement (a CONTRACT function) does not hold ...
        const auto hit = matchMend({mends[1]}, gate);
        CHECK(hit && hit->name == "undefined-declared-member" && hit->requires_ == "declared" && hit->action == "add-section" && hit->symbol == "calc::Parser::Parser");   // ... and the gate goes on to this one
    }
    // Row 74, from run-v12: the diagnostics table equals its file; the REAL refusal the section got three times matches the entry; the entry's
    // mechanical edit turns the REAL reply (sent three times) into the fix; an edit that changes nothing is no edit.
    {
        CHECK_EQ(slurp(root / "registry" / "diagnostics.json"), builtinDiagnosticsJson());
        const auto& table = builtinDiagnostics();
        CHECK(!table.empty());
        for (const auto& d : table) { const auto hit = matchDiagnostic(table, slurp(root / d.fixture)); CHECK(hit && hit->name == d.name); }
        const std::string refusal = slurp(root / "tests/data/mends/const-iterator-ref.txt"), reply = slurp(root / "tests/data/mends/const-iterator-reply.txt");
        const auto known = matchDiagnostic(table, refusal);
        CHECK(known && known->name == "iterator-for-const-iterator-ref" && known->edit == "const-iterators" && contains(known->hint, "cbegin()"));
        const auto fixed = known ? applyDiagnosticEdit(known->edit, reply) : std::nullopt;
        CHECK(fixed && contains(*fixed, "    auto pos = tokens.cbegin();\n    auto end = tokens.cend();\n") && !contains(*fixed, ".begin()") && !contains(*fixed, ".end()"));
        CHECK(fixed && !applyDiagnosticEdit("const-iterators", *fixed));                      // nothing left to change
        CHECK(!applyDiagnosticEdit("rename-everything", reply));                              // a closed set
        CHECK(!matchDiagnostic(table, "src/calc.cpp:3:1: error: expected ';' before '}' token\n"));
        // The measure of a turn: the first error without its place. The same mistake on another line is the same kind (run-v12: line 156, then 205).
        const std::string moved = "your function does not pass the check, so it was not kept:\nsrc/calc.cpp:156:37: error: cannot bind non-const lvalue reference of type 'std::vector<calc::Token>::const_iterator&' to an rvalue of type 'std::vector<calc::Token>::const_iterator'\n";
        CHECK_EQ(errorKind(moved), errorKind(refusal));
        CHECK(errorKind(refusal).rfind("error: cannot bind", 0) == 0);
        CHECK(errorKind("src/a.cpp:3:1: error: expected ';'\n") != errorKind(refusal));
        // A table of one's own is checked: a hint is required, an edit must be known, a pattern must compile, a key must be known.
        CHECK(parseDiagnostics("{\"schema\":\"diagnostics-1\",\"diagnostics\":[{\"name\":\"x\",\"match\":[\"a\"],\"hint\":\"h\"}]}").has_value());
        CHECK(!parseDiagnostics("{\"schema\":\"diagnostics-1\",\"diagnostics\":[{\"name\":\"x\",\"match\":[\"a\"]}]}").has_value());
        CHECK(!parseDiagnostics("{\"schema\":\"diagnostics-1\",\"diagnostics\":[{\"name\":\"x\",\"match\":[\"a\"],\"hint\":\"h\",\"edit\":\"sed\"}]}").has_value());
        CHECK(!parseDiagnostics("{\"schema\":\"diagnostics-1\",\"diagnostics\":[{\"name\":\"x\",\"match\":[\"(\"],\"hint\":\"h\"}]}").has_value());
        CHECK(!parseDiagnostics("{\"schema\":\"diagnostics-1\",\"diagnostics\":[{\"name\":\"x\",\"match\":[\"a\"],\"hint\":\"h\",\"command\":\"rm\"}]}").has_value());
    }
    // Row 75, from run-v12's attempt 1: `fork.json` names the section that was never accepted; the gate's first error is a `-Wunused` consequence, which
    // the table WOULD mend by pattern (the real run spent three mends on it) and which is not a mend while that section is missing.
    {
        const std::string forkJson = slurp(root / "tests/data/mends/run-v12-fork.json"), gate = slurp(root / "tests/data/mends/run-v12-gate.txt");
        CHECK_EQ(unacceptedSections(forkJson), std::string("evaluate"));
        CHECK(unacceptedSections("{\"passed\":true,\"failure\":\"\"}").empty() && unacceptedSections("").empty());
        CHECK(unacceptedSections("{\"failure\":\"sections-missing\",\"error\":\"sections never accepted: a, b::c\"}") == "a, b::c");
        const auto would = matchMend(mends, gate);
        CHECK(would && would->name == "unused-entity" && would->symbol == "hasDot");
        CHECK(isUnusedConsequence(firstErrorLine(gate)));
        CHECK(isUnusedConsequence("src/calc.cpp:269:15: error: 'double calc::parsePrimary(int)' defined but not used [-Werror=unused-function]"));
        CHECK(!isUnusedConsequence("src/calc.cpp:9:1: error: expected ';' before '}' token"));
    }
    // Rows 25/26 and 70, from run-v11's real near pass: the failing tests are found by name and quoted as they are written.
    {
        const std::string gate = slurp(root / "tests/data/mends/near-pass.txt");
        CHECK(gate.rfind("GATE FAIL: 2 of 22 tests failed", 0) == 0);
        const std::string tests = "#include \"helpers/check.hpp\"\nstatic double ev(const char* e) { return calc::evaluate(e); }\n\nTEST(basic_addition) { CHECK_NEAR(ev(\"1+2\"), 3, 1e-9); }\n"
                                  "TEST(basic_power_right_associativity) {\n    CHECK_NEAR(ev(\"2^3^2\"), 512, 1e-9);\n}\n\nTEST(precedence_and_unary_minus)\n{\n    CHECK_NEAR(ev(\"-2^2\"), -4, 1e-9);\n    CHECK_NEAR(ev(\"2+3*4\"), 14, 1e-9);\n}\n";
        const std::string quoted = failingTestSources(gate, {{"tests/eval.test.cpp", tests}});
        CHECK(quoted.rfind("The failing tests as they are written:\n--- tests/eval.test.cpp, basic_power_right_associativity\nTEST(basic_power_right_associativity) {\n    CHECK_NEAR(ev(\"2^3^2\"), 512, 1e-9);\n}\n", 0) == 0);
        CHECK(contains(quoted, "--- tests/eval.test.cpp, precedence_and_unary_minus\nTEST(precedence_and_unary_minus)\n{\n    CHECK_NEAR(ev(\"-2^2\"), -4, 1e-9);\n    CHECK_NEAR(ev(\"2+3*4\"), 14, 1e-9);\n}\n"));
        CHECK(!contains(quoted, "basic_addition"));                                           // only the tests that fail
        CHECK(failingTestSources("GATE FAIL: does not compile: src/calc.cpp\n", {{"tests/eval.test.cpp", tests}}).empty());
        const std::string py = "def test_add():\n    assert ev('1+2') == 3\n\ndef test_power():\n    assert ev('2^3^2') == 512\n    assert ev('2^0') == 1\n\ndef test_last():\n    pass\n";
        CHECK_EQ(failingTestSources("GATE FAIL: 1 of 3 tests failed\nnot ok 2 - test_power\n", {{"tests/test_calc.py", py}}), std::string("The failing tests as they are written:\n--- tests/test_calc.py, test_power\ndef test_power():\n    assert ev('2^3^2') == 512\n    assert ev('2^0') == 1\n\n"));
        // a constructor's member-initializer list is the section's to write: the declaration is the skeleton's, the list is kept
        CHECK_EQ(applySectionSignature("Parser::Parser(const std::string& e, bool d) : expr_(e), pos_{0}, degrees_(d)\n{\n}\n", "Parser::Parser(const std::string& expr, bool degrees)", "", "src/calc.cpp"),
                 std::string("Parser::Parser(const std::string& expr, bool degrees)\n    : expr_(e), pos_{0}, degrees_(d)\n{\n}\n"));
        // every failed attempt says why (row 72): the record round-trips, quotes and newlines included, and is gone when cleared
        const fs::path dir = makeTempDir("why");
        recordAttemptFailure(dir, "agent", FailureClass::formatError, "no reply was kept: 6 call(s)\nthe last refusal: too many arguments to function 'app::Result app::run(const std::string&)' \"x\"");
        CHECK_EQ(attemptFailureJson(dir), std::string("{\"schema\":\"attempt-failure-1\",\"role\":\"agent\",\"kind\":\"format_error\",\"reason\":\"no reply was kept: 6 call(s)\\nthe last refusal: too many arguments to function 'app::Result app::run(const std::string&)' \\\"x\\\"\"}"));
        clearAttemptFailure(dir);
        CHECK(attemptFailureJson(dir).empty());
        recordAttemptExit(dir, "gate", "failed: killed (python3)");   // the daemon's record of a job that wrote none: not a failure class
        CHECK_EQ(attemptFailureJson(dir), std::string("{\"schema\":\"attempt-failure-1\",\"role\":\"gate\",\"kind\":\"exit\",\"reason\":\"failed: killed (python3)\"}"));
        clearAttemptFailure(dir);
        removeTree(dir);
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
    {   // A CHECK_EQ of multi-line text is laid out line by line with the first difference, not clipped inside one escaped line (tier 0 write-file).
        const std::string t = allFailuresText(parseTap("not ok 1 - screen_frame\n  ---\n  error: CHECK_EQ failed: out is +--+\\n| = 4 |\\n+--+\\n but expected is +--+\\n| = 4  |\\n+--+\\n\n  ...\n# tests 1\n# pass 0\n# fail 1\n"));
        CHECK(contains(t, "FAIL 1 - screen_frame: CHECK_EQ failed\n"));
        CHECK(contains(t, "  the code gave:\n    \"+--+\"\n    \"| = 4 |\"\n    \"+--+\"\n"));
        CHECK(contains(t, "  the test expected:\n    \"+--+\"\n    \"| = 4  |\"\n"));
        CHECK(contains(t, "first difference: line 2, column 7: the code's line is 7 characters, the expected one 8 (1 short)"));
        // The TAP plan line after the failure is not more of its message (it showed as an extra expected line).
        const std::string planned = allFailuresText(parseTap("not ok 1 - f\n  ---\n  error: CHECK_EQ failed: out is a\\nb\\n but expected is a\\nc\\n\n1..1\n# tests 1\n# pass 0\n# fail 1\n"));
        CHECK(!contains(planned, "1..1"));
        const std::string single = allFailuresText(parseTap("not ok 1 - add\n  ---\n  error: CHECK_EQ failed: add(1, 2) is 4 but 3 is 3\n  ...\n# tests 1\n# pass 0\n# fail 1\n"));
        CHECK(contains(single, "FAIL 1 - add: CHECK_EQ failed: add(1, 2) is 4 but 3 is 3\n"));   // one-line values stay as they were
        const std::string inExpr = allFailuresText(parseTap("not ok 1 - mixed\n  ---\n  error: CHECK_EQ failed: count(\"a\\n b\") is 1 but 2 is 2\n  ...\n# tests 1\n# pass 0\n# fail 1\n"));
        CHECK(contains(inExpr, "FAIL 1 - mixed: CHECK_EQ failed: count(\"a\\n b\") is 1 but 2 is 2\n"));   // a newline in the expression, not the values
    }
    {   // Test counts from a gate's text. A compiler error that contains " of " is no count (wrong-approach: a draft that did not build ranked as 0 failing).
        CHECK((gateTestCounts("GATE FAIL: 2 of 22 tests failed\nFAIL 3 - x\n") == std::pair{2, 22}));
        // Names of the code are looked for in what failed, not in the advice: "name" and "rest" are also functions.
        CHECK_EQ(withoutAdvice("GATE FAIL: 1 of 2 tests failed\nFAIL 1 - x\nNext: repair only what these failures name; the rest passes.\n"),
                 std::string("GATE FAIL: 1 of 2 tests failed\nFAIL 1 - x\n"));
        CHECK((gateTestCounts("GATE PASS: all tests pass (22 tests, 0.4 s)\n") == std::pair{0, 22}));
        CHECK((gateTestCounts("GATE FAIL: does not compile:\nsrc/a.cpp:4:9: error: binding reference of type 'int&' to 'const int' discards qualifiers\n") == std::pair{-1, -1}));
        CHECK((gateTestCounts("GATE FAIL: ") == std::pair{-1, -1}));
        CHECK((gateTestCounts("") == std::pair{-1, -1}));
    }
    {   // A stub written on ONE line (what a planner writes for a web module): the signature ends where the body opens. Taken whole, the section the harness
        // declared was `export function pack() { return ''; } {`, which no reply could repair because the declaration is the harness's (the browser OS run).
        const auto g = contractFunctions("src/capsule.js", "export function pack() { return ''; }\nexport function open({ a } = {}, b = '{') { return a; }\nexport function none() {}\n", {});
        CHECK_EQ(g.size(), static_cast<std::size_t>(3));
        if (g.size() == 3) {
            CHECK_EQ(g[0].signature, std::string("export function pack()"));
            CHECK_EQ(g[1].signature, std::string("export function open({ a } = {}, b = '{')"));
            CHECK_EQ(g[2].signature, std::string("export function none()"));
        }
        const auto stubbed = withStubFunction("const M = 1;\n", "src/capsule.js", "export function pack()", "");
        CHECK(contains(stubbed, "export function pack() {") && !contains(stubbed, "{ return ''; } {"));
        CHECK(!contains(stubbed, "#include"));   // local2: the page began with a C++ include line that no script parses
        {   // local2: the page's outline held a forward declaration for every function, valid in C++ and a syntax error in a script
            const std::string outline = "const A = 1;\nfunction open(appId);\n  export function close(win);\n@@ function open(appId)\n@@ function close(win)\nfunction keep() { return 1; }\n";
            const std::string clean = withoutForwardDeclarations(outline, "index.html");
            CHECK(!contains(clean, "function open(appId);") && !contains(clean, "export function close(win);"));
            CHECK(contains(clean, "@@ function open(appId)\n") && contains(clean, "@@ function close(win)\n") && contains(clean, "function keep() { return 1; }\n") && contains(clean, "const A = 1;\n"));
            CHECK_EQ(withoutForwardDeclarations("int f(int);\n", "src/a.cpp"), std::string("int f(int);\n"));   // C++ needs them
        }
        const auto cpp = contractFunctions("src/a.cpp", "int sides(int) { return 0; }\n", {});
        CHECK(cpp.size() == 1 && cpp[0].signature == "int sides(int)");
        CHECK_EQ(declarationOfLine("  export function pack() { return ''; }"), std::string("export function pack()"));
        CHECK_EQ(declarationOfLine("export function pack() {"), std::string("export function pack()"));
        CHECK_EQ(declarationOfLine("def pack(a={}):"), std::string("def pack(a={})"));
    }
    return finish();
}
