"""邊玩邊驗證推出來的欄位：鑰匙、門、任務目標、關卡狀態有變化就印一行。只讀不寫。用法: python struct_live.py <最長秒數>"""
import struct, sys, time
from gamectl import *
sys.stdout.reconfigure(encoding='utf-8'); M, MAP = 0x140144E40, 0x14013F780; last = None; t0 = time.time(); sec = float(sys.argv[1])
KIND = {}
def kind(c):                                                          # 格子種類的 +2C：0 地板、1 牆、2 門
    if c not in KIND: KIND[c] = i32(c+0x2C) if c else -1
    return KIND[c]
KEY = {1: '黃', 2: '綠', 4: '藍', 8: '紅'}
while time.time()-t0 < sec:
    try:
        n, sz = i32(MAP+0x18), i32(MAP+0x10); raw = rd(u64(MAP+8), n*sz); q = lambda i, o: struct.unpack_from('<Q', raw, i*sz+o)[0]
        doors = [i for i in range(n) if q(i, 0x10) and kind(q(i, 0)) == 2]; opened = sum(raw[i*sz+0xC] for i in doors)
        o = u64(M+8)+0x220; ob = [(i32(u64(o)+0x48*i+0x44), i32(u64(o)+0x48*i+0x34)) for i in range(i32(o+0x10))]; k_, st, over = i32(M+4), i32(M+0x38), rd(M+0x3E, 1)[0]
    except OSError: break
    now = (k_, opened, ob, st, over)
    if now != last: print(f'{time.time()-t0:5.1f}s 鑰匙 {k_:2d}（{"".join(v for b, v in KEY.items() if k_ & b) or "無"}） 門 {opened}/{len(doors)} 開 目標 {" ".join(f"{a}/{b}" for a, b in ob)} 狀態 {st}', flush=True); last = now
    if over: print('關卡結束', flush=True); break
    time.sleep(0.05)
