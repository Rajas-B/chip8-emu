// lets start
// display 64 * 32 bytes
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

uint8_t* make_font()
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

class CHIP8 {
private:
    uint8_t memory[CHIP8_MEMORY_SIZE];
    bool draw_flag = 0, vblank_ready = 1;
    uint16_t PC, idx;
    uint8_t V[V_REGISTER_COUNT];
    uint16_t stack[STACK_DEPTH];
    uint8_t stack_pointer, delay_timer, sound_timer;
    int8_t waiting_key;
    Quirks quirks;

    void clear() {
        memset(display, 0, CHIP8_DISPLAY_SIZE);
    }

    void draw(uint16_t instruction, uint8_t x, uint8_t y)
    {
        uint8_t rx = V[x] % DISPLAY_WIDTH; //sprite x
        uint8_t ry = V[y] % DISPLAY_HEIGHT; //sprite y
        uint8_t sprite_height = instruction & 0x000F;
        uint8_t sprite_row;
        V[0xF] = 0;

        for (int i = 0; i < sprite_height; i++)
        {
            int py = ry + i;
            if (py >= DISPLAY_HEIGHT) {
                if (quirks.clip_sprites) break;
                py %= DISPLAY_HEIGHT;
            }
            sprite_row = memory[idx + i];
            for (int j = 0; j < 8; j++)
            {
                //get the j-th pixel from the sprite row
                if ((sprite_row & (0x80 >> j)) != 0)
                {
                    int px = rx+j;
                    if (px >= DISPLAY_WIDTH) {
                        if (quirks.clip_sprites)    break;
                        px %= DISPLAY_WIDTH;
                    }
                    int display_pixel_address = py*DISPLAY_WIDTH + px;
                    if (display[display_pixel_address] == 1)
                    {
                        V[0xF] = 1;
                    }
                    display[display_pixel_address] ^= 1;
                }
            }
        }
        vblank_ready = 0;
        draw_flag = 1;
    }

    void load_font() {
        uint8_t* font = make_font();
        memcpy(memory + FONT_OFFSET, font, FONT_SIZE);
    }


public:    
    uint8_t display[CHIP8_DISPLAY_SIZE];
    uint8_t keys[CHIP8_KEY_COUNT];

    bool is_draw_allowed() {
        return draw_flag;
    }

    void update_draw_flag(bool draw) {
        draw_flag = draw;
    } 

    CHIP8() {
        reset();
    }
    void reset() {
        PC = PROGRAM_OFFSET;
        idx = 0;
        delay_timer = 0;
        sound_timer = 0;
        stack_pointer = 0;
        draw_flag = false;
        vblank_ready = true;
        waiting_key = -1; // only needed if you use the release-wait FX0A below

        memset(memory, 0, sizeof(memory));
        memset(display, 0, sizeof(display));
        memset(V, 0, sizeof(V));
        memset(stack, 0, sizeof(stack)); // 32 bytes, not 16
        memset(keys, 0, sizeof(keys));   // eliminates phantom startup keypresses

        load_font(); // reload font after zeroing memory
    }
    void set_quirks(Quirks rom_quirks) {
        quirks = rom_quirks;
    }

    
    void load_rom(const uint8_t* rom, size_t rom_size) {
        // copy rom to memory at PC=0x200
        memcpy(&memory[PROGRAM_OFFSET], rom, rom_size);
    }

    void tick_timers() {
        vblank_ready = true;
        if (sound_timer > 0) sound_timer--;
        if (delay_timer > 0) delay_timer--;
    }

    bool is_sound_active() {
        return (sound_timer > 0);
    }

