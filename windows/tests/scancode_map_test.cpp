// Unit tests for windows/scancode_map.hpp: PC set-1 make codes -> evdev
// KEY_* codes, including the E0-extended disambiguation. No device, no
// window, no registration needed.

#include "scancode_map.hpp"

#include <cassert>
#include <cstdio>

#include <linux/input-event-codes.h>

using takt::to_input_code;

int main() {
    // Plain (non-E0) codes: evdev equals the PC set-1 number for 1..88.
    assert(to_input_code(0x1E, false) == KEY_A);
    assert(to_input_code(0x01, false) == KEY_ESC);
    assert(to_input_code(0x58, false) == KEY_F12);
    assert(to_input_code(0x1C, false) == KEY_ENTER);
    assert(to_input_code(0x1D, false) == KEY_LEFTCTRL);
    assert(to_input_code(0x38, false) == KEY_LEFTALT);
    assert(to_input_code(0x2A, false) == KEY_LEFTSHIFT);
    assert(to_input_code(0x36, false) == KEY_RIGHTSHIFT);
    // Keypad 8/4/6/2 (non-E0) stay on the keypad codes.
    assert(to_input_code(0x48, false) == KEY_KP8);
    assert(to_input_code(0x4B, false) == KEY_KP4);
    assert(to_input_code(0x4D, false) == KEY_KP6);
    assert(to_input_code(0x50, false) == KEY_KP2);

    // E0-extended codes that shadow a plain code.
    assert(to_input_code(0x1C, true) == KEY_KPENTER);
    assert(to_input_code(0x1D, true) == KEY_RIGHTCTRL);
    assert(to_input_code(0x38, true) == KEY_RIGHTALT);
    assert(to_input_code(0x35, true) == KEY_KPSLASH);
    assert(to_input_code(0x37, true) == KEY_SYSRQ);
    // Arrows: E0 48/4B/4D/50 -> Up/Left/Right/Down.
    assert(to_input_code(0x48, true) == KEY_UP);
    assert(to_input_code(0x4B, true) == KEY_LEFT);
    assert(to_input_code(0x4D, true) == KEY_RIGHT);
    assert(to_input_code(0x50, true) == KEY_DOWN);
    assert(to_input_code(0x47, true) == KEY_HOME);
    assert(to_input_code(0x49, true) == KEY_PAGEUP);
    assert(to_input_code(0x4F, true) == KEY_END);
    assert(to_input_code(0x51, true) == KEY_PAGEDOWN);
    assert(to_input_code(0x52, true) == KEY_INSERT);
    assert(to_input_code(0x53, true) == KEY_DELETE);
    assert(to_input_code(0x5B, true) == KEY_LEFTMETA);
    assert(to_input_code(0x5C, true) == KEY_RIGHTMETA);
    assert(to_input_code(0x5D, true) == KEY_COMPOSE);

    // Fake shifts and everything unmapped -> nullopt.
    assert(!to_input_code(0x2A, true));  // fake left shift
    assert(!to_input_code(0x36, true));  // fake right shift
    assert(!to_input_code(0x00, false)); // no make code
    assert(!to_input_code(0x59, false)); // 89: past the plain range (F13+ region)
    assert(!to_input_code(0xE0, false)); // beyond the table
    assert(!to_input_code(0x20, true));  // E0 media key, not in the extended table

    std::printf("scancode_map_test: OK\n");
    return 0;
}
