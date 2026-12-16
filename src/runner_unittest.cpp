#include "sub0squad/runner.hpp"
#include "sub0squad/paths.hpp"

#include "runner_check.hpp"

#include <algorithm>
#include <cstdlib>
#include <format>
#include <sstream>

namespace sub0squad {

namespace {

namespace fs = std::filesystem;
using std::chrono::milliseconds;

constexpr const char* kParse = "import ast, sys\n"
                               "f = sys.argv[1]\n"
                               "try:\n"
                               "    ast.parse(open(f).read(), f)\n"
                               "except SyntaxError as e:\n"
                               "    print('%s:%s: %s\\n    %s' % (f, e.lineno, e.msg, (e.text or '').strip()))\n"
                               "    sys.exit(1)\n";

/// The finding of the parse check's `file:line: message`.
[[nodiscard]] Diagnostic syntaxFinding(const std::string& file, const std::string& output)
{
    Diagnostic d;
    d.cls = FailureClass::compileError;
    d.file = file;
    const std::string first = output.substr(0, output.find('\n'));
    if (first.starts_with(file + ":")) {
        d.line = std::atoi(first.c_str() + file.size() + 1);
        const auto colon = first.find(": ", file.size());
        if (colon != std::string::npos) d.message = "SyntaxError: " + first.substr(colon + 2, 280);
    }
    if (d.message.empty()) d.message = output.empty() ? std::string{"the file does not parse"} : output.substr(0, 300);
    return d;
}

/// What a test file that gave no report says about itself: the last error line of its traceback, at the last place in the workspace.
[[nodiscard]] Diagnostic loadFailure(const std::string& testFile, const fs::path& root, const ProcResult& proc)
{
    const std::string base = fs::absolute(root).generic_string() + "/";
    Diagnostic d;
    d.file = testFile;
    d.test = testFile;
    std::istringstream in(proc.output);
    for (std::string line; std::getline(in, line);) {
        if (line.ends_with('\r')) line.pop_back();
        if (const auto at = line.find("File \""); at != std::string::npos) {
            const auto quote = line.find('"', at + 6);
            if (quote == std::string::npos) continue;
            const std::string path = fs::path(line.substr(at + 6, quote - at - 6)).generic_string();
            if (!path.starts_with(base)) continue;
            d.file = path.substr(base.size());
            if (const auto number = line.find("line ", quote); number != std::string::npos) d.line = std::atoi(line.c_str() + number + 5);
        } else if (!line.empty() && line.front() != ' ' && line.find("Error") != std::string::npos) {
            d.message = line.substr(0, 300);
        }
    }
    if (d.message.empty()) d.message = std::format("the file failed while loading or crashed (exit code {})", proc.exitCode);
    return d;
}

/// Run one test file through the kit's TAP runner; `strict`: Python's development mode with warnings as errors, the counterpart of sanitizers.
[[nodiscard]] Program testRun(const RunRequest& req, const std::string& testFile, bool strict)
{
    std::vector<std::string> argv = {programFor("python3", "python3")};
    if (strict) argv.insert(argv.end(), {"-X", "dev", "-W", "error"});
    argv.insert(argv.end(), {"-B", "tests/helpers/tap.py", "--timeout", std::format("{:.3f}", static_cast<double>(req.perTest.count()) / 1000.0), testFile});
    Program p;
    p.name = testFile;
    p.file = testFile;
    p.proc = runTree(argv, req.ws.root, within(req, req.perStep));
    p.noReport = loadFailure(testFile, req.ws.root, p.proc);
    return p;
}

/// The first package of the project that runs as a program (`<package>/__main__.py`); empty when none does.
[[nodiscard]] std::string packageWithMain(const fs::path& root)
{
    std::vector<std::string> found;
    std::error_code ec;
    for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_directory(ec) && fs::exists(it->path() / "__main__.py", ec)) found.push_back(it->path().filename().string());
    std::ranges::sort(found);
    return found.empty() ? std::string{} : found.front();
}

class UnittestRunner final : public IRunner
{
public:
    [[nodiscard]] std::string_view id() const override { return "unittest"; }

