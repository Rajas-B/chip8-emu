<div align="center">

# CHIP-8 Emulator

**A CHIP-8 interpreter written in C++17. It runs natively with SDL3 and in the browser through WebAssembly.**

### [▶ Play it in your browser](https://rajas-b.github.io/chip8-emu/)

[![Deploy to GitHub Pages](https://github.com/Rajas-B/chip8-emu/actions/workflows/pages.yml/badge.svg)](https://github.com/Rajas-B/chip8-emu/actions/workflows/pages.yml)
![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white)
![WebAssembly](https://img.shields.io/badge/WebAssembly-Emscripten-654FF0?logo=webassembly&logoColor=white)
![SDL3](https://img.shields.io/badge/SDL-3-1d4f91)

<img src="docs/media/ui-desktop.png" alt="The emulator running Br8kout in a desktop browser" width="72%">&nbsp;<img src="docs/media/ui-mobile.png" alt="The emulator running Slippery Slope on a phone" width="22%">

</div>

## Games

Six community games from the [CHIP-8 Archive](https://github.com/JohnEarnest/chip8Archive) come built in, each with its own speed and compatibility settings.
The recordings below were made by this emulator.

<table>
  <tr>
    <td width="50%" align="center">
      <img src="docs/media/br8kout.gif" alt="Br8kout gameplay" width="100%"><br>
      <b>Br8kout</b> &middot; Breakout clone<br>
      <sub><kbd>A</kbd> <kbd>D</kbd> move the paddle</sub>
    </td>
    <td width="50%" align="center">
      <img src="docs/media/snek.gif" alt="Snek gameplay" width="100%"><br>
      <b>Snek</b> &middot; Snake in 65 bytes<br>
      <sub><kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> steer</sub>
    </td>
  </tr>
  <tr>
    <td align="center">
      <img src="docs/media/superpong.gif" alt="Super Pong gameplay" width="100%"><br>
      <b>Super Pong</b> &middot; Four-paddle Pong<br>
      <sub><kbd>W</kbd> <kbd>S</kbd> side paddles, <kbd>A</kbd> <kbd>D</kbd> top and bottom, <kbd>E</kbd> restart</sub>
    </td>
    <td align="center">
      <img src="docs/media/slipperyslope.gif" alt="Slippery Slope gameplay" width="100%"><br>
      <b>Slippery Slope</b> &middot; Ice-sliding puzzle<br>
      <sub><kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> slide, <kbd>E</kbd> reset level</sub>
    </td>
  </tr>
  <tr>
    <td align="center">
      <img src="docs/media/flightrunner.gif" alt="Flight Runner gameplay" width="100%"><br>
      <b>Flight Runner</b> &middot; Tunnel flyer<br>
      <sub><kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> fly</sub>
    </td>
    <td align="center">
      <img src="docs/media/caveexplorer.gif" alt="Cave Explorer intro" width="100%"><br>
      <b>Cave Explorer</b> &middot; Adventure<br>
      <sub><kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> move, <kbd>E</kbd> grab, <kbd>Q</kbd> retry</sub>
    </td>
  </tr>
</table>

You can also load your own `.ch8` file with **[ Open ]**.

## Features

- **The complete original instruction set.** Every CHIP-8 instruction except `0NNN`, a machine-code call that modern interpreters also ignore. Plus a 60 Hz delay and sound timer and a 64×32 display drawn with XOR sprites.
- **Compatibility modes.** CHIP-8, S-CHIP and XO-CHIP presets switch the quirks that differ between interpreters: `VF` reset, `I` increment, display wait, sprite clipping, shift source and `BNNN` jump.
  These are quirk presets only; the extra S-CHIP/XO-CHIP instructions aren't implemented.
- **Adjustable speed.** From 420 Hz to 60 kHz. Each game starts at the speed it was designed for.
- **Reliable input.** A quick tap stays pressed inside the emulator until the game reads that key, for up to 250 ms, so short presses aren't lost between frames.
- **Made for phones too.** The on-screen keypad supports multi-touch and sliding between keys, and labels the keys the current game uses.
- **Old-terminal look.** Black and white in the style of a BIOS setup screen, with the [VT323](https://fonts.google.com/specimen/VT323) pixel font.

## Controls

The 16-key CHIP-8 keypad maps to the left side of a QWERTY keyboard, or you can tap the on-screen keys.

```
CHIP-8 keypad      Keyboard
1 2 3 C            1 2 3 4
4 5 6 D     ->     Q W E R
7 8 9 E            A S D F
A 0 B F            Z X C V
```

## How it works

```
chip8.hpp / chip8.cpp   The emulator core: memory, registers, timers, instruction decoding
main.cpp                Desktop front end (SDL3 window, keyboard and audio)
web/chip8_wasm.cpp      A small C API around the core, exported to JavaScript
web/app.js              Browser front end: game loop, drawing, input, sound
```

The same core compiles for both front ends. For the web, [Emscripten](https://emscripten.org) compiles it into `chip8-web.wasm` plus a small JavaScript loader.
The page calls the exported functions directly, for example `chip8_run_cycles(n)` and `chip8_set_key(key, pressed)`. It reads the display straight out of WebAssembly memory.

Each browser frame runs a fixed number of instructions for every 60 Hz tick that has passed, then ticks the timers. This keeps games at the same speed on 60, 120 and 144 Hz screens.

## Building

### Web (WebAssembly)

You need [CMake](https://cmake.org), [Ninja](https://ninja-build.org) and the [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html).

```powershell
# PowerShell: load Emscripten into this terminal first
. C:\path\to\emsdk\emsdk_env.ps1

emcmake cmake -S . -B build-web -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-web
python -m http.server 8000 -d build-web   # then open http://localhost:8000
```

`build-web` then holds the whole site. The page must be served over HTTP, because browsers won't load WebAssembly modules from `file://`.
Every push to `master` builds and deploys the site to GitHub Pages through [this workflow](.github/workflows/pages.yml).

### Desktop (SDL3)

You need CMake, a C++17 compiler and [SDL3](https://github.com/libsdl-org/SDL).

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/chip8-emu [chip8|schip|xochip]
```

The desktop build currently loads `roms/8-scrolling.ch8`. The `roms/` folder holds Timendus' [CHIP-8 test suite](https://github.com/Timendus/chip8-test-suite), which checks the emulator's behaviour.

## Credits

- The games are from John Earnest's [CHIP-8 Archive](https://github.com/JohnEarnest/chip8Archive) and are released under CC0. Authors are listed in [web/games/CREDITS.md](web/games/CREDITS.md).
- The test ROMs are from Timendus' [chip8-test-suite](https://github.com/Timendus/chip8-test-suite).
- The [VT323](https://fonts.google.com/specimen/VT323) font is by Peter Hull and is licensed under the [SIL Open Font License](web/fonts/OFL.txt).
