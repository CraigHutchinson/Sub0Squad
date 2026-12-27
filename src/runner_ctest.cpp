#include "sub0squad/runner.hpp"
#include "sub0squad/paths.hpp"

#include "json_util.hpp"
#include "qt_install.hpp"
#include "runner_check.hpp"
#include "sub0platform/file.hpp"
#include "sub0platform/proc.hpp"
#include "sub0squad/surface.hpp"
#include "window_drive.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <format>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <utility>

namespace sub0squad {

std::string compilerExcerpt(const std::string& output, int maxErrors)
{
    std::istringstream in(output);
    std::string line, shown;
    int errors = 0, context = 0;
    while (std::getline(in, line)) {
        if (const auto at = line.find("undefined reference to"); at != std::string::npos) {  // a link error: the symbol is the evidence ("collect2: error: ld returned 1" says nothing)
            if (errors++ >= maxErrors) break;
            shown += "  " + line.substr(at, 240) + "\n";   // from the words on: the linker's own path before them can be longer than the cut (MinGW's ld.exe)
        } else if (line.find(" error: ") != std::string::npos || line.find(" error:") != std::string::npos) {
            if (errors++ >= maxErrors) break;
            context = 2;
            shown += "  " + line.substr(0, 240) + "\n";
        } else if (context > 0) {
            --context;
            shown += "  " + line.substr(0, 160) + "\n";
        }
    }
    if (shown.empty()) shown = "  " + output.substr(0, 600) + "\n";
    return shown;
}

namespace {

namespace fs = std::filesystem;
using std::chrono::milliseconds;
using Env = std::vector<std::pair<std::string, std::string>>;

constexpr std::size_t kFindings = 12;

[[nodiscard]] std::string compiler() { return programFor("cxx", "g++"); }

/// `path:line:column` taken apart from the right; what has no numbers is all path.
void place(std::string_view text, const std::string& root, Diagnostic& d)
{
    int numbers[2] = {0, 0};
    int found = 0;
    while (found < 2) {
        const auto colon = text.rfind(':');
        if (colon == std::string_view::npos) break;
        const std::string_view digits = text.substr(colon + 1);
        int value = 0;
        const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
        if (digits.empty() || error != std::errc{} || end != digits.data() + digits.size()) break;
        numbers[found++] = value;
        text = text.substr(0, colon);
    }
    d.file = fs::path(text).generic_string();
    if (!root.empty() && d.file.starts_with(root + "/")) d.file.erase(0, root.size() + 1);
    d.line = found == 2 ? numbers[1] : numbers[0];
    d.column = found == 2 ? numbers[0] : 0;
}

/// Each compiler error and unresolved symbol of a build's output, located, relative to `root`.
[[nodiscard]] std::vector<Diagnostic> compilerFindings(const std::string& output, const fs::path& root)
{
    const std::string base = fs::absolute(root).generic_string();
    std::vector<Diagnostic> found;
    std::istringstream in(output);
    for (std::string line; std::getline(in, line) && found.size() < kFindings;) {
        if (line.ends_with('\r')) line.pop_back();
        Diagnostic d;
        d.cls = FailureClass::compileError;
        if (const auto link = line.find("undefined reference to"); link != std::string::npos) {
            d.message = line.substr(link, 240);
        } else {
            auto at = line.find(": fatal error: ");
            const std::size_t width = at != std::string::npos ? 15 : 9;
            if (at == std::string::npos) at = line.find(": error: ");
            if (at == std::string::npos) continue;
            d.message = line.substr(at + width, 240);
            if (d.message.starts_with("ld returned")) continue;   // the linker's verdict, not the reason
            place(std::string_view{line}.substr(0, at), base, d);
        }
        found.push_back(std::move(d));
    }
    return found;
}

/// `tests/eval.test.cpp` -> `test_eval`, the CMake target the kit's CMakeLists.txt gives that file.
[[nodiscard]] std::string testTarget(const std::string& testFile)
{
    const std::string base = fs::path(testFile).filename().string();
    return "test_" + base.substr(0, base.find('.'));
}

/// Whether `path` begins as a program does (ELF, PE, Mach-O). Not the file's permissions: a mounted Windows drive marks every file executable.
[[nodiscard]] bool isProgram(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    char head[4] = {};
    if (!in.read(head, sizeof head)) return false;
    const std::string_view magic{head, sizeof head};
    return magic == "\x7f" "ELF" || magic.starts_with("MZ") || magic == "\xcf\xfa\xed\xfe";
}

/// The program the build made: the executable at the top of the build directory that is not a test. Learned from the build, never named here.
[[nodiscard]] fs::path builtProgram(const fs::path& build)
{
    std::vector<fs::path> found;
    std::error_code ec;
    for (fs::directory_iterator it(build, ec), end; !ec && it != end; it.increment(ec)) {
        const fs::path& p = it->path();
        if (!it->is_regular_file(ec) || p.filename().string().starts_with("test_")) continue;
        if ((p.extension().empty() || p.extension() == ".exe") && isProgram(p)) found.push_back(p);
    }
    std::ranges::sort(found);
    return found.empty() ? fs::path{} : found.front();
}

/// What CMake says is wrong, from its first error on: what it found before that says nothing.
[[nodiscard]] std::string cmakeExcerpt(const std::string& output)
{
    const auto at = output.find("CMake Error");
    return output.substr(at == std::string::npos ? 0 : at, 800);
}

/// Whether the kit's build says what a file is compiled with (it ships parts of it under cmake/: a toolkit, packages). Such a file is not compiled, and its
/// project not linked, without asking the build.
[[nodiscard]] bool builtWithToolkit(const RunRequest& req)
{
    return req.kit && std::ranges::any_of(req.kit->files, [](const KitFile& f) { return f.path.starts_with("cmake/"); });
}

/// The environment of a project's build and of its programs: what its toolkit needs, and no network for CMake's packages unless the request has it.
[[nodiscard]] Env projectEnvironment(const RunRequest& req, const fs::path& scratch)
{
    if (!builtWithToolkit(req)) return {};
    Env env = qtEnvironment(*req.kit, scratch);
    if (!req.network) env.emplace_back("SUB0SQUAD_OFFLINE", "1");
    return env;
}
[[nodiscard]] Env buildEnvironment(const RunRequest& req, const fs::path& scratch)
{
    Env env = temporaryFilesIn(scratch);
    for (auto& one : projectEnvironment(req, scratch)) env.push_back(std::move(one));
    return env;
}

/// The words of a command line as CMake writes it in compile_commands.json.
[[nodiscard]] std::vector<std::string> wordsOf(std::string_view line)
{
    std::vector<std::string> words;
    std::string word;
    bool quoted = false, any = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (c == '\\' && i + 1 < line.size()) { word += line[++i]; any = true; }
        else if (c == '"') { quoted = !quoted; any = true; }
        else if (c == ' ' && !quoted) { if (any) words.push_back(std::exchange(word, {})); any = false; }
        else { word += c; any = true; }
    }
    if (any) words.push_back(std::move(word));
    return words;
}

/// What the project's build compiles each file with (its include directories, definitions and language options), by workspace-relative path.
struct BuildFlags
{
    std::map<std::string, std::vector<std::string>> byFile;
    std::optional<ProcResult> failed;   ///< the configure step, when it did not succeed

