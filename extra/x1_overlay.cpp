// 延伸示範：不改任何一個 byte 的程式碼，在遊戲畫面上疊出敵人位置、血量和導航路線
//
// 1. Hook：把主執行緒的除錯暫存器 DR0 設成 HUDDraw 裡的一個位址（執行斷點）。CPU 跑到那裡會丟出
//    EXCEPTION_SINGLE_STEP，由 VEH 接手把 RIP 導到自己的 Stub，畫完再跳回原位址。
// 2. 畫圖：直接呼叫遊戲內部的 FontStrMask 和 DrawRectangle，沒有自己的繪圖程式。
// 3. 資料：從還原出來的 Camera / Map / Tile / Actor 結構讀座標、牆壁和視線，自己做 BFS。
// 左下角會逐 byte 比對記憶體和磁碟上的 .text，顯示目前有幾個 byte 不一樣。
#define CAMP_CUSTOM_MAIN
#include "../src/camp.h"
#include <vector>
const char *kName = "x1_overlay";

// ---- 這一版主程式的位址（RVA）。載入時會先核對 PE 時間戳記，版本不同就不動作 ----
enum : uint32_t { BUILD_STAMP = 0x68A95B52, RVA_HOOK = 0x7713D, RVA_FONT = 0x2C960, RVA_RECT = 0x2AC90,
                  RVA_ACTORS = 0x13F5C0, RVA_MAP = 0x13F780, RVA_PLAYERS = 0x1451C0 };
struct V2i { int x, y; };
struct CArray { uint8_t *data; uint64_t elem, size, cap; };
using FontStrMask_t = uint64_t (*)(const char *, V2i, uint32_t);
using DrawRectangle_t = void (*)(void *gfx, V2i pos, V2i size, uint32_t color, bool filled);

static uint8_t *g_base, *g_hook;
static DWORD g_mainThread;
static volatile bool g_inDraw;             // Stub 執行期間為 true，卸載時不能抽掉 DLL
static volatile int g_modified = -1;       // .text 與磁碟不同的 byte 數
static uint8_t *g_text; static std::vector<uint8_t> g_disk;

template <class T> static T &At(void *p, int off) { return *(T *)((uint8_t *)p + off); }
static uint32_t RGBA(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) { return r | g << 8 | b << 16 | (uint32_t)a << 24; }

