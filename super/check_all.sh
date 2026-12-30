#!/bin/sh
# 編譯並對多個版本的執行檔跑離線檢查。用法: VERSIONS=<放各版本的資料夾> sh check_all.sh [額外的執行檔]
cd "$(dirname "$0")"; [ -n "$W64DEVKIT" ] && export PATH="$W64DEVKIT/bin:$PATH"
g++ -std=c++17 -O2 -Wall -Wextra -static -municode resolve_check.cpp -o resolve_check.exe && ./resolve_check.exe "$@" $(for v in 2.3.2 2.3.1 2.3.0 2.1.0 2.0.0; do echo "$VERSIONS/$v/C-Dogs.SDL-$v-win64/bin/cdogs-sdl.exe"; done)
