#!/usr/bin/env bash
set -euo pipefail

# Run from the SourceСode directory in the MSYS2 UCRT64 terminal.
# Required package:
# pacman -S --needed mingw-w64-ucrt-x86_64-toolchain

command -v g++ >/dev/null || { echo "g++ not found. Open the MSYS2 UCRT64 terminal."; exit 1; }
command -v windres >/dev/null || { echo "windres not found. Install the UCRT64 toolchain."; exit 1; }

if [[ ! -f NotificationsYou3.cpp || ! -f app.rc || ! -f app.ico ]]; then
  echo "Run this script from the SourceСode directory containing the project sources."
  exit 1
fi

echo "[1/4] Compiling application resources..."
windres app.rc -O coff -o app.res

echo "[2/4] Building NotificationsYou3.exe..."
g++ -static -static-libgcc -static-libstdc++ -O3 -std=c++17 \
  -DUNICODE -D_UNICODE -mwindows \
  NotificationsYou3.cpp app.res \
  -o NotificationsYou3.exe \
  -luser32 -lgdi32 -lshell32 -lole32 \
  -ld2d1 -ldwrite -lwindowscodecs -ladvapi32

echo "[3/4] Compiling installer resources (installer.rc embeds the application EXE)..."
windres installer.rc -O coff -o installer.res

echo "[4/4] Building NotificationsYou3_Setup.exe..."
g++ -static -static-libgcc -static-libstdc++ -O3 -std=c++17 \
  -DUNICODE -D_UNICODE -mwindows \
  installer.cpp installer.res \
  -o NotificationsYou3_Setup.exe \
  -luser32 -lgdi32 -lshell32 -lole32 -luuid \
  -lcomctl32 -ladvapi32

echo
echo "Build completed:"
ls -lh NotificationsYou3.exe NotificationsYou3_Setup.exe
