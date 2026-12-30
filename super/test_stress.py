"""壓力測試：F12 全開，自動破關和倒流交替進行，過關後進下一關，最後卸載並比對 .text 是否還原。"""
import sys, os; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
from gamectl import *
import random
B = 0x140000000; T = lambda: i32(B+0x144E70); done = lambda: rd(B+0x144E7E, 1)[0]; P = lambda: u64(B+0x1451C0); random.seed(1); k.OpenEventW.restype = W.HANDLE; k.SetEvent.argtypes = [W.HANDLE]
def modified():
    """記憶體和磁碟的 .text 有幾個 byte 不同"""
    raw = open(PATH, 'rb').read(); pe = struct.unpack_from('<I', raw, 0x3c)[0]; so = pe+24+struct.unpack_from('<H', raw, pe+20)[0]; vs, rv, rs, ro = struct.unpack_from('<IIII', raw, so+8); n = min(vs, rs)
    hm = (W.HMODULE * 1)(); need = W.DWORD(); ps = C.WinDLL('psapi'); ps.EnumProcessModulesEx.argtypes = [W.HANDLE, C.c_void_p, W.DWORD, C.c_void_p, W.DWORD]; ps.EnumProcessModulesEx(PROC, hm, C.sizeof(hm), C.byref(need), 3)
    b = C.create_string_buffer(n); k.ReadProcessMemory(PROC, C.c_void_p(hm[0]+rv), b, n, None); return sum(x != y for x, y in zip(b.raw, raw[ro:ro+n]))
print('注入後 .text 改動', modified(), 'bytes'); key('f12'); t0 = time.time(); rew = lv = 0; ends = 0; LV = []
LIMIT = float(sys.argv[1]) if len(sys.argv) > 1 else 70
while time.time()-t0 < LIMIT and ends < 2:
    if ends == 0 and len(LV) == 0 and time.time()-t0 > 9: LV.append(i32(P()+0xE8))
    if done():                                                       # 過關：關掉自動破關，按過結算和簡報畫面，進下一關再打開
        ends += 1; print(f'{time.time()-t0:5.1f}s 過第 {ends} 關'); key('f8'); t1 = time.time()
        while time.time()-t1 < 12 and not (done() == 0 and i32(P()) >= 0 and T() > 30): key('x'); time.sleep(0.5)
        key('f8'); continue
    time.sleep(random.uniform(1.0, 2.5))
    if not done() and time.time()-t0 < 9: send('r', 1); time.sleep(random.uniform(0.2, 0.9)); send('r', 0); rew += 1
a = actor(i32(P())) if i32(P()) >= 0 else None; print(('PASS' if LV == [99] else 'FAIL'), '倒流後命數', LV); print(f'倒流 {rew} 次，過關 {ends} 次，主角血量 {i32(a+0x190) if a else None}，命數 {i32(P()+0xE8)}'); key('f12')
h = k.OpenEventW(2, False, f'Local\\CampEngine_{PID}_CampSuper'); k.SetEvent(h); time.sleep(1.2); m = modified(); t = T(); time.sleep(0.4); u_ = T()
print(('PASS' if m == 0 else 'FAIL'), f'卸載後 .text 改動 {m} bytes，遊戲時間 {t} -> {u_}'); sys.exit(m)
