cmake_minimum_required(VERSION 3.16)
project(Chip8-emu VERSION 1.0 LANGUAGES CXX)

add_library(chip8_lib
    chip8.cpp
)
target_compile_features(chip8_lib PUBLIC cxx_std_17)

find_package(SDL3 REQUIRED CONFIG COMPONENTS SDL3)

add_executable(chip8-emu
    main.cpp
)

target_link_libraries(chip8-emu
    PRIVATE
        chip8_lib
        SDL3::SDL3
)
