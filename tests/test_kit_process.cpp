// The one way a gate starts a program (docs/architecture/kit-core.md, R1): a deadline ends the whole process tree, a grandchild that ignores stop
// requests and holds the output pipe included, and nothing a program leaves behind survives its run. Also the time budget, the output cap, the run
// store record, the host tool table, and the web kit's own helpers under node: the browser's profile and infrastructure message, and the network guard.
// argv[1] is kit_process_child, which plays the programs; this test signals nothing but what it started itself.
#include "check.hpp"
#include "sub0platform/proc.hpp"
#include "sub0squad/kit.hpp"
#include "sub0squad/kit_process.hpp"
#include "sub0squad/run_store.hpp"

#include <algorithm>
#include <format>
#include <optional>
#include <sstream>

using namespace sub0squad;
using namespace std::chrono_literals;
namespace fs = std::filesystem;
using std::chrono::milliseconds;
using Clock = std::chrono::steady_clock;

namespace {

std::string gChild;

std::vector<std::string> child(const std::string& mode, const std::string& value) { return {gChild, mode, value}; }

/// A process as its own record names it: the id and the start stamp, so a reused id is never taken for it.
struct Recorded
{
    sub0platform::ProcessId id = 0;
    std::uint64_t start = 0;
};

std::optional<Recorded> recorded(const fs::path& file)
{
    std::istringstream in(sub0platform::readFileText(file));
    Recorded r;
    if (!(in >> r.id >> r.start) || r.id <= 0 || r.start == 0) return std::nullopt;
    return r;
}

/// The recorded process is gone (an ending one is given a moment). One that survives is a failure, and is ended here: this test started it.
void checkGone(const fs::path& file)
{
    const auto r = recorded(file);
    CHECK(r.has_value());   // it did start: otherwise this proves nothing
    if (!r) return;
    for (const auto until = Clock::now() + 5s; Clock::now() < until && sub0platform::isAlive(r->id, r->start);) std::this_thread::sleep_for(10ms);
    const bool alive = sub0platform::isAlive(r->id, r->start);
    CHECK(!alive);
    if (alive) (void)sub0platform::killProcess(r->id);
}

void checkDeadline()
{
    CHECK_EQ(Deadline{-5s}.left(), milliseconds(0));
    CHECK(Deadline{0s}.expired());
    const Deadline whole{10s};
    CHECK(!whole.expired());
    CHECK(whole.left() <= 10s && whole.left() > 9s);
    CHECK(whole.share(0.5, 0ms).left() <= 5s);
    CHECK(whole.share(0.5, 0ms).left() > 4s);
    CHECK(whole.share(0.0, 2s).left() > 1s);             // the floor
    CHECK(whole.share(0.0, 2s).left() <= 2s);
    CHECK(whole.share(0.1, 60s).left() <= whole.left() + 1ms);   // a floor never extends
    CHECK(whole.share(7.0, 0ms).left() <= 10s);
    CHECK(Deadline{0s}.share(1.0, 5s).expired());
    CHECK(Deadline{std::chrono::steady_clock::duration::max()}.left() > 24h);
}

void checkPlain(const fs::path& dir)
{
    const auto ok = runTree(child("exit", "0"), dir, Deadline{30s});
    CHECK_EQ(ok.exitCode, 0);
    CHECK(!ok.timedOut && !ok.killed && !ok.leftovers && !ok.truncated);
    {   // how a program ended is said as seen: only a signal, or a code one gives, is a crash
        ProcResult ended;
        ended.exitCode = 3;
        CHECK_EQ(endedHow(ended), std::string{"ended (exit code 3)"});
        ended.exitCode = 139;
        CHECK_EQ(endedHow(ended), std::string{"crashed (exit code 139)"});
        ended.killed = true;
        CHECK_EQ(endedHow(ended), std::string{"crashed (a signal ended it)"});
    }
    CHECK_EQ(ok.output, std::string{"leaving with 0\n"});
    CHECK(ok.outputId.empty());
    CHECK_EQ(runTree(child("exit", "7"), dir, Deadline{30s}).exitCode, 7);

    const std::pair<std::string, std::string> env[] = {{"S0Q_TEST_VALUE", "a b\"c"}};
    const auto shown = runTree(child("show", "S0Q_TEST_VALUE"), dir, Deadline{30s}, env);
    CHECK_EQ(shown.output, std::format("S0Q_TEST_VALUE=a b\"c\ncwd={}\n", dir.filename().string()));

    const auto absent = runTree(std::vector<std::string>{(dir / "no-such-program").string()}, dir, Deadline{30s});
    CHECK_EQ(absent.exitCode, 127);
    CHECK(!absent.output.empty() && !absent.timedOut);

    const auto late = runTree(child("exit", "0"), dir, Deadline{0s});
    CHECK(late.timedOut);
    CHECK_EQ(late.exitCode, -1);

    // The cap keeps the start and the end.
    const auto big = runTree(child("spew", "3000000"), dir, Deadline{60s}, {}, 64 * 1024);
    CHECK_EQ(big.exitCode, 0);
    CHECK(big.truncated);
    CHECK(big.output.size() <= 64 * 1024 + 100);
    CHECK(big.output.starts_with("HEAD\n"));
    CHECK(big.output.ends_with("TAIL\n"));
    CHECK(big.output.contains("bytes dropped"));
    const auto whole = runTree(child("spew", "3000000"), dir, Deadline{60s});
    CHECK(!whole.truncated);
    CHECK(whole.output.size() > 3'000'000);
}

/// The deadline ends a parent and the grandchild that ignores stop requests and holds the pipe, and the call returns soon after.
void checkTimeout(const fs::path& dir, const std::string& mode)
{
    const fs::path pid = dir / (mode + ".pid");
    const auto began = Clock::now();
    const auto r = runTree(child(mode, pid.string()), dir, Deadline{4s});
    const auto took = Clock::now() - began;
    CHECK(r.timedOut);
    CHECK(r.killed);
    CHECK_EQ(r.exitCode, -1);
    CHECK(r.output.contains("parent ready") && r.output.contains("grandchild ready"));   // what was written before the end is kept
    CHECK(took >= 4s);
    CHECK(took < 20s);
    checkGone(pid);
}

/// A program that exits and leaves a process behind: the run is not a timeout, ends at once, and the process is gone.
void checkLeftovers(const fs::path& dir, const std::string& mode)
{
    const fs::path pid = dir / (mode + ".pid");
    const auto began = Clock::now();
    const auto r = runTree(child(mode, pid.string()), dir, Deadline{45s});
    CHECK_EQ(r.exitCode, 0);
    CHECK(!r.timedOut && !r.killed);
    CHECK(r.leftovers);
    CHECK(r.output.contains("parent ready"));
    CHECK(Clock::now() - began < 20s);
    checkGone(pid);
}

/// A deadline in whole seconds ends the tree too.
void checkShortDeadline(const fs::path& dir)
{
    const fs::path pid = dir / "short.pid";
    const auto r = runTree(child("hang", pid.string()), dir, Deadline{3s});
    CHECK(r.timedOut);
    CHECK_EQ(r.exitCode, -1);
    checkGone(pid);
}

void checkRunStore(const fs::path& dir)
{
    const fs::path workflow = dir / "w-000001";
    fs::create_directories(workflow);
    ProcResult first, second, outside;
    {
        const ScopedRunStore gate{workflow, "item-a", 2, false};
        first = runTree(child("exit", "0"), dir, Deadline{30s});
        {
            const ScopedRunStore pre{workflow, "item-b", 1, true};
            second = runTree(child("exit", "3"), dir, Deadline{30s});
        }
        CHECK(!runTree(child("exit", "0"), dir, Deadline{30s}).outputId.empty());   // the outer one records again
    }
    outside = runTree(child("exit", "0"), dir, Deadline{30s});
    CHECK(!first.outputId.empty() && !second.outputId.empty() && outside.outputId.empty());
    CHECK(fs::exists(workflow / "store"));
}

void checkHostTools(const fs::path& dir)
{
    const auto unknown = hostTool("fortran");
    CHECK(!unknown.has_value() && unknown.error().cls == FailureClass::harnessDefect);

    const auto saved = sub0platform::getEnvironment("PATH").value_or("");
    const auto cxx = sub0platform::getEnvironment("CXX");
    const auto chrome = sub0platform::getEnvironment("SUB0SQUAD_CHROME");
    const fs::path empty = dir / "empty-path";
    fs::create_directories(empty);
    const auto before = hostTool("cmake");
    sub0platform::setEnvironment("PATH", empty.string());
    sub0platform::unsetEnvironment("CXX");
    for (const char* tool : {"node", "cmake", "ninja", "cxx", "python3"}) {
        const auto missing = hostTool(tool);
        CHECK(!missing.has_value());   // cmake too, although it was found a moment ago: PATH changed
        if (missing) continue;
        CHECK(missing.error().cls == FailureClass::toolMissing);
        CHECK(!missing.error().message.empty() && !missing.error().hint.empty());
    }
    sub0platform::setEnvironment("CXX", (dir / "no-compiler").string());
    const auto noCompiler = hostTool("cxx");
    CHECK(!noCompiler.has_value() && noCompiler.error().message.contains("no-compiler"));
    sub0platform::setEnvironment("CXX", gChild);   // any program that can be run serves as the name CXX gives
    const auto named = hostTool("cxx");
    CHECK(named.has_value() && *named == fs::path{gChild});
    sub0platform::setEnvironment("SUB0SQUAD_CHROME", gChild);
    const auto chosen = hostTool("chrome");
    CHECK(chosen.has_value() && *chosen == fs::path{gChild});

    sub0platform::setEnvironment("PATH", saved);
    if (cxx) sub0platform::setEnvironment("CXX", *cxx);
    else sub0platform::unsetEnvironment("CXX");
    if (chrome) sub0platform::setEnvironment("SUB0SQUAD_CHROME", *chrome);
    else sub0platform::unsetEnvironment("SUB0SQUAD_CHROME");
    CHECK_EQ(hostTool("cmake").has_value(), before.has_value());
}

/// A workspace holding the web kit's own files.
fs::path webWorkspace(const fs::path& dir)
{
    const fs::path ws = dir / "web";
    for (const KitFile& f : builtinKit("web/app@1").files) CHECK(sub0platform::writeFile(ws / f.path, f.content).has_value());
    return ws;
}

ProcResult node(const fs::path& node, const fs::path& ws, const std::string& name, const std::string& source, Deadline deadline,
                std::vector<std::string> before = {}, std::span<const std::pair<std::string, std::string>> env = {})
{
    CHECK(sub0platform::writeFile(ws / name, source).has_value());
    std::vector<std::string> argv{node.string()};
    argv.insert(argv.end(), before.begin(), before.end());
    argv.push_back(name);
    return runTree(argv, ws, deadline, env);
}

/// Every host but this machine is refused before anything is sent. The names are ones that lead nowhere (RFC 5737, RFC 2606) should the guard fail.
void checkNetGuard(const fs::path& program, const fs::path& ws)
{
    const auto r = node(program, ws, "guard.mjs", R"JS(
import net from 'node:net';
import dns, { lookup } from 'node:dns';
import dgram from 'node:dgram';
import http from 'node:http';
import https from 'node:https';
import http2 from 'node:http2';
import { promisify } from 'node:util';
const why = (e) => String(e?.cause?.message ?? e?.message ?? e);
const say = (name, value) => console.log(name + ': ' + value);
const failed = (name, start) => new Promise((done) => {
  try { start((e) => { say(name, e ? why(e) : 'reached'); done(); }); } catch (e) { say(name, why(e)); done(); }
});
await failed('tcp', (cb) => net.connect(80, '192.0.2.1').on('error', cb).on('connect', () => cb()));
await failed('tcp-options', (cb) => new net.Socket().on('error', cb).connect({ host: 'example.invalid', port: 80 }, () => cb()));
await failed('http', (cb) => http.get('http://192.0.2.1/', () => cb()).on('error', cb));
await failed('https', (cb) => https.get('https://example.invalid/', () => cb()).on('error', cb));
await failed('fetch', (cb) => fetch('http://192.0.2.1/').then(() => cb(), cb));
await failed('dns', (cb) => dns.lookup('example.invalid', cb));
await failed('dns-named', (cb) => lookup('example.invalid', { all: true }, cb));
await failed('dns-promise', (cb) => dns.promises.lookup('example.invalid').then(() => cb(), cb));
const udp = dgram.createSocket('udp4');
await failed('udp', (cb) => udp.send('x', 9, '192.0.2.1', cb));
await failed('udp-connect', (cb) => udp.connect(9, '192.0.2.1', cb));
udp.close();
await failed('http2', (cb) => { http2.connect('http://192.0.2.1'); cb(); });
const server = http.createServer((q, s) => s.end('ok'));
await new Promise((r) => server.listen(0, '127.0.0.1', r));
const port = server.address().port;
for (const host of ['127.0.0.1', 'localhost'])
  say('local ' + host, await fetch(`http://${host}:${port}/`).then((r) => r.text(), why));
server.close();
say('promisified', (await promisify(dns.lookup)('localhost')).family > 0 ? 'ok' : 'no family');
const any = net.createServer();
await new Promise((r) => any.listen(0, '0.0.0.0', r));
say('listen', 'ok');
any.close();
)JS", Deadline{60s}, {"--import", "./tests/helpers/net-guard.mjs"});
    CHECK_EQ(r.exitCode, 0);
    CHECK(!r.timedOut);
    for (const auto& [name, host] : std::initializer_list<std::pair<const char*, const char*>>{
             {"tcp", "192.0.2.1"}, {"tcp-options", "example.invalid"}, {"http", "192.0.2.1"}, {"https", "example.invalid"}, {"fetch", "192.0.2.1"},
             {"dns", "example.invalid"}, {"dns-named", "example.invalid"}, {"dns-promise", "example.invalid"}, {"udp", "192.0.2.1"},
             {"udp-connect", "192.0.2.1"}, {"http2", "192.0.2.1"}}) {
        const bool refused = r.output.contains(std::format("{}: S0Q-NET: {} is outside this machine\n", name, host));
        if (!refused) std::fprintf(stderr, "not refused: %s\n%s\n", name, r.output.c_str());
        CHECK(refused);
    }
    for (const char* line : {"local 127.0.0.1: ok\n", "local localhost: ok\n", "listen: ok\n", "promisified: ok\n"}) CHECK(r.output.contains(line));
}

/// The processes whose command line names `text`: the browser and its helpers, whose profile is under this test's own directory.
std::vector<sub0platform::ProcessId> naming(const std::string& text)
{
    std::vector<sub0platform::ProcessId> found;
    for (const sub0platform::ProcessId id : sub0platform::allProcesses()) {
        const auto args = sub0platform::commandLine(id);
        if (args && std::ranges::any_of(*args, [&](const std::string& a) { return a.contains(text); })) found.push_back(id);
    }
    return found;
}

/// The browser helper: a browser that cannot start is an infrastructure fault; its profile is under S0Q_SCRATCH; a deadline ends the browser too.
void checkBrowser(const fs::path& program, const fs::path& ws)
{
    CHECK(builtinKit("web/app@1").file("tests/helpers/browser.mjs")->content.contains("S0Q-INFRA: ' + what"));
    const fs::path scratch = ws / ".s0q";
    const std::pair<std::string, std::string> toScratch[] = {{"S0Q_SCRATCH", scratch.string()}};
    const std::string open = R"JS(
import { openPage } from './tests/helpers/browser.mjs';
import { readdirSync } from 'node:fs';
const count = () => readdirSync(process.env.S0Q_SCRATCH).filter((n) => n.startsWith('s0q-browser-')).length;
try {
  const page = await openPage({ html: '<p>hi</p>' });
  console.log('open profiles: ' + count());
  if (process.argv[2] === 'hang') setInterval(() => {}, 1000);
  else { await page.close(); console.log('closed profiles: ' + count()); }
} catch (e) { console.log(e.message); }
)JS";
    CHECK(sub0platform::writeFile(ws / "not-a-browser", "not a program\n").has_value());
    const std::pair<std::string, std::string> broken[] = {{"S0Q_SCRATCH", scratch.string()}, {"SUB0SQUAD_CHROME", (ws / "not-a-browser").string()}};
    const auto bad = node(program, ws, "open.mjs", open, Deadline{60s}, {}, broken);
    CHECK(!bad.timedOut);
    const bool said = bad.output.starts_with("S0Q-INFRA: Chrome did not start: ");
    if (!said) std::fprintf(stderr, "%s\n", bad.output.c_str());
    CHECK(said);
    CHECK(fs::exists(scratch) && fs::is_empty(scratch));