    /// Those of `file`; of another file of the project when the build does not name it.
    [[nodiscard]] std::vector<std::string> of(const std::string& file) const
    {
        const auto it = byFile.find(file);
        return it != byFile.end() ? it->second : byFile.empty() ? std::vector<std::string>{} : byFile.begin()->second;
    }
};

[[nodiscard]] BuildFlags buildFlags(const RunRequest& req, const fs::path& scratch, const Env& env)
{
    BuildFlags flags;
    const fs::path build = fs::absolute(scratch) / "flags", root = fs::absolute(req.ws.root);
    ProcResult c = runTree(std::vector<std::string>{programFor("cmake", "cmake"), "-S", root.string(), "-B", build.string(), "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Debug",
                                                    "-DCMAKE_CXX_COMPILER=" + compiler(), "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"}, root, within(req, req.perCheck), env);
    if (c.exitCode != 0) {
        flags.failed = std::move(c);
        return flags;
    }
    try {
        json::withObject("{\"all\":" + sub0platform::readFileText(build / "compile_commands.json") + "}", [&](simdjson::ondemand::object& obj) {
            for (auto entry : obj["all"].get_array()) {
                std::string command, file;
                for (auto field : entry.get_object()) {
                    const std::string_view key = json::keyOf(field);
                    if (key == "command") command = json::toString(field.value());
                    else if (key == "file") file = json::toString(field.value());
                }
                std::vector<std::string> kept;
                const std::vector<std::string> words = wordsOf(command);
                for (std::size_t i = 0; i < words.size(); ++i) {
                    if (words[i] == "-isystem" && i + 1 < words.size()) { kept.push_back(words[i]); kept.push_back(words[++i]); }
                    else if (std::ranges::any_of(std::array{"-I", "-D", "-f", "-std="}, [&](const char* start) { return words[i].starts_with(start); }) && !words[i].starts_with("-DAPP_PATH")) kept.push_back(words[i]);
                }
                flags.byFile.emplace(fs::path(file).lexically_relative(root).generic_string(), std::move(kept));
            }
        });
    } catch (const simdjson::simdjson_error&) {
        flags.byFile.clear();   // the compiler then says what it lacks
    }
    return flags;
}

/// Every `from` of `text` as `to`: what a program said about the kept sources, said about the attempt's workspace.
void rename(std::string& text, const std::string& from, const std::string& to)
{
    for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) text.replace(at, from.size(), to);
}

