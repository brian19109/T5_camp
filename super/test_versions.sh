#!/bin/sh
# 同時測多個版本。用法: test_versions.sh dm|sand|combat|stress|toggle|eject <版本...>   結果寫到 $OUT/<版本>_<模式>.txt
export PYTHONUTF8=1; cd "$(dirname "$0")"; MODE=$1; shift; cp CampSuper.ini CampSuper.ini.bak 2>/dev/null; trap "mv -f CampSuper.ini.bak CampSuper.ini 2>/dev/null" EXIT;     # 測試會改掉記住的遊戲路徑，結束時還原
 V=${VERSIONS:?先設定 VERSIONS，指到放各版本的資料夾}; OUT=${OUT:-.}; rm -f CampSuper.log
for v in "$@"; do ./CampSuperCli.exe --new "$V/$v/C-Dogs.SDL-$v-win64/bin/cdogs-sdl.exe" --screen=800x600 > "$OUT/${v}_launch.txt" 2>&1 & done; wait
sleep 11
for v in "$@"; do (
  export GAME_PID=$(grep -oE 'PID [0-9]+' "$OUT/${v}_launch.txt" | cut -d' ' -f2); f="$OUT/${v}_$MODE.txt"
  [ -n "$GAME_PID" ] || { echo "launch failed" > "$f"; exit; }
  if [ "$MODE" = dm ]; then sh ../tools/enter_deathmatch.sh > "$f" 2>&1; python test_features.py >> "$f" 2>&1
  elif [ "$MODE" = toggle ] || [ "$MODE" = eject ]; then sh ../tools/enter_sand.sh > "$f" 2>&1; python test_pickup.py $MODE >> "$f" 2>&1
  elif [ "$MODE" = stress ]; then sh ../tools/enter_sand.sh > "$f" 2>&1; python test_stress.py ${LIMIT:-70} >> "$f" 2>&1
  elif [ "$MODE" = combat ]; then sh ../tools/enter_sand.sh > "$f" 2>&1; python test_combat.py $VERBOSE >> "$f" 2>&1
  else sh ../tools/enter_sand.sh > "$f" 2>&1; python test_rewind.py >> "$f" 2>&1; python test_pilot.py 45 >> "$f" 2>&1; fi
  python ../tools/gamectl.py "shot:$OUT/${v}_$MODE.png" >> "$f" 2>&1; for i in 1 2 3 4 5; do taskkill //PID $GAME_PID > /dev/null 2>&1 || break; sleep 1; done     # 關卡中第一次關閉只會離開關卡
  tasklist //NH //FI "PID eq $GAME_PID" 2>/dev/null | grep -q cdogs-sdl && taskkill //F //PID $GAME_PID > /dev/null 2>&1     # 2.3.0 會卡在結算畫面，正常關不掉
) & done; wait
