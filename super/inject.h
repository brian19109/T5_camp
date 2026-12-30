// inject.h - 找遊戲、注入、卸載。視窗版（gui.cpp）和指令版（launcher.cpp）共用
#pragma once
#include "resolver.h"
#include <tlhelp32.h>
static bool IsGame(const wchar_t *n) { return !_wcsnicmp(n, L"cdogs-sdl", 9) && !wcsstr(n, L"editor"); }
static DWORD FindGame() {
    PROCESSENTRY32W e{}; e.dwSize = sizeof e; DWORD pid = 0; HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    for (BOOL ok = Process32FirstW(s, &e); ok; ok = Process32NextW(s, &e)) if (IsGame(e.szExeFile)) { pid = e.th32ProcessID; break; }
    CloseHandle(s); return pid;
}
static bool Loaded(DWORD pid) {
    MODULEENTRY32W m{}; m.dwSize = sizeof m; bool hit = false; HANDLE s = INVALID_HANDLE_VALUE;
    for (int i = 0; i < 5 && (s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid)) == INVALID_HANDLE_VALUE && GetLastError() == ERROR_BAD_LENGTH; ++i) Sleep(10);      // 微軟的文件說這個錯誤要重試
    if (s == INVALID_HANDLE_VALUE) return false;
    for (BOOL ok = Module32FirstW(s, &m); ok; ok = Module32NextW(s, &m)) hit |= !_wcsicmp(m.szModule, L"CampSuper.dll");
    CloseHandle(s); return hit;
}
static bool Alive(DWORD pid) { HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, pid); if (!p) return GetLastError() == ERROR_ACCESS_DENIED; const bool on = WaitForSingleObject(p, 0) == WAIT_TIMEOUT; CloseHandle(p); return on; }
struct WndQuery { DWORD pid; HWND wnd; };
static HWND GameWindow(DWORD pid) {
    WndQuery q{pid, nullptr};
    EnumWindows([](HWND w, LPARAM p) -> BOOL {
        auto q = (WndQuery *)p; DWORD pid; GetWindowThreadProcessId(w, &pid); char c[32]; GetClassNameA(w, c, sizeof c);
        if (pid == q->pid && !strcmp(c, "SDL_app") && IsWindowVisible(w)) { q->wnd = w; return FALSE; }
        return TRUE;
    }, (LPARAM)&q);
    return q.wnd;
}
// 等遊戲視窗出現。遊戲自己先關掉就回傳 false
static bool WaitWindow(DWORD pid) {
    HANDLE alive = OpenProcess(SYNCHRONIZE, FALSE, pid); bool ok = false;
    for (int i = 0; i < 600 && !(ok = GameWindow(pid) != nullptr); ++i) if (!alive) Sleep(100); else if (WaitForSingleObject(alive, 100) == WAIT_OBJECT_0) break;
    if (alive) CloseHandle(alive);
    return ok;
}
enum InjectResult { INJ_OK, INJ_OPEN, INJ_32BIT, INJ_WRITE, INJ_THREAD, INJ_GONE };
static InjectResult Inject(DWORD pid, const std::wstring &dll) {
    HANDLE p = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid); if (!p) return INJ_OPEN;
    BOOL wow = FALSE; IsWow64Process(p, &wow); if (wow) { CloseHandle(p); return INJ_32BIT; }
    const size_t n = (dll.size() + 1) * sizeof(wchar_t); void *mem = VirtualAllocEx(p, nullptr, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!mem || !WriteProcessMemory(p, mem, dll.c_str(), n, nullptr)) { CloseHandle(p); return INJ_WRITE; }
    HANDLE t = CreateRemoteThread(p, nullptr, 0, (LPTHREAD_START_ROUTINE)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"), mem, 0, nullptr); if (!t) { CloseHandle(p); return INJ_THREAD; }
    const bool finished = WaitForSingleObject(t, 10000) == WAIT_OBJECT_0; DWORD code = 1; if (finished) { GetExitCodeThread(t, &code); VirtualFreeEx(p, mem, 0, MEM_RELEASE); }
    CloseHandle(t); CloseHandle(p); if (!code) return INJ_THREAD;                                                   // LoadLibraryW 回傳 0：DLL 沒有載入，多半是被擋下來
    Sleep(500); return Loaded(pid) ? INJ_OK : INJ_GONE;                                             // 找不到需要的東西時，DLL 會自己卸載
}
static bool Eject(DWORD pid) {
    wchar_t ev[64]; swprintf(ev, 64, L"Local\\CampEngine_%lu_CampSuper", pid); HANDLE e = OpenEventW(EVENT_MODIFY_STATE, FALSE, ev); if (!e) return false;
    SetEvent(e); CloseHandle(e); for (int i = 0; i < 60 && Loaded(pid); ++i) Sleep(50);
    return !Loaded(pid);
}
static DWORD g_startError;
static DWORD StartGame(const std::wstring &path, const std::wstring &args, DWORD flags) {
    std::wstring cwd = path, cmd = L"\"" + path + L"\"" + args; cwd.erase(cwd.rfind(L'\\')); STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{};
    if (!CreateProcessW(path.c_str(), &cmd[0], nullptr, nullptr, FALSE, flags, nullptr, cwd.c_str(), &si, &pi)) { g_startError = GetLastError(); return 0; }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return pi.dwProcessId;
}
