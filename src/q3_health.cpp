// 第三題：主角不扣血
// 所有傷害最後都進 InjureActor（名稱在 log 字串裡）：血量 = 血量 - 傷害。
// 直接 NOP 掉減法會連敵人都打不死，所以先判斷 PlayerUID（actor+78h，敵人是 -1），只有玩家的傷害歸零。
#include "camp.h"
const char *kName = "q3_health";

bool Install() {
    // mov eax,r15d / sub eax,edx / mov [rcx+190h],eax / mov ecx,3
    uint8_t *a = Scan("41 8B C7 2B C2 89 81 90 01 00 00 B9 03 00 00 00");
    if (!a) return false;
    static const uint8_t code[] = {
        0x83, 0x79, 0x78, 0x00,   // cmp  dword [rcx+78h],0   ; PlayerUID（名稱在 assert 字串裡）
        0x7C, 0x02,               // jl   normal              ; 小於 0 是敵人，照常扣血
        0x33, 0xD2,               // xor  edx,edx             ; 玩家：injury = 0
        0x41, 0x8B, 0xC7,         // normal: mov eax,r15d     ; 原指令
        0x2B, 0xC2,               // sub  eax,edx             ; 原指令
    };
    return Hook(a, 5, code, sizeof code);
}
void Tick() {}
