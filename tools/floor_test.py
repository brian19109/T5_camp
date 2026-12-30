"""毒地板測試：進 Campaign / Doom，走到會扣血的地板站著不動，量每秒扣多少血。用法: python floor_test.py [dll 路徑 ...]"""
import os, subprocess, sys, time
from gamemap import *
B = 0x140000000; f = lambda a: struct.unpack('<f', rd(a, 4))[0]; me = lambda: actor(i32(u64(B+0x1451C0))); I = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'bin', 'injector.exe')
bad = {c for c in set(cls) if u64(c+0x30) and rd(u64(c+0x30), 1)[0] and rd(c+0x28, 1)[0]}; goals = {(i % W_, i//W_) for i, c in enumerate(cls) if c in bad and sum((i+d) < n and cls[i+d] in bad for d in (1, -1, W_, -W_)) == 4}
print('會扣血的格子', len(goals)); held = set(); t0 = time.time()
def press(w): [send(k_, 0) for k_ in held-w]; [send(k_, 1) for k_ in w-held]; held.clear(); held.update(w)
def awake():                                                         # 視窗失去焦點時遊戲會自己暫停
    for _ in range(5):
        t = i32(B+0x144E70); time.sleep(0.12)
        if i32(B+0x144E70) != t: return
        key('enter')
awake(); n_ = 0; last = (0, 0, t0)
while time.time()-t0 < 55:
    n_ += 1
    a = me(); x, y = f(a), f(a+4); s = (int(x)//16, int(y)//12)
    if s in goals: break
    if abs(x-last[0])+abs(y-last[1]) > 3: last = (x, y, time.time())
    elif time.time()-last[2] > 1.2: press(set()); awake(); ok[blk[1]*W_+blk[0]] = 0; last = (x, y, time.time())          # 試了過不去的格子當成牆，換條路
    r = path(s, goals)
    if not r: press(set()); sys.exit('走不到')
    blk = r[0]
    tx, ty = r[0][0]*16+8, r[0][1]*12+6; press({m for m, c in (('right', tx-x > 1), ('left', x-tx > 1), ('down', ty-y > 1), ('up', y-ty > 1)) if c}); time.sleep(0.01)
else: press(set()); sys.exit(f'55 秒內沒走到，停在 {s}')
press(set()); time.sleep(0.5); awake(); print(f'走了 {time.time()-t0:.0f}s，站在會扣血的地板上，血量 {i32(me()+0x190)}')
def rate(sec):
    """毒地板每次剛好扣 1，其他數字是敵人打的，分開算"""
    a = me(); h = i32(a+0x190); t = time.time(); floor = other = 0
    while time.time()-t < sec and h > 0:
        n_ = i32(a+0x190); d = h-n_; h = n_
        if 0 < d <= 3: floor += d
        elif d > 3: other += d
        time.sleep(0.004)
    return f'毒地板每秒扣 {floor/(time.time()-t):.1f}（敵人另外打掉 {other}）'
print(f'沒有注入：{rate(4)}')
for d in sys.argv[1:]:
    print(subprocess.run([I, d], capture_output=True, text=True).stdout.strip().split('\n')[-1]); time.sleep(0.1); q = rate(0.8 if 'old' in d else 4); print(f'{os.path.basename(d)}：{q}，時間 {i32(B+0x144E70)}，血量 {i32(me()+0x190) if me() else "死亡"}'); subprocess.run([I, '--eject', d], capture_output=True); time.sleep(0.4)
