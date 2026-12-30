"""開 F8 自動破關並記錄進度。用法: python test_pilot.py <最長秒數> [截圖檔名]"""
import sys, os, time, struct; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
from gamectl import *
B = 0x140000000; P = lambda: u64(B+0x1451C0); sec = float(sys.argv[1]); t0 = time.time(); last = None; pic = sys.argv[2] if len(sys.argv) > 2 else None
def goals():
    m = u64(B+0x144E48); d, sz, n = u64(m+0x220), u64(m+0x228), i32(m+0x230); return [(i32(d+i*sz+8), i32(d+i*sz+0x44), i32(d+i*sz+0x34)) for i in range(n)]
key('f8'); names = ['殺', '撿', '破壞', '救', '調查']; tp = 0
while time.time()-t0 < sec:
    g_, done, st = goals(), rd(B+0x144E7E, 1)[0], i32(B+0x144E78); a = actor(i32(P())) if i32(P()) >= 0 else None; h = i32(a+0x190) if a else None
    if (g_, done, st) != last or time.time()-tp > 8:
        last = (g_, done, st); tp = time.time(); print(f'{tp-t0:5.1f}s 任務 ' + ' '.join(f'{names[t] if t < 5 else t}{d}/{r}' for t, d, r in g_) + f'  血量 {h} 命數 {i32(P()+0xE8)} 狀態 {st} 完成 {done}')
        if pic and any(d for _, d, _ in g_): shot(pic); pic = None
    if done: win = all(d >= r for _, d, r in g_) and i32(P()+0xE8) > 0; print(f'{"過關" if win else "沒過，主角死了"}，共 {time.time()-t0:.1f}s'); break      # 死掉也會結束關卡，不能只看有沒有結束
    time.sleep(0.05)
key('f8')
