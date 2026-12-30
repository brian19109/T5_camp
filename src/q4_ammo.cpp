// 第四題：無限子彈
// 開槍後的事件呼叫 140070970（叫它 AddAmmo），數量是負的，負號來自 neg r8d。
// 改成 xor r8d,r8d（長度同為 3 bytes），等於「扣 0 發」。撿彈藥走另一個呼叫，不受影響。
#include "camp.h"
const char *kName = "q4_ammo";

bool Install() {
    // mov r8d,[rbx+18h] / mov rcx,rsi / mov edx,[rbx+14h] / neg r8d
    uint8_t *a = Scan("44 8B 43 18 48 8B CE 8B 53 14 41 F7 D8");
    if (!a) return false;
    static const uint8_t code[] = {0x45, 0x33, 0xC0};   // xor r8d,r8d
    return Apply(a + 10, code, sizeof code);
}
void Tick() {}
