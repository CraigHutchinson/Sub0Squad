#include "hello/hello.hpp"
#include "helpers/check.hpp"

#include <string>

// intent: new covers: a1
TEST(line_is_the_greeting_and_a_newline) { CHECK_EQ(hello::line(), std::string("Hello, world!\n")); }
// intent: new
TEST(line_is_fourteen_characters_long) { CHECK_EQ(hello::line().size(), static_cast<std::size_t>(14)); }
// intent: new
TEST(line_ends_with_a_newline) { const std::string text = hello::line(); CHECK(!text.empty() && text.back() == '\n'); }
