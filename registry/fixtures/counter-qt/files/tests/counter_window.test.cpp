#include "counter_window.hpp"
#include "helpers/check.hpp"
#include "helpers/window.hpp"

// intent: new covers: a1
TEST(starts_at_zero) { CounterWindow w; window::show(w); CHECK_EQ(window::text("count"), "0"); }
// intent: new covers: a1
TEST(add_counts_each_click)
{
    CounterWindow w;
    window::show(w);
    window::click("add");
    window::click("add");
    CHECK_EQ(window::text("count"), "2");
}
// intent: new covers: a2
TEST(plus_counts_whatever_has_the_focus)
{
    CounterWindow w;
    window::show(w);
    window::click("reset");
    window::press("+");
    CHECK_EQ(window::text("count"), "1");
}
// intent: new covers: a1
TEST(reset_goes_back_to_zero)
{
    CounterWindow w;
    window::show(w);
    window::click("add");
    window::click("reset");
    CHECK_EQ(window::text("count"), "0");
}
