#!/bin/sh
# Needs mingw-w64 (Debian/Ubuntu: apt install g++-mingw-w64-x86-64). Makes TarnishedGrandArmory.exe
set -e
cd "$(dirname "$0")/src"
x86_64-w64-mingw32-g++ -std=c++17 -O2 -s -static -municode -mwindows main.cpp imgui/*.cpp -o ../TarnishedGrandArmory.exe \
  -lopengl32 -lgdi32 -ldwmapi -lversion -lcomdlg32 -lshell32 -ladvapi32 -limm32
