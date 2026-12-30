"""過關倒數中關掉 F2 或整個卸載，倒數要照常是 5 秒。時間接回原本的值時，倒數的起點也要跟著移。用法: python test_pickup.py toggle|eject"""
import sys, os, time; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
from gamectl import *
B = 0x140000000; mode = sys.argv[1]; T = lambda: i32(B+0x144E70); START = lambda: i32(B+0x144E74); ST = lambda: i32(B+0x144E78); END = lambda: rd(B+0x144E7E, 1)[0]
key('f3'); key('f2'); time.sleep(2); a = T(); key('f2'); time.sleep(0.4); send('r', 1); time.sleep(1.2); send('r', 0); time.sleep(0.4); b = T()
print(f'{"PASS" if a >= 420000 > b else "FAIL"} F2 開過再關掉，倒流回開著的那段：時間 {a} -> {b}')
for f in ('f2', 'f8'): key(f); time.sleep(0.1)
t0 = time.time(); last = (T(), t0)
while ST() != 2 and time.time()-t0 < 75:
    time.sleep(0.02)
    if T() != last[0]: last = (T(), time.time())
    elif time.time()-last[1] > 1.5: key('x'); last = (T(), time.time())      # 別的視窗搶走焦點時遊戲會自己暫停
if ST() != 2: print('FAIL 75 秒內沒有進到過關倒數'); sys.exit(1)
time.sleep(0.5); a = (T(), START()); s0 = time.time()
if mode == 'toggle': key('f2')
else: k.OpenEventW.restype = W.HANDLE; k.SetEvent.argtypes = [W.HANDLE]; k.SetEvent(k.OpenEventW(2, False, f'Local\\CampEngine_{PID}_CampSuper'))      # 跟工具卸載用的是同一個通知
time.sleep(0.4); b = (T(), START()); left = (b[1]+350-b[0])/70
while not END() and time.time()-s0 < 12: time.sleep(0.02)
ok = b[0] < 420000 and 0 <= b[0]-b[1] <= 350 and END()
print(f'{"PASS" if ok else "FAIL"} {mode}：時間 {a[0]} -> {b[0]}，倒數起點 {a[1]} -> {b[1]}，還剩 {left:.1f} 秒，{"關卡在 %.1f 秒後結束" % (time.time()-s0) if END() else "等了 12 秒關卡沒有結束"}')
