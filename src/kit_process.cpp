#include "sub0squad/kit_process.hpp"

#include "json_util.hpp"
#include "qt_install.hpp"
#include "sub0canvas/content_id.hpp"
#include "sub0platform/proc.hpp"
#include "sub0platform/process.hpp"
#include "sub0squad/run_store.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <map>
#include <mutex>
#include <optional>
#include <vector>

namespace sub0squad {

namespace fs = std::filesystem;
using std::chrono::milliseconds;
using Clock = std::chrono::steady_clock;

// ---- Deadline -------------------------------------------------------------------------------------------------------------------------

Deadline::Deadline(Clock::duration budget)
{
    // Capped at a year, so adding it to the clock never wraps.
    constexpr Clock::duration kMost = std::chrono::hours(24 * 365);
    at_ = Clock::now() + std::clamp(budget, Clock::duration::zero(), kMost);
}

milliseconds Deadline::left() const
{
    return std::max(milliseconds::zero(), std::chrono::ceil<milliseconds>(at_ - Clock::now()));
}

Deadline Deadline::share(double fraction, milliseconds floor) const
{
    const auto now = Clock::now();
    const auto remaining = std::max(Clock::duration::zero(), at_ - now);
    const auto part = std::chrono::duration_cast<Clock::duration>(remaining * std::clamp(fraction, 0.0, 1.0));
    Deadline child;
    child.at_ = now + std::min(remaining, std::max<Clock::duration>(part, floor));
    return child;
}

bool Deadline::expired() const { return Clock::now() >= at_; }

// ---- the run store ------------------------------------------------------------------------------------------------------------------

struct ScopedRunStore::State
{
    std::unique_ptr<RunStoreWriter> writer;
    fs::path storeDir;
    std::string itemId;
    int attempt = 0;
    int seq = 0;
    bool precheck = false;
};

namespace {
thread_local ScopedRunStore::State* gStore = nullptr;
}

ScopedRunStore::ScopedRunStore(const fs::path& workflowDir, const std::string& itemId, int attempt, bool precheck) : previous_(gStore)
{
    if (workflowDir.empty() || itemId.empty()) return;
    state_ = std::make_unique<State>();
    state_->storeDir = workflowDir / "store";
    const std::string writerName = std::format("gate-{}-a{}", itemId, attempt);
    state_->writer = std::make_unique<RunStoreWriter>(RunStoreWriter::segmentPath(state_->storeDir, writerName),
                                                      workflowDir.filename().string(), writerName);
    state_->itemId = itemId;
    state_->attempt = attempt;
    state_->precheck = precheck;
    gStore = state_.get();
}

ScopedRunStore::~ScopedRunStore() { gStore = previous_; }

namespace {

void record(std::span<const std::string> argv, const fs::path& cwd, ProcResult& r)
{
    if (!gStore) return;
    r.outputId = storeBody(gStore->storeDir, r.output);
    std::string cmdline;
    for (const auto& arg : argv) cmdline += (cmdline.empty() ? "" : " ") + arg;
    const std::string key = std::format("test/{}/a{}/{}-{}", gStore->itemId, gStore->attempt, gStore->precheck ? "pre" : "cmd", ++gStore->seq);
    json::Writer w;
    w.beginObject().kv("item", gStore->itemId).kv("attempt", gStore->attempt).kvBool("precheck", gStore->precheck).key("argv").beginArray();
    for (const auto& arg : argv) w.str(arg);
    w.endArray().kv("cwd", cwd.generic_string()).kv("exitCode", r.exitCode).kvBool("timedOut", r.timedOut)
        .kv("durationMs", static_cast<std::int64_t>(r.took.count())).kv("outputTextId", r.outputId)
        .kv("outputBytes", static_cast<std::int64_t>(r.output.size())).endObject();
    sub0canvas::ItemInput in;
    in.item = {"test", 0, gStore->precheck ? "precheck" : "gate-cmd",
               std::format("{} -> exit {}", argv.empty() ? std::string{"cmd"} : argv.front(), r.exitCode), cmdline, {}, key};
    in.data = w.take();
    (void)gStore->writer->putItem("test", "squad-gate", in);
}

// ---- the process tree ---------------------------------------------------------------------------------------------------------------

/// The head and the tail of a stream, `max` bytes in all: the first errors of a build and the verdict at the end of a test run.
class Capture
{
public:
    explicit Capture(std::size_t max) : headMax_(max / 8), tailMax_(max - max / 8) {}

