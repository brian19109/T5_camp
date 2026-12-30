// guard.cpp - 單機遊戲的 user mode 防護原型（藍隊）
// 正式做法是直接編進遊戲。題目不能改遊戲檔案，所以這裡做成 DLL，在遊戲開好之後先載入，當作遊戲自己的模組。
// 要開哪幾層寫在同資料夾的 guard.cfg，用空白隔開：dacl cig acg watch
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <psapi.h>
#include <sddl.h>
#include <tlhelp32.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

static HMODULE g_self; static HWND g_wnd; static bool g_watching, g_tainted; static std::wstring g_dir;
static void Log(const char *fmt, ...) {
    char m[600], l[700]; va_list a; va_start(a, fmt); vsnprintf(m, sizeof m, fmt, a); va_end(a); SYSTEMTIME t; GetLocalTime(&t);
    const int n = snprintf(l, sizeof l, "%02d:%02d:%02d.%03d %s\r\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, m); DWORD w;
    HANDLE f = CreateFileW((g_dir + L"guard.log").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) { WriteFile(f, l, n, &w, nullptr); CloseHandle(f); }
}
// 發現異常時不關遊戲，只把這一局標成「已修改」。單機玩家改的是自己的遊戲，正式版可以拿這個旗標決定要不要記成績、解成就
static void Alert(const std::string &what) {
    static std::set<std::string> seen; if (!seen.insert(what).second) return;
    Log("[ALERT] %s", what.c_str());
    g_tainted = true;                                                        // 標題由主迴圈去改，這裡可能在 loader lock 裡，不能等別的執行緒
}

// ---- 第一層：不讓別的程式拿到能寫入的 handle ----
// 拒絕建立執行緒、改記憶體、複製 handle、暫停。OW（OWNER RIGHTS）那條是為了不讓同一個使用者把權限改回來
static bool ProtectHandle() {
    PSECURITY_DESCRIPTOR sd;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;GA;;;SY)(D;;0xC0A6A;;;WD)(A;;0x20000;;;OW)(A;;0x121411;;;WD)", SDDL_REVISION_1, &sd, nullptr)) return false;
    const bool ok = SetKernelObjectSecurity(GetCurrentProcess(), DACL_SECURITY_INFORMATION, sd); LocalFree(sd); return ok;
}
// ---- 第二層：CIG，從現在起只准載入微軟簽章的 DLL。遊戲自己的 DLL 已經在裡面了，不受影響 ----
static bool EnableCig() { PROCESS_MITIGATION_BINARY_SIGNATURE_POLICY p{}; p.MicrosoftSignedOnly = 1; return SetProcessMitigationPolicy(ProcessSignaturePolicy, &p, sizeof p); }
// ---- 第三層：ACG，這個程序不能再產生或修改可執行的記憶體 ----
static bool EnableAcg() { PROCESS_MITIGATION_DYNAMIC_CODE_POLICY p{}; p.ProhibitDynamicCode = 1; return SetProcessMitigationPolicy(ProcessDynamicCodePolicy, &p, sizeof p); }

