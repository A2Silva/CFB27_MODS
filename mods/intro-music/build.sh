#!/bin/sh
# Builds IntroMusic.dll. Needs MinGW-w64 (x86_64-w64-mingw32-gcc).
cd "$(dirname "$0")/src" || exit 1
x86_64-w64-mingw32-gcc -O2 -Wall -Wextra -Wno-unused-function -DMA_API=static -shared -static -s -Wl,--no-insert-timestamp \
  -o ../IntroMusic.dll intro_music.c -lwinmm -lole32 -lshell32 -lgdi32
