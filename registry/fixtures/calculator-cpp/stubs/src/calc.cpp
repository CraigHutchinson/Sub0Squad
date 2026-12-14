#include "calc/calc.hpp"

#include <limits>

namespace calc {

// A stub must not throw: a test that expects an exception would pass against it for free (the tester gate needs most tests to FAIL on the stub).
double evaluate(const std::string&, bool)
{
    return std::numeric_limits<double>::quiet_NaN();
}

}  // namespace calc
