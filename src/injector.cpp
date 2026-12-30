// injector.cpp - 用 CreateRemoteThread + LoadLibraryW 把 DLL 注入 C-Dogs
//   injector.exe <dll>            注入
//   injector.exe --eject <dll>    通知 DLL 還原指令並卸載
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cwchar>

static const wchar_t *kGame = L"cdogs-sdl_no_rebase.exe";

static DWORD FindGame() {
    PROCESSENTRY32W pe{sizeof pe}; DWORD pid = 0;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    for (BOOL ok = Process32FirstW(s, &pe); ok; ok = Process32NextW(s, &pe))
        if (!_wcsicmp(pe.szExeFile, kGame)) { pid = pe.th32ProcessID; break; }
    CloseHandle(s); return pid;
}
static bool g_unreadable;   // 讀不到模組清單（遊戲限制了存取權限），這時不能說 DLL 沒載入
static BYTE *FindModule(DWORD pid, const wchar_t *name) {
    MODULEENTRY32W me{sizeof me}; BYTE *base = nullptr;
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
    g_unreadable = s == INVALID_HANDLE_VALUE; if (g_unreadable) return nullptr;
    for (BOOL ok = Module32FirstW(s, &me); ok; ok = Module32NextW(s, &me))
        if (!_wcsicmp(me.szModule, name)) { base = me.modBaseAddr; break; }
    CloseHandle(s); return base;
}
static int Fail(const char *what) { printf("[-] %s failed, error %lu\n", what, GetLastError()); return 1; }

int wmain(int argc, wchar_t **argv) {
    bool eject = argc == 3 && !wcscmp(argv[1], L"--eject");
    if (argc != 2 && !eject) { printf("usage: injector.exe [--eject] <dll>\n"); return 2; }
    wchar_t path[MAX_PATH]; GetFullPathNameW(argv[argc - 1], MAX_PATH, path, nullptr);
    const wchar_t *name = wcsrchr(path, L'\\') + 1;

    DWORD pid = FindGame();
    if (!pid) { printf("[-] game process not found: %ls\n", kGame); return 1; }
    printf("[+] %ls  PID = %lu\n", kGame, pid);
    BYTE *loaded = FindModule(pid, name);

    if (eject) {
        if (!loaded) { printf("[-] %ls is not loaded\n", name); return 1; }
        wchar_t ev[96]; swprintf(ev, 96, L"Local\\CampEngine_%lu_%.*ls", pid, (int)(wcsrchr(name, L'.') - name), name);
        HANDLE e = OpenEventW(EVENT_MODIFY_STATE, FALSE, ev);
        if (!e) return Fail("OpenEvent");
        SetEvent(e); CloseHandle(e);
        for (int i = 0; i < 40 && FindModule(pid, name); ++i) Sleep(50);
        bool gone = !FindModule(pid, name);
        printf(gone ? "[+] %ls unloaded\n" : "[-] %ls is still loaded\n", name); return gone ? 0 : 1;
    }
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) { printf("[-] dll not found\n"); return 1; }
    if (loaded) { printf("[=] %ls is already loaded at %p\n", name, loaded); return 0; }

    HANDLE p = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
    if (!p) return Fail("OpenProcess");
    SIZE_T size = (wcslen(path) + 1) * sizeof(wchar_t);
    void *mem = VirtualAllocEx(p, nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!mem) return Fail("VirtualAllocEx");
    if (!WriteProcessMemory(p, mem, path, size, nullptr)) return Fail("WriteProcessMemory");
    printf("[+] dll path written at %p\n", mem);
    // kernel32.dll 在同一次開機內，每個程序的載入位址都相同，所以可以直接用自己的 LoadLibraryW 位址
    auto load = (LPTHREAD_START_ROUTINE)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW");
    HANDLE t = CreateRemoteThread(p, nullptr, 0, load, mem, 0, nullptr);
    if (!t) return Fail("CreateRemoteThread");
    printf("[+] remote thread started at LoadLibraryW %p\n", (void *)load);
    const bool finished = WaitForSingleObject(t, 10000) == WAIT_OBJECT_0;
    CloseHandle(t); if (finished) VirtualFreeEx(p, mem, 0, MEM_RELEASE);   // 還沒跑完就釋放，LoadLibraryW 會讀到已經不在的字串
    CloseHandle(p);
    Sleep(300);   // DLL 找不到特徵碼時會自己卸載，稍等再確認它還在
    loaded = FindModule(pid, name);
    if (!loaded && g_unreadable) { printf("[=] %ls injected, but the module list is no longer readable\n", name); return 0; }
    if (!loaded) { printf("[-] %ls did not stay loaded, see the .log next to the dll\n", name); return 1; }
    printf("[+] %ls loaded at %p\n", name, loaded);
    return 0;
}