    if (!hostTool("chrome")) { std::printf("no Chrome: the browser itself is not checked\n"); return; }
    const auto ran = node(program, ws, "open.mjs", open, Deadline{60s}, {}, toScratch);
    // The browser outlives its pages (the next one of the process reuses it): the profile stays past close() and is gone when the process is.
    const bool used = ran.output.contains("open profiles: 1\n") && ran.output.contains("closed profiles: 1\n");
    if (!used) std::fprintf(stderr, "%s\n", ran.output.c_str());
    CHECK(used);
    CHECK(!ran.timedOut);
    CHECK(fs::exists(scratch) && fs::is_empty(scratch));
    CHECK(naming(scratch.string()).empty());

    CHECK(sub0platform::writeFile(ws / "open.mjs", open).has_value());
    const std::vector<std::string> hang{program.string(), "open.mjs", "hang"};
    const auto ended = runTree(hang, ws, Deadline{10s}, toScratch);
    CHECK(ended.timedOut);
    CHECK(ended.output.contains("open profiles: 1\n"));
    std::vector<sub0platform::ProcessId> left = naming(scratch.string());
    for (const auto until = Clock::now() + 10s; !left.empty() && Clock::now() < until; left = naming(scratch.string())) std::this_thread::sleep_for(100ms);
    CHECK(left.empty());
    for (const auto id : left) {   // ours: their command line names this test's directory
        std::fprintf(stderr, "a browser process survived: %lld\n", static_cast<long long>(id));
        (void)sub0platform::killProcess(id);
    }
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc < 2 || !fs::is_regular_file(argv[1])) {
        std::fprintf(stderr, "usage: test_kit_process <kit_process_child>\n");
        return 2;
    }
    gChild = fs::absolute(argv[1]).string();
    const fs::path dir = makeTempDir("kit-process");

    checkDeadline();
    checkPlain(dir);
    checkTimeout(dir, "hang");
    checkTimeout(dir, "detached-hang");
    checkLeftovers(dir, "leave");
    checkLeftovers(dir, "leave-quiet");
    checkShortDeadline(dir);
    checkRunStore(dir);
    checkHostTools(dir);
    if (const auto program = hostTool("node")) {
        const fs::path ws = webWorkspace(dir);
        checkNetGuard(*program, ws);
        checkBrowser(*program, ws);
    } else {
        std::printf("no node: the web kit's helpers are not checked\n");
    }

    removeTree(dir);
    return finish();
}
