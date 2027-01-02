#pragma once
#include <stdint.h>
#include <string.h>
#include <iostream>

#define V_REGISTER_COUNT 16
#define STACK_DEPTH 16
#define DISPLAY_WIDTH 64
#define DISPLAY_HEIGHT 32
#define CHIP8_DISPLAY_SIZE DISPLAY_WIDTH*DISPLAY_HEIGHT
#define CHIP8_MEMORY_SIZE 4096
#define CHIP8_KEY_COUNT 16
#define FONT_OFFSET 0x10
#define PROGRAM_OFFSET 0x200
#define FONT_SIZE 80

inline uint8_t* make_font()
{
    static uint8_t font[FONT_SIZE] = {
        0xF0, 0x90, 0x90, 0x90, 0xF0, // 0
        0x20, 0x60, 0x20, 0x20, 0x70, // 1
        0xF0, 0x10, 0xF0, 0x80, 0xF0, // 2
        0xF0, 0x10, 0xF0, 0x10, 0xF0, // 3
        0x90, 0x90, 0xF0, 0x10, 0x10, // 4
        0xF0, 0x80, 0xF0, 0x10, 0xF0, // 5
        0xF0, 0x80, 0xF0, 0x90, 0xF0, // 6
        0xF0, 0x10, 0x20, 0x40, 0x40, // 7
        0xF0, 0x90, 0xF0, 0x90, 0xF0, // 8
        0xF0, 0x90, 0xF0, 0x10, 0xF0, // 9
        0xF0, 0x90, 0xF0, 0x90, 0x90, // A
        0xE0, 0x90, 0xE0, 0x90, 0xE0, // B
        0xF0, 0x80, 0x80, 0x80, 0xF0, // C
        0xE0, 0x90, 0x90, 0x90, 0xE0, // D
        0xF0, 0x80, 0xF0, 0x80, 0xF0, // E
        0xF0, 0x80, 0xF0, 0x80, 0x80  // F
    };
    return font;
};

struct Quirks {
    bool vf_reset     = false;  // 8XY1, 8XY2, 8XY3 reset VF = 0
    bool memory_inc_i = false;  // FX55, FX65 increment I by X + 1
    bool display_wait = false;  // DXYN waits for next 60 Hz tick
    bool clip_sprites = false;  // DXYN clips at edges instead of wrapping
    bool shift_uses_vy = false; // 8XY6, 8XYE copy Vy to Vx before shifting
    bool jump_uses_vx = false; // BNNN uses Vx instead of V0 (true = SCHIP)
};

namespace quirk_presets {
    inline constexpr Quirks chip8     {1, 1, 1, 1, 1, 0};
    inline constexpr Quirks superchip {0, 0, 0, 1, 0, 1};
    inline constexpr Quirks xochip    {0, 1, 0, 0, 1, 0};
}

class CHIP8 {
private:
    uint8_t memory[CHIP8_MEMORY_SIZE];
    bool draw_flag = 0, vblank_ready = 1;
    uint16_t PC, idx;
    uint8_t V[V_REGISTER_COUNT];
    uint16_t stack[STACK_DEPTH];
    uint8_t stack_pointer, delay_timer, sound_timer;
    int8_t waiting_key;
    uint16_t key_reads = 0; // bit k set when the program checked key k (EX9E, EXA1, FX0A)
    Quirks quirks;
    void clear();
    void draw(uint16_t instruction, uint8_t x, uint8_t y);
    void load_font() {
        uint8_t* font = make_font();
        memcpy(memory + FONT_OFFSET, font, FONT_SIZE);
    }

public:    
    uint8_t display[CHIP8_DISPLAY_SIZE];
    uint8_t keys[CHIP8_KEY_COUNT];

    bool is_draw_allowed();

    void update_draw_flag(bool draw); 

    CHIP8();

    void reset();
    void set_quirks(Quirks rom_quirks);
    void load_rom(const uint8_t* rom, size_t rom_size);

    void tick_timers();
    bool is_sound_active();

    // Returns which keys the program has checked since the last call, then clears the set.
    uint16_t take_key_reads();

    void cycle();
};