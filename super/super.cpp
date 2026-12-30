// super.cpp - C-Dogs SDL 綜合工具（注入用 DLL）
// 只用一種手法：把遊戲裡既有的 call 改接到自己的函式，做完事再決定要不要呼叫原本的。
// 要改接哪些 call、結構偏移是多少，全部由 resolver.h 在載入時算出來，所以不綁定特定版本。
#define CAMP_CUSTOM_MAIN
#include "../src/camp.h"
#include "game.h"
#include <cmath>
#include <memory>
const char *kName = "CampSuper";

enum Feature { LIVES, TIME, HEALTH, AMMO, SLIDE, HOMING, SLOWMO, PILOT, ESP, FEATURES };
static struct { const char *label; bool on, ok; } F[FEATURES] = {
    {"LIVES 99", 0, 0}, {"TIME 100:00", 0, 0}, {"NO DAMAGE", 0, 0}, {"INF AMMO", 0, 0}, {"INF SLIDE", 0, 0},
    {"HOMING BULLETS", 0, 0}, {"SLOW MOTION", 0, 0}, {"AUTOPILOT", 0, 0}, {"ESP + ROUTE", 0, 0}};
static bool On(int f) { return F[f].on && F[f].ok; }
static bool g_menu = true, g_rewindKey, g_rewindOk;
static unsigned g_frame;

#include "rewind.h"
#include "autopilot.h"

// ---- 第一到五題 ----
static bool g_newRound = true; static int g_lastTime;
static void SetLives() { EachPlayer([](uint8_t *p) { if (p[4] && At<int>(p, 0) >= 0) At<int>(p, G.pLives) = 99; }); }
enum { LOCKED = 420000 };
static void SetTime(int v) { if (MissionState() == 2) Global<int>(G.mission + 0x34) += v - MissionTime(); MissionTime() = v; }      // 過關倒數是拿 +34 記的起點來算，時間接回去的時候要一起移，不然會變成倒數五千多秒
static void StartRound() { g_newRound = true; g_realTime = g_lastTime = MissionTime(); Rewind::Clear(); }
static void AfterTick() {
    int &t = MissionTime();
    if (t < g_lastTime && t < LOCKED) StartRound();                                     // 時間倒退代表開了新的一場（鎖定時繞圈的倒退不算）
    if (g_newRound && On(LIVES)) SetLives();
    g_newRound = false;
    if (On(TIME)) { ++g_realTime; if (MissionState() != 2) t = LOCKED + g_realTime % 70; }   // 過關倒數要照常走。不能固定成 420000，毒地板是 time % 70 == 0 時扣血
    else g_realTime = t;
    g_lastTime = t;
}
using Fn = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t);
static Fn oUpdate, oHud, oSpecial, oCommand, oInjure, oSlide, oAmmo, oGet, oFree[2];

static uint64_t MyInjure(uint8_t *a, int injury) { return oInjure((uint64_t)a, On(HEALTH) && IsPlayer(a) ? 0 : injury, 0, 0); }
static uint64_t MySlide(uint8_t *a, uint64_t cmd) { uint64_t r = oSlide((uint64_t)a, cmd, 0, 0); if (On(SLIDE)) At<int>(a, G.aSlide) = 0; return r; }
static uint64_t MyAmmo(uint8_t *a, uint64_t id, int amount) { return oAmmo((uint64_t)a, id, On(AMMO) && amount < 0 && IsPlayer(a) ? 0 : (uint32_t)amount, 0); }

