#pragma once
#include <string>

namespace calc {

/// Evaluate an arithmetic expression. `degrees` makes sin, cos and tan take degrees and asin, acos and atan return degrees.
/// Throws std::runtime_error with a clear message for any invalid input.
double evaluate(const std::string& expr, bool degrees = false);

}  // namespace calc
