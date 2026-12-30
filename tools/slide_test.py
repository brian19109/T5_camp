"""第五題量測：按住 Z+方向鍵，每 10ms 取樣 冷卻 與座標。用法: python slide_test.py <方向> <秒> [截圖檔名]"""
import sys, time, struct
from gamectl import *
d, sec = sys.argv[1], float(sys.argv[2])
B = 0x140000000; a = actor(i32(u64(B+0x1451C0))); f = lambda o: struct.unpack('<f', rd(a+o, 4))[0]
x0, y0 = f(0), f(4); locks = []; slides = 0; t0 = time.time(); send(d, 1); send('z', 1); done = len(sys.argv) < 4
while time.time() - t0 < sec:
    v = i32(a+0x1B0)
    if locks and v > locks[-1]: slides += 1
    locks.append(v); time.sleep(0.01)
    if not done and time.time() - t0 > sec * 0.6: shot(sys.argv[3]); done = True
send('z', 0); send(d, 0); time.sleep(0.2)
dist = ((f(0)-x0)**2 + (f(4)-y0)**2) ** 0.5
print(f'按住 Z+{d} {sec}s：位移 {dist:.0f}px，冷卻 最大 {max(locks)}，重新進入冷卻 {slides} 次')
