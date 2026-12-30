// CampSuper.exe - 視窗版，給一般使用者用。雙擊打開，按「開始」就會找遊戲、開遊戲、注入，之後每個功能都有按鈕
// DLL 包在這個 exe 裡面，要用的時候才寫出來，所以只需要一個檔案
#include "inject.h"
#include <commdlg.h>
#include <shlobj.h>
#include <windowsx.h>
#include <functional>
#include <thread>

static HWND g_main, g_path, g_start, g_status, g_btn[10]; static HFONT g_font, g_big; static int g_dpi = 96;
static std::wstring g_dir, g_ini, g_game; static DWORD g_pid; static bool g_busy; static uint64_t g_state;
enum { ID_START = 100, ID_PICK, ID_F1 = 200, ID_ALL = 209, WM_STATUS = WM_APP + 1, WM_DONE };
static int S(int v) { return MulDiv(v, g_dpi, 96); }
enum : uint64_t { ST_VALID = 1ull << 63, ST_PAUSED = 1ull << 62, ST_HASMENU = 1ull << 61 };                                                  // 和 super.cpp 的 ShowState 對應
static void Say(const std::wstring &s) { PostMessageW(g_main, WM_STATUS, 0, (LPARAM) new std::wstring(s)); }

// ---- 找遊戲 ----
static bool Usable(const std::wstring &p) { Image i; if (!i.load(p.c_str())) return false; Game g; g.resolve(i); return g.has("Update") && g.has("Players") && g.has("Hud"); }
// 一層一層往下找，淺的先看，才不會被某個很大的資料夾卡住
static bool Search(const std::wstring &root, int depth, ULONGLONG until, std::wstring &out) {
  std::vector<std::wstring> level{root};
  for (int d = 0; d <= depth && !level.empty(); ++d) {
   std::vector<std::wstring> sub;
   for (auto &dir : level) {
    if (GetTickCount64() > until) return false;
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) continue;
    bool hit = false;
    do {
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (f.cFileName[0] != L'.' && !(f.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_HIDDEN))) sub.push_back(dir + L"\\" + f.cFileName); }
        else if (const wchar_t *x = wcsrchr(f.cFileName, L'.'); x && !_wcsicmp(x, L".exe") && IsGame(f.cFileName) && Usable(dir + L"\\" + f.cFileName)) { out = dir + L"\\" + f.cFileName; hit = true; }
    } while (!hit && FindNextFileW(h, &f));
    FindClose(h); if (hit) return true;
   }
   level.swap(sub);
  }
  return false;
}
static void Remember(const std::wstring &p) {                                                            // 先寫好 UTF-16 的開頭，路徑裡有別國文字才不會變成問號
    HANDLE f = CreateFileW(g_ini.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) { const wchar_t bom = 0xFEFF; DWORD w; WriteFile(f, &bom, 2, &w, nullptr); CloseHandle(f); }
    WritePrivateProfileStringW(L"game", L"path", p.c_str(), g_ini.c_str());
}
static std::wstring AutoFind() {
    wchar_t p[MAX_PATH] = L""; GetPrivateProfileStringW(L"game", L"path", L"", p, MAX_PATH, g_ini.c_str());
    if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES && Usable(p)) return p;                        // 上次用過的
    std::vector<std::wstring> dirs{g_dir.substr(0, g_dir.size() - 1)};                                  // 放在遊戲旁邊、桌面、下載、Program Files 都找得到
    for (const KNOWNFOLDERID *id : {&FOLDERID_Desktop, &FOLDERID_Downloads, &FOLDERID_ProgramFiles, &FOLDERID_ProgramFilesX86}) { PWSTR s = nullptr; if (SUCCEEDED(SHGetKnownFolderPath(*id, 0, nullptr, &s))) dirs.push_back(s); CoTaskMemFree(s); }
    std::wstring out; for (auto &d : dirs) if (Search(d, 4, GetTickCount64() + 2500, out)) return out;
    return L"";
}
static bool Pick() {
    wchar_t p[MAX_PATH] = L""; OPENFILENAMEW o{}; o.lStructSize = sizeof o; o.hwndOwner = g_main; o.lpstrFilter = L"C-Dogs SDL (cdogs-sdl*.exe)\0cdogs-sdl*.exe\0"; o.lpstrFile = p; o.nMaxFile = MAX_PATH;
    o.lpstrTitle = L"請選擇遊戲的執行檔（cdogs-sdl 開頭的 .exe）"; o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&o)) return false;
    if (!Usable(p)) { MessageBoxW(g_main, L"這個檔案不能用。\n\n只支援 64-bit 的 C-Dogs SDL，2.0.0 到 2.3.2 都可以。", L"CampSuper", MB_ICONINFORMATION); return false; }
    g_game = p; Remember(p); return true;
}