/// The build of one item's attempts, kept in `RunRequest::keep`: `tree` mirrors the workspace's sources at one path, so `build` is configured once and
/// ninja compiles only what an attempt changed. Held by one gate at a time; a second one builds in its own workspace.
class KeptBuild
{
public:
    explicit KeptBuild(const RunRequest& req)
    {
        if (req.keep.empty()) return;
        std::error_code ec;
        fs::create_directories(req.keep, ec);
        auto lock = sub0platform::FileLock::tryExclusive(req.keep / "build.lock");
        if (!lock || !*lock) return;
        lock_ = std::move(**lock);
        tree_ = fs::absolute(req.keep / "tree");
        build_ = fs::absolute(req.keep / "build");
        mirror(req.ws.root);
    }

    [[nodiscard]] bool held() const { return !tree_.empty(); }
    [[nodiscard]] const fs::path& tree() const { return tree_; }
    [[nodiscard]] const fs::path& build() const { return build_; }
    /// After a build that was ended part-way: what it left may look finished.
    void discard() const { (void)sub0platform::removeTree(build_); }

private:
    /// Write what differs and remove what is gone. A removed file takes the build with it: its object and program would linger.
    void mirror(const fs::path& from) const
    {
        std::error_code ec;
        std::set<std::string> wanted;
        for (fs::recursive_directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string name = it->path().filename().string();
            if (it->is_directory(ec) && it.depth() == 0 && (name == "build" || name == ".s0q")) {
                it.disable_recursion_pending();
                continue;
            }
            if (!it->is_regular_file(ec)) continue;
            const std::string rel = it->path().lexically_relative(from).generic_string();
            wanted.insert(rel);
            const std::string content = sub0platform::readFileText(it->path());
            const auto had = sub0platform::readFile(tree_ / rel);
            if (had && *had == content) continue;
            fs::create_directories((tree_ / rel).parent_path(), ec);
            (void)sub0platform::writeFile(tree_ / rel, content);
        }
        std::vector<fs::path> gone;
        for (fs::recursive_directory_iterator it(tree_, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec) && !wanted.contains(it->path().lexically_relative(tree_).generic_string())) gone.push_back(it->path());
        for (const fs::path& p : gone) fs::remove(p, ec);
        if (!gone.empty()) discard();
    }

    std::optional<sub0platform::FileLock> lock_;
    fs::path tree_, build_;
};

