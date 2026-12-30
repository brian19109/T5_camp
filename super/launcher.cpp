// CampSuper.exe - 一鍵啟動：遊戲沒開就先開，等視窗出現後注入 CampSuper.dll
//   雙擊                          自動完成。第一次會請你選遊戲執行檔，之後記在 CampSuper.ini
//   CampSuper.exe <遊戲 exe>      指定要開哪一個（把遊戲 exe 拖到圖示上也可以）
//   CampSuper.exe --eject         卸載工具，還原遊戲
#include "resolver.h"
#include <commdlg.h>
#include <cstdio>
#include <tlhelp32.h>
static std::wstring g_dir;
static int Stop(const wchar_t *msg) { wprintf(L"[-] %ls\n", msg); if (GetConsoleProcessList(new DWORD[1], 1) == 1) { wprintf(L"Press Enter to close."); getwchar(); } return 1; }   // 雙擊開啟時才停下來等
static bool IsGame(const wchar_t *n) { return !_wcsnicmp(n, L"cdogs-sdl", 9) && !wcsstr(n, L"editor"); }
static DWORD FindGame() {
    PROCESSENTRY32W e{}; e.dwSize = sizeof e; DWORD pid = 0; HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    for (BOOL ok = Process32FirstW(s, &e); ok; ok = Process32NextW(s, &e)) if (IsGame(e.szExeFile)) { pid = e.th32ProcessID; break; }
    CloseHandle(s); return pid;
}
static bool Loaded(DWORD pid) {
    MODULEENTRY32W m{}; m.dwSize = sizeof m; bool hit = false; HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid); if (s == INVALID_HANDLE_VALUE) return false;
    for (BOOL ok = Module32FirstW(s, &m); ok; ok = Module32NextW(s, &m)) hit |= !_wcsicmp(m.szModule, L"CampSuper.dll");
    CloseHandle(s); return hit;
}
static BOOL CALLBACK HasWindow(HWND w, LPARAM p) {
    auto a = (DWORD *)p; DWORD pid; GetWindowThreadProcessId(w, &pid); char c[32]; GetClassNameA(w, c, sizeof c);
    if (pid == a[0] && !strcmp(c, "SDL_app") && IsWindowVisible(w)) { a[1] = 1; return FALSE; }
    return TRUE;
}
int wmain(int argc, wchar_t **argv) {
    wchar_t self[MAX_PATH]; GetModuleFileNameW(nullptr, self, MAX_PATH); g_dir = self; g_dir.erase(g_dir.rfind(L'\\') + 1);
    const std::wstring dll = g_dir + L"CampSuper.dll", ini = g_dir + L"CampSuper.ini"; DWORD pid = FindGame();
    if (argc > 2 && !wcscmp(argv[1], L"--new")) { pid = 0; --argc; ++argv; }                                    // 測試用：不管有沒有遊戲在跑，都開新的
    if (argc > 1 && !wcscmp(argv[1], L"--eject")) {
        if (!pid || !Loaded(pid)) return Stop(L"CampSuper is not loaded in a running game");
        wchar_t ev[64]; swprintf(ev, 64, L"Local\\CampEngine_%lu_CampSuper", pid); HANDLE e = OpenEventW(EVENT_MODIFY_STATE, FALSE, ev); if (!e) return Stop(L"cannot signal the tool");
        SetEvent(e); CloseHandle(e); for (int i = 0; i < 60 && Loaded(pid); ++i) Sleep(50);
        if (Loaded(pid)) return Stop(L"still loaded");
        wprintf(L"[+] unloaded, game restored\n"); return 0;
    }
    if (GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES) return Stop(L"CampSuper.dll must be next to CampSuper.exe");
    if (!pid) {
        wchar_t path[MAX_PATH] = L""; if (argc > 1) GetFullPathNameW(argv[1], MAX_PATH, path, nullptr); else GetPrivateProfileStringW(L"game", L"path", L"", path, MAX_PATH, ini.c_str());
        if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
            OPENFILENAMEW o{}; o.lStructSize = sizeof o; o.lpstrFilter = L"C-Dogs SDL (cdogs-sdl*.exe)\0cdogs-sdl*.exe\0"; o.lpstrFile = path; path[0] = 0; o.nMaxFile = MAX_PATH; o.lpstrTitle = L"Select the C-Dogs SDL executable"; o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
            if (!GetOpenFileNameW(&o)) return Stop(L"no game selected");
        }
        Image img; if (!img.load(path)) return Stop(L"only 64-bit C-Dogs SDL is supported");                    // 先離線確認能用，再啟動遊戲
        Game g; g.resolve(img); wprintf(L"[+] %ls\n[+] %d/%d symbols located\n", wcsrchr(path, L'\\') + 1, g.found(), (int)g.report.size());
        WritePrivateProfileStringW(L"game", L"path", path, ini.c_str());
        std::wstring cwd = path; cwd.erase(cwd.rfind(L'\\')); STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{};
        std::wstring cmd = L"\"" + std::wstring(path) + L"\""; for (int i = 2; i < argc; ++i) cmd += L" " + std::wstring(argv[i]);
        if (!CreateProcessW(path, &cmd[0], nullptr, nullptr, FALSE, CREATE_NEW_CONSOLE, nullptr, cwd.c_str(), &si, &pi)) return Stop(L"cannot start the game");
        pid = pi.dwProcessId; CloseHandle(pi.hThread); CloseHandle(pi.hProcess); wprintf(L"[+] game started, waiting for its window\n");
    }
    DWORD a[2] = {pid, 0}; HANDLE alive = OpenProcess(SYNCHRONIZE, FALSE, pid);
    for (int i = 0; i < 300 && !a[1]; ++i) { EnumWindows(HasWindow, (LPARAM)a); if (!a[1] && alive && WaitForSingleObject(alive, 100) == WAIT_OBJECT_0) return Stop(L"the game closed before showing a window (it failed on its own, nothing was injected yet)"); }
    if (alive) CloseHandle(alive);
    if (!a[1]) return Stop(L"the game window did not appear");
    if (Loaded(pid)) { wprintf(L"[=] already loaded\n"); return 0; }
    HANDLE p = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid); if (!p) return Stop(L"cannot open the game process");
    BOOL wow = FALSE; IsWow64Process(p, &wow); if (wow) return Stop(L"this is the 32-bit build, only 64-bit is supported");
    const size_t n = (dll.size() + 1) * sizeof(wchar_t); void *mem = VirtualAllocEx(p, nullptr, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); if (!mem || !WriteProcessMemory(p, mem, dll.c_str(), n, nullptr)) return Stop(L"cannot write to the game process");
    HANDLE t = CreateRemoteThread(p, nullptr, 0, (LPTHREAD_START_ROUTINE)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"), mem, 0, nullptr); if (!t) return Stop(L"cannot create the remote thread");
    const bool finished = WaitForSingleObject(t, 10000) == WAIT_OBJECT_0; CloseHandle(t); if (finished) VirtualFreeEx(p, mem, 0, MEM_RELEASE); CloseHandle(p); Sleep(500);
    if (!Loaded(pid)) return Stop(L"the tool unloaded itself, see CampSuper.log");
    wprintf(L"[+] ready, PID %lu. Press F1-F9 / F12 in the game, hold R to rewind.\n", pid); return 0;
}
