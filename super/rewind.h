// rewind.h - 時間倒流
// 每 2 個 tick 把場上狀態存一份，按住 R 時改成一份一份倒著放回去，期間遊戲原本的更新完全不執行。
// 存：角色、子彈、物件、撿取物四個陣列，加上子彈數、命數、分數、任務進度、時間。
// 不存：牆和門的開關、血跡等粒子、AI 腦中的路線。
#pragma once
#include <deque>
#include <memory>
static int g_realTime;
namespace Rewind {
using Bytes = std::vector<uint8_t>; using Blob = std::shared_ptr<Bytes>;
struct Snap { Blob array[4], ammo, players, goals; int time, pickup, state, keys, real; };
static std::deque<Snap> g_hist; enum { MAX_SNAPS = 350 };                    // 350 份 * 2 tick / 70 = 10 秒
static const Entity *Ents(int i) { const Entity *e[4] = {&G.actor, &G.bullet, &G.object, &G.pickup}; return e[i]; }
static void Clear() { g_hist.clear(); }
static float Seconds() { return g_hist.size() * 2 / 70.0f; }
// 和上一份相同就共用同一塊記憶體。物件和撿取物很少變，這樣省下大部分空間
static Blob Keep(const void *p, size_t n, const Blob &last) {
    if (last && last->size() == n && !memcmp(last->data(), p, n)) return last;
    return std::make_shared<Bytes>((const uint8_t *)p, (const uint8_t *)p + n);
}
static Bytes PackAmmo() {
    Bytes b; Each(G.actor, [&](uint8_t *a, Thing &) { CArray &m = At<CArray>(a, G.aAmmo); if (m.data) b.insert(b.end(), m.data, m.data + m.size * m.elem); });
    return b;
}
enum { P_KEEP = 28 };                                                        // 從 Lives 開始：命數、HP、這一關的 5 個統計值
static Bytes PackPlayers() {
    Bytes b; EachPlayer([&](uint8_t *p) { b.insert(b.end(), p, p + 4); b.insert(b.end(), p + G.pLives, p + G.pLives + P_KEEP); }); return b;
}
static void Record() {
    static const Snap none{}; const Snap &last = g_hist.empty() ? none : g_hist.back(); Snap s;
    for (int i = 0; i < 4; ++i) { CArray &a = Arr(Ents(i)->array); s.array[i] = Keep(a.data, a.size * a.elem, last.array[i]); }
    const Bytes am = PackAmmo(), pl = PackPlayers(); CArray &o = Objectives();
    s.ammo = Keep(am.data(), am.size(), last.ammo); s.players = Keep(pl.data(), pl.size(), last.players); s.goals = Keep(o.data, o.size * o.elem, last.goals);
    s.time = MissionTime(); s.pickup = Global<int>(G.mission + 0x34); s.state = MissionState(); s.keys = Global<int>(G.mission + 4); s.real = g_realTime;
    g_hist.push_back(std::move(s)); if (g_hist.size() > MAX_SNAPS) g_hist.pop_front();
}
// 每個格子都記著「誰在這一格」。物件不在清單上時硬移除，遊戲會當成程式錯誤直接結束，所以先查
static bool Listed(const Thing &t) {
    const V2i m = MapSize(); const int i = TileOf(t.Pos); if (t.Pos.x < 0 || t.Pos.y < 0 || i < 0 || i >= m.x * m.y || (int)t.Pos.x / TILE_W >= m.x) return false;
    CArray &l = TileThings(i); for (uint64_t k = 0; k < l.size; ++k) { auto id = (const int *)(l.data + k * l.elem); if (id[0] == t.id && id[1] == t.kind) return true; }
    return false;
}
static void Apply(const Snap &s) {
    for (int i = 0; i < 4; ++i) Each(*Ents(i), [](uint8_t *, Thing &t) { if (Listed(t)) MapRemove(t); });      // 1. 先把現在的全部從地圖拿掉
    for (int i = 0; i < 4; ++i) {                                                                             // 2. 換成當時的內容；當時還不存在的標成未使用
        CArray &a = Arr(Ents(i)->array); const size_t n = std::min<size_t>(s.array[i]->size() / a.elem, a.size);
        memcpy(a.data, s.array[i]->data(), n * a.elem); for (size_t k = n; k < a.size; ++k) a.data[k * a.elem + Ents(i)->inUse] = 0;
    }
    size_t at = 0;                                                                                            // 3. 子彈數另外存在別塊記憶體
    Each(G.actor, [&](uint8_t *a, Thing &) { CArray &m = At<CArray>(a, G.aAmmo); const size_t n = m.size * m.elem; if (m.data && at + n <= s.ammo->size()) { memcpy(m.data, &(*s.ammo)[at], n); at += n; } });
    for (int i = 0; i < 4; ++i) Each(*Ents(i), [](uint8_t *, Thing &t) { const V2f p = t.Pos, l = t.PrevPos; if (p.x < 0 || p.y < 0) return; t.Pos = {-1, -1}; MapMove(t, p); t.PrevPos = l; });   // 4. 用遊戲自己的函式放回地圖
    at = 0; EachPlayer([&](uint8_t *p) { if (at + 4 + P_KEEP > s.players->size()) return; memcpy(p, &(*s.players)[at], 4); memcpy(p + G.pLives, &(*s.players)[at + 4], P_KEEP); at += 4 + P_KEEP; });
    CArray &o = Objectives(); if (o.size * o.elem == s.goals->size()) memcpy(o.data, s.goals->data(), s.goals->size());
    MissionTime() = s.time; Global<int>(G.mission + 0x34) = s.pickup; MissionState() = s.state; Global<int>(G.mission + 4) = s.keys; g_realTime = s.real;
    Arr(G.events).size = 0;                                                                                   // 5. 還在排隊的事件也不算數。最後一條命死掉就沒辦法了，那時關卡已經標記結束，遊戲不會再呼叫更新
}
// 開啟「命數 99」時，把歷史紀錄裡的命數也改掉，不然倒流到按鍵之前又會變回去
static void PatchLives(int lives) {
    Blob from, to;
    for (auto &s : g_hist) {
        if (s.players != from) { from = s.players; to = std::make_shared<Bytes>(*from); for (size_t i = 4; i + 4 <= to->size(); i += 4 + P_KEEP) memcpy(&(*to)[i], &lives, 4); }
        s.players = to;
    }
}
static bool Step() { if (!g_hist.empty()) { Apply(g_hist.back()); g_hist.pop_back(); } return true; }         // 沒有更早的紀錄時就停在原地
}
