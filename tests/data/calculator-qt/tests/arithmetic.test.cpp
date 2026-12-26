#include "arithmetic.hpp"
#include "helpers/check.hpp"

using arithmetic::Operation;

TEST(divides) { CHECK_EQ(arithmetic::calculate(7, Operation::divide, 2).value(), 3.5); }
TEST(no_division_by_zero) { CHECK(!arithmetic::calculate(7, Operation::divide, 0)); }