// ---- 每一格畫面，遊戲畫 HUD 時會呼叫一次。hud 是 HUDDraw 當時的 rdi ----
extern "C" void OverlayDraw(uint8_t *hud) {
    auto text = (FontStrMask_t)(g_base + RVA_FONT);
    auto rect = (DrawRectangle_t)(g_base + RVA_RECT);
    void *gfx = At<void *>(hud, 0x110);
    V2i res = At<V2i>(gfx, 0xE0);
    uint8_t *camera = hud - 0x78;                                   // Camera = { DrawBuffer(70h), lastPosition(8), HUD }
    const int ox = -At<int>(camera, 0x08) - 4, oy = -At<int>(camera, 0x0C) - 8;   // 世界座標 -> 螢幕座標：減 xTop/yTop，再加 centerOffset
    char s[96];

    auto &players = *(CArray *)(g_base + RVA_PLAYERS), &actors = *(CArray *)(g_base + RVA_ACTORS), &tiles = *(CArray *)(g_base + RVA_MAP + 8);
    const V2i map = At<V2i>(g_base, RVA_MAP + 0x28);

    snprintf(s, sizeof s, "HOOK: DR0 + VEH   CODE BYTES MODIFIED: %d", g_modified);
    text(s, V2i{6, res.y - 12}, g_modified ? RGBA(255, 90, 90) : RGBA(90, 255, 120));

    int me = -1, locals = 0;
    for (int i = 0; i < (int)players.size; ++i) { uint8_t *p = players.data + i * players.elem; if (p[4]) { ++locals; me = At<int>(p, 0); } }
    if (locals != 1 || map.x <= 0 || map.y <= 0 || map.x * map.y > 65536) return;   // 分割畫面有多台攝影機，只支援單人

    auto tileOf = [&](uint8_t *a) { return (int)At<float>(a, 4) / 12 * map.x + (int)At<float>(a, 0) / 16; };
    static uint8_t enemyAt[65536]; static int prev[65536], queue[65536];
    const int n = map.x * map.y; memset(enemyAt, 0, n);
    int start = -1, alive = 0;
    for (int i = 0; i < (int)actors.size; ++i) {
        uint8_t *a = actors.data + i * actors.elem;
        if (!a[0x4B8]) continue;                                    // isInUse
        const int hp = At<int>(a, 0x190), t = tileOf(a);
        if (t < 0 || t >= n) continue;
        if (At<int>(a, 0x7C) == me) start = t;
        if (At<int>(a, 0x78) >= 0 || hp <= 0) continue;             // PlayerUID >= 0 是玩家
        ++alive; enemyAt[t] = 1;
        const int x = (int)At<float>(a, 0) + ox, y = (int)At<float>(a, 4) + oy;
        if (x < -10 || y < -10 || x > res.x + 10 || y > res.y + 20) continue;
        const bool hidden = At<uint8_t>(tiles.data + t * tiles.elem, 0x68);         // Tile.outOfSight：被牆擋住
        const uint32_t c = hidden ? RGBA(255, 170, 0) : RGBA(255, 60, 60);
        rect(gfx, V2i{x - 9, y - 18}, V2i{18, 24}, c, false);
        rect(gfx, V2i{x - 9, y - 21}, V2i{hp > 72 ? 18 : hp / 4 + 1, 2}, RGBA(80, 255, 80), true);
        snprintf(s, sizeof s, "%d", hp); text(s, V2i{x + 11, y - 18}, c);
    }

    int goal = -1, steps = 0;
    if (start >= 0 && alive) {                                      // BFS 找最近、真的走得到的敵人
        for (int i = 0; i < n; ++i) prev[i] = -2;
        int head = 0, tail = 0; queue[tail++] = start; prev[start] = -1;
        while (head < tail && goal < 0) {
            const int t = queue[head++], tx = t % map.x, ty = t / map.x;
            if (enemyAt[t]) { goal = t; break; }
            const int nb[4] = {tx > 0 ? t - 1 : -1, tx < map.x - 1 ? t + 1 : -1, ty > 0 ? t - map.x : -1, ty < map.y - 1 ? t + map.x : -1};
            for (int k : nb) {
                if (k < 0 || prev[k] != -2) continue;
                uint8_t *cls = At<uint8_t *>(tiles.data + k * tiles.elem, 0);
                if (cls && cls[0x28]) { prev[k] = t; queue[tail++] = k; }            // TileClass.canWalk
            }
        }
        for (int t = goal; t >= 0; t = prev[t], ++steps)
            rect(gfx, V2i{t % map.x * 16 + 8 + ox - 1, t / map.x * 12 + 6 + oy - 1}, V2i{3, 3}, RGBA(70, 200, 255, 220), true);
    }
    snprintf(s, sizeof s, "ENEMIES %d   NEAREST %d TILES", alive, goal < 0 ? 0 : steps - 1);
    text(s, V2i{6, res.y - 36}, RGBA(70, 200, 255));
}

// 斷點位置剛好在一個 call 之後，volatile 暫存器都不會再用到，堆疊也已對齊，所以 Stub 只要傳 hud 再跳回去
extern "C" void OverlayStub();
extern "C" { uint8_t *g_resume; }
asm(".globl OverlayStub\nOverlayStub:\n  mov %rdi, %rcx\n  call OverlayDraw\n  jmp *g_resume(%rip)\n");

static LONG CALLBACK OnException(EXCEPTION_POINTERS *e) {
    CONTEXT *c = e->ContextRecord;
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || c->Rip != (DWORD64)g_hook || !(c->Dr6 & 1)) return EXCEPTION_CONTINUE_SEARCH;
    c->Dr6 = 0;
    if (g_inDraw) { g_inDraw = false; c->EFlags |= 0x10000; }       // 畫完回來：設 RF，讓原指令執行一次而不再觸發
    else { g_inDraw = true; c->Rip = (DWORD64)OverlayStub; }        // 第一次到：先去畫
    return EXCEPTION_CONTINUE_EXECUTION;
}

