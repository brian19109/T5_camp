"""驗證用小工具：對遊戲視窗送按鍵、截圖、讀取記憶體（只讀不寫）。
用法: python gamectl.py <指令> [參數] [<指令> ...]
  key:NAME[*次數]   按一下        hold:NAME[+NAME]:秒   按住
  wait:秒           等待          shot:檔名.png         截圖
  state             印出五題目標數值      addr   印出 Lives health ammo slideLock 的位址
"""
import ctypes as C, ctypes.wintypes as W, struct, sys, time, os
from PIL import Image
u, k, g = C.WinDLL('user32', use_last_error=True), C.WinDLL('kernel32', use_last_error=True), C.WinDLL('gdi32')
u.SetProcessDPIAware()
EXES = ('cdogs-sdl_no_rebase.exe', 'cdogs-sdl.exe')
VK = dict(up=0x26, down=0x28, left=0x25, right=0x27, enter=0x0D, back=0x08, esc=0x1B, x=0x58, z=0x5A, c=0x43, tab=0x09, space=0x20)
EXT = {'up', 'down', 'left', 'right', 'nenter'}
VK.update(n4=0x64, n6=0x66, n8=0x68, n2=0x62, nenter=0x0D, ndot=0x6E)        # 第二位玩家用數字鍵盤
VK.update({f'f{i}': 0x6F+i for i in range(1, 13)}, r=0x52, home=0x24); EXT.add('home')
SCAN = dict(n4=0x4B, n6=0x4D, n8=0x48, n2=0x50, nenter=0x1C, ndot=0x53)
for f, r, a in [(u.PostMessageW, W.BOOL, [W.HWND, W.UINT, W.WPARAM, W.LPARAM]), (u.GetWindowDC, W.HDC, [W.HWND]),
                (g.CreateCompatibleDC, W.HDC, [W.HDC]), (g.CreateCompatibleBitmap, W.HBITMAP, [W.HDC, C.c_int, C.c_int]),
                (g.SelectObject, W.HGDIOBJ, [W.HDC, W.HGDIOBJ]), (u.PrintWindow, W.BOOL, [W.HWND, W.HDC, W.UINT]),
                (g.GetDIBits, C.c_int, [W.HDC, W.HBITMAP, W.UINT, W.UINT, C.c_void_p, C.c_void_p, W.UINT]),
                (k.OpenProcess, W.HANDLE, [W.DWORD, W.BOOL, W.DWORD]),
                (k.QueryFullProcessImageNameW, W.BOOL, [W.HANDLE, W.DWORD, W.LPWSTR, C.POINTER(W.DWORD)]),
                (k.ReadProcessMemory, W.BOOL, [W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t, C.c_void_p])]:
    f.restype, f.argtypes = r, a

def find():
    out = []
    @C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
    def cb(h, _):
        pid = W.DWORD(); u.GetWindowThreadProcessId(h, C.byref(pid))
        cls = C.create_unicode_buffer(64); u.GetClassNameW(h, cls, 64)
        if u.IsWindowVisible(h) and cls.value == 'SDL_app':
            p = k.OpenProcess(0x0410, False, pid.value); n = W.DWORD(520); s = C.create_unicode_buffer(520)
            if p and k.QueryFullProcessImageNameW(p, 0, s, C.byref(n)) and os.path.basename(s.value).lower() in EXES:
                out.append((h, pid.value, p, s.value))
        return True
    u.EnumWindows(cb, 0)
    want = os.environ.get('GAME_PID')                     # 同時開好幾個遊戲時用來指定
    out = [o for o in out if not want or o[1] == int(want)]
    if not out: sys.exit('找不到遊戲視窗')
    return out[0]

H, PID, PROC, PATH = find()
USE, THING, BUSE = 0x4B8, 0x418, 0x108       # 角色 isInUse、角色 thing、子彈 isInUse 的偏移（2.3.x）
REMAP = []                                   # 其他版本：腳本照樣寫 2.3.2 的位址，讀取時換成該版本的實際位址
if not PATH.lower().endswith('no_rebase.exe'):
    import subprocess
    v = [int(x) for x in subprocess.run([os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'super', 'resolve_check.exe'), '--raw', PATH], capture_output=True, text=True).stdout.split()]
    USE, THING, BUSE = v[6:9]; ps = C.WinDLL('psapi'); hm = (W.HMODULE * 1)(); need = W.DWORD(); ps.EnumProcessModulesEx.argtypes = [W.HANDLE, C.c_void_p, W.DWORD, C.c_void_p, W.DWORD]; ps.EnumProcessModulesEx(PROC, hm, C.sizeof(hm), C.byref(need), 3)
    REMAP = [(0x140000000+c, n, hm[0]+r) for c, n, r in zip((0x1451C0, 0x13F5C0, 0x13F5A0, 0x13F580, 0x13F780, 0x144E40), (32, 32, 32, 32, 0x100, 0x60), v)]
