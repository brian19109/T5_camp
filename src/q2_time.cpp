// 第二題：時間鎖在 100:00
// 遊戲每個 tick 執行 add [rax+30h],esi 累加經過的時間，每秒 70 tick，所以 100:00 = 100 * 60 * 70 = 420000。
// 不能把值固定成 420000：站在毒地板上每秒扣一次血，判斷方式是 time % 70 == 0，固定住會變成每個 tick 都扣。
// 所以讓它在 420000 到 420069 之間繞圈，這一整段畫面都是 100:00，每秒一次的事件也照常每秒一次。
#include "camp.h"
const char *kName = "q2_time";

bool Install() {
    // mov rax,[rbx+8] / add [rax+30h],esi / cmp byte ptr [...],0
    uint8_t *a = Scan("48 8B 43 08 01 70 30 80 3D ?? ?? ?? ?? 00");
    if (!a) return false;
    static const uint8_t code[] = {
        0x48, 0x8B, 0x43, 0x08,                    // mov  rax,[rbx+8]          ; 原指令
        0x01, 0x70, 0x30,                          // add  [rax+30h],esi        ; 原指令
        0x83, 0x78, 0x38, 0x02,                    // cmp  dword [rax+38h],2    ; 狀態 2 = 過關倒數，照常走，否則關卡結束不了
        0x74, 0x15,                                // je   end
        0x8B, 0x48, 0x30,                          // mov  ecx,[rax+30h]
        0x81, 0xE9, 0xA0, 0x68, 0x06, 0x00,        // sub  ecx,420000
        0x83, 0xF9, 0x46,                          // cmp  ecx,70
        0x72, 0x07,                                // jb   end                  ; 已經在 420000..420069 之間
        0xC7, 0x40, 0x30, 0xA0, 0x68, 0x06, 0x00,  // mov  dword [rax+30h],420000
    };                                             // end: jmp 回原程式（Hook 自動補上）
    return Hook(a, 7, code, sizeof code);
}
void Tick() {}
