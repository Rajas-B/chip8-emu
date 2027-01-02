#include "chip8.hpp"

void CHIP8::clear() {
    memset(display, 0, CHIP8_DISPLAY_SIZE);
}

void CHIP8::draw(uint16_t instruction, uint8_t x, uint8_t y)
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

bool CHIP8::is_draw_allowed() {
    return draw_flag;
}

void CHIP8::update_draw_flag(bool draw) {
    draw_flag = draw;
} 

CHIP8::CHIP8() {
    reset();
}
void CHIP8::reset() {
    PC = PROGRAM_OFFSET;
    idx = 0;
    delay_timer = 0;
    sound_timer = 0;
    stack_pointer = 0;
    draw_flag = false;
    vblank_ready = true;
    waiting_key = -1; // only needed if you use the release-wait FX0A below
    key_reads = 0;

    memset(memory, 0, sizeof(memory));
    memset(display, 0, sizeof(display));
    memset(V, 0, sizeof(V));
    memset(stack, 0, sizeof(stack)); // 32 bytes, not 16
    memset(keys, 0, sizeof(keys));   // set to 0, keys filled with garbage value messes up the emulator

    load_font(); // reload font after zeroing memory
}
void CHIP8::set_quirks(Quirks rom_quirks) {
    quirks = rom_quirks;
}


void CHIP8::load_rom(const uint8_t* rom, size_t rom_size) {
    // copy rom to memory at PC=0x200
    memcpy(&memory[PROGRAM_OFFSET], rom, rom_size);
}

void CHIP8::tick_timers() {
    vblank_ready = true;
    if (sound_timer > 0) sound_timer--;
    if (delay_timer > 0) delay_timer--;
}

bool CHIP8::is_sound_active() {
    return (sound_timer > 0);
}

uint16_t CHIP8::take_key_reads() {
    const uint16_t reads = key_reads;
    key_reads = 0;
    return reads;
}

void CHIP8::cycle() {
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
                    std::cout << "Unknown instruction [0x0000]: 0x" << std::hex << instruction << std::dec << "\n";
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
                    key_reads |= static_cast<uint16_t>(1u << (V[x] & 0x0F));
                    if (keys[V[x] & 0x0F])
                        PC += 2;
                    break;
                case 0x00A1:
                    //skip next instruction if key at x is not pressed
                    key_reads |= static_cast<uint16_t>(1u << (V[x] & 0x0F));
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
                    key_reads = 0xFFFF;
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