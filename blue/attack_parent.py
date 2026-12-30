"""DACL 的漏洞：遊戲由攻擊者啟動時，CreateProcess 直接給完整權限的 handle，之後再改 DACL 也收不回來。"""
import ctypes as C, ctypes.wintypes as W, os, subprocess, time
k = C.WinDLL('kernel32', use_last_error=True); D = os.path.dirname(os.path.abspath(__file__)); G = os.environ['CDOGS_DIR']     # 放 cdogs-sdl_no_rebase.exe 的資料夾
k.OpenProcess.restype = W.HANDLE; k.WriteProcessMemory.argtypes = k.ReadProcessMemory.argtypes = [W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t, C.c_void_p]
open(os.path.join(D, 'guard.cfg'), 'w').write('dacl'); p = subprocess.Popen([os.path.join(G, 'cdogs-sdl_no_rebase.exe'), '--screen=640x480'], cwd=G, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); time.sleep(7)
subprocess.run([os.path.join(D, 'injector.exe'), os.path.join(D, 'guard.dll')], capture_output=True); time.sleep(1)
h = k.OpenProcess(0x0038, False, p.pid); print('防護啟動後重新開啟程序：' + ('成功' if h else f'失敗，錯誤 {C.get_last_error()}'))
a = 0x140144E70; old, new, v = C.c_int(), C.c_int(), C.c_int(420000); k.ReadProcessMemory(int(p._handle), a, C.byref(old), 4, None); ok = k.WriteProcessMemory(int(p._handle), a, C.byref(v), 4, None); k.ReadProcessMemory(int(p._handle), a, C.byref(new), 4, None)
print(f'用啟動時就拿到的 handle 寫入：{"成功" if ok else "失敗"}，時間變數 {old.value} -> {new.value}'); p.terminate()
