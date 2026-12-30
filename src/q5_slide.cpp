// 第五題：衝刺沒有冷卻
// 140075360（叫它 Dash）開頭檢查角色+1B0h 的冷卻，大於 0 就不能衝刺，結尾再執行 mov [rbx+1B0h],32h 設定冷卻 50 tick。
// 把立即值 32h 改成 0，冷卻時間就變成 0。
#include "camp.h"
const char *kName = "q5_slide";

bool Install() {
    uint8_t *a = Scan("C7 83 B0 01 00 00 32 00 00 00");   // mov dword ptr [rbx+1B0h],32h
    if (!a) return false;
    static const uint8_t zero = 0;
    return Apply(a + 6, &zero, 1);
}
void Tick() {}