// ---- 第四層：偵測 ----
static std::string Narrow(const wchar_t *w) { char b[600]; WideCharToMultiByte(CP_UTF8, 0, w, -1, b, sizeof b, nullptr, nullptr); return b; }
static std::vector<HMODULE> Modules() { std::vector<HMODULE> m(1024); DWORD n = 0; EnumProcessModules(GetCurrentProcess(), m.data(), (DWORD)(m.size() * sizeof(HMODULE)), &n); m.resize(n / sizeof(HMODULE)); return m; }
static uint8_t *g_text; static std::vector<uint8_t> g_disk;
static void LoadBaseline() {                                                 // 基準從磁碟讀，不是從記憶體，所以比防護更早進來的修改也看得到
    auto base = (uint8_t *)GetModuleHandleW(nullptr); auto nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew); auto s = IMAGE_FIRST_SECTION(nt);
    g_text = base + s->VirtualAddress; g_disk.resize(s->Misc.VirtualSize < s->SizeOfRawData ? s->Misc.VirtualSize : s->SizeOfRawData);
    wchar_t p[MAX_PATH]; GetModuleFileNameW(nullptr, p, MAX_PATH); HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); DWORD n = 0;
    SetFilePointer(f, s->PointerToRawData, nullptr, FILE_BEGIN); ReadFile(f, g_disk.data(), (DWORD)g_disk.size(), &n, nullptr); CloseHandle(f);
}
static void CheckCode() {
    size_t n = 0, first = 0; for (size_t i = 0; i < g_disk.size(); ++i) if (g_text[i] != g_disk[i]) { if (!n++) first = i; }
    if (n) { char b[120]; snprintf(b, sizeof b, "code modified: %zu bytes, first at RVA 0x%llX", n, (unsigned long long)(g_text + first - (uint8_t *)GetModuleHandleW(nullptr))); Alert(b); }
}
static void CheckModules() {
    static std::set<std::wstring> known; static bool init; wchar_t win[MAX_PATH]; const UINT wl = GetWindowsDirectoryW(win, MAX_PATH);
    std::set<std::wstring> now;                                              // 用路徑比對，不用位址：卸載後再載入的 DLL 常常落在同一個位址
    for (HMODULE m : Modules()) { wchar_t p[MAX_PATH] = L"?"; GetModuleFileNameW(m, p, MAX_PATH); now.insert(p); }
    if (init) for (auto &p : now) if (!known.count(p)) { if (_wcsnicmp(p.c_str(), win, wl)) Alert("unknown module loaded: " + Narrow(p.c_str())); else Log("[info] system module loaded later: %s", Narrow(p.c_str()).c_str()); }
    known = now; init = true;
}
static void CheckThreads() {                                                 // 硬體斷點不會改到任何 byte，只能從每條執行緒的 debug register 看
    THREADENTRY32 e{}; e.dwSize = sizeof e; HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    for (BOOL ok = Thread32First(s, &e); ok; ok = Thread32Next(s, &e)) {
        if (e.th32OwnerProcessID != GetCurrentProcessId() || e.th32ThreadID == GetCurrentThreadId()) continue;
        HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, e.th32ThreadID); if (!h) continue;
        alignas(16) CONTEXT c{}; c.ContextFlags = CONTEXT_DEBUG_REGISTERS; SuspendThread(h); const BOOL got = GetThreadContext(h, &c); ResumeThread(h); CloseHandle(h);
        if (got && (c.Dr7 & 0xFF)) { char b[120]; snprintf(b, sizeof b, "hardware breakpoint set: DR0=0x%llX DR7=0x%llX", c.Dr0, c.Dr7); Alert(b); }
    }
    CloseHandle(s);
}
static void CheckWindow() {
    const auto p = g_wnd ? (LPCWSTR)GetWindowLongPtrW(g_wnd, GWLP_WNDPROC) : nullptr; if (!p) return;       // 遊戲關閉時視窗會先消失，不是被換掉
    HMODULE m = nullptr; wchar_t n[MAX_PATH] = L"";
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, p, &m)) GetModuleFileNameW(m, n, MAX_PATH);
    static std::wstring first = n; if (first != n) Alert("window procedure replaced by: " + (*n ? Narrow(n) : std::string("memory outside any module")));
}
// 規則檢查：不管用什麼方法改，數值不合理就是不合理。遊戲自己當然知道變數在哪，這裡用題目執行檔的位址
static void CheckRules() {
    auto base = (uint8_t *)GetModuleHandleW(nullptr); auto nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew); if (nt->FileHeader.TimeDateStamp != 0x68A95B52) return;
    static int lastTime = -1, lastLives, lastUid = -1; static ULONGLONG at; const ULONGLONG now = GetTickCount64(); char b[120];
    const int t = *(int *)(base + 0x144E70); auto p = *(int **)(base + 0x1451C0); const int count = *(int *)(base + 0x1451D0), uid = count > 0 && p ? p[0] : -1, lives = count > 0 && p ? p[0xE8 / 4] : 0;
    if (lastTime >= 0 && t - lastTime > (int)((now - at) * 70 / 1000) + 70) { snprintf(b, sizeof b, "mission time jumped: %d -> %d in %llu ms", lastTime, t, now - at); Alert(b); }
    if (uid >= 0 && lastUid >= 0 && lives > lastLives + 1) { snprintf(b, sizeof b, "lives jumped: %d -> %d", lastLives, lives); Alert(b); }
    lastTime = t; lastLives = lives; lastUid = uid; at = now;
}
static BOOL CALLBACK FindWnd(HWND w, LPARAM) { DWORD p; GetWindowThreadProcessId(w, &p); char c[32]; GetClassNameA(w, c, sizeof c); if (p == GetCurrentProcessId() && !strcmp(c, "SDL_app")) { g_wnd = w; return FALSE; } return TRUE; }

