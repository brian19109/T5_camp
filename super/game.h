// game.h - 把定位結果包成好用的存取函式。結構只寫五個版本都相同的部分，會變動的偏移一律從 G 讀。
#pragma once
#include "resolver.h"
struct V2i { int x, y; };
struct V2f { float x, y; };
struct CArray { uint8_t *data; uint64_t elem, size, cap; };
struct Thing { V2f Pos, PrevPos, Vel; V2i size; int kind, id, flags; };
enum { THING_IMPASSABLE = 1, THING_OBJECTIVE = 0xF8, KIND_CHARACTER = 0, KIND_OBJECT = 3, KIND_PICKUP = 4 };
enum { FLAG_FRIENDLY = 1 << 17, FLAG_CAPTIVE = 1 << 18, FLAG_PENALTY = 1 << 21 };
enum { CMD_LEFT = 1, CMD_RIGHT = 2, CMD_UP = 4, CMD_DOWN = 8, CMD_FIRE = 16 };
enum { TILE_W = 16, TILE_H = 12 };

static Game G;
static uint8_t *g_base;
template <class T> static T &At(void *p, int off) { return *(T *)((uint8_t *)p + off); }
template <class T> static T &Global(Rva r) { return *(T *)(g_base + r); }
static CArray &Arr(Rva r) { return Global<CArray>(r); }

// ---- 任務資料 ----
static int &MissionTime() { return Global<int>(G.mission + 0x30); }
static int &MissionState() { return Global<int>(G.mission + 0x38); }      // 1 = 進行中，2 = 過關倒數
struct Objective { char *desc; int type, pad; uint8_t u[0x20]; int count, required, flags; uint32_t color; int placed, done; };
static CArray &Objectives() { return At<CArray>(Global<uint8_t *>(G.mission + 8), G.hudObjectives); }

// ---- 地圖 ----
static V2i MapSize() { return Global<V2i>(G.map + 0x28); }
static uint8_t *TileAt(int i) { CArray &t = Arr(G.map + 8); return t.data + i * t.elem; }
static bool TileWalk(int i) { auto c = At<uint8_t *>(TileAt(i), 0); return c && c[0x28]; }
static bool TileStopsBullet(int i) {
    uint8_t *t = TileAt(i), *c = At<uint8_t *>(t, 0); if (!c || c[0x2A]) return true;
    return At<uint8_t *>(t, 0x10) && !t[0x0C];                                // DoorState { Count, IsOpen, Class... }：有門而且沒開
}
static bool TileIsDoor(int i) { auto c = At<uint8_t *>(TileAt(i), 0); return c && At<int>(c, 0x2C) == 2 && At<uint8_t *>(TileAt(i), 0x10); }
static CArray &TileThings(int i) { return At<CArray>(TileAt(i), 0x48); }
static bool TileHidden(int i) { return TileAt(i)[0x68]; }
static bool TileVisited(int i) { return TileAt(i)[0x69]; }
static int TileOf(V2f p) { return (int)p.y / TILE_H * MapSize().x + (int)p.x / TILE_W; }

// ---- 實體 ----
template <class F> static void Each(const Entity &e, F f) {
    CArray &a = Arr(e.array);
    for (uint64_t i = 0; i < a.size; ++i) { uint8_t *p = a.data + i * a.elem; if (p[e.inUse]) f(p, At<Thing>(p, e.thing)); }
}
static int &Health(uint8_t *a) { return At<int>(a, G.aHealth); }
static bool IsPlayer(uint8_t *a) { return At<int>(a, G.aPlayer) >= 0; }
static int ActorFlags(uint8_t *a) { return At<int>(a, G.aSlide - 8); }    // 旗標在衝刺冷卻前面 8 個 byte
static bool IsEnemy(uint8_t *a) { return !IsPlayer(a) && Health(a) > 0 && !(ActorFlags(a) & (FLAG_FRIENDLY | FLAG_CAPTIVE | FLAG_PENALTY)); }
static uint8_t *ActorByUid(int uid) { uint8_t *r = nullptr; if (uid >= 0) Each(G.actor, [&](uint8_t *a, Thing &) { if (At<int>(a, G.aUid) == uid) r = a; }); return r; }
template <class F> static void EachPlayer(F f) { CArray &p = Arr(G.players); for (uint64_t i = 0; i < p.size; ++i) f(p.data + i * p.elem); }

// ---- 遊戲自己的函式 ----
static uint32_t RGBA(int r, int g, int b, int a = 255) { return r | g << 8 | b << 16 | (uint32_t)a << 24; }
static void Text(int x, int y, const char *s, uint32_t c) { ((uint64_t(*)(const char *, V2i, uint32_t))(g_base + G.fontStrMask))(s, V2i{x, y}, c); }
static void Rect(void *gfx, int x, int y, int w, int h, uint32_t c, bool fill) { ((void (*)(void *, V2i, V2i, uint32_t, bool))(g_base + G.drawRect))(gfx, V2i{x, y}, V2i{w, h}, c, fill); }
static void MapRemove(Thing &t) { ((void (*)(void *, Thing *))(g_base + G.removeThing))(g_base + G.map, &t); }
static bool MapMove(Thing &t, V2f p) { return ((bool (*)(void *, Thing *, V2f))(g_base + G.moveThing))(g_base + G.map, &t, p); }
