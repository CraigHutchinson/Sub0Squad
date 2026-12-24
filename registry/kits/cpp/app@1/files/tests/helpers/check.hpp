#pragma once
// A tiny test framework. TEST(name) { ... } registers a case; CHECK, CHECK_EQ, CHECK_NEAR and CHECK_THROWS fail it with each side's own text and value (CHECK_NEAR(a, b, tol) reads `a is X but b is Y`: no side is 'expected', so the order does not mislead).
// The runner (tests/helpers/main.cpp) prints a TAP report and exits non-zero when a case fails.
#include <cmath>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace check::detail {   // what the macros below use; a test calls the macros

struct Case { std::string name; std::function<void()> fn; };
inline std::vector<Case>& registry() { static std::vector<Case> r; return r; }
struct Registrar { Registrar(const char* n, std::function<void()> f) { registry().push_back({n, std::move(f)}); } };

struct Failure { std::string message, expected, actual, file; int line; };

template <class T> std::string show(const T& v) { std::ostringstream o; o << v; return o.str(); }

}  // namespace check::detail

#define TEST(name) static void name(); static check::detail::Registrar registrar_##name(#name, name); static void name()
#define CHECK(cond) do { if (!(cond)) throw check::detail::Failure{"CHECK failed: " #cond, "", "", __FILE__, __LINE__}; } while (0)
#define CHECK_EQ(a, b) do { const auto va_ = (a); const auto vb_ = (b); if (!(va_ == vb_)) throw check::detail::Failure{"CHECK_EQ failed: " #a " is " + check::detail::show(va_) + " but " #b " is " + check::detail::show(vb_), "", "", __FILE__, __LINE__}; } while (0)
#define CHECK_NEAR(a, b, tol) do { const double va_ = (a); const double vb_ = (b); if (!(std::fabs(va_ - vb_) <= (tol))) throw check::detail::Failure{"CHECK_NEAR failed: " #a " is " + check::detail::show(va_) + " but " #b " is " + check::detail::show(vb_), "", "", __FILE__, __LINE__}; } while (0)
#define CHECK_THROWS(expr) do { bool threw_ = false; try { (void)(expr); } catch (const std::exception&) { threw_ = true; } if (!threw_) throw check::detail::Failure{"CHECK_THROWS failed: " #expr " did not throw", "", "", __FILE__, __LINE__}; } while (0)