    void append(std::string_view data)
    {
        const std::size_t toHead = std::min(data.size(), headMax_ - head_.size());
        head_ += data.substr(0, toHead);
        tail_ += data.substr(toHead);
        if (tail_.size() / 2 > tailMax_) trim();  // in large steps, not on every read
    }
    [[nodiscard]] std::string take(bool& truncated)
    {
        trim();
        truncated = dropped_ > 0;
        if (truncated) head_ += std::format("\n... [{} bytes dropped] ...\n", dropped_);
        return head_ + tail_;
    }

private:
    void trim()
    {
        if (tail_.size() <= tailMax_) return;
        dropped_ += tail_.size() - tailMax_;
        tail_.erase(0, tail_.size() - tailMax_);
    }
    std::size_t headMax_, tailMax_, dropped_ = 0;
    std::string head_, tail_;
};

/// End the child's group or job, and every descendant that has left it. The descendants are listed FIRST, while their parents still name them.
void endTree(sub0platform::Child& child)
{
    std::vector<std::pair<sub0platform::ProcessId, std::uint64_t>> found;
    for (const sub0platform::ProcessId id : sub0platform::descendants(child.id()))
        if (const auto start = sub0platform::processStart(id)) found.emplace_back(id, *start);
    (void)child.kill();
    for (const auto& [id, start] : found)
        if (sub0platform::isAlive(id, start)) (void)sub0platform::killProcess(id);  // the start stamp: never a later process with the same id
}

/// Ends the tree when an exception leaves runTree (no memory for the output), so that nothing is left behind.
class TreeGuard
{
public:
    explicit TreeGuard(sub0platform::Child& child) : child_(&child) {}
    TreeGuard(const TreeGuard&) = delete;
    TreeGuard& operator=(const TreeGuard&) = delete;
    ~TreeGuard()
    {
        if (!child_) return;
        endTree(*child_);
        (void)child_->wait(std::chrono::seconds(5));
    }
    void release() { child_ = nullptr; }

private:
    sub0platform::Child* child_;
};

/// How long output may stay open after its program ended, and after the tree was ended, before runTree stops listening.
constexpr milliseconds kDrainGrace{250};
/// One wait on the pipe: how soon an ended program is noticed while something else holds its output.
constexpr milliseconds kPoll{20};

void supervise(sub0platform::Child& child, sub0platform::Pipe& out, const Deadline& deadline, Capture& capture, ProcResult& r)
{
    std::array<char, 1 << 16> buffer;
    bool open = out.isOpen();
    /// Read once, waiting at most `wait`; false when the pipe has ended.
    const auto pump = [&](milliseconds wait) {
        const auto n = out.readSome(buffer.data(), buffer.size(), wait);
        if (!n || (*n && **n == 0)) return false;
        if (*n) capture.append({buffer.data(), **n});
        return true;
    };
    const auto drainFor = [&](milliseconds most) {
        for (const Deadline until{most}; open && !until.expired();) open = pump(std::min(kPoll, until.left()));
    };

    std::optional<sub0platform::ExitStatus> status;
    std::optional<Clock::time_point> endedAt;
    while (!deadline.expired()) {
        if (!status && (status = child.wait(milliseconds::zero()))) endedAt = Clock::now();
        if (status && (!open || Clock::now() - *endedAt >= kDrainGrace)) break;
        const milliseconds wait = std::min(kPoll, deadline.left());
        if (open) open = pump(wait);
        else status = child.wait(wait), endedAt = status ? std::optional{Clock::now()} : std::nullopt;
    }

    if (!status) status = child.wait(milliseconds::zero());  // ended within the budget, seen only now
    if (!status) {
        r.timedOut = true;
        r.killed = true;
        endTree(child);
        status = child.wait(std::chrono::seconds(10));
    } else {
        // It ended by itself (or the deadline passed only while its output was drained). What it left running goes now.
        r.leftovers = child.kill() || open;
        r.exitCode = status->exited() ? status->code : -1;
        r.killed = !status->exited();
    }
    drainFor(kDrainGrace);  // what was still in the pipe
}

}  // namespace

ProcResult runTree(std::span<const std::string> argv, const fs::path& cwd, const Deadline& deadline,
                   std::span<const std::pair<std::string, std::string>> env, std::size_t maxOutput)
{
    ProcResult r;
    const auto began = Clock::now();
    if (deadline.expired()) {
        r.timedOut = true;
        r.output = "not started: no time was left\n";
    } else {
        sub0platform::ProcessSpec spec;
        spec.argv.assign(argv.begin(), argv.end());
        spec.cwd = cwd;
        spec.stdoutTo = sub0platform::Piped{};
        spec.stderrTo = sub0platform::WithStdout{};
        spec.environment.set.assign(env.begin(), env.end());
        spec.newSession = true;
        auto child = sub0platform::spawn(spec);
        if (!child) {
            r.exitCode = 127;  // as a shell reports it
            r.output = child.error().message + "\n";
        } else {
            TreeGuard guard{*child};
            sub0platform::Pipe out = child->takeStdout();
            Capture capture{maxOutput};
            supervise(*child, out, deadline, capture, r);
            r.output = capture.take(r.truncated);
            guard.release();
        }
    }
    r.took = std::chrono::duration_cast<milliseconds>(Clock::now() - began);
    record(argv, cwd, r);
    return r;
}

// ---- host tools ---------------------------------------------------------------------------------------------------------------------

namespace {

struct Tool
{
    std::string_view name, program, variable, hint;
};

constexpr std::array kTools = {
    Tool{"node", "node", {}, "install Node.js"},
    Tool{"chrome", "google-chrome", "SUB0SQUAD_CHROME", "install Chrome or Chromium, or set SUB0SQUAD_CHROME to its program"},
    Tool{"cmake", "cmake", {}, "install CMake"},
    Tool{"ninja", "ninja", {}, "install Ninja"},
    Tool{"cxx", "g++", "CXX", "install a C++ compiler, or set CXX to one"},
    Tool{"qt6", "Qt 6", "SUB0SQUAD_QT", "install Qt 6 with its development files (Debian and Ubuntu: qt6-base-dev), or set SUB0SQUAD_QT to the prefix of one (the directory that holds its lib and include)"},
    Tool{"python3", "python3", {}, "install Python 3"},
    Tool{"blender", "blender", "SUB0SQUAD_BLENDER", "point SUB0SQUAD_BLENDER at an existing Blender executable"},
};

std::string variable(const std::string& name) { return sub0platform::getEnvironment(name).value_or(std::string{}); }

/// The list, and its order, of tests/helpers/browser.mjs `findChrome`: what exists is what that helper will start.
std::optional<fs::path> findChrome(const std::string& chosen)
{
    std::vector<fs::path> candidates;
    if (!chosen.empty()) candidates.emplace_back(chosen);
    if (const std::string programFiles = variable("ProgramFiles"); !programFiles.empty())
        candidates.push_back(fs::path{programFiles} / "Google/Chrome/Application/chrome.exe");
    for (const char* path : {"/usr/bin/google-chrome", "/usr/bin/chromium", "/usr/bin/chromium-browser", "/snap/bin/chromium",
                             "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"})
        candidates.emplace_back(path);
    std::error_code ec;
    for (const fs::path& path : candidates)
        if (fs::exists(path, ec)) return path;
    return std::nullopt;
}

Diagnostic finding(FailureClass cls, std::string message, std::string_view hint)
{
    Diagnostic d;
    d.cls = cls;
    d.message = std::move(message);
    d.hint = hint;
    return d;
}

/// `program` as a path when it names one, else as PATH finds it.
std::optional<fs::path> findProgram(const std::string& program)
{
    if (program.find_first_of("/\\") != std::string::npos) {
        if (sub0platform::isExecutable(program)) return fs::path{program};
        return std::nullopt;
    }
    const fs::path found = sub0platform::findOnPath(program);
    if (found.empty()) return std::nullopt;
    return found;
}

}  // namespace

std::expected<fs::path, Diagnostic> hostTool(std::string_view tool)
{
    const auto known = std::ranges::find(kTools, tool, &Tool::name);
    if (known == kTools.end())
        return std::unexpected(finding(FailureClass::harnessDefect, std::format("no host tool is called '{}'", tool), {}));

    const std::string chosen = known->variable.empty() ? std::string{} : variable(std::string{known->variable});
    static std::mutex mutex;
    static std::map<std::string, fs::path> found;  // only what was found: a tool installed meanwhile is seen at the next look
    const std::string key = std::format("{}\n{}\n{}", tool, chosen, variable("PATH"));
    const std::scoped_lock lock{mutex};
    if (const auto it = found.find(key); it != found.end()) return it->second;

    const std::string program = chosen.empty() ? std::string{known->program} : chosen;
    const auto look = [&]() -> std::optional<fs::path> {
        if (tool == "chrome") return findChrome(chosen);
        if (tool != "qt6") return findProgram(program);
        const auto qt = findQt(chosen);
        return qt ? std::optional{qt->config} : std::nullopt;
    };
    const std::optional<fs::path> at = look();
    if (at) return found.emplace(key, *at).first->second;
    const std::string what = tool == "chrome" ? std::string{"no Chrome or Chromium was found"}
                             : tool == "qt6"  ? (chosen.empty() ? std::string{"no Qt 6 was found"} : std::format("SUB0SQUAD_QT names {}, which holds no Qt 6 (lib/cmake/Qt6/Qt6Config.cmake)", chosen))
                                              : std::format("{} is not on PATH", program);
    return std::unexpected(finding(FailureClass::toolMissing, what, known->hint));
}

std::string endedHow(const ProcResult& proc)
{
    if (proc.killed) return "crashed (a signal ended it)";   // there is no exit code of its own to give
    return std::format("{} (exit code {})", proc.exitCode >= 128 ? "crashed" : "ended", proc.exitCode);
}

}  // namespace sub0squad
