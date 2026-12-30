"""模擬 x64dbg / Cheat Engine 這類外部工具：不注入 DLL，直接從別的程序改記憶體，並嘗試附加除錯器。用法: python attack_external.py"""
import ctypes as C, ctypes.wintypes as W, os, sys, time; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
from gamectl import *
k.WriteProcessMemory.argtypes = [W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t, C.c_void_p]; B = 0x140000000
h = k.OpenProcess(0x0038, False, PID); e = C.get_last_error()                      # VM_OPERATION | VM_READ | VM_WRITE
if not h: print(f'外部改記憶體：OpenProcess 失敗，錯誤 {e}')
elif i32(B+0x1451D0) > 0:
    a = u64(B+0x1451C0)+0xE8; o = i32(a); v = C.c_int(99); ok = k.WriteProcessMemory(h, a, C.byref(v), 4, None); print(f'外部改記憶體：{"成功" if ok else "失敗"}，命數 {o} -> {i32(a)}')
else: print('外部改記憶體：拿得到可寫入的 handle（還沒進關卡，沒有寫入）')
ok = k.DebugActiveProcess(PID); e = C.get_last_error(); print('附加除錯器：' + ('成功' if ok else f'失敗，錯誤 {e}'))
if ok: k.DebugActiveProcessStop(PID)
