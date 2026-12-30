#!/bin/sh
# 卸載舊的、重新編譯、再注入（遊戲不用重開）
cd "$(dirname "$0")"; ./CampSuper.exe --eject; sh build.sh && ./CampSuper.exe; sleep 0.4; tail -1 CampSuper.log
