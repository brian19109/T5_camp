// camp.h - 五題共用的 DLL 骨架：特徵碼搜尋、修改/還原指令、code cave、卸載流程
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdarg>

// ---- 由各題 .cpp 提供 ----
extern const char *kName;   // 題目名稱（也用在 log 檔名）
bool Install();             // 找到指令並套用修改，失敗回傳 false
void Tick();                // 每 50ms 呼叫一次，不需要就留空

static HMODULE g_self;

static void Log(const char *fmt, ...) {
    char msg[512], line[600];
    va_list ap; va_start(ap, fmt); vsnprintf(msg, sizeof msg, fmt, ap); va_end(ap);
    SYSTEMTIME t; GetLocalTime(&t);
    int n = snprintf(line, sizeof line, "%02d:%02d:%02d [%s] %s\r\n", t.wHour, t.wMinute, t.wSecond, kName, msg);
    DWORD w; WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), line, n, &w, nullptr);   // 遊戲是 console 程式，會直接印在它的視窗
    wchar_t path[MAX_PATH]; GetModuleFileNameW(g_self, path, MAX_PATH);          // 同時寫到 DLL 旁邊的 .log
    if (wchar_t *dot = wcsrchr(path, L'.')) wcscpy(dot, L".log");
    HANDLE f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) { WriteFile(f, line, n, &w, nullptr); CloseHandle(f); }
}

// 在主程式 .text 搜尋特徵碼，"??" 代表任意位元組。必須剛好一個結果才算數。
static uint8_t *Scan(const char *pattern) {
    int pat[64], n = 0;
    for (const char *p = pattern; *p && n < 64;) {
        if (*p == ' ') { ++p; continue; }
        if (*p == '?') pat[n++] = -1; else { unsigned v; sscanf(p, "%2x", &v); pat[n++] = (int)v; }
        p += 2;
    }
    auto base = (uint8_t *)GetModuleHandleW(nullptr);
    auto nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    uint8_t *hit = nullptr; int count = 0;
    for (int s = 0; s < nt->FileHeader.NumberOfSections; ++s) {
        if (memcmp(sec[s].Name, ".text", 6)) continue;
        uint8_t *a = base + sec[s].VirtualAddress, *end = a + sec[s].Misc.VirtualSize - n;
        for (; a <= end; ++a) {
            int i = 0; while (i < n && (pat[i] < 0 || a[i] == pat[i])) ++i;
            if (i == n) { hit = a; ++count; }
        }
    }
    if (count != 1) { Log("signature matched %d times (need 1): %s", count, pattern); return nullptr; }
    return hit;
}

// RIP 相對定址：回傳指令真正指向的位址（disp 是位移欄位，next 是下一條指令）
static uint8_t *RipTarget(uint8_t *disp, uint8_t *next) { return next + *(int32_t *)disp; }

// ---- 修改指令 ----
struct Patch { uint8_t *at; uint8_t old[16]; size_t len; };
static Patch g_patches[4]; static int g_patchCount;

// 暫停其他執行緒再寫入，並確認沒有執行緒正停在要改的範圍中間
static bool WriteCode(uint8_t *at, const uint8_t *bytes, size_t len) {
    static HANDLE th[256];
    for (;;) {
        int n = 0; THREADENTRY32 te{sizeof te};
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te))
            if (te.th32OwnerProcessID == GetCurrentProcessId() && te.th32ThreadID != GetCurrentThreadId() && n < 256)
                if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID)) th[n++] = h;
        CloseHandle(snap);
        bool busy = false;
        for (int i = 0; i < n; ++i) {
            SuspendThread(th[i]);
            alignas(16) CONTEXT c{}; c.ContextFlags = CONTEXT_CONTROL;
            if (GetThreadContext(th[i], &c) && c.Rip > (DWORD64)at && c.Rip < (DWORD64)at + len) busy = true;
        }
        bool ok = false; DWORD prot;
        if (!busy && VirtualProtect(at, len, PAGE_EXECUTE_READWRITE, &prot)) {   // 遊戲如果開了 ACG，這裡會失敗，硬寫會讓遊戲當掉
            memcpy(at, bytes, len);
            VirtualProtect(at, len, prot, &prot);
            FlushInstructionCache(GetCurrentProcess(), at, len); ok = true;
        }
        for (int i = 0; i < n; ++i) { ResumeThread(th[i]); CloseHandle(th[i]); }
        if (!busy) return ok;
        Sleep(1);
    }
}

static bool Apply(uint8_t *at, const uint8_t *bytes, size_t len) {
    Patch &p = g_patches[g_patchCount]; p.at = at; p.len = len; memcpy(p.old, at, len);
    if (!WriteCode(at, bytes, len)) { Log("cannot change code, error %lu", GetLastError()); return false; }
    ++g_patchCount;
    Log("patched %zu bytes at RVA 0x%llX", len, (unsigned long long)(at - (uint8_t *)GetModuleHandleW(nullptr)));
    return true;
}

// 在主程式 ±2GB 內配置一塊 code cave，放入 code，結尾自動補 jmp 回 at+len，
// 再把 at 改成 jmp cave（不足的位元組補 NOP）。
static bool Hook(uint8_t *at, size_t len, const uint8_t *code, size_t codeLen) {
    SYSTEM_INFO si; GetSystemInfo(&si);
    uint8_t *cave = nullptr;
    for (uintptr_t a = ((uintptr_t)at & ~0xFFFFull) + 0x1000000; !cave && a < (uintptr_t)at + 0x70000000; a += si.dwAllocationGranularity)
        cave = (uint8_t *)VirtualAlloc((void *)a, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!cave) { Log("no memory near the game module"); return false; }
    memcpy(cave, code, codeLen);
    cave[codeLen] = 0xE9; *(int32_t *)(cave + codeLen + 1) = (int32_t)((at + len) - (cave + codeLen + 5));
    DWORD o; if (!VirtualProtect(cave, 0x1000, PAGE_EXECUTE_READ, &o)) { Log("cannot make the cave executable, error %lu", GetLastError()); VirtualFree(cave, 0, MEM_RELEASE); return false; }
    uint8_t jmp[16]; memset(jmp, 0x90, sizeof jmp);
    jmp[0] = 0xE9; *(int32_t *)(jmp + 1) = (int32_t)(cave - (at + 5));
    return Apply(at, jmp, len);   // 卸載後 cave 刻意不釋放：避免剛好有執行緒還在裡面
}

#ifndef CAMP_CUSTOM_MAIN   // extra/ 的示範有自己的進入點
// ---- 進入點 ----
// 注入器用具名事件通知卸載；由 DLL 自己還原指令後離開，不在 DllMain 裡做事
static DWORD WINAPI Worker(LPVOID) {
    wchar_t ev[64]; swprintf(ev, 64, L"Local\\CampEngine_%lu_%hs", GetCurrentProcessId(), kName);
    HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, ev);
    if (Install()) {
        Log("active");
        while (WaitForSingleObject(stop, 50) == WAIT_TIMEOUT) Tick();
    }
    while (g_patchCount) { Patch &p = g_patches[--g_patchCount]; WriteCode(p.at, p.old, p.len); }
    Log("unloaded, original code restored");
    CloseHandle(stop);
    FreeLibraryAndExitThread(g_self, 0);
}

BOOL APIENTRY DllMain(HMODULE m, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = m; DisableThreadLibraryCalls(m);
        if (HANDLE h = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)) CloseHandle(h); else return FALSE;
    }
    return TRUE;
}
#endif