/// Configure and build `targets` (none: everything). False: `log`, `errors` and `timedOut` say why.
struct Build
{
    bool ok = false;
    bool timedOut = false;
    std::string log;
    std::vector<Diagnostic> errors;
};

[[nodiscard]] Build configureAndBuild(const RunRequest& req, const std::vector<std::string>& targets, bool sanitize, const Env& env,
                                      std::vector<Program>* record, const KeptBuild* kept = nullptr)
{
    Build b;
    const bool reuse = kept && kept->held();
    const fs::path src = reuse ? kept->tree() : req.ws.root, build = reuse ? kept->build() : src / "build";
    const std::string tree = src.generic_string(), ws = fs::absolute(req.ws.root).generic_string();
    const auto fail = [&](std::string log, const std::string& output) {
        b.log = std::move(log);
        b.errors = compilerFindings(output, req.ws.root);   // what a kept build said was renamed to the workspace (`step`)
        if (b.errors.empty()) {
            Diagnostic d;
            d.cls = FailureClass::compileError;
            d.message = b.log.substr(0, 300);
            b.errors.push_back(std::move(d));
        }
    };
    const auto step = [&](const std::string& name, const std::vector<std::string>& argv) {
        ProcResult r = runTree(argv, src, within(req, req.perStep), env);
        if (reuse) rename(r.output, tree, ws);
        if (record) record->push_back({name, {}, r, std::nullopt});
        return r;
    };
    std::vector<std::string> cfg = {programFor("cmake", "cmake"), "-S", src.string(), "-B", build.string(), "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Debug",
                                    "-DCMAKE_CXX_COMPILER=" + compiler()};
    if (sanitize) cfg.push_back("-DSANITIZE=ON");
    // A kept build is configured once: ninja runs CMake again itself when CMakeLists.txt or what it globs changes. Another compiler starts afresh.
    std::string configured;
    for (const auto& word : cfg) configured += word + "\n";
    for (const auto& [name, value] : env)
        if (name == "CMAKE_PREFIX_PATH") configured += value + "\n";
    std::error_code ec;
    if (reuse && sub0platform::readFileText(build / "s0q-configured") != configured) kept->discard();
    if (!reuse || !fs::exists(build / "build.ninja", ec)) {
        const ProcResult c = step("configure", cfg);
        if (c.timedOut) {
            b.timedOut = true;
            b.log = "cmake configure failed:\n" + cmakeExcerpt(c.output);
            return b;
        }
        if (c.exitCode != 0) {
            fail("cmake configure failed:\n" + cmakeExcerpt(c.output), c.output);
            return b;
        }
        if (reuse) (void)sub0platform::writeFile(build / "s0q-configured", configured);
    }
    std::vector<std::string> bld = {programFor("cmake", "cmake"), "--build", build.string()};
    if (!targets.empty()) {
        bld.push_back("--target");
        bld.insert(bld.end(), targets.begin(), targets.end());
    }
    const ProcResult r = step("build", bld);
    if (r.timedOut) {
        if (reuse) kept->discard();
        b.timedOut = true;
        b.log = "the build timed out";
        return b;
    }
    if (r.exitCode != 0) {
        fail(compilerExcerpt(r.output, 6), r.output);
        return b;
    }
    b.ok = true;
    return b;
}

/// Whether this compiler can link a program with AddressSanitizer and UBSan: GCC on Linux can; MinGW-w64's GCC ships neither runtime. Probed once
/// per process (a one-line program in the scratch directory); without them the integration builds plainly and says so.
[[nodiscard]] bool sanitizersLink(const RunRequest& req, const fs::path& scratch, const Env& env)
{
    static const bool ok = [&] {
        const fs::path dir = scratch / "sanitizer-probe";
        (void)sub0platform::writeFile(dir / "probe.cpp", "int main() { return 0; }\n");
        const ProcResult c = runTree(std::vector<std::string>{compiler(), "-fsanitize=address,undefined", "probe.cpp", "-o", "probe"}, dir,
                                     within(req, req.perStep), env);
        (void)sub0platform::removeTree(dir);
        return c.exitCode == 0;
    }();
    return ok;
}

