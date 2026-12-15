#include "hello/hello.hpp"
#include "helpers/check.hpp"

#include <string>

// intent: new covers: a1
TEST(greeting_is_hello_world) { CHECK_EQ(hello::greeting(), std::string("Hello, world!")); }
// intent: new
TEST(greeting_is_thirteen_characters_long) { CHECK_EQ(hello::greeting().size(), static_cast<std::size_t>(13)); }
// intent: new
TEST(greeting_starts_with_hello) { CHECK(hello::greeting().rfind("Hello", 0) == 0); }
