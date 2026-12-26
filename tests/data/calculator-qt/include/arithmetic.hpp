#pragma once
#include <optional>
#include <string>

namespace arithmetic {

enum class Operation { add, subtract, multiply, divide };

/// `a` and `b` under `operation`; nothing when the divisor is zero.
std::optional<double> calculate(double a, Operation operation, double b);

/// The number as a person writes it: up to twelve digits, no trailing zeros.
std::string written(double value);

}  // namespace arithmetic
