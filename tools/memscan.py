"""簡單的記憶體掃描器，只讀不寫，用法跟 Cheat Engine 的精神一樣。執行後輸入指令：
  first <數值>        找出所有等於這個數值的位址（4 byte，對齊 4）
  next <數值>         從上次剩下的裡面，留下現在等於這個數值的
  list                列出剩下的位址
  ptr <位址>          這個位址裡放的是哪裡（8 byte）
  watch <位址> <長度> <秒>   盯著這一塊，列出有變動的欄位，用來猜結構裡每個欄位是什麼（長度是 16 進位）
  trace <位址> <秒>   盯著這個位址前後 512 byte，列出「變大之後一格一格減回去」的欄位，用來找倒數用的計時器
  quit"""
import ctypes as C, ctypes.wintypes as W, sys, time
import numpy as np
import gamectl as g
class MBI(C.Structure): _fields_ = [('base', C.c_uint64), ('alloc', C.c_uint64), ('aprot', W.DWORD), ('part', W.DWORD), ('size', C.c_uint64), ('state', W.DWORD), ('prot', W.DWORD), ('type', W.DWORD), ('pad', W.DWORD)]
k = g.k; k.VirtualQueryEx.argtypes = [W.HANDLE, C.c_uint64, C.c_void_p, C.c_size_t]; k.VirtualQueryEx.restype = C.c_size_t
def regions():
    a, m = 0x10000, MBI()
    while a < 0x7FFFFFFF0000 and k.VirtualQueryEx(g.PROC, a, C.byref(m), C.sizeof(m)):
        if m.state == 0x1000 and m.prot & 0xCC and not m.prot & 0x100: yield m.base, m.size          # 已配置、可寫、不是 guard page
        a = m.base+m.size
def read(a, n):
    b = C.create_string_buffer(n); r = C.c_size_t(); k.ReadProcessMemory(g.PROC, a, b, n, C.byref(r)); return b.raw[:r.value]
hits = np.array([], dtype=np.uint64)
def first(v):
    global hits; out = []; t = time.time(); total = 0
    for a, n in regions():
        for o in range(0, n, 1 << 24):
            b = read(a+o, min(1 << 24, n-o)); b = b[:len(b)//4*4]; total += len(b); i = np.nonzero(np.frombuffer(b, dtype=np.int32) == v)[0]; out.append(a+o+i.astype(np.uint64)*4)
    hits = np.concatenate(out) if out else hits; print(f'掃了 {total/1e6:.0f} MB，{len(hits)} 個（{time.time()-t:.1f} 秒）')
def nxt(v):
    global hits; keep = [a for a in hits if (lambda b: len(b) == 4 and int.from_bytes(b, 'little', signed=True) == v)(read(int(a), 4))]; hits = np.array(keep, dtype=np.uint64); print(f'剩下 {len(hits)} 個'); 0 < len(hits) <= 8 and lst()
def lst(): [print(f'  {int(a):X} = {int.from_bytes(read(int(a), 4), "little", signed=True)}') for a in hits[:12]]
def watch(a, n, sec):
    S = []; t = time.time()
    while time.time()-t < sec:
        b = read(a, n)
        if len(b) == n: S.append(np.frombuffer(b, dtype=np.int32))
        time.sleep(0.01)
    I = np.array(S); F = I.view(np.float32); print(f'取樣 {len(S)} 次，有變動的欄位：'); out = []
    for i in range(I.shape[1]):
        c = int((np.diff(I[:, i].astype(np.int64)) != 0).sum())
        if not c: continue
        f = F[:, i]; isf = bool(np.isfinite(f).all() and np.abs(f).max() < 1e6 and ((np.abs(f) > 1e-3) | (f == 0)).all()); v = f if isf else I[:, i]
        out.append((i*4, isf, v[0], v[-1], c))
    L = [f'+{o:03X} ' + (f'float {p:8.2f} {q:8.2f}' if f else f'int {p:10d} {q:8d}') + f' x{c}' for o, f, p, q, c in out]                 # 開始、結束、變了幾次
    for i in range(0, len(L), 2): print(''.join(f'{x:34s}' for x in L[i:i+2]))
    return out
def trace(a, sec):
    base, size = next((b, n) for b, n in regions() if b <= a < b+n); lo = max(a-512, base); n = min(a+512, base+size)-lo; S = []; tm = []; t = time.time()   # 只要有一個 byte 跨到沒配置的 page，整塊都會讀不到
    while time.time()-t < sec: S.append(np.frombuffer(read(lo, n), dtype=np.int32)); tm.append(time.time()); time.sleep(0.004)
    out = []; S = np.array(S); tm = np.array(tm); d = np.diff(S.astype(np.int64), axis=0); print(f'取樣 {len(S)} 次')
    for i in range(d.shape[1]):
        c = d[:, i]; dn = int((c == -1).sum()); up = int((c > 1).sum()); other = int(((c < -3)).sum())
        if dn >= 8 and up >= 1 and other == 0 and S[:, i].min() == 0: off = (lo+i*4)-a; ju = np.nonzero(c > 1)[0]; w = [tm[j]-tm[np.nonzero(S[:j+1, i] > 0)[0][-1]] for j in ju if (S[:j+1, i] > 0).any()]; print(f'  {off:+#x}：最大 {S[:, i].max()}，跳上去 {up} 次，減一 {dn} 次' + (f'，歸零後隔 {np.median(w)*1000:.0f} ms 又跳' if w else '')); out.append((off, float(np.median(w))*1000 if w else None))
    return out
if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    while True:
        try: c = input('scan> ').split()
        except EOFError: break
        if not c: continue
        if c[0] == 'first': first(int(c[1]))
        elif c[0] == 'next': nxt(int(c[1]))
        elif c[0] == 'ptr': print(f'  [{c[1]}] = {int.from_bytes(read(int(c[1], 16), 8), "little"):X}')
        elif c[0] == 'watch': watch(int(c[1], 16), int(c[2], 16), float(c[3]))
        elif c[0] == 'list': lst()
        elif c[0] == 'trace': trace(int(c[1], 16), float(c[2]))
        elif c[0] == 'quit': break
        else: print(__doc__)
