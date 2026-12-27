#pragma once
// Runs the project's program and returns what it printed. ONE string is ONE argument, as given (app::run("sample label") gives the program the single argument
// `sample label`), except that a string starting with '-' is a command line of options written as in a shell: app::run("--degrees \"sin(90)\"");
// or SEVERAL strings, one per argument, passed exactly as given: app::run("--name", "sample label"). No string: the program with no arguments. The program's path is supplied by the build; do not use APP_PATH yourself.
#include <cstdio>
#include <string>
#include <utility>
#if !defined(_WIN32)
#include <sys/wait.h>
#endif

namespace app {

struct Result { std::string output; int code; };  // stdout and stderr together; the exit code (0 = success)

namespace detail {   // what run uses; a test calls run

#if defined(_WIN32)
inline Result runLine(const std::string& line)
{
    // cmd.exe /c strips the outer pair of quotes, so the whole line gets one more pair; the program's path is quoted for spaces.
    const std::string cmd = "\"\"" + std::string(APP_PATH) + "\" " + line + " 2>&1\"";
    Result r{"", -1};
    if (FILE* p = _popen(cmd.c_str(), "r")) {   // text mode: the program's CR LF lines read as LF, as on POSIX
        char buf[256];
        while (std::fgets(buf, sizeof buf, p)) r.output += buf;
        r.code = _pclose(p);
    }
    return r;
}

inline std::string quoted(const std::string& arg)
{
    std::string q = "\"";
    for (const char c : arg) { if (c == '"') q += "\\\""; else q += c; }
    return q + "\"";
}
#else
inline Result runLine(const std::string& line)
{
    const std::string cmd = std::string(APP_PATH) + " " + line + " 2>&1";
    Result r{"", -1};
    if (FILE* p = popen(cmd.c_str(), "r")) {
        char buf[256];
        while (std::fgets(buf, sizeof buf, p)) r.output += buf;
        const int st = pclose(p);
        r.code = st == -1 ? -1 : WIFEXITED(st) ? WEXITSTATUS(st) : WIFSIGNALED(st) ? 128 + WTERMSIG(st) : -1;
    }
    return r;
}

inline std::string quoted(const std::string& arg)
{
    std::string q = "'";
    for (const char c : arg) { if (c == '\'') q += "'\\''"; else q += c; }
    return q + "'";
}
#endif

}  // namespace detail

inline Result run(const std::string& args) { return !args.empty() && args[0] == '-' ? detail::runLine(args) : detail::runLine(detail::quoted(args)); }
inline Result run() { return detail::runLine(""); }   // the program with no arguments (a test of its usage message is natural; the first full runs wrote app::run() and could not compile)

template <class... More>
Result run(const std::string& first, const std::string& second, const More&... more)
{
    std::string line = detail::quoted(first) + " " + detail::quoted(second);
    ((line += " " + detail::quoted(std::string(more))), ...);
    return detail::runLine(line);
}

}  // namespace app