// ---- 把包在 exe 裡的 DLL 寫出來 ----
static bool SameFile(const std::wstring &p, const void *d, DWORD n) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (f == INVALID_HANDLE_VALUE) return false;
    std::vector<uint8_t> b(n + 1); DWORD got = 0; const BOOL ok = ReadFile(f, b.data(), n + 1, &got, nullptr); CloseHandle(f); return ok && got == n && !memcmp(b.data(), d, n);
}
static std::wstring UnpackDll() {
    HRSRC r = FindResourceW(nullptr, L"TOOL", (LPCWSTR)RT_RCDATA); if (!r) return L"";
    const void *d = LockResource(LoadResource(nullptr, r)); const DWORD n = SizeofResource(nullptr, r); wchar_t t[MAX_PATH]; GetTempPathW(MAX_PATH, t);
    for (std::wstring dir : {g_dir, std::wstring(t) + L"CampSuper\\"}) {                                 // 自己的資料夾不能寫的話，改放暫存資料夾
        CreateDirectoryW(dir.c_str(), nullptr); const std::wstring p = dir + L"CampSuper.dll"; if (SameFile(p, d, n)) return p;
        HANDLE f = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (f == INVALID_HANDLE_VALUE) continue;
        DWORD w = 0; const BOOL ok = WriteFile(f, d, n, &w, nullptr); CloseHandle(f); if (ok && w == n) return p;
    }
    return L"";
}

