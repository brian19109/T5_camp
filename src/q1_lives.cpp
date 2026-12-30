// 第一題：命數改成 99
// 關鍵指令是玩家死亡時的 dec dword ptr [rax+0E8h]，rax 來自前面那個找玩家的 call（1400292B0，叫它 FindPlayer）。
// 順著這個 call 進到 FindPlayer，再從它的 lea rcx,[1401451C0] 取得玩家陣列，
// 把本機玩家的 命數（玩家資料+0E8h）寫成 99。每一場只寫一次，之後死亡會正常變成 98、97…
#include "camp.h"
const char *kName = "q1_lives";

static uint8_t **g_players;   // 陣列：+0x00 資料指標、+0x10 元素個數
static int *g_missionTime;    // 用時間倒退判斷「開了新的一場」
enum { PLAYER_SIZE = 0x140, OFF_ACTOR_UID = 0x00, OFF_IS_LOCAL = 0x04, OFF_LIVES = 0xE8, NEW_LIVES = 99 };

bool Install() {
    // call FindPlayer / mov rdi,rax / test rax,rax / je / dec dword ptr [rax+0E8h]
    uint8_t *a = Scan("E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 0F 84 ?? ?? ?? ?? FF 88 E8 00 00 00");
    // mov ecx,[時間] / mov eax,0EA0EA0EBh / imul ecx / lea r9d,[rcx+rdx]（畫面時間的除以 70）
    uint8_t *t = Scan("8B 0D ?? ?? ?? ?? B8 EB A0 0E EA F7 E9 44 8D 0C 11");
    if (!a || !t) return false;
    uint8_t *lea = RipTarget(a + 1, a + 5) + 0x23;                      // FindPlayer+23h: lea rcx,[玩家陣列]
    if (lea[0] != 0x48 || lea[1] != 0x8D || lea[2] != 0x0D) { Log("unexpected FindPlayer body"); return false; }
    g_players = (uint8_t **)RipTarget(lea + 3, lea + 7);
    g_missionTime = (int *)RipTarget(t + 2, t + 6);
    return true;
}

void Tick() {
    static bool done; static int last;
    int now = *g_missionTime;
    if (now < last && now < 420000) done = false;   // 第二題會讓時間在 420000..420069 繞圈，那種倒退不算新的一場
    last = now;
    int count = *(int *)((uint8_t *)g_players + 0x10);
    if (done || count <= 0 || count > 32 || !*g_players) return;
    for (int i = 0; i < count; ++i) {
        uint8_t *p = *g_players + i * PLAYER_SIZE;
        if (*(int *)(p + OFF_ACTOR_UID) < 0 || !p[OFF_IS_LOCAL]) continue;   // 還沒進場，或不是本機玩家
        int *lives = (int *)(p + OFF_LIVES);
        Log("player %d lives %d -> %d", i, *lives, NEW_LIVES);
        *lives = NEW_LIVES; done = true;
    }
}