[[nodiscard]] milliseconds programLimit(const RunRequest& req)
{
    return req.perStep > milliseconds::zero() ? std::min(req.perTest, req.perStep) : req.perTest;
}

/// Run the test executable of `testFile`, built in `build`.
[[nodiscard]] Program testRun(const RunRequest& req, const std::string& testFile, const fs::path& build, const fs::path& scratch)
{
    Program p;
    p.name = testTarget(testFile);
    p.file = testFile;
    p.proc = runTree(std::vector<std::string>{(build / p.name).string()}, req.ws.root, within(req, programLimit(req)), projectEnvironment(req, scratch));
    Diagnostic d;   // say which: an endless loop and a crash are fixed differently
    d.file = testFile;
    d.message = std::format("the test program {} crashed (exit code {}) before it reported a result", p.name, p.proc.exitCode);
    p.noReport = std::move(d);
    return p;
}

class CtestRunner final : public IRunner
{
public:
    [[nodiscard]] std::string_view id() const override { return "ctest"; }

    [[nodiscard]] std::span<const std::string_view> tools() const override
    {
        static constexpr std::string_view kTools[] = {"cmake", "ninja", "cxx"};
        return kTools;
    }

    [[nodiscard]] std::string faultText(std::span<const CheckFault> faults) const override
    {
        std::string text;
        for (const CheckFault& f : faults) text += "does not compile: " + f.file + "\n" + f.excerpt;
        return text;
    }
    [[nodiscard]] std::string_view faultSummary() const override { return "The code does not compile, so no test could run. Fix the errors first."; }

    [[nodiscard]] std::string linkFault(const RunRequest& req, std::span<const std::string> units) const override
    {
        const ScratchDir temporary{req.ws};
        if (builtWithToolkit(req)) return configureAndBuild(req, {}, false, buildEnvironment(req, temporary.path()), nullptr).log;
        std::vector<std::string> argv = {compiler(), "-std=c++20", "-Wall", "-Wextra", "-Werror", "-D_USE_MATH_DEFINES", "-Iinclude", "-Isrc", "-o", "linkcheck"};
        argv.insert(argv.end(), units.begin(), units.end());
        const ProcResult c = runTree(argv, req.ws.root, within(req, std::chrono::seconds(90)), temporaryFilesIn(temporary.path()));
        return c.exitCode == 0 ? std::string{} : compilerExcerpt(c.output, 4);
    }

    [[nodiscard]] std::vector<CheckFault> check(const RunRequest& req, std::span<const std::string> files, bool partial) const override
    {
        std::vector<CheckFault> faults;
        const ScratchDir scratch{req.ws};
        const Env env = buildEnvironment(req, scratch.path());
        std::optional<BuildFlags> flags;
        for (const std::string& rel : files) {
            if (fs::path(rel).extension() != ".cpp") continue;
            if (builtWithToolkit(req) && !flags) flags = buildFlags(req, scratch.path(), env);
            if (flags && flags->failed) {   // no file can be compiled: said once, of the first
                const ProcResult& c = *flags->failed;
                Diagnostic d;
                d.cls = FailureClass::compileError;
                d.file = rel;
                d.message = "the project's build cannot be configured: " + cmakeExcerpt(c.output);
                if (auto unsaid = unsaidFinding(c, "cmake", rel)) d = std::move(*unsaid);
                faults.push_back({.file = rel, .output = c.output, .excerpt = "  " + d.message + "\n", .findings = {d}});
                return faults;
            }
            // A real compile to nowhere, not -fsyntax-only: the checks that judge a whole function or a whole file (a path with no return, a function
            // nobody calls) run after parsing, and the build would otherwise be the first to report them (run-v9).
            std::vector<std::string> argv = {compiler(), "-std=c++20", "-c", "-o", sub0platform::nullDevice(), "-Wall", "-Wextra", "-Werror",
                                             "-D_USE_MATH_DEFINES", "-Iinclude", "-Isrc", "-Itests", "-DAPP_PATH=\"x\""};
            // A file still being written in sections: what is unused is expected (a stub calls nothing), so it is not an error until the file is whole.
            if (partial) argv.insert(argv.end(), {"-Wno-unused-function", "-Wno-unused-parameter", "-Wno-unused-variable", "-Wno-unused-but-set-variable"});
            if (flags) {
                const auto& own = flags->of(rel);
                argv.insert(argv.end(), own.begin(), own.end());
            }
            argv.push_back(rel);
            const ProcResult c = runTree(argv, req.ws.root, within(req, req.perCheck), env);
            if (c.exitCode == 0) continue;
            CheckFault fault;
            fault.file = rel;
            fault.output = c.output;
            fault.excerpt = compilerExcerpt(c.output, 4);
            if (auto unsaid = unsaidFinding(c, "cxx", rel)) fault.findings = {std::move(*unsaid)};
            else fault.findings = compilerFindings(c.output, req.ws.root);
            if (fault.findings.empty()) {
                Diagnostic d;
                d.cls = FailureClass::compileError;
                d.file = rel;
                d.message = fault.excerpt.substr(0, 300);
                fault.findings = {std::move(d)};
            }
            faults.push_back(std::move(fault));
        }
        return faults;
    }