// ---- 開始和卸載，在另一條 thread 上做，視窗才不會卡住 ----
static void Run() {
    DWORD pid = FindGame();
    if (!pid) {
        if (!g_game.empty() && GetFileAttributesW(g_game.c_str()) == INVALID_FILE_ATTRIBUTES) g_game.clear();               // 上次的遊戲已經搬走了
        if (g_game.empty()) { Say(L"正在找遊戲…"); g_game = AutoFind(); if (!g_game.empty()) Remember(g_game); }
        if (g_game.empty()) { PostMessageW(g_main, WM_DONE, 1, 0); return; }
        Say(L"正在打開遊戲…"); pid = StartGame(g_game, L"", CREATE_NO_WINDOW); if (!pid) { Say(g_startError == ERROR_ELEVATION_REQUIRED ? L"這個遊戲設定成要用系統管理員身分執行，這個工具也要用系統管理員身分打開。" : L"遊戲打不開。請先確認直接點兩下遊戲能不能玩。"); PostMessageW(g_main, WM_DONE, 0, 0); return; }
    }
    if (!WaitWindow(pid)) { Say(Alive(pid) ? L"等不到遊戲的畫面，請等遊戲完全打開之後再按一次「開始」。" : L"遊戲自己關掉了，還沒有套用任何東西。請先確認直接點兩下遊戲能不能玩。"); PostMessageW(g_main, WM_DONE, 0, 0); return; }
    if (!Loaded(pid)) {
        Say(L"正在這台電腦上找遊戲資料的位置…"); const std::wstring dll = UnpackDll();
        static const wchar_t *why[] = {L"", L"沒有權限存取遊戲。如果遊戲是用系統管理員身分開的，這個工具也要用同樣的方式開。", L"這是 32-bit 的遊戲，只支援 64-bit 版。", L"沒辦法寫入遊戲，可能被防毒軟體擋住了。",
                                       L"套用失敗，可能被防毒軟體擋住了。", L"這個版本找不到需要的位置，工具已經自己退出，遊戲沒有被改到。"};
        if (dll.empty()) { Say(L"沒辦法把工具寫到硬碟，請把 CampSuper.exe 換到別的資料夾再試。"); PostMessageW(g_main, WM_DONE, 0, 0); return; }
        if (int r = Inject(pid, dll)) { Say(why[r]); PostMessageW(g_main, WM_DONE, 0, 0); return; }
    }
    bool ready = false; for (int i = 0; i < 150 && !ready && Loaded(pid); ++i) { const HWND w = GameWindow(pid); ready = w && GetPropW(w, L"CampSuperState"); if (!ready) Sleep(100); }      // 等 DLL 真的裝好
    if (!ready) { Say(L"這個版本找不到需要的位置，工具已經自己退出，遊戲沒有被改到。"); PostMessageW(g_main, WM_DONE, 0, 0); return; }
    g_pid = pid; Say(L"完成！進到關卡裡面，按下面的按鈕，或直接在遊戲裡按鍵盤。"); PostMessageW(g_main, WM_DONE, 0, 0);
}
static uint64_t ReadState() { const HWND w = g_pid ? GameWindow(g_pid) : nullptr; return w ? (uint64_t)GetPropW(w, L"CampSuperState") : 0; }
// 按這個視窗會讓遊戲失去焦點而暫停，所以送完按鍵之後切回遊戲，暫停選單還開著的話就幫忙關掉。
// 用 Esc 不用 Enter：Enter 會執行目前選到的那一項，滑鼠經過就可能選到 Quit。2.0.0 沒有這個選單，Esc 會直接離開關卡，所以不送
static void Press(UINT vk) {
    const HWND w = GameWindow(g_pid); if (!w) return;
    const LPARAM lp = 1 | (LPARAM)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC) << 16; PostMessageW(w, WM_KEYDOWN, vk, lp); PostMessageW(w, WM_KEYUP, vk, lp | 0xC0000000);
    if (IsIconic(w)) ShowWindowAsync(w, SW_RESTORE);
    SetForegroundWindow(w);
    std::thread([w] {
        for (int i = 0; i < 2; ++i) {
            Sleep(250); const uint64_t a = ReadState(); Sleep(150); const uint64_t b = ReadState();
            if (b && !(b & ST_HASMENU)) { if ((a >> 18 & 0xFFFFF) != (b >> 18 & 0xFFFFF) && (a >> 38 & 0xFFFFF) == (b >> 38 & 0xFFFFF)) Say(L"遊戲暫停中，回到遊戲按 X 就會繼續。"); return; }
            if (GetForegroundWindow() != w || !(b & ST_PAUSED) || (a >> 18 & 0xFFFFF) == (b >> 18 & 0xFFFFF)) return;            // 選單沒開，或畫面根本沒在畫
            const LPARAM e = 1 | (LPARAM)MapVirtualKeyW(VK_ESCAPE, MAPVK_VK_TO_VSC) << 16; PostMessageW(w, WM_KEYDOWN, VK_ESCAPE, e); Sleep(60); PostMessageW(w, WM_KEYUP, VK_ESCAPE, e | 0xC0000000);
        }
    }).detach();
}

