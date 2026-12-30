"""追蹤子彈與慢動作：用時間倒流讓「關」和「開」從同一個狀態開始，再比較差異。用法: python test_combat.py（剛進關卡、已注入）"""
import sys, os, math; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
from gamemap import *
import time
B = 0x140000000; f = lambda a: struct.unpack('<f', rd(a, 4))[0]; me = lambda: actor(i32(u64(B+0x1451C0))); T = lambda: i32(B+0x144E70); pos = lambda: (f(me()), f(me()+4))
foes = lambda: {i32(a+0x7C): (f(a), f(a+4), i32(a+0x190)) for a in actors() if i32(a+0x78) < 0 and i32(a+0x190) > 0}
def running():                                                      # 視窗失去焦點時遊戲會自己暫停
    for _ in range(5):
        t = T(); time.sleep(0.15)
        if T() != t: return True
        key('enter')
    return False
D = {'left': (-1, 0), 'right': (1, 0), 'up': (0, -1), 'down': (0, 1)}
def room(d):                                                        # 這個方向有幾格空地
    x, y = pos(); c, r = int(x)//16, int(y)//12; n = 0
    while free(c+D[d][0]*(n+1), r+D[d][1]*(n+1)) and n < 12: n += 1
    return n * (16 if D[d][0] else 12)
def los(x, y, X, Y): n = int(math.hypot(X-x, Y-y)/4)+1; return all(free(int(x+(X-x)*i/n)//16, int(y+(Y-y)*i/n)//12) for i in range(n+1))
def closest(): x, y = pos(); return min(((math.hypot(e[0]-x, e[1]-y), e[0]-x, e[1]-y) for e in foes().values() if los(x, y, e[0], e[1])), default=(999, 1, 1))
def moving():                                                       # 敵人已經發現主角、正在移動
    p = foes(); time.sleep(0.12); n = foes(); return sum(math.hypot(n[k_][0]-p[k_][0], n[k_][1]-p[k_][1]) for k_ in n if k_ in p) > 4
def back(t):                                                        # 倒流到時間 t
    send('r', 1); t0 = time.time()
    while T() > t and time.time()-t0 < 8: time.sleep(0.002)
    send('r', 0); time.sleep(0.05)
def fire(d, sec):
    key(d, 0.04); ang, turn, end = {}, {}, {}; h0 = sum(e[2] for e in foes().values()); send('x', 1); t0 = time.time()
    while time.time()-t0 < sec:
        A, sz, n = u64(B+0x13F5A0), u64(B+0x13F5A8), i32(B+0x13F5B0); raw = rd(A, sz*n) if n else b''
        for i in range(n):
            b = raw[i*sz:(i+1)*sz]
            if not b[BUSE]: continue
            u_, (vx, vy) = struct.unpack_from('<i', b)[0], struct.unpack_from('<ff', b, 0x38)
            if abs(vx)+abs(vy) < .1: continue
            bx, by = struct.unpack_from('<ff', b, 0x28); near_ = min((math.hypot(e[0]-bx, e[1]-by) for e in foes().values()), default=999) if len(sys.argv) > 1 else 0; end[u_] = (round(bx), round(by), round(vx, 1), round(vy, 1), struct.unpack_from('<i', b, 0x18)[0], round(min(near_, end[u_][5] if u_ in end else 999)))
            a = math.degrees(math.atan2(vy, vx)); turn.setdefault(u_, 0); q = abs((a-ang.get(u_, a)+180) % 360-180); turn[u_] += q if q <= 50 else 0; ang[u_] = a      # 一次超過 50 度是撞牆反彈
        time.sleep(0.003)
    send('x', 0); time.sleep(0.4); v = list(turn.values())
    if len(sys.argv) > 1: print('   子彈最後位置(x, y, vx, vy, 飛行 tick, 離敵人最近):', list(end.values())[:5], '主角', [round(q) for q in pos()], '敵人', [(round(e[0]), round(e[1]), e[2]) for e in foes().values() if math.hypot(e[0]-pos()[0], e[1]-pos()[1]) < 160])
    return sum(q > 5 for q in v), len(v), max(v, default=0), h0-sum(e[2] for e in foes().values())
def run(sec, win):
    """移動中敵人的速度：每 win 秒一窗，只算前後兩半都有移動的窗，取中位數。慢動作時窗要放長 4 倍，
    讓敵人經過一樣長的時間，不然走走停停的比例不同，兩邊不能比。主角左右來回走，量總位移"""
    w = []; ps = 0; t0 = time.time(); hist = [(t0, foes())]; q = pos(); d = None; ds = sorted(D, key=room)[-1]; opp = {'left': 'right', 'right': 'left', 'up': 'down', 'down': 'up'}
    while time.time()-t0 < sec:
        nd = ds if int((time.time()-t0)/.6) % 2 == 0 else opp[ds]
        if nd != d: d and send(d, 0); send(nd, 1); d = nd
        time.sleep(win/2); hist.append((time.time(), foes())); r = pos(); ps += math.hypot(r[0]-q[0], r[1]-q[1]); q = r
        if len(hist) > 2:
            (ta, a), (_, b), (tc, c) = hist[-3:]
            for k_ in c:
                if k_ in a and k_ in b and all(math.hypot(p[k_][0]-o[k_][0], p[k_][1]-o[k_][1]) > .4 for o, p in ((a, b), (b, c))): w.append(math.hypot(c[k_][0]-a[k_][0], c[k_][1]-a[k_][1])/(tc-ta))
    send(d, 0); w.sort(); return (w[len(w)//2] if w else 0), ps/sec, len(w)
bad = 0
if not running(): sys.exit('FAIL 遊戲沒有在跑')
key('f3'); key('f8'); t0 = time.time()
while time.time()-t0 < 20:                                           # 等到附近有敵人，而且背對敵人的方向有空間
    c, dx, dy = closest(); away = [d for d in D if D[d][0]*dx+D[d][1]*dy < 0 and room(d) >= 70]
    if 25 < c < 85 and away and moving(): break
    time.sleep(0.02)
else: print('（20 秒內沒有等到理想的起點）')
key('f8'); running(); c, dx, dy = closest(); away = max((d for d in D if D[d][0]*dx+D[d][1]*dy < 0), key=room); s = T(); time.sleep(0.05)
print(f'起點：最近敵人 {c:.0f}px，朝反方向 {away}（空地 {room(away)}px）')
a = fire(away, 1.2); back(s); key('f6'); b = fire(away, 1.2); key('f6'); ok = a[0] == 0 and b[0] >= 3 and b[3] > a[3]; bad += not ok
print(('PASS' if ok else 'FAIL'), f'追蹤子彈：關 {a[0]}/{a[1]} 顆轉彎、敵人扣血 {a[3]}；開 {b[0]}/{b[1]} 顆轉彎（最多 {b[2]:.0f} 度）、敵人扣血 {b[3]}')
back(s); a = run(3, .25); key('f7'); b = run(8, 1.); key('f7'); r = b[0]/max(a[0], .1); ok = a[2] > 5 and b[2] > 5 and .15 <= r <= .4 and b[1] > a[1]*.6; bad += not ok
print(('PASS' if ok else 'FAIL'), f'慢動作：移動中的敵人 {a[0]:.0f} -> {b[0]:.0f} px/s（{r:.0%}，樣本 {a[2]}/{b[2]}），主角 {a[1]:.0f} -> {b[1]:.0f} px/s'); key('f3'); sys.exit(bad)
