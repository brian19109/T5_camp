"""第三題量測：追著最近的敵人走，每 20ms 取樣主角血量並印出變化。
用法: python health_test.py <秒> [until=血量] [fire]   血量低於 until 就提早停；加 fire 會同時開槍"""
import sys, time, struct
from gamectl import *
sec, until, fire = float(sys.argv[1]), int(sys.argv[2]) if len(sys.argv) > 2 else -1, 'fire' in sys.argv
B = 0x140000000; f = lambda p: struct.unpack('<f', rd(p, 4))[0]; held = set(); t0 = time.time(); last = None; mn = 10**9; contact = 0; n = 0
foes0 = [i32(a+0x190) for a in actors() if i32(a+0x78) < 0]
def press(want):
    for k_ in held - want: send(k_, 0)
    for k_ in want - held: send(k_, 1)
    held.clear(); held.update(want)
while time.time() - t0 < sec:
    uid = i32(u64(B+0x1451C0)); a = actor(uid) if uid >= 0 else None
    h = i32(a+0x190) if a else None
    if h != last: print(f'{time.time()-t0:6.2f}s health {last} -> {h}'); last = h
    if h is None: break
    mn = min(mn, h)
    if h < until: break
    x, y = f(a), f(a+4); foes = [(f(e), f(e+4)) for e in actors() if i32(e+0x78) < 0 and i32(e+0x190) > 0]; want = {'x'} if fire else set()
    if foes:
        ex, ey = min(foes, key=lambda p: (p[0]-x)**2 + (p[1]-y)**2); n += 1; contact += (ex-x)**2 + (ey-y)**2 < 20**2
        if ex - x > 6: want.add('right')
        if x - ex > 6: want.add('left')
        if ey - y > 6: want.add('down')
        if y - ey > 6: want.add('up')
        if time.time() * 2 % 4 < 0.6: want ^= {'up'} if 'down' not in want else {'down'}   # 偶爾換方向，避免卡牆
    press(want); time.sleep(0.02)
press(set())
foes1 = [i32(a+0x190) for a in actors() if i32(a+0x78) < 0]
print(f'觀察 {time.time()-t0:.1f}s，主角最低血量 {mn}，貼身敵人的時間 {100*contact/max(1,n):.0f}%；敵人 {len(foes0)}→{len(foes1)} 名，總血量 {sum(max(0,v) for v in foes0)}→{sum(max(0,v) for v in foes1)}')
