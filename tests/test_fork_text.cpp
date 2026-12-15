// The fork's own text functions (include/sub0squad/fork.hpp), pure and without a model: the failing tests quoted as they are written (rows 25/26 and 70) and a
// constructor's member-initializer list kept when its declaration is the skeleton's. The fixture near-pass.txt is the gate output of the real run-v11.
#include "check.hpp"
#include "sub0squad/fork.hpp"

#include <fstream>
#include <sstream>

using namespace sub0squad;
namespace fs = std::filesystem;

static std::string slurp(const fs::path& p) { std::ifstream in(p, std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str(); }
static bool contains(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

int main()
{
    const fs::path root = SUB0SQUAD_SOURCE_DIR;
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
    }
    return finish();
}