    [[nodiscard]] Execution execute(const RunRequest& req) const override
    {
        Execution done;
        const KeptBuild kept{req};
        {
            const ScratchDir scratch{req.ws};
            std::vector<std::string> targets;
            for (const auto& t : req.tests) targets.push_back(testTarget(t));
            Build build = configureAndBuild(req, targets, false, buildEnvironment(req, scratch.path()), nullptr, &kept);
            if (!build.ok) {
                done.buildLog = std::move(build.log);
                done.buildTimedOut = build.timedOut;
                if (!build.timedOut) done.buildErrors = std::move(build.errors);
                for (const std::string_view tool : tools())
                    if (const auto found = hostTool(tool); !found && !done.infra) done.infra = found.error();
                return done;
            }
        }
        const ScratchDir scratch{req.ws};
        for (const auto& t : req.tests) {
            done.programs.push_back(testRun(req, t, kept.held() ? kept.build() : req.ws.root / "build", scratch.path()));
            // Test programs name their own sources: said of the workspace, like the compiler's.
            if (kept.held()) rename(done.programs.back().proc.output, kept.tree().generic_string(), fs::absolute(req.ws.root).generic_string());
        }
        return done;
    }

    [[nodiscard]] Delivery deliver(const RunRequest& req) const override
    {
        Delivery d;
        {
            const ScratchDir scratch{req.ws};
            if (!checkProject(req, scratch.path(), d)) {
                if (drives(req) && d.driven.empty()) d.driven = "drive: not checked: the delivery stopped before it, at '" + d.failed + "'\n";
                return d;
            }
        }
        d.ok = true;
        describe(req, d);
        return d;
    }

private:
    /// Whether the request asks for the program's windows to be driven.
    [[nodiscard]] static bool drives(const RunRequest& req) { return req.drive && hasWindow(req); }
    [[nodiscard]] static bool hasWindow(const RunRequest& req)
    {
        const Surface* surface = req.kit ? surfaceOf(*req.kit) : nullptr;
        return surface && surface->kind == Surface::Kind::window;
    }