    void cycle() {
        // fetch
        uint16_t instruction = (memory[PC] << 8) | memory[PC+1];
        PC += 2;
        
        uint8_t x, y;
        x = (instruction & 0x0F00) >> 8;
        y = (instruction & 0x00F0) >> 4;
        //decode and execute
        switch (instruction & 0xF000) {
            case 0x0000:
                switch (instruction & 0x00FF)
                {
                    case 0x00E0:
                        //clear display
                        clear();
                        draw_flag = true;
                        break;
                    case 0x00EE:
                        if (stack_pointer > 0) {
                            PC = stack[--stack_pointer];
                        }
                        break;
                }
                break;
            case 0x1000:
                //jump to NNN
                PC = instruction & 0x0FFF;
                break;
            case 0x2000:
                //call subroutine at NNN
                if (stack_pointer < STACK_DEPTH) {
                    stack[stack_pointer++] = PC;
                    PC = instruction & 0x0FFF;
                }
                PC = instruction & 0x0FFF;
                break;
            case 0x3000:
                //skip if x == NN
                if (V[x] == (instruction & 0x00FF))
                    PC += 2;
                break;
            case 0x4000:
                //skip if x != NN
                if (V[x] != (instruction & 0x00FF))
                    PC += 2;
                break;
            case 0x5000:
                //skip if x == y
                if (V[x] == V[y])
                    PC += 2;
                break;
            case 0x6000:
                //set register X to NN (6XNN)
                V[x] = instruction & 0x00FF;
                break;
            case 0x7000:
                //add NN to x
                V[x] += instruction & 0x00FF;
                break;
            case 0x8000:
                //arithmetic
                switch (instruction & 0x000F)
                {
                    case 0x0000:
                        //x = y
                        V[x] = V[y];
                        break;
                    case 0x0001:
                        //x = x | y
                        V[x] |= V[y];
                        if (quirks.vf_reset) {
                            V[0xF] = 0;
                        }
                        break;
                    case 0x0002:
                        //x = x & y
                        V[x] &= V[y];
                        if (quirks.vf_reset) {
                            V[0xF] = 0;
                        }
                        break;
                    case 0x0003:
                        //x = x ^ y
                        V[x] ^= V[y];
                        if (quirks.vf_reset) {
                            V[0xF] = 0;
                        }
                        break;
                    case 0x0004:
                        //x = x+y, vf=carry
                    {
                        uint16_t result = V[x] + V[y];
                        uint8_t overflow = result > 0xFF ? 1 : 0;
                        V[x] = result & 0xFF;
                        V[0xF] = overflow;
                    }
                    break;
                    case 0x0005:
                        //y is subtracted from x. VF is set to 0 when there's a borrow, and 1 when there isn't.
                    {
                        uint8_t overflow = V[x] >= V[y] ? 1 : 0;
                        V[x] = V[x] - V[y];
                        V[0xF] = overflow;
                        break;
                    }
                    case 0x0006: {
                        //Stores the least significant bit of x in VF and then shifts x to the right by 1.
                        if (quirks.shift_uses_vy) {
                            V[x] = V[y];
                        }
                        uint8_t overflow = V[x] & 0x1;
                        V[x] >>= 1;
                        V[0xF] = overflow;
                        break;
                    }
                    case 0x0007:
                        //Sets x to y minus x. VF is set to 0 when there's a borrow, and 1 when there isn't.
                        //x = y - x
                    {
                        uint8_t overflow = V[y] >= V[x] ? 1 : 0;
                        V[x] = V[y] - V[x];
                        V[0xF] = overflow;
                        break;
                    }
                    case 0x000E:
                        //Stores the most significant bit of x in VF and then shifts x to the left by 1.
                    {
                        if (quirks.shift_uses_vy) {
                            V[x] = V[y];
                        }
                        uint8_t overflow = V[x] >> 7;
                        V[x] <<= 1;
                        V[0xF] = overflow;
                        break;
                    }
                    default:
                        printf("Unknown instruction [0x0000]: 0x%X\n", instruction);
                }
                break;
            case 0x9000:
                //skips next instruction if x doesn't equal y.
                if (V[x] != V[y])
                    PC += 2;
                break;
            case 0xA000:
                //set index register to NNN
                idx = instruction & 0x0FFF;
                break;
            case 0xB000:
                //jump to NNN plus V0
                if (quirks.jump_uses_vx) {
                    PC = (instruction & 0xFFF) + V[x];
                } 
                else {
                    PC = (instruction & 0xFFF) + V[0];
                }
                break;
            case 0xC000:
                //Sets x to the result of a bitwise and operation on a random number (Typically: 0 to 255) and NN.
                V[x] = rand() & (instruction & 0x00FF);
                break;
            case 0xD000:
                if (quirks.display_wait && !vblank_ready) {
                    PC -= 2;
                }
                else {
                    draw(instruction, x, y);
                }
                break;
            case 0xE000:
                //key operations
                switch (instruction & 0x00FF)
                {
                    case 0x009E:
                        //skip next instruction if key at x is pressed
                        if (keys[V[x] & 0x0F])
                            PC += 2;
                        break;
                    case 0x00A1:
                        //skip next instruction if key at x is not pressed
                        if (!keys[V[x] & 0x0F])
                            PC += 2;
                        break;
                }
                break;
            case 0xF000:
                switch (instruction & 0x00FF)
                {
                    case 0x0007:
                        //set x = timer delay
                        V[x] = delay_timer;
                        break;
                    case 0x000A:{
                        if (waiting_key != -1) {
                            if (keys[waiting_key] == 0) {
                                V[x] = static_cast<uint8_t>(waiting_key);
                                waiting_key = -1;
                            } else {
                                PC -= 2;
                            }
                        } else {
                            for (int i = 0; i < CHIP8_KEY_COUNT; i++) {
                                if (keys[i] != 0) {
                                    waiting_key = static_cast<int8_t>(i);
                                    break;
                                }
                            }
                            PC -= 2;
                        }
                        break;
                    }
                    case 0x0015:
                        //set delay timer to x
                        delay_timer = V[x];
                        break;
                    case 0x0018:
                        //set sound timer to x
                        sound_timer = V[x];
                        break;
                    case 0x001E:
                        // add x to I
                        idx += V[x];
                        break;
                    case 0x0029:
                        //set i to the location of sprite for the character in x
                        idx = (V[x] & 0x0F) * 5 + FONT_OFFSET;
                        break;
                    case 0x0033:
                        //take the decimal representation of x, place the hundreds digit in memory at location in I, the tens digit at location I+1, and the ones digit at location I+2.
                        memory[idx] = V[x] / 100;
                        memory[idx + 1] = (V[x] / 10) % 10;
                        memory[idx + 2] = (V[x] % 100) % 10;
                        break;
                    case 0x0055:
                        //fill memory at idx to idx+x (inclusive!) with values of v0 to x
                        //idx should stay incremented afterwards
                        for (int i = 0; i <= x; i++)
                        {
                            memory[idx + i] = V[i];
                        }
                        if (quirks.memory_inc_i) {
                            idx += x + 1;
                        }
                        break;
                    case 0x0065:
                        //fill v0 to x with values from memory starting at i
                        //I should stay incremented afterwards
                        for (int i = 0; i <= x; i++)
                        {
                            V[i] = memory[idx + i];
                        }
                        if (quirks.memory_inc_i) {
                            idx += x + 1;
                        }
                }
                break;
            default:
                std::cout << "Unknown instruction [0x0000]: 0x" << instruction << std::endl;
            
        }
    }
};