// ---- 視窗 ----
static HWND Ctl(const wchar_t *cls, const wchar_t *text, DWORD style, int x, int y, int w, int h, int id, HFONT f) {
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h), g_main, (HMENU)(INT_PTR)id, nullptr, nullptr); SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE); return c;
}
// 只顯示檔名和遊戲資料夾的名稱。完整路徑太長，也會把使用者名稱露出來
static std::wstring ShortName(const std::wstring &p) {
    std::vector<std::wstring> v; for (size_t a = 0, b; a <= p.size(); a = b + 1) { b = std::min(p.find(L'\\', a), p.size()); v.push_back(p.substr(a, b - a)); }
    const size_t n = v.size(); std::wstring dir = n > 2 && !_wcsicmp(v[n - 2].c_str(), L"bin") ? v[n - 3] : n > 1 ? v[n - 2] : L"";
    return v[n - 1] + (dir.empty() ? L"" : L"（" + dir + L"）");
}
// 內容一樣就不重設，不然每次更新都會閃一下
static void SetText(HWND c, const std::wstring &t) { wchar_t b[512]; GetWindowTextW(c, b, 512); if (t != b) SetWindowTextW(c, t.c_str()); }
static void Refresh() {
    if (g_pid && !g_busy && !Loaded(g_pid)) { SetWindowTextW(g_status, Alive(g_pid) ? L"工具已經從遊戲裡卸載了。要再用就按「開始」。" : L"遊戲已經關閉。要再玩就按「開始」。"); g_pid = 0; }
    g_state = ReadState(); const bool ready = g_pid && g_state;
    SetText(g_start, g_busy ? L"請稍等…" : g_pid ? L"卸載，把遊戲還原" : L"開始"); if ((bool)IsWindowEnabled(g_start) == g_busy) EnableWindow(g_start, !g_busy);
    SetText(g_path, g_game.empty() ? L"遊戲：按「開始」會自動尋找" : L"遊戲：" + ShortName(g_game));
    for (int i = 0; i < 10; ++i) {
        const bool all = i == 9, ok = ready && (all || (g_state >> (i + 9) & 1)), on = ready && (all ? (g_state & 0x1FF) == (g_state >> 9 & 0x1FF) : (g_state >> i & 1));
        if ((bool)IsWindowEnabled(g_btn[i]) != ok) EnableWindow(g_btn[i], ok);
        if ((SendMessageW(g_btn[i], BM_GETCHECK, 0, 0) == BST_CHECKED) != on) SendMessageW(g_btn[i], BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
    }
}
static void Start() { g_busy = true; Refresh(); std::thread(Run).detach(); }
static void Stop() {                                                                                     // 也放到另一條 thread。結束後再等一下才能按，不然連按兩下會變成卸載完又套用
    const DWORD pid = g_pid; g_busy = true; Refresh(); SetWindowTextW(g_status, L"正在卸載…");
    std::thread([pid] { const bool ok = Eject(pid); if (ok) g_pid = 0; Say(ok ? L"已經卸載，遊戲恢復原狀，可以繼續玩。" : L"卸載失敗，請直接關掉遊戲。"); Sleep(500); PostMessageW(g_main, WM_DONE, 0, 0); }).detach();
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_COMMAND: {
        const int id = LOWORD(w);
        if (id == ID_START && !g_busy) { if (g_pid) Stop(); else Start(); }
        if (id == ID_PICK && !g_busy && Pick()) Refresh();
        if (id >= ID_F1 && id <= ID_ALL && g_pid && !g_busy) {
            static int last; static ULONGLONG at; const ULONGLONG now = GetTickCount64(); if (id == last && now - at < GetDoubleClickTime()) return 0;      // 習慣連按兩下的話，不要打開又關掉
            last = id; at = now; Press(id == ID_ALL ? VK_F12 : VK_F1 + (id - ID_F1));
        }
        return 0;
    }
    case WM_STATUS: { auto s = (std::wstring *)l; SetWindowTextW(g_status, s->c_str()); delete s; return 0; }
    case WM_DONE:
        g_busy = false;
        if (w == 1) { SetWindowTextW(g_status, L"找不到遊戲，請自己選一次，之後會記住。"); if (Pick()) { Start(); return 0; } }
        Refresh(); return 0;
    case WM_TIMER: if (!g_busy) Refresh(); return 0;
    case WM_CTLCOLORSTATIC: SetBkMode((HDC)w, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_DESTROY: PostQuitMessage(0); return 0;                                                       // 關掉這個視窗不影響遊戲，功能會留著
    }
    return DefWindowProcW(h, m, w, l);
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int show) {
    CreateMutexW(nullptr, FALSE, L"Local\\CampSuperGui");                                             // 已經開著就叫出原本那個，不開第二個
    if (GetLastError() == ERROR_ALREADY_EXISTS) if (const HWND o = FindWindowW(L"CampSuperGui", nullptr)) { ShowWindow(o, SW_RESTORE); SetForegroundWindow(o); return 0; }
    wchar_t self[MAX_PATH]; GetModuleFileNameW(nullptr, self, MAX_PATH); g_dir = self; g_dir.erase(g_dir.rfind(L'\\') + 1); g_ini = g_dir + L"CampSuper.ini";
    HDC dc = GetDC(nullptr); g_dpi = GetDeviceCaps(dc, LOGPIXELSX); ReleaseDC(nullptr, dc);
    g_font = CreateFontW(-S(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft JhengHei UI"); g_big = CreateFontW(-S(20), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft JhengHei UI");
    WNDCLASSW c{}; c.lpfnWndProc = Proc; c.hInstance = inst; c.hCursor = LoadCursor(nullptr, IDC_ARROW); c.hbrBackground = GetSysColorBrush(COLOR_WINDOW); c.lpszClassName = L"CampSuperGui"; c.hIcon = LoadIcon(nullptr, IDI_APPLICATION); RegisterClassW(&c);
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX; RECT r{0, 0, S(520), S(566)}; AdjustWindowRect(&r, style, FALSE);
    g_main = CreateWindowExW(0, c.lpszClassName, L"CampSuper － C-Dogs SDL 一鍵外掛", style, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, nullptr, nullptr, inst, nullptr);
    g_path = Ctl(L"STATIC", L"", SS_ENDELLIPSIS | SS_CENTERIMAGE, 20, 16, 380, 32, 0, g_font); Ctl(L"BUTTON", L"換一個…", WS_TABSTOP, 408, 16, 92, 32, ID_PICK, g_font);
    g_start = Ctl(L"BUTTON", L"開始", WS_TABSTOP | BS_DEFPUSHBUTTON, 20, 58, 480, 58, ID_START, g_big);
    g_status = Ctl(L"STATIC", L"按「開始」就好，會自動打開遊戲並套用。", 0, 20, 126, 480, 44, 0, g_font);
    static const wchar_t *names[10] = {L"F1　命數變 99", L"F2　時間停在 100:00", L"F3　怪物打不痛", L"F4　子彈不會少", L"F5　衝刺不用等", L"F6　子彈會追敵人", L"F7　敵人變慢", L"F8　自動破關", L"F9　看穿牆壁", L"F12　全部打開或關掉"};
    for (int i = 0; i < 10; ++i) g_btn[i] = Ctl(L"BUTTON", names[i], WS_TABSTOP | BS_CHECKBOX | BS_PUSHLIKE | WS_DISABLED, i % 2 ? 264 : 20, 178 + i / 2 * 54, 236, 46, ID_F1 + i, g_font);
    Ctl(L"STATIC", L"按住 R　時間倒流，最多 10 秒（要在遊戲裡按）\nHome　隱藏遊戲裡的選單\n\n按鈕亮起來就是開著。只改執行中的記憶體，不會動到遊戲檔案，關掉遊戲就恢復原狀。只給單機玩，不要用在連線對戰。", 0, 20, 456, 480, 104, 0, g_font);
    wchar_t p[MAX_PATH] = L""; GetPrivateProfileStringW(L"game", L"path", L"", p, MAX_PATH, g_ini.c_str()); if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) g_game = p;
    if (const DWORD pid = FindGame(); pid && Loaded(pid)) { g_pid = pid; SetWindowTextW(g_status, L"工具已經在遊戲裡面了，直接按下面的按鈕。"); }
    Refresh(); ShowWindow(g_main, show); SetTimer(g_main, 1, 400, nullptr);
    MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) if (!IsDialogMessageW(g_main, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
