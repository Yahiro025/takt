#pragma once

// PC set-1 make code -> Linux evdev KEY_* code, translated so KeyEvent (and
// everything downstream, sound packs included) carries the same numbers as
// on Linux. Pure header: no Windows headers, no state, unit-tested in
// tests/scancode_map_test.cpp.

#include <cstdint>
#include <optional>

#include <linux/input-event-codes.h>

namespace takt {

// `make` is RAWKEYBOARD.MakeCode; `e0` is the RI_KEY_E0 flag. Non-E0 make
// codes 1..88 coincide with their evdev numbers; the extended (E0) codes
// that shadow a different key (arrows vs keypad, right vs left modifiers,
// keypad Enter) are translated explicitly. Everything else -- fake shifts
// (E0 2A/E0 36), media keys, F13+, JIS keys -- is not mapped.
constexpr std::optional<uint16_t> to_input_code(uint16_t make, bool e0) noexcept {
    if (e0) {
        switch (make) {
            case 0x1C: return KEY_KPENTER;
            case 0x1D: return KEY_RIGHTCTRL;
            case 0x35: return KEY_KPSLASH;
            case 0x37: return KEY_SYSRQ;
            case 0x38: return KEY_RIGHTALT;
            case 0x47: return KEY_HOME;
            case 0x48: return KEY_UP;
            case 0x49: return KEY_PAGEUP;
            case 0x4B: return KEY_LEFT;
            case 0x4D: return KEY_RIGHT;
            case 0x4F: return KEY_END;
            case 0x50: return KEY_DOWN;
            case 0x51: return KEY_PAGEDOWN;
            case 0x52: return KEY_INSERT;
            case 0x53: return KEY_DELETE;
            case 0x5B: return KEY_LEFTMETA;
            case 0x5C: return KEY_RIGHTMETA;
            case 0x5D: return KEY_COMPOSE;
            default: return std::nullopt;
        }
    }
    if (make >= 1 && make <= 88) return make;
    return std::nullopt;
}

} // namespace takt
