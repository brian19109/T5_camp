#!/bin/sh
# 從剛啟動的主選單進入 Deathmatch / Doom（按鍵順序也就是手動操作的順序）
cd "$(dirname "$0")" && python gamectl.py key:enter wait:0.5 key:up*2 wait:0.2 key:enter wait:0.5 key:down*2 wait:0.2 key:enter wait:2.5 \
  key:enter wait:1 key:enter wait:1 key:x wait:0.7 key:x wait:1 key:x wait:3 state
