#include <stdio.h>
#include <string.h>

#include "../src/input/input.h"

#include "rs64_test.h"

static Rs64PadId pad(const char *name, int vendor, int product) {
    Rs64PadId p;
    memset(&p, 0, sizeof(p));
    snprintf(p.name, sizeof(p.name), "%s", name);
    p.vendor = vendor;
    p.product = product;
    return p;
}

TEST(test_builtin_controls_win_port0) {
    int builtin[2] = {0, 1};
    check(rs64_input_pick_port0(builtin, 2) == 1, "built-in at index 1 beats a Bluetooth pad at 0");
}

TEST(test_first_pad_when_no_builtin) {
    int builtin[2] = {0, 0};
    check(rs64_input_pick_port0(builtin, 2) == 0, "no built-in controls: the first pad");
}

TEST(test_no_pads_gives_none) {
    check(rs64_input_pick_port0(NULL, 0) == -1, "no pads: no port 0");
}

TEST(test_builtin_alone) {
    int builtin[1] = {1};
    check(rs64_input_pick_port0(builtin, 1) == 0, "built-in controls alone are port 0");
}

TEST(test_match_by_vendor_and_product) {
    Rs64PadId internal[1];
    Rs64PadId p = pad("Some Other Name", 0x1234, 0x5678);
    internal[0] = pad("Thor Controller", 0x1234, 0x5678);
    check(rs64_input_is_builtin(&p, internal, 1), "same vendor and product is built-in");
}

TEST(test_match_by_name) {
    Rs64PadId internal[1];
    Rs64PadId p = pad("Thor Controller", 0, 0);
    internal[0] = pad("Thor Controller", 0, 0);
    check(rs64_input_is_builtin(&p, internal, 1), "same name is built-in");
}

TEST(test_external_pad_does_not_match) {
    Rs64PadId internal[1];
    Rs64PadId p = pad("Xbox Wireless Controller", 0x045e, 0x0b13);
    internal[0] = pad("Thor Controller", 0x1234, 0x5678);
    check(!rs64_input_is_builtin(&p, internal, 1), "a different pad is not built-in");
    check(!rs64_input_is_builtin(&p, internal, 0), "with no internal devices nothing is built-in");
}

TEST(test_zero_ids_and_empty_names_never_match) {
    Rs64PadId internal[1];
    Rs64PadId p = pad("", 0, 0);
    internal[0] = pad("", 0, 0);
    check(!rs64_input_is_builtin(&p, internal, 1), "zero ids and empty names prove nothing");
}

TEST(test_the_thors_own_controls_are_known_by_name) {
    check(rs64_input_is_own_pad("Odin Controller", 1), "the Thor's controls are built in though Android calls them external");
    check(rs64_input_is_own_pad("Some Handheld", 0), "a pad Android calls internal is built in");
    check(!rs64_input_is_own_pad("Xbox Wireless Controller", 1), "a Bluetooth pad is not");
    check(!rs64_input_is_own_pad("", 1), "an external pad with no name is not");
}