// ---- 追蹤子彈：每回合把玩家子彈的速度往敵人轉一點，速度大小不變 ----
static bool OwnedByPlayer(uint8_t *bullet) { uint8_t *a = ActorByUid(At<int>(bullet, 4)); return a && IsPlayer(a); }
static V2f Steer(V2f pos, V2f vel, V2f to) {                                             // 往目標轉一步。越近轉得越急，每步 11 到 46 度
    const float dx = to.x - pos.x, dy = to.y - pos.y, limit = std::min(0.8f, std::max(0.2f, hypotf(vel.x, vel.y) / (0.35f * hypotf(dx, dy) + 1)));
    const float a = std::min(limit, std::max(-limit, atan2f(vel.x * dy - vel.y * dx, vel.x * dx + vel.y * dy))), c = cosf(a), s = sinf(a);
    return {vel.x * c - vel.y * s, vel.x * s + vel.y * c};
}
// 看得到敵人不代表飛得到：轉彎需要空間，可能擦到牆角。所以先把接下來的彎曲路線模擬一遍，回傳幾步會打中，撞牆或射程不夠就是 -1
static int Reach(V2f pos, V2f vel, V2f to, int steps) {
    const V2i m = MapSize(); const int n = m.x * m.y, first = TileOf(pos), last = TileOf(to);
    for (int i = 1; i <= steps; ++i) {
        vel = Steer(pos, vel, to); pos.x += vel.x; pos.y += vel.y;
        if (fabsf(pos.x - to.x) < 7 && fabsf(pos.y - to.y) < 5) return i;
        const int t = TileOf(pos); if (t < 0 || t >= n || TileStopsBullet(t) || (t != first && t != last && Pilot::Covered(t))) return -1;
    }
    return -1;
}
static void Homing() {
    if (g_frame % 8 == 0) Pilot::Cover();
    Each(G.bullet, [&](uint8_t *b, Thing &t) {
        const float speed = hypotf(t.Vel.x, t.Vel.y); if (speed < 0.5f || !OwnedByPlayer(b)) return;      // 地雷、落地的手榴彈不動
        const int range = At<int>(b, 0x1C); int best = range < 0 ? 100 : std::min(200, range - At<int>(b, 0x18)); bool found = false; V2f to{};
        Each(G.actor, [&](uint8_t *a, Thing &e) {
            if (!IsEnemy(a) || hypotf(e.Pos.x - t.Pos.x, e.Pos.y - t.Pos.y) > best * speed) return;
            const int k = Reach(t.Pos, t.Vel, e.Pos, best); if (k > 0) { best = k; to = e.Pos; found = true; }           // 挑最快打得中的
        });
        if (found) t.Vel = Steer(t.Pos, t.Vel, to);
    });
}
// ---- 慢動作：遊戲在迴圈裡取出敵人或敵人的子彈時，四次有三次給它一個「沒在使用」的假物件，它就會跳過 ----
static uint8_t g_dummy[0x1000];
static bool Skip() { return On(SLOWMO) && (g_frame & 3); }
static uint8_t *LoopActor(uint64_t arr, uint64_t i) { auto a = (uint8_t *)oGet(arr, i, 0, 0); return Skip() && !IsPlayer(a) ? g_dummy : a; }
static uint8_t *LoopBullet(uint64_t arr, uint64_t i) { auto b = (uint8_t *)oGet(arr, i, 0, 0); return Skip() && b[G.bullet.inUse] && !OwnedByPlayer(b) ? g_dummy : b; }

// ---- 每回合更新 ----
static uint64_t MyUpdate(uint64_t data, uint64_t ticks, uint64_t sound, uint64_t x) {
    ++g_frame;
    if (MissionTime() < g_lastTime && MissionTime() < LOCKED) StartRound();                                  // 要在倒流之前檢查，不然剛換關卡就按 R 會把上一關的狀態倒進來
    if (g_rewindKey && g_rewindOk && Rewind::Step()) { if (!On(TIME)) SetTime(g_realTime); g_lastTime = MissionTime(); return 0; }      // 倒流時完全不執行原本的更新。F2 已經關掉的話，不能倒回鎖住的時間
    if (On(HOMING)) Homing();
    if (Skip()) At<int>((void *)data, G.aiClock) += (int)ticks;                                             // AI 每 4 個 tick 思考一次。敵人跳過的 tick 不能讓它倒數，不然兩個節奏錯開時敵人永遠不會思考
    const uint64_t r = oUpdate(data, ticks, sound, x);
    AfterTick();
    if (g_rewindOk && !(g_frame & 1)) Rewind::Record();
    return r;
}
// 銷毀角色時遊戲會釋放兩塊記憶體。快照裡還留著它們的指標，所以可以倒流時就不釋放（代價是每次有角色死亡就少還一小塊記憶體）
template <int N> static uint64_t MyFree(uint64_t p) { return g_rewindOk ? 0 : oFree[N](p, 0, 0, 0); }
static uint64_t MySpecial(uint64_t actor, uint64_t cmd) { return On(PILOT) ? 0 : oSpecial(actor, cmd, 0, 0); }
static uint64_t MyCommand(uint8_t *a, uint64_t cmd, uint64_t ticks) { if (On(PILOT) && IsPlayer(a)) cmd = Pilot::Think(a); return oCommand((uint64_t)a, cmd, ticks, 0); }

