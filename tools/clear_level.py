"""過關測試：從記憶體讀地圖做 BFS，自動走到最近的敵人旁邊開火，並記錄 gMission 的 time / state 變化。
用法: python clear_level.py <最長秒數> [過關倒數時的截圖檔名]"""
import sys, time, struct
from gamemap import *
sec = float(sys.argv[1]); pic = sys.argv[2] if len(sys.argv) > 2 else None
B = 0x140000000; MIS = B+0x144E40; f = lambda a: struct.unpack('<f', rd(a, 4))[0]
held = set()
def press(want):
    for k_ in held-want: send(k_, 0)
    for k_ in want-held: send(k_, 1)
    held.clear(); held.update(want)
t0 = time.time(); last = None; names = {0: 'WAITING', 1: 'PLAY', 2: 'PICKUP'}; tp = 0; stuck = (0, 0, t0); jig = 0
kills0 = None
while time.time()-t0 < sec:
    st, tm, done = i32(MIS+0x38), i32(MIS+0x30), rd(MIS+0x3E, 1)[0]
    foes = [(int(f(e)), int(f(e+4)), i32(e+0x190)) for e in actors() if i32(e+0x78) < 0 and i32(e+0x190) > 0]
    if (st, done) != last or (st == 2 and time.time()-tp > 1):
        print(f'{time.time()-t0:5.1f}s state={st} time={tm} ({tm//4200}:{tm//70%60:02d}) 結束={done} 剩餘敵人 {len(foes)}'); last = (st, done); tp = time.time()
        if st == 2 and pic: press(set()); shot(pic); pic = None
    if done: break
    uid = i32(u64(B+0x1451C0)); a = actor(uid) if uid >= 0 else None
    if a and st == 1 and foes:
        x, y = f(a), f(a+4); s = (int(x)//16, int(y)//12); r = path(s, {(ex//16, ey//12) for ex, ey, _ in foes}); want = set()
        if r is not None:
            near = min(foes, key=lambda e: (e[0]-x)**2+(e[1]-y)**2)
            tx, ty = ((r[0][0]*16+8, r[0][1]*12+6) if len(r) > 1 else near[:2])
            if tx-x > 2: want.add('right')
            if x-tx > 2: want.add('left')
            if ty-y > 2: want.add('down')
            if y-ty > 2: want.add('up')
            if len(r) <= 6: want.add('x')
        if abs(x-stuck[0])+abs(y-stuck[1]) > 4: stuck = (x, y, time.time())
        elif time.time()-stuck[2] > 0.7: jig = time.time()+0.25; stuck = (x, y, time.time())
        if time.time() < jig: want = {('up', 'down', 'left', 'right')[int(time.time()*4) % 4], 'x'}
        press(want)
    else: press(set())
    time.sleep(0.02)
press(set()); print(f'結束，共 {time.time()-t0:.1f}s')
