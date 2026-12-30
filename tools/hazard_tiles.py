"""數目前地圖有幾格會扣血的地板。用法: python hazard_tiles.py"""
from gamemap import *
bad = {c for c in set(cls) if u64(c+0x30) and rd(u64(c+0x30), 1)[0]}; print(f'地圖 {W_}x{H_}，會扣血的地板 {sum(c in bad for c in cls)} 格')