// ---- 畫面 ----
static void DrawEsp(void *gfx, V2i res, int ox, int oy) {
    char s[32]; const V2i m = MapSize(); const int n = m.x * m.y;
    Each(G.actor, [&](uint8_t *a, Thing &t) {
        if (!IsEnemy(a)) return;
        const int x = (int)t.Pos.x + ox, y = (int)t.Pos.y + oy, hp = Health(a), ti = TileOf(t.Pos);
        if (x < -10 || y < -10 || x > res.x + 10 || y > res.y + 20 || ti < 0 || ti >= n) return;
        const uint32_t c = TileHidden(ti) ? RGBA(255, 170, 0) : RGBA(255, 60, 60);
        Rect(gfx, x - 9, y - 18, 18, 24, c, false); Rect(gfx, x - 9, y - 21, hp > 72 ? 18 : hp / 4 + 1, 2, RGBA(80, 255, 80), true);
        snprintf(s, sizeof s, "%d", hp); Text(x + 11, y - 18, s, c);
    });
    for (int t : Pilot::Route()) Rect(gfx, t % m.x * TILE_W + TILE_W / 2 + ox - 1, t / m.x * TILE_H + TILE_H / 2 + oy - 1, 3, 3, RGBA(70, 200, 255, 220), true);
}
static void FollowWindow(); static void ShowState();
static unsigned g_huds; static bool g_paused;
static uint64_t MyHud(uint8_t *hud, uint64_t a, uint64_t b, uint64_t c) {
    FollowWindow(); ++g_huds; g_paused = G.pauseMenu && (uint8_t)b; ShowState();                 // 第三個參數是「暫停選單開著」
    const uint64_t r = oHud((uint64_t)hud, a, b, c);
    void *gfx = At<void *>(hud, 0x110); const V2i res = At<V2i>(gfx, 0xE0); uint8_t *camera = hud - 0x78; char s[64];
    int locals = 0; uint8_t *me = nullptr; EachPlayer([&](uint8_t *p) { if (p[4]) { ++locals; me = ActorByUid(At<int>(p, 0)); } });
    if (locals == 1) {                                                                   // 分割畫面有多台攝影機，只支援單人
        if (On(ESP) || On(PILOT)) { if (!On(PILOT)) Pilot::Plan(me); DrawEsp(gfx, res, -At<int>(camera, 8) - 4, -At<int>(camera, 12) - 8); }
    }
    if (g_rewindKey && g_rewindOk) { snprintf(s, sizeof s, "<< REWIND  %.1fs LEFT", Rewind::Seconds()); Text(134, 46, s, g_frame & 8 ? RGBA(120, 220, 255) : RGBA(255, 255, 255)); }
    if (g_menu) {
        Rect(gfx, 3, 40, 124, 22 + 10 * (FEATURES + 2), RGBA(0, 0, 0, 150), true);
        snprintf(s, sizeof s, "CAMP SUPER   %d/%d FOUND", G.found(), (int)G.report.size()); Text(7, 44, s, RGBA(255, 210, 90));
        for (int i = 0; i < FEATURES; ++i) {
            snprintf(s, sizeof s, "F%d %s", i + 1, F[i].label); Text(7, 56 + i * 10, s, !F[i].ok ? RGBA(110, 110, 110) : F[i].on ? RGBA(90, 255, 120) : RGBA(230, 230, 230));
            Text(108, 56 + i * 10, !F[i].ok ? "N/A" : F[i].on ? "ON" : "-", !F[i].ok ? RGBA(110, 110, 110) : F[i].on ? RGBA(90, 255, 120) : RGBA(150, 150, 150));
        }
        snprintf(s, sizeof s, "HOLD R  REWIND %.0fs", Rewind::Seconds()); Text(7, 56 + FEATURES * 10, s, g_rewindOk ? RGBA(120, 220, 255) : RGBA(110, 110, 110));
        Text(7, 66 + FEATURES * 10, "F12 ALL   HOME HIDE", RGBA(190, 190, 190));
    }
    return r;
}

