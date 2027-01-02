#include "../chip8.hpp"

#include <cstdlib>
#include <ctime>

#include <emscripten/emscripten.h>

namespace {
constexpr int ROM_CAPACITY = CHIP8_MEMORY_SIZE - PROGRAM_OFFSET;

CHIP8 emu;
uint8_t rom_staging[ROM_CAPACITY];
}

extern "C" {

// returns the pointer to the ROM staging buffer in wasm linear memory.
EMSCRIPTEN_KEEPALIVE uint8_t* chip8_rom_buffer() { return rom_staging; }

EMSCRIPTEN_KEEPALIVE int chip8_rom_capacity() { return ROM_CAPACITY; }

// variant: 0 = CHIP-8, 1 = SUPER-CHIP, 2 = XO-CHIP.
// returns 1 on success, 0 if the ROM size or variant is invalid.
EMSCRIPTEN_KEEPALIVE int chip8_load_rom(int rom_size, int variant) {
    if (rom_size <= 0 || rom_size > ROM_CAPACITY) return 0;

    const Quirks* quirks = nullptr;
    switch (variant) {
        case 0: quirks = &quirk_presets::chip8; break;
        case 1: quirks = &quirk_presets::superchip; break;
        case 2: quirks = &quirk_presets::xochip; break;
        default: return 0;
    }

    srand(static_cast<unsigned>(time(nullptr)));
    emu.reset();
    emu.set_quirks(*quirks);
    emu.load_rom(rom_staging, static_cast<size_t>(rom_size));
    return 1;
}

EMSCRIPTEN_KEEPALIVE void chip8_set_key(int key, int pressed) {
    if (key < 0 || key >= CHIP8_KEY_COUNT) return;
    emu.keys[key] = pressed ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void chip8_run_cycles(int count) {
    for (int i = 0; i < count; ++i) emu.cycle();
}

EMSCRIPTEN_KEEPALIVE void chip8_tick_timers() { emu.tick_timers(); }

EMSCRIPTEN_KEEPALIVE int chip8_sound_active() { return emu.is_sound_active() ? 1 : 0; }

// bitmask of keys the program checked since the last call (bit k = key k), then clears it.
EMSCRIPTEN_KEEPALIVE int chip8_take_key_reads() { return emu.take_key_reads(); }

// address of the 64x32 display; each byte is 0 (off) or 1 (on).
EMSCRIPTEN_KEEPALIVE const uint8_t* chip8_display() { return emu.display; }

EMSCRIPTEN_KEEPALIVE int chip8_display_width() { return DISPLAY_WIDTH; }

EMSCRIPTEN_KEEPALIVE int chip8_display_height() { return DISPLAY_HEIGHT; }

// returns 1 if the display changed since the last call, then clears the flag.
EMSCRIPTEN_KEEPALIVE int chip8_take_draw_flag() {
    if (!emu.is_draw_allowed()) return 0;
    emu.update_draw_flag(false);
    return 1;
}

}
