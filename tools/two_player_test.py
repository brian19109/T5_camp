"""雙人測試：兩人同時開火、同時衝刺，再讓 P1 走到 P2 旁邊對他開槍。用法: python two_player_test.py stats | shoot <秒> [截圖]"""
import sys, time
from gamemap import *
B = 0x140000000; f = lambda a: struct.unpack('<f', rd(a, 4))[0]
P = lambda i: u64(B+0x1451C0) + i*0x140
act = lambda i: actor(i32(P(i)))
ammo = lambda i: i32(u64(act(i)+0x168)); hp = lambda i: i32(act(i)+0x190)
def hold(ks, t, sample=None):
    [send(k_, 1) for k_ in ks]; t0 = time.time(); out = []
    while time.time()-t0 < t: out.append(sample() if sample else 0); time.sleep(0.01)
    [send(k_, 0) for k_ in ks]; time.sleep(0.2); return out
if sys.argv[1] == 'stats':
    a0 = (ammo(0), ammo(1)); hold(['x', 'nenter'], 1.5); print(f'命數 {i32(P(0)+0xE8)}/{i32(P(1)+0xE8)}　同時開火 1.5s 子彈 {a0} -> {(ammo(0), ammo(1))}')
    L = hold(['z', 'left', 'ndot', 'n4'], 0.6, lambda: (i32(act(0)+0x1B0), i32(act(1)+0x1B0))); print(f'同時衝刺 0.6s 冷卻 最大 {max(l[0] for l in L)}/{max(l[1] for l in L)}　時間 {i32(B+0x144E70)//4200}:{i32(B+0x144E70)//70%60:02d}')
else:
    held = set(); t0 = time.time(); ok_ = False; last = (0, 0, t0)
    def press(w): [send(k_, 0) for k_ in held-w]; [send(k_, 1) for k_ in w-held]; held.clear(); held.update(w)
    while time.time()-t0 < 25:
        a, b = act(0), act(1); x, y, X, Y = f(a), f(a+4), f(b), f(b+4); row, col = int(Y)//12, int(X)//16
        side = next((s_ for s_ in (1, -1) if all(free(col+s_*k_, row) for k_ in (1, 2))), None)     # 站在 P2 同一列、隔兩格、中間沒有牆
        if side is None: break
        gx, gy = col*16+8+side*32, Y
        if abs(x-gx) <= 6 and abs(y-gy) <= 2: ok_ = True; break
        r = path((int(x)//16, int(y)//12), {(int(gx)//16, row)})
        nxt = r[0] if r else (int(gx)//16, row)
        if abs(x-last[0])+abs(y-last[1]) > 2: last = (x, y, time.time())
        elif time.time()-last[2] > 1.2: ok[nxt[1]*W_+nxt[0]] = 0; last = (x, y, time.time()); continue        # 試了過不去的格子當成牆，換條路或換一邊站
        tx, ty = (r[0][0]*16+8, r[0][1]*12+6) if r and len(r) > 1 else (gx, gy)
        press({n_ for n_, c in (('right', tx-x > 2), ('left', x-tx > 2), ('down', ty-y > 1), ('up', y-ty > 1)) if c}); time.sleep(0.01)
    press(set())
    if not ok_: sys.exit('沒有走到定位')
    d = 'left' if side > 0 else 'right'; send(d, 1); time.sleep(0.05); send(d, 0); h0 = hp(1); sec = float(sys.argv[2]); send('x', 1)
    time.sleep(sec*0.7); len(sys.argv) > 3 and shot(sys.argv[3]); time.sleep(sec*0.3); send('x', 0); time.sleep(0.3)
    print(f'P1 和 P2 同一列，向{d}開火 {sec}s：P2 血量 {h0} -> {hp(1)}')
