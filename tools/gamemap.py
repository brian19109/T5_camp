"""從遊戲記憶體讀 gMap，提供可走格子的 BFS 找路。"""
import struct
from collections import deque
from gamectl import *
MAP = 0x140000000 + 0x13F780   # +8 Tiles(CArray) +28h 寬高；Tile+0 -> TileClass，TileClass+28h = canWalk
tiles, tsz, n, W_, H_ = u64(MAP+8), u64(MAP+0x10), i32(MAP+0x18), i32(MAP+0x28), i32(MAP+0x2C)
raw = rd(tiles, tsz*n); cls = [struct.unpack_from('<Q', raw, i*tsz)[0] for i in range(n)]
walk = {c: rd(c+0x28, 1)[0] for c in set(cls)}; ok = [walk[c] for c in cls]
free = lambda x, y: 0 <= x < W_ and 0 <= y < H_ and ok[y*W_+x]
def path(s, goals):
    prev = {s: None}; q = deque([s])
    while q:
        c = q.popleft()
        if c in goals:
            r = []
            while c != s: r.append(c); c = prev[c]
            return r[::-1]
        for d in ((1,0),(-1,0),(0,1),(0,-1)):
            t = (c[0]+d[0], c[1]+d[1])
            if t not in prev and free(*t): prev[t] = c; q.append(t)
    return None