    [[nodiscard]] std::span<const std::string_view> tools() const override
    {
        static constexpr std::string_view kTools[] = {"python3"};
        return kTools;
    }

    [[nodiscard]] std::string faultText(std::span<const CheckFault> faults) const override
    {
        std::string text;
        for (const CheckFault& f : faults) text += "syntax error in " + f.excerpt;
        return text;
    }
    [[nodiscard]] std::string_view faultSummary() const override { return "The code does not parse, so no test could run. Fix the syntax first."; }

    [[nodiscard]] std::vector<CheckFault> check(const RunRequest& req, std::span<const std::string> files, bool) const override
    {
        std::vector<CheckFault> faults;
        for (const std::string& rel : files) {
            if (fs::path(rel).extension() != ".py") continue;
            const ProcResult c = runTree(std::vector<std::string>{programFor("python3", "python3"), "-B", "-c", kParse, rel}, req.ws.root,
                                         within(req, req.perCheck));
            if (c.exitCode == 0) continue;
            CheckFault fault;
            fault.file = rel;
            fault.output = c.output;
            fault.excerpt = c.output.substr(0, 400);
            const auto unsaid = unsaidFinding(c, "python3", rel);
            fault.findings = {unsaid ? *unsaid : syntaxFinding(rel, c.output)};
            faults.push_back(std::move(fault));
        }
        return faults;
    }

    [[nodiscard]] Execution execute(const RunRequest& req) const override
    {
        Execution done;
        for (const auto& t : req.tests) {
            done.programs.push_back(testRun(req, t, false));
            if (done.programs.back().proc.exitCode == 127 && !done.infra)
                if (const auto python = hostTool("python3"); !python) done.infra = python.error();
        }
        return done;
    }

    [[nodiscard]] Delivery deliver(const RunRequest& req) const override
    {
        Delivery d;
        if (req.onPhase) req.onPhase("test");
        for (const auto& t : req.tests) {
            d.programs.push_back(testRun(req, t, true));
            const Program& p = d.programs.back();
            const RunReport report = parseTap(p.proc.output);
            if (p.proc.exitCode != 0 || report.leafCount() == 0 || report.leafFailed() != 0) {
                d.failed = p.name;
                Diagnostic problem;
                problem.file = t;
                problem.message = t + ": the tests do not pass";
                d.problems.push_back(std::move(problem));
                return d;
            }
            d.passed += passedInSummary(p.proc.output);
        }
        const std::string package = packageWithMain(req.ws.root);
        const std::vector<std::string> program = package.empty() ? std::vector<std::string>{}
                                                                 : std::vector<std::string>{programFor("python3", "python3"), "-B", "-m", package};
        if (!runAcceptance(req, program, d)) return d;
        d.ok = true;
        describe(req, d);
        return d;
    }

private:
    static void describe(const RunRequest& req, Delivery& d)
    {
        std::size_t files = 0;
        std::error_code ec;
        for (fs::recursive_directory_iterator it(req.ws.root, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec) && it->path().extension() == ".py") ++files;
        const std::string package = packageWithMain(req.ws.root);
        d.verification = std::to_string(d.passed) + " tests passed over the merged project in Python development mode with warnings as errors.";
        d.runIt = "```sh\ncd " + std::string{WorkflowLayout::productDirName()} + "\n" + (package.empty() ? std::string{"python3 -B tests/helpers/tap.py tests/<name>_test.py"} : "python3 -m " + package) + "\n```";
        if (!package.empty())
            d.items.push_back({"app", "native-app", "The command-line app", WorkflowLayout::productRel(package + "/__main__.py"), "file",
                               "cd " + std::string{WorkflowLayout::productDirName()} + " && python3 -m " + package});
        d.items.push_back({"report", "report", "Final report", "report.md", "file", {}});
        d.items.push_back({"source", "source-tree", "Project sources (" + std::to_string(files) + " files)", WorkflowLayout::productRel(), "tree", {}});
    }
};

}  // namespace

std::unique_ptr<IRunner> makeUnittestRunner() { return std::make_unique<UnittestRunner>(); }

}  // namespace sub0squad
