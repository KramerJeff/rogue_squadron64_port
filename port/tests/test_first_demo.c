#include <stdio.h>

#include "../src/first_demo.h"

#include "rs64_test.h"

TEST(first_demo_option) {
    check(rs64_first_demo(0) == 0, "no option keeps the game's demo");
    check(rs64_first_demo(3) == 3, "no option keeps any demo");
    check(!rs64_first_demo_parse("6"), "6 rejected");
    check(!rs64_first_demo_parse("-1"), "negative rejected");
    check(!rs64_first_demo_parse("x"), "non-number rejected");
    check(!rs64_first_demo_parse(""), "empty rejected");
    check(!rs64_first_demo_parse("2x"), "trailing text rejected");
    check(rs64_first_demo(1) == 1, "rejected option changes nothing");
    check(rs64_first_demo_parse("5"), "5 parses");
    check(rs64_first_demo(0) == 5, "first demo is the option");
    check(rs64_first_demo(1) == 1, "later demos follow the game");
    check(rs64_first_demo(0) == 0, "option used once");
}
