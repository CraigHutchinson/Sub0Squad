#include "arithmetic.hpp"

#include <cstdio>

namespace arithmetic {

std::optional<double> calculate(double a, Operation operation, double b)
{
    switch (operation) {
    case Operation::add: return a + b;
    case Operation::subtract: return a - b;
    case Operation::multiply: return a * b;
    case Operation::divide: break;
    }
    if (b == 0) return std::nullopt;
    return a / b;
}

std::string written(double value)
{
    char text[40];
    std::snprintf(text, sizeof text, "%.12g", value == 0 ? 0.0 : value);
    return text;
}

}  // namespace arithmetic
