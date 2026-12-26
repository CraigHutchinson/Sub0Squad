// The runner of every test executable: it runs each TEST case once and prints a TAP report; it exits non-zero when a case fails.
#include "helpers/check.hpp"
#if __has_include("helpers/toolkit.hpp")
#include "helpers/toolkit.hpp"   // a kit whose tests need something alive while they run (an application object) ships it as check::detail::Toolkit
#else
namespace check::detail { struct Toolkit { Toolkit(int&, char**) {} }; }
#endif

#include <cstdio>
#include <exception>
#include <string>

// A TAP value must stay on one line: a multi-line string is shown with its newlines escaped.
static std::string one(const std::string& s)
{
    std::string r;
    for (const char c : s) { if (c == '\n') r += "\\n"; else r += c; }
    return r;
}

int main(int argc, char** argv)
{
    [[maybe_unused]] const check::detail::Toolkit toolkit{argc, argv};
    int pass = 0, fail = 0, n = 0;
    std::printf("TAP version 13\n");
    for (const auto& c : check::detail::registry()) {
        ++n;
        try {
            c.fn();
            ++pass;
            std::printf("ok %d - %s\n", n, c.name.c_str());
        } catch (const check::detail::Failure& f) {
            ++fail;
            std::printf("not ok %d - %s\n  ---\n  error: %s\n  location: '%s:%d'\n  ...\n", n, c.name.c_str(), one(f.message).c_str(), f.file.c_str(), f.line);
        } catch (const std::exception& e) {
            ++fail;
            std::printf("not ok %d - %s\n  ---\n  error: unexpected exception: %s\n  ...\n", n, c.name.c_str(), e.what());
        } catch (...) {
            ++fail;
            std::printf("not ok %d - %s\n  ---\n  error: unexpected exception of unknown type\n  ...\n", n, c.name.c_str());
        }
    }
    std::printf("1..%d\n# tests %d\n# pass %d\n# fail %d\n", n, n, pass, fail);
    return fail == 0 ? 0 : 1;
}
