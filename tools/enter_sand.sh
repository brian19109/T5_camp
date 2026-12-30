#!/bin/sh
# 從剛啟動的主選單進入 Campaign / Sand 第一關
cd "$(dirname "$0")" && python gamectl.py key:enter wait:0.5 key:up*4 wait:0.2 key:enter wait:0.5 key:down wait:0.2 key:enter wait:2.5 key:enter wait:1.2 key:enter wait:1.2 \
  key:x wait:0.8 key:x wait:1.2 key:x wait:1.2 key:down*2 wait:0.2 key:x wait:1.5 key:x wait:1.8 key:x wait:1.2 key:x wait:1.2 key:x wait:3 state
