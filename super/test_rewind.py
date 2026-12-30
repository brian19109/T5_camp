"""追蹤子彈轉彎角度 + 時間倒流一致性。用法: python test_rewind.py [截圖檔名]（在關卡中、已注入）。用 F8 自動破關去打怪，打死至少 2 隻後倒流"""
import sys, os, time, struct, math; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
from gamectl import *
B = 0x140000000; f2 = lambda b, o: struct.unpack_from('<ff', b, o); T = lambda: i32(B+0x144E70); P = lambda: u64(B+0x1451C0); me = lambda: actor(i32(P()))
def arr(a): return u64(a), u64(a+8), i32(a+16)
def bullets():
    d, sz, n = arr(B+0x13F5A0); raw = rd(d, sz*n) if n else b''; r = {}
    for i in range(n):
        b = raw[i*sz:(i+1)*sz]
        if b[BUSE]: r[struct.unpack_from('<i', b)[0]] = f2(b, 0x28+0x10)
    return r
def turning(t):
    first, turn = {}, {}; send('x', 1); t0 = time.time()
    while time.time()-t0 < t:
        for u_, (vx, vy) in bullets().items():
            if abs(vx)+abs(vy) < .1: continue
            a = math.atan2(vy, vx); p = first.get(u_); 
            if p is not None: d = abs((a-p+math.pi) % (2*math.pi)-math.pi); turn[u_] = turn.get(u_, 0)+d
            first[u_] = a
        time.sleep(0.004)
    send('x', 0); return len(first), math.degrees(max(turn.values(), default=0))
def state():                                                        # 隔 1.5 ms 讀兩次，時間和內容都一樣才採用，避免讀到更新一半的狀態
    for _ in range(20):
        a = once(); time.sleep(0.0015); b = once()
        if a and a == b: return a
    return None
def once():
    for _ in range(20):
        t = T(); d, sz, n = arr(B+0x13F5C0); raw = rd(d, sz*n); L = i32(P()+0xE8); goals = i32(u64(u64(B+0x144E48)+0x220)+0x44)
        s = tuple((struct.unpack_from('<i', raw, i*sz+0x7C)[0], f2(raw, i*sz+THING), struct.unpack_from('<i', raw, i*sz+0x190)[0]) for i in range(n) if raw[i*sz+USE])
        if T() == t: return t, (s, L, goals)
    return None
log = {}; t0 = time.time(); s0 = state(); key('f8'); ang = {}; turn = {}; g0 = s0[1][2]
while time.time()-t0 < 20:
    s = state()
    if s: log[s[0]] = s[1]
    for u_, (vx, vy) in bullets().items():
        if abs(vx)+abs(vy) < .1: continue
        a = math.atan2(vy, vx)
        if u_ in ang: turn[u_] = turn.get(u_, 0)+abs((a-ang[u_]+math.pi) % (2*math.pi)-math.pi)
        ang[u_] = a
    if s and s[1][2] >= g0+2 and time.time()-t0 > 5: break
    time.sleep(0.003)
key('f8'); print(f'子彈 {len(ang)} 顆，單顆最多轉 {math.degrees(max(turn.values(), default=0)):.0f} 度')
time.sleep(0.1); e = state(); H = lambda s: sum(a[2] for a in s[1][0][1:] if a[2] > 0)
print(f'自動打鬥：時間 {s0[0]} -> {e[0]}，場上角色 {len(s0[1][0])} -> {len(e[1][0])}，敵人總血量 {H(s0)} -> {H(e)}，擊殺進度 {s0[1][2]} -> {e[1][2]}')
send('r', 1); same = diff = 0; t0 = time.time(); seen = set(); ex = None
while time.time()-t0 < 4.5 and (ex is None or same < 9999):
    s = state()
    if s and s[0] in log and s[0] not in seen and s[0] < e[0]-2:
        seen.add(s[0]); ok = s[1] == log[s[0]]; same += ok; diff += not ok
        if not ok and ex is None: ex = [(a, b) for a, b in zip(s[1][0], log[s[0]][0]) if a != b][:2] or (s[1][1:], log[s[0]][1:])
    if len(sys.argv) > 1 and 1.0 < time.time()-t0 < 1.05: shot(sys.argv[1])
    time.sleep(0.003)
r = state(); send('r', 0); time.sleep(0.4); g_ = state()
print(f'倒流 4.5s：時間回到 {r[0]}，角色 {len(r[1][0])}，敵人總血量 {H(r)}，擊殺進度 {r[1][2]}；比對 {same+diff} 個時間點，完全相同 {same}，不同 {diff}', ex or ''); print(f'放開後繼續：時間 {g_[0]}')
