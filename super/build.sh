#!/bin/sh
cd "$(dirname "$0")"; [ -n "$W64DEVKIT" ] && export PATH="$W64DEVKIT/bin:$PATH"     # g++ 不在 PATH 的話，先設 W64DEVKIT
F="-std=c++17 -O2 -Wall -Wextra -Wno-unused-function -Wno-missing-field-initializers -Wno-cast-function-type -static -s"
for i in 1 2 3 4 5 6; do rm -f CampSuper.dll 2>/dev/null && break; sleep 0.5; done     # 遊戲剛關閉時檔案可能還被占用
g++ $F -shared super.cpp -o CampSuper.dll -luser32 && g++ $F -municode launcher.cpp -o CampSuperCli.exe && windres gui.rc -O coff -o gui.res && g++ $F -municode -mwindows gui.cpp gui.res -o CampSuper.exe -lcomdlg32 -lshell32 -lole32 -luuid && rm -f gui.res && echo "build ok"