static DWORD WINAPI Main(LPVOID) {
    char cfg[128] = ""; HANDLE f = CreateFileW((g_dir + L"guard.cfg").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); DWORD n = 0; if (f != INVALID_HANDLE_VALUE) { ReadFile(f, cfg, sizeof cfg - 1, &n, nullptr); CloseHandle(f); }
    EnumWindows(FindWnd, 0); Log("guard started: %s", cfg);
    if (strstr(cfg, "watch")) { LoadBaseline(); CheckModules(); CheckWindow(); g_watching = true; }
    if (strstr(cfg, "dacl")) Log("dacl %s", ProtectHandle() ? "on" : "FAILED");
    if (strstr(cfg, "cig")) Log("cig %s", EnableCig() ? "on" : "FAILED");
    if (strstr(cfg, "acg")) Log("acg %s", EnableAcg() ? "on" : "FAILED");
    for (int i = 0; g_watching; ++i) {
        static HWND marked; if (!IsWindow(g_wnd)) { g_wnd = nullptr; EnumWindows(FindWnd, 0); }                              // 切換全螢幕會換一個新視窗
        if (g_tainted && g_wnd && marked != g_wnd) { marked = g_wnd; SetWindowTextW(g_wnd, L"C-Dogs SDL v2.3.2  [MODIFIED RUN - not ranked]"); }
        CheckRules(); if (i % 5 == 0) { CheckCode(); CheckModules(); CheckThreads(); CheckWindow(); }
        Sleep(100);
    }
    return 0;
}
// 新執行緒開始之前會先進到這裡。起點是 LoadLibrary 的執行緒，就是最典型的注入手法
static void OnNewThread() {
    using Q = LONG(NTAPI *)(HANDLE, int, void *, ULONG, ULONG *); static const auto q = (Q)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread"); void *start = nullptr;
    if (!g_watching || !q || q(GetCurrentThread(), 9, &start, sizeof start, nullptr) < 0) return;
    HMODULE k = GetModuleHandleW(L"kernel32.dll"); HMODULE m = nullptr;
    if (start == (void *)GetProcAddress(k, "LoadLibraryW") || start == (void *)GetProcAddress(k, "LoadLibraryA")) { static LONG n; char b[80]; snprintf(b, sizeof b, "remote thread starting at LoadLibrary (#%ld)", InterlockedIncrement(&n)); Alert(b); }
    else if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)start, &m)) Alert("thread starting outside any module");
}
BOOL APIENTRY DllMain(HMODULE m, DWORD r, LPVOID) {
    if (r == DLL_PROCESS_ATTACH) { g_self = m; wchar_t p[MAX_PATH]; GetModuleFileNameW(m, p, MAX_PATH); g_dir = p; g_dir.erase(g_dir.rfind(L'\\') + 1); if (HANDLE h = CreateThread(nullptr, 0, Main, nullptr, 0, nullptr)) CloseHandle(h); }
    if (r == DLL_THREAD_ATTACH) OnNewThread();
    return TRUE;
}
