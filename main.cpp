#include "chip8.hpp"

#include <memory>
#include <cstdlib>
#include <ctime>

#include <SDL2/SDL.h>

#define SCREEN_WIDTH 640
#define SCREEN_HEIGHT 320
#define SDL_WINDOW_FLAGS 0


const static SDL_Keycode KEYMAP[CHIP8_KEY_COUNT] = {
    SDLK_x, // 0
    SDLK_1, // 1
    SDLK_2, // 2
    SDLK_3, // 3
    SDLK_q, // 4
    SDLK_w, // 5
    SDLK_e, // 6
    SDLK_a, // 7
    SDLK_s, // 8
    SDLK_d, // 9
    SDLK_z, // A
    SDLK_c, // B
    SDLK_4, // C
    SDLK_r, // D
    SDLK_f, // E
    SDLK_v  // F
};

const static Quirks chip8     {1, 1, 1, 1, 1, 0};
const static Quirks superchip {0, 0, 0, 1, 0, 1};
const static Quirks xochip    {0, 1, 0, 0, 1, 0};


// read rom
uint8_t* read_rom(char* path_to_rom, size_t& size_of_rom) {
    FILE* file = fopen(path_to_rom, "rb");
    if (!file) {
        std::cout << "Could not read ROM!";
        exit(1);
    }
    fseek(file, 0, SEEK_END);
    size_of_rom = (size_t)ftell(file);
    fseek(file, 0, SEEK_SET);

    uint8_t *rom_buffer = (uint8_t*)malloc(size_of_rom);
    int read = fread(rom_buffer, sizeof(uint8_t), size_of_rom, file);
    fclose(file);

    return rom_buffer;
}

struct AudioState {
    uint32_t sample_index = 0;
};

void audio_callback(void* userdata, Uint8* stream, int len) {
    auto* state  = static_cast<AudioState*>(userdata);
    auto* buffer = reinterpret_cast<Sint16*>(stream);
    int sample_count = len / static_cast<int>(sizeof(Sint16));

    constexpr int SAMPLE_RATE = 44100;
    constexpr int TONE_HZ     = 440;
    constexpr Sint16 AMPLITUDE = 3000;
    constexpr uint32_t HALF_PERIOD = SAMPLE_RATE / (2 * TONE_HZ);
    constexpr uint32_t FULL_PERIOD = 2 * HALF_PERIOD;

    for (int i = 0; i < sample_count; ++i) {
        buffer[i] = (state->sample_index < HALF_PERIOD) ? AMPLITUDE : -AMPLITUDE;
        state->sample_index = (state->sample_index + 1) % FULL_PERIOD;
    }
}

void update_screen(CHIP8* emu, SDL_Renderer* renderer, SDL_Texture* texture) {
    void* pixels = nullptr;
    int pitch = 0;

    if (SDL_LockTexture(texture, NULL, &pixels, &pitch) != 0) {
        fprintf(stderr, "SDL_LockTexture failed: %s\n", SDL_GetError());
        return;
    }
    uint8_t* row_ptr = static_cast<uint8_t*>(pixels);
    for (int y = 0; y < DISPLAY_HEIGHT; ++y) {
        uint32_t* row = reinterpret_cast<uint32_t*>(row_ptr + y * pitch);
        for (int x = 0; x < DISPLAY_WIDTH; ++x) {
            row[x] = emu->display[y * DISPLAY_WIDTH + x] ? 0xFFFFFFFF : 0xFF000000;
        }
    }

    SDL_UnlockTexture(texture);

    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, texture, NULL, NULL); // scaling is done here, automatically handled behind the scenes
    SDL_RenderPresent(renderer);
}

int main() {
    srand(static_cast<unsigned>(time(nullptr)));
    CHIP8 emu;
    emu.set_quirks(xochip);
    char name[] = "roms/6-keypad.ch8";
    size_t size_of_rom = 0;
    uint8_t* rom_buffer = read_rom(name, size_of_rom);
    emu.load_rom(rom_buffer, size_of_rom);
    free(rom_buffer);

    // create SDL window
    if (SDL_Init(SDL_INIT_EVERYTHING) != 0) {
        printf("error initializing SDL: %s\n", SDL_GetError());
    }
    SDL_Window* window = SDL_CreateWindow("chip8-emu", // creates a window
                                       SDL_WINDOWPOS_UNDEFINED,
                                       SDL_WINDOWPOS_UNDEFINED,
                                       SCREEN_WIDTH, SCREEN_HEIGHT, SDL_WINDOW_SHOWN);

    
    if (window == NULL)
    {
        fprintf(stderr, "could not create window: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_PRESENTVSYNC);


    SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, DISPLAY_WIDTH, DISPLAY_HEIGHT);

    AudioState audio_state;

    SDL_AudioSpec desired{};
    desired.freq     = 44100;
    desired.format   = AUDIO_S16SYS; 
    desired.channels = 1;            
    desired.samples  = 512;          
    desired.callback = audio_callback;
    desired.userdata = &audio_state;

    SDL_AudioDeviceID audio_dev = SDL_OpenAudioDevice(NULL, 0, &desired, NULL, 0);
    if (audio_dev == 0) {
        fprintf(stderr, "Failed to open audio: %s\n", SDL_GetError());
    }

    constexpr double CPU_HZ   = 600.0;
    constexpr double CPU_STEP = 1.0 / CPU_HZ;   

    constexpr double TIMER_HZ   = 60.0;
    constexpr double TIMER_STEP = 1.0 / TIMER_HZ; 

    const double perf_freq = static_cast<double>(SDL_GetPerformanceFrequency());
    Uint64 prev_time = SDL_GetPerformanceCounter();

    double cpu_acc   = 0.0;
    double timer_acc = 0.0;
    bool is_beeping  = false;
    bool running     = true;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) {
                running = false;
                break;
            }
            else if (e.type == SDL_KEYDOWN) {
                for (int i = 0;i<CHIP8_KEY_COUNT;++i) {
                    if (e.key.keysym.sym == KEYMAP[i]) {
                        emu.keys[i] = 1;
                    }
                }
            }
            else if (e.type == SDL_KEYUP) {
                for (int i = 0;i<CHIP8_KEY_COUNT;++i) {
                    if (e.key.keysym.sym == KEYMAP[i]) {
                        emu.keys[i] = 0;
                    }
                }
            }
        }

        Uint64 now = SDL_GetPerformanceCounter();
        double dt = static_cast<double>(now - prev_time) / perf_freq;
        prev_time = now;

        if (dt > 0.1) dt = 0.1;

        cpu_acc += dt;
        timer_acc += dt; 

        while (cpu_acc >= CPU_STEP) {
            emu.cycle();
            cpu_acc -= CPU_STEP;
        }

        while (timer_acc >= TIMER_STEP) {
            emu.tick_timers();
            timer_acc -= TIMER_STEP;
        }

        bool should_beep = emu.is_sound_active();
        if (should_beep != is_beeping) {
            SDL_PauseAudioDevice(audio_dev, should_beep ? 0:1);
            is_beeping = should_beep;
        }

        if (emu.is_draw_allowed()) {
            emu.update_draw_flag(0);
            update_screen(&emu, renderer, texture);
        }

        SDL_Delay(1);
    }

    SDL_CloseAudioDevice(audio_dev);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();

}