    /// Build everything (under sanitizers where the toolchain has them: a leak or an out-of-bounds read fails), run every test, start the program.
    [[nodiscard]] static bool checkProject(const RunRequest& req, const fs::path& scratch, Delivery& d)
    {
        const auto phase = [&](std::string_view name) { if (req.onPhase) req.onPhase(name); };
        const auto stop = [&](std::string step, FailureClass cls, const std::string& message) {
            d.failed = std::move(step);
            Diagnostic p;
            p.cls = cls;
            p.message = message;
            d.problems.push_back(std::move(p));
            return false;
        };
        phase("build");
        const Env env = buildEnvironment(req, scratch);
        d.sanitized = sanitizersLink(req, scratch, env);
        Build build = configureAndBuild(req, {}, d.sanitized, env, &d.programs);
        if (!build.ok) {
            d.failed = "build";
            d.buildLog = std::move(build.log);
            d.problems = std::move(build.errors);
            return false;
        }
        if (fs::exists(req.ws.root / "src/main.cpp")) d.executable = builtProgram(req.ws.root / "build");   // a program an earlier build left there is not this project's

        phase("test");
        for (const auto& t : req.tests) {
            d.programs.push_back(testRun(req, t, req.ws.root / "build", scratch));
            const Program& p = d.programs.back();
            const RunReport report = parseTap(p.proc.output);
            if (p.proc.exitCode != 0 || report.leafCount() == 0 || report.leafFailed() != 0)
                return stop(p.name, FailureClass::testFailure, p.name + ": the tests do not pass");
            d.passed += passedInSummary(p.proc.output);
        }

        phase("run");
        if (!runAcceptance(req, d.executable.empty() ? std::vector<std::string>{} : std::vector<std::string>{d.executable.string()}, d)) return false;
        if (drives(req)) d.driven = driveWindow(req, scratch, d.executable, d.programs);   // it opens the program and closes it: a start of its own says no more
        else if (req.startProgram && !d.executable.empty()) {
            // Nothing here may assume what the program takes. The tests already ran every behaviour; this only checks that it starts and ends without a
            // crash or a sanitizer report. One that is still waiting for input when its time runs out is fine.
            // A window waits for a person for good, so one that is still open after a few seconds has started.
            const milliseconds limit = hasWindow(req) ? std::min<milliseconds>(req.perCheck > milliseconds::zero() ? req.perCheck : milliseconds::max(), std::chrono::seconds(5)) : req.perCheck;
            d.programs.push_back({"start", {}, runTree(std::vector<std::string>{d.executable.string()}, req.ws.root, within(req, limit), projectEnvironment(req, scratch)), std::nullopt});
            const ProcResult& start = d.programs.back().proc;
            d.capture = start.output;
            const bool crashed = !start.timedOut && (start.killed || start.exitCode >= 128);
            if (crashed || start.output.find("Sanitizer") != std::string::npos)
                return stop("start", FailureClass::testFailure, "the program crashed or tripped a sanitizer when started with no arguments:\n" + start.output.substr(0, 400));
        }
        return true;
    }

    static void describe(const RunRequest& req, Delivery& d)
    {
        std::size_t files = 0;
        std::error_code ec;
        for (const char* sub : {"src", "include", "tests"})
            for (fs::recursive_directory_iterator it(req.ws.root / sub, ec), end; !ec && it != end; it.increment(ec))
                if (it->is_regular_file(ec)) ++files;
        const std::string app = d.executable.empty() ? std::string{} : "build/" + d.executable.filename().string();
        d.verification = std::to_string(d.passed) + " tests passed over the merged project, " +
                         (d.sanitized ? "built with AddressSanitizer and UBSan" : "built WITHOUT sanitizers (this compiler has no AddressSanitizer or UBSan runtime)") +
                         (app.empty() || !(req.startProgram || drives(req)) ? "." : "; the program starts.");
        d.runIt = "```sh\ncd " + std::string{WorkflowLayout::productDirName()} + "\ncmake -S . -B build -G Ninja && cmake --build build\n" + (app.empty() ? std::string{"ctest --test-dir build"} : app) + "\n```";
        if (!app.empty())
            d.items.push_back({"app", "native-app", "The program", WorkflowLayout::productRel(app), "file",
                               "cd " + std::string{WorkflowLayout::productDirName()} + " && cmake -S . -B build -G Ninja && cmake --build build && " + app});
        d.items.push_back({"report", "report", "Final report", "report.md", "file", {}});
        d.items.push_back({"source", "source-tree", "Project sources (" + std::to_string(files) + " files)", WorkflowLayout::productRel(), "tree", {}});
    }
};

}  // namespace

std::unique_ptr<IRunner> makeCtestRunner() { return std::make_unique<CtestRunner>(); }

}  // namespace sub0squad
