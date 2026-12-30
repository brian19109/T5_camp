"""離線檢查每個 DLL 的特徵碼在遊戲 .text 裡是否剛好出現一次。用法: python check_signatures.py <遊戲 exe>"""
import glob, os, re, struct, sys
b = open(sys.argv[1], 'rb').read(); pe = struct.unpack_from('<I', b, 0x3c)[0]; so = pe + 24 + struct.unpack_from('<H', b, pe + 20)[0]
vs, rva, rs, ro = struct.unpack_from('<IIII', b, so + 8); text = b[ro:ro + min(vs, rs)]; bad = 0
for f in sorted(glob.glob(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'q*.cpp'))):
    for sig in re.findall(r'Scan\("([^"]+)"\)', open(f, encoding='utf-8').read()):
        rx = b''.join(b'.' if t == '??' else re.escape(bytes([int(t, 16)])) for t in sig.split())
        m = [x.start() for x in re.finditer(b'(?=' + rx + b')', text, re.S)]; bad += len(m) != 1
        print('OK ' if len(m) == 1 else 'BAD', os.path.basename(f), [hex(0x140000000 + rva + o) for o in m])
sys.exit(bad)
