"""逐項開關綜合工具的五題功能並檢查記憶體。用法: python test_features.py（遊戲要在關卡中、已注入）"""
import sys, os, time, struct; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
from gamectl import *
B = 0x140000000; P = lambda: u64(B+0x1451C0); A = lambda: actor(i32(P())); T = lambda: i32(B+0x144E70); bad = 0
def ck(name, ok, info=''):
    global bad; bad += not ok; print(('PASS ' if ok else 'FAIL ')+name, info)
def hold(ks, t): [send(k_, 1) for k_ in ks]; time.sleep(t); [send(k_, 0) for k_ in ks]; time.sleep(0.25)
ammo = lambda: [i32(u64(A()+0x168)+4*j) for j in range(i32(A()+0x178))]
def locks(t):
    [send(k_, 1) for k_ in ('z', 'down')]; m = 0; t0 = time.time()
    while time.time()-t0 < t: m = max(m, i32(A()+0x1B0)); time.sleep(0.01)
    [send(k_, 0) for k_ in ('z', 'down')]; time.sleep(0.2); return m
l0 = i32(P()+0xE8); key('f1'); ck('F1 命數', i32(P()+0xE8) == 99, f'{l0} -> {i32(P()+0xE8)}')
t0 = T(); key('f2'); time.sleep(0.6); a = T(); time.sleep(0.6); b = T(); key('f2'); time.sleep(0.1); c = T(); ck('F2 時間鎖定', all(420000 <= q < 420070 for q in (a, b)), f'{t0} -> {a}, {b}'); ck('F2 關閉後接回原本時間', t0 < c < t0+250, f'{t0} -> {c}')
a0 = ammo(); hold(['x'], 0.6); a1 = ammo(); key('f4'); hold(['x'], 0.6); a2 = ammo(); key('f4'); print('SKIP F4 子彈（這個模式的武器不耗子彈）') if a0 == a1 else ck('F4 子彈', a1 == a2, f'關閉時 {[x-y for x, y in zip(a0, a1)]}，開啟時 {[x-y for x, y in zip(a1, a2)]}')
x = locks(0.5); key('f5'); y = locks(0.5); key('f5'); ck('F5 衝刺', x > 40 and y == 0, f'slideLock 最大 {x} -> {y}')
key('f1'); print('失敗', bad); sys.exit(bad)
