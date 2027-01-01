#include "chip8.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <memory>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#define SCREEN_WIDTH 640
#define SCREEN_HEIGHT 320
const static SDL_Keycode KEYMAP[CHIP8_KEY_COUNT] = {
    SDLK_X, // 0
    SDLK_1, // 1
    SDLK_2, // 2
    SDLK_3, // 3
    SDLK_Q, // 4
    SDLK_W, // 5
    SDLK_E, // 6
    SDLK_A, // 7
    SDLK_S, // 8
    SDLK_D, // 9
    SDLK_Z, // A
    SDLK_C, // B
    SDLK_4, // C
    SDLK_R, // D
    SDLK_F, // E
    SDLK_V  // F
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

void SDLCALL audio_callback(void* userdata, SDL_AudioStream* stream, int additional_amount, int) {
    auto* state = static_cast<AudioState*>(userdata);
    constexpr int SAMPLE_RATE = 44100;
    constexpr int TONE_HZ     = 440;
    constexpr Sint16 AMPLITUDE = 3000;
    constexpr uint32_t HALF_PERIOD = SAMPLE_RATE / (2 * TONE_HZ);
    constexpr uint32_t FULL_PERIOD = 2 * HALF_PERIOD;
    std::array<Sint16, 512> samples{};
    int remaining_samples = additional_amount / static_cast<int>(sizeof(Sint16));

    while (remaining_samples > 0) {
        const int sample_count = (remaining_samples < static_cast<int>(samples.size()))
            ? remaining_samples
            : static_cast<int>(samples.size());

        for (int i = 0; i < sample_count; ++i) {
            samples[i] = (state->sample_index < HALF_PERIOD) ? AMPLITUDE : -AMPLITUDE;
            state->sample_index = (state->sample_index + 1) % FULL_PERIOD;
        }

        if (!SDL_PutAudioStreamData(stream, samples.data(),
                                    sample_count * static_cast<int>(sizeof(Sint16)))) {
            SDL_Log("Failed to queue audio: %s", SDL_GetError());
            return;
        }
        remaining_samples -= sample_count;
    }
}

bool update_screen(CHIP8* emu, SDL_Renderer* renderer, SDL_Texture* texture) {
    void* pixels = nullptr;
    int pitch = 0;

    if (!SDL_LockTexture(texture, nullptr, &pixels, &pitch)) {
        std::fprintf(stderr, "SDL_LockTexture failed: %s\n", SDL_GetError());
        return false;
    }
    uint8_t* row_ptr = static_cast<uint8_t*>(pixels);
    for (int y = 0; y < DISPLAY_HEIGHT; ++y) {
        uint32_t* row = reinterpret_cast<uint32_t*>(row_ptr + y * pitch);
        for (int x = 0; x < DISPLAY_WIDTH; ++x) {
            row[x] = emu->display[y * DISPLAY_WIDTH + x] ? 0xFFFFFFFF : 0xFF000000;
        }
    }

    SDL_UnlockTexture(texture);

    if (!SDL_RenderClear(renderer) ||
        !SDL_RenderTexture(renderer, texture, nullptr, nullptr) ||
        !SDL_RenderPresent(renderer)) {
        std::fprintf(stderr, "SDL rendering failed: %s\n", SDL_GetError());
        return false;
    }
    return true;
}

int main(int argc, char* argv[]) {
    if (argc > 2) {
        std::fprintf(stderr, "Usage: %s [chip8|schip|xochip]\n", argv[0]);
        return 2;
    }

    const Quirks* selected_quirks = &chip8;
    if (argc == 2) {
        if (std::strcmp(argv[1], "chip8") == 0) {
            selected_quirks = &chip8;
        } else if (std::strcmp(argv[1], "schip") == 0) {
            selected_quirks = &superchip;
        } else if (std::strcmp(argv[1], "xochip") != 0) {
            std::fprintf(stderr, "Unknown variant '%s'. Usage: %s [chip8|schip|xochip]\n",
                         argv[1], argv[0]);
            return 2;
        }
    }

    srand(static_cast<unsigned>(time(nullptr)));
    CHIP8 emu;
    emu.set_quirks(*selected_quirks);
    char name[] = "roms/8-scrolling.ch8";
    size_t size_of_rom = 0;
    uint8_t* rom_buffer = read_rom(name, size_of_rom);
    emu.load_rom(rom_buffer, size_of_rom);
    free(rom_buffer);

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    struct SDLQuit {
        ~SDLQuit() { SDL_Quit(); }
    } sdl_quit;

    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("chip8-emu", SCREEN_WIDTH, SCREEN_HEIGHT, 0),
        SDL_DestroyWindow);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        return 1;
    }

    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
        SDL_CreateRenderer(window.get(), nullptr), SDL_DestroyRenderer);
    if (!renderer) {
        std::fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        return 1;
    }
    if (!SDL_SetRenderVSync(renderer.get(), 1)) {
        SDL_Log("Could not enable VSync: %s", SDL_GetError());
    }

    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture(
        SDL_CreateTexture(renderer.get(), SDL_PIXELFORMAT_ARGB8888,
                          SDL_TEXTUREACCESS_STREAMING, DISPLAY_WIDTH, DISPLAY_HEIGHT),
        SDL_DestroyTexture);
    if (!texture) {
        std::fprintf(stderr, "SDL_CreateTexture failed: %s\n", SDL_GetError());
        return 1;
    }

    if (!SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_NEAREST)) {
        std::fprintf(stderr, "Could not set texture scale mode: %s\n", SDL_GetError());
        return 1;
    }

    AudioState audio_state;
    const SDL_AudioSpec desired{SDL_AUDIO_S16, 1, 44100};
    std::unique_ptr<SDL_AudioStream, decltype(&SDL_DestroyAudioStream)> audio_stream(
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &desired,
                                  audio_callback, &audio_state),
        SDL_DestroyAudioStream);
    if (!audio_stream) {
        std::fprintf(stderr, "SDL_OpenAudioDeviceStream failed: %s\n", SDL_GetError());
        return 1;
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
            if (e.type == SDL_EVENT_QUIT) {
                running = false;
                break;
            }
            else if (e.type == SDL_EVENT_KEY_DOWN) {
                for (int i = 0; i < CHIP8_KEY_COUNT; ++i) {
                    if (e.key.key == KEYMAP[i]) {
                        emu.keys[i] = 1;
                    }
                }
            }
            else if (e.type == SDL_EVENT_KEY_UP) {
                for (int i = 0; i < CHIP8_KEY_COUNT; ++i) {
                    if (e.key.key == KEYMAP[i]) {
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
            const bool audio_ok = should_beep
                ? SDL_ResumeAudioStreamDevice(audio_stream.get())
                : SDL_PauseAudioStreamDevice(audio_stream.get());
            if (!audio_ok) {
                std::fprintf(stderr, "Failed to update audio playback: %s\n", SDL_GetError());
                running = false;
                break;
            }
            is_beeping = should_beep;
        }

        if (emu.is_draw_allowed()) {
            emu.update_draw_flag(0);
            if (!update_screen(&emu, renderer.get(), texture.get())) {
                running = false;
            }
        }

        SDL_Delay(1);
    }

    return 0;
}