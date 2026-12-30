// CampSuperCli.exe - 指令版，給測試腳本用。一般使用者用視窗版的 CampSuper.exe
//   CampSuperCli.exe                  遊戲沒開就先開（路徑記在 CampSuper.ini），等視窗出現後注入 CampSuper.dll
//   CampSuperCli.exe <遊戲 exe>       指定要開哪一個
//   CampSuperCli.exe --new <遊戲 exe> 不管有沒有遊戲在跑，都開新的
//   CampSuperCli.exe --eject          卸載工具，還原遊戲
#include "inject.h"
#include <cstdio>
static int Stop(const wchar_t *msg) { wprintf(L"[-] %ls\n", msg); return 1; }
int wmain(int argc, wchar_t **argv) {
    wchar_t self[MAX_PATH]; GetModuleFileNameW(nullptr, self, MAX_PATH); std::wstring dir = self; dir.erase(dir.rfind(L'\\') + 1);
    const std::wstring dll = dir + L"CampSuper.dll", ini = dir + L"CampSuper.ini"; DWORD pid = FindGame();
    if (argc > 2 && !wcscmp(argv[1], L"--new")) { pid = 0; --argc; ++argv; }
    if (argc > 1 && !wcscmp(argv[1], L"--eject")) {
        if (!pid || !Loaded(pid)) return Stop(L"CampSuper is not loaded in a running game");
        if (!Eject(pid)) return Stop(L"still loaded");
        wprintf(L"[+] unloaded, game restored\n"); return 0;
    }
    if (GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES) return Stop(L"CampSuper.dll must be next to CampSuperCli.exe");
    if (!pid) {
        wchar_t path[MAX_PATH] = L""; if (argc > 1) GetFullPathNameW(argv[1], MAX_PATH, path, nullptr); else GetPrivateProfileStringW(L"game", L"path", L"", path, MAX_PATH, ini.c_str());
        if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return Stop(L"give the path of the C-Dogs SDL executable");
        Image img; if (!img.load(path)) return Stop(L"only 64-bit C-Dogs SDL is supported");                    // 先離線確認能用，再啟動遊戲
        Game g; g.resolve(img); wprintf(L"[+] %ls\n[+] %d/%d symbols located\n", wcsrchr(path, L'\\') + 1, g.found(), (int)g.report.size());
        WritePrivateProfileStringW(L"game", L"path", path, ini.c_str());
        std::wstring args; for (int i = 2; i < argc; ++i) args += L" " + std::wstring(argv[i]);
        if (!(pid = StartGame(path, args, CREATE_NEW_CONSOLE))) return Stop(L"cannot start the game");
        wprintf(L"[+] game started, waiting for its window\n");
    }
    if (!WaitWindow(pid)) return Stop(L"the game window did not appear (it closed on its own, nothing was injected yet)");
    if (Loaded(pid)) { wprintf(L"[=] already loaded\n"); return 0; }
    static const wchar_t *why[] = {L"", L"cannot open the game process", L"this is the 32-bit build, only 64-bit is supported", L"cannot write to the game process", L"cannot create the remote thread", L"the tool unloaded itself, see CampSuper.log"};
    if (int r = Inject(pid, dll)) return Stop(why[r]);
    wprintf(L"[+] ready, PID %lu. Press F1-F9 / F12 in the game, hold R to rewind.\n", pid); return 0;
}