// ---- 改接 call ----
struct Site { uint8_t *at; int32_t old; };
static std::vector<Site> g_sites; static uint8_t *g_thunks; static int g_thunkCount;
static Fn Redirect(Rva site, void *fn) {
    if (!site) return nullptr;
    uint8_t *at = g_base + site, *thunk = g_thunks + 16 * g_thunkCount++;                // call 只能跳 ±2GB，先跳到附近的 thunk 再跳到 DLL
    static const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0}; memcpy(thunk, jmp, 6); memcpy(thunk + 6, &fn, 8);
    g_sites.push_back({at, *(int32_t *)(at + 1)}); const auto old = (Fn)(at + 5 + *(int32_t *)(at + 1));
    DWORD p; VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &p); *(int32_t *)(at + 1) = (int32_t)(thunk - (at + 5)); VirtualProtect(at, 5, p, &p);
    return old;
}
static std::vector<std::pair<Rva, Rva>> g_expected; static const char *g_why = "the game did not answer";
static bool InstallHooks() {
    for (uintptr_t a = ((uintptr_t)g_base & ~0xFFFFull) + 0x1000000; !g_thunks && a < (uintptr_t)g_base + 0x70000000; a += 0x10000)
        g_thunks = (uint8_t *)VirtualAlloc((void *)a, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (!g_thunks) { g_why = "cannot allocate executable memory (ACG?)"; return false; }
    const bool core = G.has("Update") && G.has("Players") && G.has("Actors") && G.has("Hud") && G.has("Draw") && G.has("Map");
    if (!core) { g_why = "required symbols missing"; return false; }                                                             // 連選單都畫不出來就不動遊戲
    oGet = (Fn)(g_base + G.arrayGet);
    // 每一個要攔的 call 都先確認記憶體裡跳去的地方和磁碟上一樣，被別的工具改過就不動，避免互相打架
    for (auto &s : g_expected) { const uint8_t *at = g_base + s.first; if (*at != 0xE8 || (Rva)(at + 5 + *(int32_t *)(at + 1) - g_base) != s.second) { g_why = "a call site was already changed by something else"; return false; } }
    if (G.has("Injure")) for (Rva c : G.cInjure) oInjure = Redirect(c, (void *)MyInjure);
    if (G.has("Slide")) oSlide = Redirect(G.cSlide[0], (void *)MySlide);
    if (G.has("Ammo")) for (Rva c : G.cAmmo) oAmmo = Redirect(c, (void *)MyAmmo);
    if (G.has("Loops")) { Redirect(G.cLoopActors, (void *)LoopActor); for (Rva c : G.cLoopAi) Redirect(c, (void *)LoopActor); Redirect(G.cLoopBullets, (void *)LoopBullet); }
    if (G.has("ActorFree")) for (size_t i = 0; i < G.cFreeActor.size(); ++i) oFree[i & 1] = Redirect(G.cFreeActor[i], i & 1 ? (void *)MyFree<1> : (void *)MyFree<0>);
    if (G.has("Commands")) { oSpecial = Redirect(G.cSpecial, (void *)MySpecial); oCommand = Redirect(G.cCommand, (void *)MyCommand); }
    oHud = Redirect(G.cHud, (void *)MyHud); oUpdate = Redirect(G.cUpdate, (void *)MyUpdate);
    F[LIVES].ok = G.has("Lives"); F[TIME].ok = true; F[HEALTH].ok = G.has("Injure"); F[AMMO].ok = G.has("Ammo"); F[SLIDE].ok = G.has("Slide");
    F[HOMING].ok = G.has("Bullets") && G.has("Slide"); F[SLOWMO].ok = G.has("Loops"); F[ESP].ok = G.has("Slide");
    F[PILOT].ok = G.has("Commands") && G.has("Slide") && G.has("Objects") && G.has("Pickups") && G.has("Objectives");
    g_rewindOk = G.has("ActorFree") && G.has("Objects") && G.has("Pickups") && G.has("Bullets") && G.has("MoveThing") && G.has("Objectives") && G.has("Events");
    FlushInstructionCache(GetCurrentProcess(), nullptr, 0); return true;
}
static void Uninstall() {
    for (auto &s : g_sites) { DWORD p; VirtualProtect(s.at, 5, PAGE_EXECUTE_READWRITE, &p); *(int32_t *)(s.at + 1) = s.old; VirtualProtect(s.at, 5, p, &p); }
    if (On(TIME)) SetTime(g_realTime);
    g_sites.clear(); FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
}

// ---- 按鍵 ----
static void Toggle(int f, bool on) {
    if (!F[f].ok || F[f].on == on) return;
    F[f].on = on; Log("%s %s", F[f].label, on ? "ON" : "OFF");
    if (f == LIVES && on) { SetLives(); Rewind::PatchLives(99); }
    if (f == TIME) { if (on) g_realTime = MissionTime(); else { SetTime(g_realTime); g_lastTime = MissionTime(); } }    // 關掉時接回真正的時間
}
static bool OnKey(WPARAM k) {
    if (k >= VK_F1 && k < VK_F1 + FEATURES) { Toggle((int)(k - VK_F1), !F[k - VK_F1].on); return true; }
    if (k == VK_F12) { bool all = true; for (auto &f : F) all &= f.on || !f.ok; for (int i = 0; i < FEATURES; ++i) Toggle(i, !all); return true; }
    if (k == VK_HOME) { g_menu = !g_menu; return true; }
    return false;
}
// 安裝和移除都透過視窗訊息在遊戲主執行緒上做。收訊息時一定不在更新或繪圖途中，不需要暫停執行緒。
enum { WM_CAMP = WM_APP + 0x3C1 };
static HWND g_wnd; static WNDPROC g_oldProc;
// 把目前狀態掛在遊戲視窗上，外面的視窗版才知道哪些功能開著、遊戲是不是停在暫停選單（HUD 有在畫、更新沒有在跑）
static void ShowState() {
    uint64_t v = 1ull << 63 | (uint64_t)g_paused << 62 | (uint64_t)G.pauseMenu << 61; for (int i = 0; i < FEATURES; ++i) v |= (uint64_t)F[i].on << i | (uint64_t)F[i].ok << (i + 9);
    SetPropW(g_wnd, L"CampSuperState", (HANDLE)(v | (uint64_t)(g_huds & 0xFFFFF) << 18 | (uint64_t)(g_frame & 0xFFFFF) << 38));
}
static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    const WNDPROC old = g_oldProc;
    if (m == WM_CAMP) { if (w) { const bool ok = InstallHooks(); if (ok) ShowState(); return ok; } Uninstall(); RemovePropW(h, L"CampSuperState"); SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)old); return 1; }
    if (m == WM_KEYDOWN && w == 'R') g_rewindKey = true;
    if ((m == WM_KEYUP && w == 'R') || m == WM_KILLFOCUS) g_rewindKey = false;
    if (m == WM_KEYDOWN && !(l & (1 << 30)) && OnKey(w)) { ShowState(); return 0; }
    return CallWindowProcW(old, h, m, w, l);
}
static BOOL CALLBACK FindWnd(HWND w, LPARAM) {
    DWORD pid; GetWindowThreadProcessId(w, &pid); char c[32]; GetClassNameA(w, c, sizeof c);
    if (pid == GetCurrentProcessId() && !strcmp(c, "SDL_app")) { g_wnd = w; return FALSE; }
    return TRUE;
}
// 切換全螢幕時遊戲會關掉視窗再開一個新的，要跟著換過去，不然收不到按鍵，也沒辦法卸載
static void FollowWindow() {
    if (IsWindow(g_wnd)) return;
    g_wnd = nullptr; EnumWindows(FindWnd, 0); if (!g_wnd) return;
    g_oldProc = (WNDPROC)GetWindowLongPtrW(g_wnd, GWLP_WNDPROC); SetWindowLongPtrW(g_wnd, GWLP_WNDPROC, (LONG_PTR)WndProc); g_rewindKey = false; Log("game window was recreated, following it");
}
static DWORD WINAPI Worker(LPVOID) {
    wchar_t ev[64]; swprintf(ev, 64, L"Local\\CampEngine_%lu_%hs", GetCurrentProcessId(), kName);
    HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, ev);
    wchar_t path[MAX_PATH]; GetModuleFileNameW(nullptr, path, MAX_PATH); g_base = (uint8_t *)GetModuleHandleW(nullptr);
    auto img = std::make_unique<Image>(); bool ok = img->load(path);
    if (ok) {
        const DWORD t0 = GetTickCount(); G.resolve(*img); Log("base %p, %d/%d symbols located in %lu ms", (void *)g_base, G.found(), (int)G.report.size(), GetTickCount() - t0);
        for (auto &i : G.report) if (!i.ok) Log("not found: %s", i.name);
    } else Log("cannot analyse this executable (64-bit C-Dogs only)");
    for (Rva r : {G.cUpdate, G.cHud, G.cSpecial, G.cCommand, G.cLoopActors, G.cLoopBullets}) if (r) g_expected.push_back({r, img->callTarget(r)});
    for (auto *v : {&G.cInjure, &G.cSlide, &G.cAmmo, &G.cFreeActor, &G.cLoopAi}) for (Rva r : *v) g_expected.push_back({r, img->callTarget(r)});
    img.reset();
    for (int i = 0; ok && i < 100 && !g_wnd; ++i) { EnumWindows(FindWnd, 0); if (!g_wnd) Sleep(100); }
    if (ok && g_wnd) {
        g_oldProc = (WNDPROC)GetWindowLongPtrW(g_wnd, GWLP_WNDPROC); SetWindowLongPtrW(g_wnd, GWLP_WNDPROC, (LONG_PTR)WndProc);
        DWORD_PTR r = 0; SendMessageTimeoutW(g_wnd, WM_CAMP, 1, 0, SMTO_NORMAL, 15000, &r); if (r) Log("installed, %d calls redirected", (int)g_sites.size()); else Log("nothing changed: %s", g_why);
        if (r) WaitForSingleObject(stop, INFINITE);
        for (int i = 0; i < 5 && !g_sites.empty(); ++i) { FollowWindow(); SendMessageTimeoutW(g_wnd, WM_CAMP, 0, 0, SMTO_NORMAL, 3000, &r); if (!g_sites.empty()) Sleep(300); }
        if (!g_sites.empty()) { Log("could not restore the game, staying loaded"); CloseHandle(stop); return 0; }          // 還有 call 指向這裡，不能卸載
        if (!r && IsWindow(g_wnd) && (WNDPROC)GetWindowLongPtrW(g_wnd, GWLP_WNDPROC) == WndProc) SetWindowLongPtrW(g_wnd, GWLP_WNDPROC, (LONG_PTR)g_oldProc);
        Sleep(200);
    }
    Log("unloaded"); CloseHandle(stop); FreeLibraryAndExitThread(g_self, 0);
}
BOOL APIENTRY DllMain(HMODULE m, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { g_self = m; DisableThreadLibraryCalls(m); if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h); else return FALSE; }
    return TRUE;
}
