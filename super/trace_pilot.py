"""短時間追蹤自動破關送出的指令。用法: python trace_pilot.py [秒]"""
import sys, os, time, struct; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
from gamectl import *
from collections import Counter
B = 0x140000000; f = lambda a: struct.unpack('<f', rd(a, 4))[0]; me = actor(i32(u64(B+0x1451C0))); N = {1: 'L', 2: 'R', 4: 'U', 8: 'D', 16: 'F', 32: 'Z'}
key('f8'); c = Counter(); tr = []; t0 = time.time()
while time.time()-t0 < float(sys.argv[1] if len(sys.argv) > 1 else 3):
    k_ = ''.join(v for b, v in N.items() if i32(me+0x6C) & b) or '-'; c[k_] += 1; p = (round(f(me+THING), 1), round(f(me+THING+4), 1))
    if not tr or tr[-1][:2] != (k_, p): tr.append((k_, p, round(time.time()-t0, 2)))
    time.sleep(0.004)
key('f8'); print(c.most_common(8)); print(tr[:14]); print('MoveVel', f(me+8), f(me+12), 'petrified', i32(me+0x1A0), 'confused', i32(me+0x1A4), 'speed?', len(tr))
