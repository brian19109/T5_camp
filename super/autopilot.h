// autopilot.h - 自動破關：決定下一個目標、找路、交戰，最後輸出這一個 tick 的按鍵
#pragma once
#include <cmath>
#include <queue>
static bool On(int f);
namespace Pilot {
enum Kind { NONE, ATTACK, TOUCH };
static std::vector<int> g_route; static Kind g_kind; static V2f g_target; static V2i g_size; static int g_targetHp; static const char *g_goal = "";
static std::vector<uint8_t> g_walk, g_mark, g_cover; static std::vector<int> g_prev; static unsigned g_planned;
static const std::vector<int> &Route() { return g_route; }

static bool Clear(V2f a, V2f b) {
    const float dx = b.x - a.x, dy = b.y - a.y; const int n = (int)(hypotf(dx, dy) / 4) + 1, total = MapSize().x * MapSize().y, ends[2] = {TileOf(a), TileOf(b)};
    for (int i = 0; i <= n; ++i) {
        const int t = TileOf({a.x + dx * i / n, a.y + dy * i / n}); if (t < 0 || t >= total || TileStopsBullet(t)) return false;
        if (t != ends[0] && t != ends[1] && (size_t)t < g_cover.size() && g_cover[t]) return false;       // 頭尾兩格不算：目標自己可能就是物件
    }
    return true;
}
static void Cover() {                                                        // 會吸收子彈的物件
    const int n = MapSize().x * MapSize().y; g_cover.assign(n, 0);
    Each(G.object, [&](uint8_t *, Thing &t) { const int c = TileOf(t.Pos); if ((t.flags & 3) && c >= 0 && c < n) g_cover[c] = 1; });
}
static bool Covered(int t) { return (size_t)t < g_cover.size() && g_cover[t]; }
static bool Wanted(const Thing &t, int *type);
// 格子：0 走不過、1 可走、2 被物件擋住但可以打掉。物件的碰撞範圍常常比一格大，所以另外用兩倍解析度記錄
// 「主角中心站在這一點會不會撞到物件」，找路時連兩格之間的中點也檢查
static std::vector<uint8_t> g_half;
static void Grid(V2i body) {
    const V2i m = MapSize(); const int n = m.x * m.y, keys = Global<int>(G.mission + 4), W = m.x * 2 + 1, H = m.y * 2 + 1; CArray &access = Arr(G.map + 0x70);
    g_walk.assign(n, 0); g_half.assign(W * H, 0); Cover();
    auto lock = [&](int i) { return (size_t)i < access.size && access.elem == 2 ? ((uint16_t *)access.data)[i] >> 8 & 15 : 0; };
    for (int i = 0; i < n; ++i) {
        if (!TileWalk(i)) continue;
        g_walk[i] = 1; int need = lock(i); const int x = i % m.x, y = i / m.x;
        if (!need && TileIsDoor(i)) for (int k : {x > 0 ? i - 1 : -1, x < m.x - 1 ? i + 1 : -1, y > 0 ? i - m.x : -1, y < m.y - 1 ? i + m.x : -1}) if (!need && k >= 0) need = lock(k);      // 門自己沒標鑰匙，就照遊戲的規則看左、右、上、下
        if (need & ~keys) g_walk[i] = 0;                                      // 鎖住的門
    }
    Each(G.object, [&](uint8_t *o, Thing &t) {
        if (!(t.flags & THING_IMPASSABLE)) return;
        const int c = TileOf(t.Pos); int type; const uint8_t v = At<int>(o, 0x10) > 0 ? 2 : 3; if (c < 0 || c >= n) return;                     // 3 = 打不壞
        if (Wanted(t, &type)) { if (g_walk[c]) g_walk[c] = 2; return; }                                                                          // 要破壞的目標本身不算障礙，不然走不到旁邊
        const float hw = (t.size.x + body.x) / 2.f, hh = (t.size.y + body.y) / 2.f;
        for (int y = 0; y < H; ++y) { if (fabsf(y * 6.f - t.Pos.y) >= hh) continue; for (int x = 0; x < W; ++x) if (fabsf(x * 8.f - t.Pos.x) < hw && g_half[y * W + x] < v) g_half[y * W + x] = v; }
    });
    for (int i = 0; i < n; ++i) if (g_walk[i] == 1) { const uint8_t h = g_half[(i / m.x * 2 + 1) * W + i % m.x * 2 + 1]; if (h) g_walk[i] = h == 3 ? 0 : 2; }
}
// Dijkstra：走空地成本 1，要先打掉擋路物件的格子成本 25，所以能繞就繞
static int Search(int start) {
    const V2i m = MapSize(); const int n = m.x * m.y, W = m.x * 2 + 1; g_prev.assign(n, -2); std::vector<int> cost(n, 1 << 30);
    std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, std::greater<>> q; q.push({0, start}); cost[start] = 0; g_prev[start] = -1;
    while (!q.empty()) {
        const auto [c, t] = q.top(); q.pop(); if (c > cost[t]) continue;
        if (g_mark[t]) return t;
        static const int dx[4] = {-1, 1, 0, 0}, dy[4] = {0, 0, -1, 1}; const int x = t % m.x, y = t / m.x;
        for (int d = 0; d < 4; ++d) {
            const int X = x + dx[d], Y = y + dy[d], k = Y * m.x + X; if (X < 0 || Y < 0 || X >= m.x || Y >= m.y) continue;
            const uint8_t mid = t == start ? 0 : g_half[(y * 2 + 1 + dy[d]) * W + x * 2 + 1 + dx[d]];
            if (!g_mark[k] && (!g_walk[k] || mid == 3)) continue;
            const int nc = c + (!g_mark[k] && (g_walk[k] == 2 || mid) ? 25 : 1); if (nc < cost[k]) { cost[k] = nc; g_prev[k] = t; q.push({nc, k}); }
        }
    }
    return -1;
}
static bool Wanted(const Thing &t, int *type) {                               // 屬於還沒完成的任務目標
    const int i = ((t.flags & THING_OBJECTIVE) >> 3) - 1; CArray &o = Objectives(); if (i < 0 || (uint64_t)i >= o.size) return false;
    auto &ob = *(Objective *)(o.data + i * o.elem); *type = ob.type; return ob.done < ob.required;
}
static void Plan(uint8_t *me) {
    g_route.clear(); g_kind = NONE; if (!me) return;
    const V2i m = MapSize(); const int n = m.x * m.y, start = TileOf(At<Thing>(me, G.actor.thing).Pos); if (n <= 0 || start < 0 || start >= n) return;
    Grid(At<Thing>(me, G.actor.thing).size);
    struct Goal { int tile; Kind kind; V2f pos; V2i size; int hp; }; std::vector<Goal> goals;
    auto run = [&](const char *name) {
        if (goals.empty()) return false;
        g_mark.assign(n, 0); for (auto &g : goals) if (g.tile >= 0 && g.tile < n) g_mark[g.tile] = 1;
        const int hit = Search(start);
        if (hit >= 0) { for (int t = hit; t >= 0; t = g_prev[t]) g_route.push_back(t); std::reverse(g_route.begin(), g_route.end()); for (auto &g : goals) if (g.tile == hit) { g_kind = g.kind; g_target = g.pos; g_size = g.size; g_targetHp = g.hp; } g_goal = name; }
        goals.clear(); return hit >= 0;
    };
    auto put = [&](Thing &t, Kind k, int hp = 0) { goals.push_back({TileOf(t.Pos), k, t.Pos, t.size, hp}); };
    int type = 0;
    Each(G.actor, [&](uint8_t *a, Thing &t) { if (Health(a) > 0 && !IsPlayer(a) && Wanted(t, &type)) put(t, type == 3 ? TOUCH : ATTACK); });      // 3 = 救人
    Each(G.object, [&](uint8_t *o, Thing &t) { if (At<int>(o, 0x10) > 0 && Wanted(t, &type)) put(t, ATTACK, At<int>(o, 0x10)); });
    Each(G.pickup, [&](uint8_t *, Thing &t) { if (Wanted(t, &type)) put(t, TOUCH); });
    if (run("OBJECTIVE")) return;
    bool all = true; CArray &o = Objectives(); for (uint64_t i = 0; i < o.size; ++i) { auto &ob = *(Objective *)(o.data + i * o.elem); all &= ob.done >= ob.required; }
    if (all) {                                                                // 出口：Rect2i(位置, 大小) + 關卡編號 + 是否隱藏
        CArray &ex = Arr(G.map + 0xC8);
        for (uint64_t i = 0; i < ex.size && i < 16; ++i) { auto r = (const int *)(ex.data + i * ex.elem); for (int y = r[1]; y <= r[1] + r[3]; ++y) for (int x = r[0]; x <= r[0] + r[2]; ++x) if (x >= 0 && y >= 0 && x < m.x && y < m.y) goals.push_back({y * m.x + x, TOUCH, {x * 16 + 8.f, y * 12 + 6.f}, {}, 0}); }
        if (run("EXIT")) return;
    }
    Each(G.pickup, [&](uint8_t *p, Thing &t) { auto cls = At<uint8_t *>(p, 8); if (!cls) return; CArray &fx = At<CArray>(cls, 8); if (fx.size && *(int *)fx.data == 4) put(t, TOUCH); });      // 4 = 鑰匙卡
    if (run("KEY")) return;
    for (int i = 0; i < n; ++i) if (g_walk[i] == 1 && !TileVisited(i)) goals.push_back({i, TOUCH, {i % m.x * 16 + 8.f, i / m.x * 12 + 6.f}, {}, 0});
    if (run("EXPLORE")) return;
    Each(G.actor, [&](uint8_t *a, Thing &t) { if (IsEnemy(a)) put(t, ATTACK); }); run("ENEMY");
}
static int Dir(float dx, float dy, float tol) { return (dx > tol ? CMD_RIGHT : dx < -tol ? CMD_LEFT : 0) | (dy > tol ? CMD_DOWN : dy < -tol ? CMD_UP : 0); }
static bool CanStep(V2f p, int dir) {
    p.x += (dir & CMD_RIGHT ? 10 : dir & CMD_LEFT ? -10 : 0); p.y += (dir & CMD_DOWN ? 8 : dir & CMD_UP ? -8 : 0);
    const int t = TileOf(p); return t >= 0 && t < (int)g_walk.size() && g_walk[t] == 1;
}
// 只能朝 8 個方向開槍，所以沒對齊時先走到同一條直線或 45 度線上。誤差看目標大小；一直打不到就換個高度再試，
// 因為槍口位置和角色中心有落差，每把槍不一樣
static int Engage(V2f me, V2f to, int hp, V2i size) {
    static int lastHp, still; static V2f lastTo; if (hp != lastHp || hypotf(to.x - lastTo.x, to.y - lastTo.y) > 20) { lastHp = hp; still = 0; lastTo = to; } else ++still;
    static const float shift[6] = {0, -4, 4, -7, 7, 0}; const float try_ = still < 80 ? 0 : shift[still / 80 % 6];
    const float dx = to.x - me.x, dy = to.y - me.y, ax = fabsf(dx), ay = fabsf(dy), tx = std::max(2.f, size.x / 2.f - 1), ty = std::max(1.5f, size.y / 2.f - 1);
    if (still > 60 && still % 80 > 50 && std::max(ax, ay) > 18) return -1;                       // 一直打不中：放開扳機，沿路線靠近
    if (On(5)) {                                                                                // 開了追蹤子彈就不用對齊，挑前方有空間、又最接近目標的方向
        static const int cmds[8] = {CMD_RIGHT, CMD_RIGHT | CMD_DOWN, CMD_DOWN, CMD_LEFT | CMD_DOWN, CMD_LEFT, CMD_LEFT | CMD_UP, CMD_UP, CMD_RIGHT | CMD_UP};
        int pick = -1; float worst = 9;
        for (int i = 0; i < 8; ++i) {
            const float a = i * 0.7853982f, off = fabsf(remainderf(atan2f(dy, dx) - a, 6.2831853f)), reach = std::min(36.f, std::max(12.f, hypotf(dx, dy)));
            if (off < worst && Clear(me, {me.x + cosf(a) * reach, me.y + sinf(a) * reach})) { worst = off; pick = i; }
        }
        if (pick < 0) return -1;
        return g_frame % 8 < 2 ? cmds[pick] | CMD_FIRE : CMD_FIRE;
    }
    const bool diagonal = fabsf(ax - ay) < std::min(tx, ty);
    const bool row = fabsf(dy + try_) < ty && ax > ay, col = fabsf(dx + try_) < tx && ay > ax;
    if (row || col || diagonal) {
        const int d = row ? Dir(dx, 0, 0) : col ? Dir(0, dy, 0) : Dir(dx, dy, 0);
        return g_frame % 8 < 2 ? d | CMD_FIRE : CMD_FIRE;
    }
    const float ex = dx + try_, ey = dy + try_; const int h = Dir(ex, 0, 0), v = Dir(0, ey, 0); const float cost[3] = {fabsf(ex), fabsf(ey), fabsf(ax - ay)}; const int opt[3] = {h, v, ax > ay ? h : v};
    int best = 0; float bc = 1e9f; for (int i = 0; i < 3; ++i) if (cost[i] < bc && CanStep(me, opt[i])) { bc = cost[i]; best = opt[i]; }
    return best;
}
static int Think(uint8_t *a) {
    static V2f lastPos; static int stuck, jig, jigDir;
    if (Health(a) <= 0) return 0;
    const V2f me = At<Thing>(a, G.actor.thing).Pos;
    if (g_route.empty() || g_frame - g_planned >= 6) { Plan(a); g_planned = g_frame; }
    if (jig > 0) { --jig; return jigDir; }                                    // 開槍時不能移動，脫困時不開槍
    V2f foe{}; V2i foeSize{}; int foeHp = 0; float best = 130 * 130;
    Each(G.actor, [&](uint8_t *e, Thing &t) { const float dx = t.Pos.x - me.x, dy = t.Pos.y - me.y, d = dx * dx + dy * dy; if (IsEnemy(e) && d < best && Clear(me, t.Pos)) { best = d; foe = t.Pos; foeHp = Health(e); foeSize = t.size; } });
    int cmd = -1;
    if (foeHp) cmd = Engage(me, foe, foeHp, foeSize);
    else if (g_kind == ATTACK && hypotf(g_target.x - me.x, g_target.y - me.y) < 100 && Clear(me, g_target)) cmd = Engage(me, g_target, g_targetHp, g_size);
    if (cmd < 0) cmd = 0; else goto moved;
    if (g_route.size() > 1) {
        const int t = g_route[1], w = MapSize().x; const V2f c{t % w * 16 + 8.f, t / w * 12 + 6.f}; cmd = Dir(c.x - me.x, c.y - me.y, 0.9f); if (g_walk[t] == 2 && g_frame % 40 < 28) cmd |= CMD_FIRE;
    } else if (g_kind == TOUCH) cmd = Dir(g_target.x - me.x, g_target.y - me.y, 1);
moved:
    if ((cmd & 15) && hypotf(me.x - lastPos.x, me.y - lastPos.y) < 2) { if (++stuck > 40) { static const int turn[4] = {CMD_RIGHT, CMD_UP, CMD_LEFT, CMD_DOWN}; static int k; jigDir = turn[k++ & 3]; jig = 18; stuck = 0; } }
    else { stuck = 0; lastPos = me; }
    return cmd;
}
}