static bool SetBreakpoint(bool on) {
    HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT, FALSE, g_mainThread);
    if (!h) return false;
    bool ok = false;
    for (int i = 0; i < 500 && !ok; ++i) {
        SuspendThread(h);
        alignas(16) CONTEXT c{}; c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
        if (GetThreadContext(h, &c) && !g_inDraw) {                 // 正在畫的時候不能動，放掉重試
            c.Dr0 = on ? (DWORD64)g_hook : 0; c.Dr6 = 0;
            c.Dr7 = (c.Dr7 & ~0xF0003ull) | (on ? 1 : 0);           // L0 啟用；R/W0 = LEN0 = 0 代表執行斷點
            ok = SetThreadContext(h, &c);
        }
        ResumeThread(h);
        if (!ok) Sleep(1);
    }
    CloseHandle(h); return ok;
}

static BOOL CALLBACK FindWindowThread(HWND w, LPARAM) {
    DWORD pid; const DWORD tid = GetWindowThreadProcessId(w, &pid); char cls[32]; GetClassNameA(w, cls, sizeof cls);
    if (pid == GetCurrentProcessId() && !strcmp(cls, "SDL_app")) { g_mainThread = tid; return FALSE; }
    return TRUE;
}

static bool Setup() {
    g_base = (uint8_t *)GetModuleHandleW(nullptr); g_hook = g_resume = g_base + RVA_HOOK;
    auto nt = (IMAGE_NT_HEADERS *)(g_base + ((IMAGE_DOS_HEADER *)g_base)->e_lfanew);
    if (nt->FileHeader.TimeDateStamp != BUILD_STAMP) { Log("different game build, not touching it"); return false; }
    auto sec = IMAGE_FIRST_SECTION(nt);                             // 第一個 section 就是 .text
    g_text = g_base + sec->VirtualAddress; g_disk.resize(sec->Misc.VirtualSize < sec->SizeOfRawData ? sec->Misc.VirtualSize : sec->SizeOfRawData);
    wchar_t path[MAX_PATH]; GetModuleFileNameW(nullptr, path, MAX_PATH);
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) { Log("cannot read the game file"); return false; }
    SetFilePointer(f, sec->PointerToRawData, nullptr, FILE_BEGIN); DWORD got = 0; ReadFile(f, g_disk.data(), (DWORD)g_disk.size(), &got, nullptr); CloseHandle(f);
    if (got != g_disk.size()) { Log("short read"); return false; }
    EnumWindows(FindWindowThread, 0);
    if (!g_mainThread) { Log("game window not found"); return false; }
    return true;
}
static int CountModified() { int n = 0; for (size_t i = 0; i < g_disk.size(); ++i) n += g_text[i] != g_disk[i]; return n; }

static DWORD WINAPI Worker(LPVOID) {
    wchar_t ev[64]; swprintf(ev, 64, L"Local\\CampEngine_%lu_%hs", GetCurrentProcessId(), kName);
    HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, ev);
    if (Setup()) {
        g_modified = CountModified();
        void *veh = AddVectoredExceptionHandler(1, OnException);
        if (SetBreakpoint(true)) {
            Log("DR0 = RVA 0x%X on thread %lu, .text bytes modified: %d / %zu", (unsigned)RVA_HOOK, g_mainThread, (int)g_modified, g_disk.size());
            int last = g_modified;
            while (WaitForSingleObject(stop, 300) == WAIT_TIMEOUT) {
                g_modified = CountModified();
                if (g_modified != last) { Log(".text bytes modified: %d", (int)g_modified); last = g_modified; }
            }
            SetBreakpoint(false); Sleep(50); SetBreakpoint(false);  // 清兩次：第一次如果剛好停在例外處理途中，恢復時會把舊的 DR0 帶回來
        } else Log("cannot set the breakpoint");
        Sleep(50); RemoveVectoredExceptionHandler(veh);
    }
    Log("unloaded"); CloseHandle(stop);
    FreeLibraryAndExitThread(g_self, 0);
}

BOOL APIENTRY DllMain(HMODULE m, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = m; DisableThreadLibraryCalls(m);
        if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h); else return FALSE;
    }
    return TRUE;
}