def send(n, down):
    vk = VK[n]; lp = 1 | (SCAN.get(n, u.MapVirtualKeyW(vk, 0)) << 16) | ((1 << 24) if n in EXT else 0)
    u.PostMessageW(H, 0x100 if down else 0x101, vk, lp if down else lp | 0xC0000000)
def key(n, t=0.06): send(n, 1); time.sleep(t); send(n, 0); time.sleep(0.12)
def rd(a, n):
    for c, m, r in REMAP:
        if c <= a < c+m: a += r-c; break
    b = C.create_string_buffer(n)
    if not k.ReadProcessMemory(PROC, a, b, n, None): raise OSError(f'read {a:#x} 失敗')
    return b.raw
i32 = lambda a: struct.unpack('<i', rd(a, 4))[0]
u64 = lambda a: struct.unpack('<Q', rd(a, 8))[0]
def shot(path):
    r = W.RECT(); u.GetWindowRect(H, C.byref(r)); w, h = r.right - r.left, r.bottom - r.top
    dc = u.GetWindowDC(H); m = g.CreateCompatibleDC(dc); b = g.CreateCompatibleBitmap(dc, w, h); g.SelectObject(m, b)
    u.PrintWindow(H, m, 2)
    bi = struct.pack('<IiiHHIIiiII', 40, w, -h, 1, 32, 0, 0, 0, 0, 0, 0); buf = C.create_string_buffer(w * h * 4)
    g.GetDIBits(m, b, 0, h, buf, C.create_string_buffer(bi, 64), 0)
    Image.frombuffer('RGB', (w, h), buf, 'raw', 'BGRX', 0, 1).save(path); print('截圖', path, (w, h))
def actors():
    B = 0x140000000; d, sz, n = u64(B+0x13F5C0), u64(B+0x13F5C8), i32(B+0x13F5D0)   # gActors：資料指標、元素大小、個數
    return [d + i*sz for i in range(max(0, min(n, 2000))) if rd(d + i*sz + USE, 1)[0]]
def actor(uid): return next((a for a in actors() if i32(a+0x7C) == uid), None)
def state():
    B = 0x140000000; n = i32(B + 0x1451D0); pl = u64(B + 0x1451C0)
    print(f'PID={PID} time={i32(B+0x144E70)} ({i32(B+0x144E70)//4200}:{i32(B+0x144E70)//70%60:02d}) players={n}', end='')
    for i in range(max(0, min(n, 8))):
        p = pl + i * 0x140; print(f' | P{i} actorUID={i32(p)} Lives={i32(p+0xE8)}', end='')
        if i32(p) >= 0:
            a = actor(i32(p))
            if a: print(f' pos=({struct.unpack("<f", rd(a, 4))[0]:.0f},{struct.unpack("<f", rd(a+4, 4))[0]:.0f}) health={i32(a+0x190)} slideLock={i32(a+0x1B0)} ammo={[i32(u64(a+0x168)+4*j) for j in range(i32(a+0x178))]}', end='')
    foes = [i32(a+0x190) for a in actors() if i32(a+0x78) < 0]
    print(f' | 敵人 {len(foes)} 名，總血量 {sum(max(0, x) for x in foes)}' if foes else '')
if __name__ == '__main__':
    for a in sys.argv[1:]:
        c, _, v = a.partition(':')
        if c == 'key':
            n, _, r = v.partition('*'); [key(n) for _ in range(int(r or 1))]
        elif c == 'hold':
            n, _, t = v.rpartition(':'); ks = n.split('+'); [send(x, 1) for x in ks]; time.sleep(float(t)); [send(x, 0) for x in ks]; time.sleep(0.1)
        elif c == 'wait': time.sleep(float(v))
        elif c == 'shot': shot(v)
        elif c == 'state': state()
        elif c == 'addr':   # 印出主角各欄位目前的絕對位址，給除錯器下斷點用
            B = 0x140000000; p = u64(B+0x1451C0); q = actor(i32(p))
            print(f'{p+0xE8:X} {q+0x190:X} {u64(q+0x168):X} {q+0x1B0:X}')
        else: sys.exit('未知指令 ' + a)
