// The programs test_kit_process runs under runTree: a parent that starts a grandchild in the ways a test suite can leave one behind, and a few plain
// ones. A separate program, so that no test ever starts itself. Every mode ends by itself, so a failing test leaves nothing for long.
//   exit N                  write a line, exit N
//   show NAME               write the variable NAME and the working directory
//   spew N                  write HEAD, N bytes, TAIL
//   stubborn FILE           record itself in FILE, ignore stop requests, hold the output, wait
//   hang FILE               start a stubborn grandchild, then wait (the deadline must end both)
//   detached-hang FILE      the same, with the grandchild in a session of its own
//   leave FILE              start a stubborn grandchild that keeps the output, exit 0 at once
//   leave-quiet FILE        the same, the grandchild's output to the null device
#include "sub0platform/file.hpp"
#include "sub0platform/proc.hpp"
#include "sub0platform/process.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <print>
#include <string>
#include <thread>

namespace {

/// Far longer than any deadline the test gives, short enough that a leak is gone soon.
constexpr auto kLife = std::chrono::seconds(60);

void say(const std::string& line)
{
    std::println("{}", line);
    std::fflush(stdout);
}

/// Start `program stubborn file` and wait until it has recorded itself.
bool startGrandchild(const std::string& program, const std::string& file, bool quiet, bool ownSession)
{
    sub0platform::ProcessSpec spec;
    spec.argv = {program, "stubborn", file};
    if (quiet) {
        spec.stdoutTo = sub0platform::NullDevice{};
        spec.stderrTo = sub0platform::NullDevice{};
    } else {
        spec.stdoutTo = sub0platform::Inherit{};
        spec.stderrTo = sub0platform::Inherit{};
    }
    spec.newSession = ownSession;
    if (!sub0platform::spawn(spec)) return false;
    for (int i = 0; i < 1000 && !std::filesystem::exists(file); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    return std::filesystem::exists(file);
}

}  // namespace

int main(int argc, char** argv)
{
    sub0platform::useBinaryStandardStreams();
    if (argc < 3) return 64;
    const std::string mode = argv[1], value = argv[2];
    if (mode == "exit") {
        say("leaving with " + value);
        return std::atoi(value.c_str());
    }
    if (mode == "show") {
        say(std::format("{}={}", value, sub0platform::getEnvironment(value).value_or("<unset>")));
        say("cwd=" + std::filesystem::current_path().filename().string());
        return 0;
    }
    if (mode == "spew") {
        say("HEAD");
        const std::string block(1024, 'x');
        for (long long left = std::atoll(value.c_str()); left > 0; left -= static_cast<long long>(block.size())) std::fputs(block.c_str(), stdout);
        say("\nTAIL");
        return 0;
    }
    if (mode == "stubborn") {
        sub0platform::ignoreStopRequests();
        const auto id = sub0platform::currentProcess();
        say("grandchild ready");
        if (!sub0platform::writeFileAtomic(value, std::format("{} {}\n", id, sub0platform::processStart(id).value_or(0)), false)) return 1;
        std::this_thread::sleep_for(kLife);
        return 0;
    }
    const bool hang = mode == "hang" || mode == "detached-hang";
    if (!hang && mode != "leave" && mode != "leave-quiet") return 64;
    if (!startGrandchild(argv[0], value, mode == "leave-quiet", mode == "detached-hang")) return 70;
    say("parent ready");
    if (hang) std::this_thread::sleep_for(kLife);
    return 0;
}
