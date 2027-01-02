cmake_minimum_required(VERSION 3.16)
project(Chip8-emu VERSION 1.0 LANGUAGES CXX)

add_library(chip8_lib
    chip8.cpp
)
target_compile_features(chip8_lib PUBLIC cxx_std_17)

if(EMSCRIPTEN)
    # Browser build: emcmake cmake -S . -B build-web && cmake --build build-web
    add_executable(chip8-web
        web/chip8_wasm.cpp
    )
    target_link_libraries(chip8-web PRIVATE chip8_lib)
    target_link_options(chip8-web PRIVATE
        "-sMODULARIZE=1"
        "-sEXPORT_ES6=1"
        "-sEXPORT_NAME=createChip8"
        "-sENVIRONMENT=web,node"
        "-sEXPORTED_RUNTIME_METHODS=HEAPU8"
        "-sFILESYSTEM=0"
    )

    # Copy the page and games next to chip8-web.js/.wasm so the build folder is the whole website.
    # configure_file re-copies automatically when a source file changes.
    foreach(site_file index.html style.css app.js fonts/VT323-Regular.woff2 fonts/OFL.txt)
        configure_file(web/${site_file} ${site_file} COPYONLY)
    endforeach()
    file(GLOB game_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/web/games/*.ch8")
    foreach(game_file ${game_files})
        get_filename_component(game_name ${game_file} NAME)
        configure_file(${game_file} games/${game_name} COPYONLY)
    endforeach()
    return()
endif()

find_package(SDL3 REQUIRED CONFIG COMPONENTS SDL3)

add_executable(chip8-emu
    main.cpp
)

target_link_libraries(chip8-emu
    PRIVATE
        chip8_lib
        SDL3::SDL3
)
