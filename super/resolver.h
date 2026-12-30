// resolver.h - 跨版本定位引擎
// 不寫死任何位址：從遊戲內的錯誤訊息字串出發，沿著交叉引用走到函式，再從指令裡讀出全域變數位址和結構偏移。
// 分析的對象是磁碟上的 exe（攤成記憶體佈局），得到的都是 RVA，所以和 ASLR、其他 DLL 的修改無關，也能離線檢查。
#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>
using Rva = uint32_t;

struct Image {
    std::vector<uint8_t> mem; Rva text = 0, textEnd = 0; uint32_t stamp = 0;
    struct Chunk { Rva begin, end, root; };
    std::vector<Chunk> chunks;                       // .pdata，已解開 chained unwind，root 是真正的函式開頭
    std::vector<std::pair<Rva, Rva>> calls;          // (E8 指令位置, 目標)
    std::vector<std::pair<Rva, Rva>> leas;           // (lea 指令位置, 目標)，只收 RIP 相對

    template <class T> T at(Rva r) const { T v{}; if (r + sizeof(T) <= mem.size()) memcpy(&v, &mem[r], sizeof(T)); return v; }

    bool load(const wchar_t *path) {
        HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE) return false;
        DWORD size = GetFileSize(f, nullptr), got = 0; std::vector<uint8_t> raw(size);
        ReadFile(f, raw.data(), size, &got, nullptr); CloseHandle(f);
        if (got != size || size < 0x400 || raw[0] != 'M') return false;
        auto nt = (IMAGE_NT_HEADERS64 *)(raw.data() + *(uint32_t *)&raw[0x3C]);
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64) return false;
        mem.assign(nt->OptionalHeader.SizeOfImage, 0); stamp = nt->FileHeader.TimeDateStamp;
        auto s = IMAGE_FIRST_SECTION(nt);
        for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
            const DWORD n = std::min(s[i].SizeOfRawData, s[i].Misc.VirtualSize);
            if (s[i].PointerToRawData + n > size || s[i].VirtualAddress + n > mem.size()) return false;
            memcpy(&mem[s[i].VirtualAddress], &raw[s[i].PointerToRawData], n);
            if (!memcmp(s[i].Name, ".text", 6)) { text = s[i].VirtualAddress; textEnd = text + n; }
        }
        auto &pd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
        for (Rva p = pd.VirtualAddress; p + 12 <= pd.VirtualAddress + pd.Size; p += 12) {
            Chunk c{at<Rva>(p), at<Rva>(p + 4), 0}; Rva unwind = at<Rva>(p + 8); c.root = c.begin;
            while ((at<uint8_t>(unwind) >> 3) & UNW_FLAG_CHAININFO) {      // 編譯器會把一個函式切成好幾段，沿著鏈走回第一段
                Rva parent = unwind + 4 + 2 * ((at<uint8_t>(unwind + 2) + 1) & ~1);
                c.root = at<Rva>(parent); unwind = at<Rva>(parent + 8);
            }
            chunks.push_back(c);
        }
        for (Rva a = text; a + 7 < textEnd; ++a) {
            const uint8_t b = mem[a];
            if (b == 0xE8) { Rva t = a + 5 + at<int32_t>(a + 1); if (t >= text && t < textEnd && !(t & 15)) calls.push_back({a, t}); }
            if ((b == 0x48 || b == 0x4C) && mem[a + 1] == 0x8D && (mem[a + 2] & 0xC7) == 5) leas.push_back({a, a + 7 + at<int32_t>(a + 3)});
        }
        return true;
    }
    Rva root(Rva a) const { for (auto &c : chunks) if (a >= c.begin && a < c.end) return c.root; return 0; }
    // 引用某段文字的 lea。lea 指向字串開頭，所以先往前走過可列印字元，再收所有落在這一段的引用。
    // exact：lea 必須剛好指向這段文字，而且文字後面就是結尾（前面可能黏著別的常數，不能要求是 0）
    std::vector<Rva> refs(const char *s, bool exact = false) const {
        std::vector<Rva> out; const size_t n = strlen(s);
        for (size_t i = textEnd; i + n < mem.size(); ++i) {
            if (memcmp(&mem[i], s, n) || (exact && mem[i + n])) continue;
            size_t b = i; if (!exact) while (b > textEnd && i - b < 200 && mem[b - 1] >= 0x20 && mem[b - 1] < 0x7F) --b;
            for (auto &l : leas) if (l.second >= b && l.second <= i) out.push_back(l.first);
            i += n;
        }
        std::sort(out.begin(), out.end()); return out;
    }
    std::vector<Rva> callers(Rva fn) const { std::vector<Rva> out; for (auto &c : calls) if (c.second == fn) out.push_back(c.first); return out; }
    std::vector<std::pair<Rva, Rva>> callsIn(Rva fnRoot) const {
        std::vector<std::pair<Rva, Rva>> out;
        for (auto &k : chunks) if (k.root == fnRoot) for (auto &c : calls) if (c.first >= k.begin && c.first < k.end) out.push_back(c);
        std::sort(out.begin(), out.end()); return out;
    }
    // 範圍 [a,b) 內找位元組樣式，"??" 是萬用；"4?" 這種只比高四位
    std::vector<Rva> find(Rva a, Rva b, const char *pat) const {
        std::vector<std::pair<uint8_t, uint8_t>> p;
        for (const char *c = pat; *c;) {
            if (*c == ' ') { ++c; continue; }
            auto h = [](char x) { return x == '?' ? -1 : x <= '9' ? x - '0' : (x | 32) - 'a' + 10; };
            int hi = h(c[0]), lo = h(c[1]); c += 2;
            p.push_back({(uint8_t)((hi < 0 ? 0 : hi << 4) | (lo < 0 ? 0 : lo)), (uint8_t)((hi < 0 ? 0 : 0xF0) | (lo < 0 ? 0 : 0x0F))});
        }
        std::vector<Rva> out; b = std::min<Rva>(b, (Rva)mem.size());
        for (Rva r = a; r + p.size() <= b; ++r) { size_t i = 0; while (i < p.size() && (mem[r + i] & p[i].second) == p[i].first) ++i; if (i == p.size()) out.push_back(r); }
        return out;
    }
    std::vector<Rva> findIn(Rva fnRoot, const char *pat) const {
        std::vector<Rva> out; for (auto &k : chunks) if (k.root == fnRoot) for (Rva r : find(k.begin, k.end, pat)) out.push_back(r);
        std::sort(out.begin(), out.end()); return out;
    }
    Rva callTarget(Rva site) const { return site + 5 + at<int32_t>(site + 1); }
    Rva callBefore(Rva a, int within) const { Rva r = 0; for (auto &c : calls) if (c.first < a && c.first + within >= a) r = c.first; return r; }   // a 之前最近的 call
    Rva callAfter(Rva a) const { for (auto &c : calls) if (c.first >= a) return c.first; return 0; }
    Rva ripTarget(Rva insn, int dispAt, int len) const { return insn + len + at<int32_t>(insn + dispAt); }
};

// 一種實體（角色、子彈、物件、撿取物）的位置資訊
struct Entity { Rva array = 0; int thing = 0, inUse = 0; };

struct Game {
    // 全域變數
    Rva players = 0, map = 0, mission = 0, events = 0; Entity actor, bullet, object, pickup;
    // 函式
    Rva arrayGet = 0, fontStrMask = 0, drawRect = 0, moveThing = 0, removeThing = 0;
    // 要改接的 call 位置
    Rva cUpdate = 0, cHud = 0, cSpecial = 0, cCommand = 0, cLoopActors = 0, cLoopBullets = 0;
    std::vector<Rva> cInjure, cSlide, cAmmo, cFreeActor, cLoopAi;
    // 結構偏移
    int pUid = 0, pLives = 0, aHealth = 0, aPlayer = 0, aUid = 0, aAmmo = 0, aSlide = 0, hudObjectives = 0, aiClock = 0;

    bool pauseMenu = false;                                                                      // 暫停時有沒有選單。2.0.0 沒有，畫 HUD 的第三個參數意思也不一樣

    struct Item { const char *name; bool ok; Rva where; };
    std::vector<Item> report;
    int found() const { int n = 0; for (auto &i : report) n += i.ok; return n; }
    bool has(const char *name) const { for (auto &i : report) if (!strcmp(i.name, name)) return i.ok; return false; }

    void resolve(const Image &m) {
        auto add = [&](const char *n, bool ok, Rva w = 0) { report.push_back({n, ok, w}); };
        auto one = [](const std::vector<Rva> &v) { return v.size() == 1 ? v[0] : 0; };

        pauseMenu = !m.refs("Resume", true).empty();
        Rva fRun = 0;
        // 玩家死亡事件：找角色 -> 找玩家 -> dec [rax+Lives]
        Rva fActor = 0, fPlayer = 0;
        for (Rva x : m.refs("Player has died too many times")) {
            auto d = m.find(x - 0x60, x, "FF 88 ?? ?? 00 00");                                  // dec [rax+Lives]
            if (d.empty()) d = m.find(x - 0x60, x, "8B 88 ?? ?? 00 00 FF C9 89 88 ?? ?? 00 00");  // 舊版：mov ecx,[] / dec ecx / mov [],ecx
            if (d.empty()) continue;
            pLives = m.at<int>(d.back() + 2);
            Rva c1 = m.callBefore(d.back(), 0x30), c0 = m.callBefore(c1, 0x20); if (!c1 || !c0) continue;
            fPlayer = m.callTarget(c1); fActor = m.callTarget(c0);
            auto u = m.find(c0, c1, "8B 48 ??"); if (!u.empty()) aPlayer = m.at<uint8_t>(u.back() + 2);
        }
        add("Lives", pLives && aPlayer, fPlayer);
        if (fPlayer) {
            auto l = m.find(fPlayer, fPlayer + 0x60, "48 8D 0D ?? ?? ?? ?? E8"), u = m.find(fPlayer, fPlayer + 0x60, "39 B8 ?? ?? 00 00");
            if (!l.empty() && !u.empty()) { players = m.ripTarget(l[0], 3, 7); pUid = m.at<int>(u[0] + 2); arrayGet = m.callTarget(l[0] + 7); }
        }
        add("Players", players && arrayGet, players);
        if (fActor) {
            auto l = m.find(fActor, fActor + 0x60, "48 8D 0D ?? ?? ?? ?? E8"), u = m.find(fActor, fActor + 0x60, "39 78 ??");
            if (!l.empty() && !u.empty()) { actor.array = m.ripTarget(l[0], 3, 7); aUid = m.at<uint8_t>(u[0] + 2); }
        }
        add("Actors", actor.array && aUid, actor.array);

        // 四種「銷毀」函式長得一樣：lea rdx,[物件+thing] / lea rcx,[地圖] / call MapRemoveThing / mov byte [物件+inUse],0
        auto destroy = [&](const char *msg, Entity &e, bool wantArray) {
            for (Rva x : m.refs(msg)) {
                auto w = m.find(x, x + 0xA0, "C6 8? ?? ?? 00 00 00"); if (w.empty()) continue;
                const Rva end = w[0]; Rva thingAt = 0; int thing = 0;
                for (Rva r : m.find(x + 7, end, "48 8D ?? ??")) {
                    const uint8_t b = m.at<uint8_t>(r + 2);
                    if ((b & 0xF8) == 0x50) { thingAt = r; thing = m.at<uint8_t>(r + 3); }
                    if ((b & 0xF8) == 0x90) { thingAt = r; thing = m.at<int>(r + 3); }
                }
                if (!thingAt) continue;
                auto g = m.find(thingAt, end, "48 8D 0D ?? ?? ?? ?? E8"); if (g.empty()) continue;
                e.thing = thing; e.inUse = m.at<int>(end + 2); map = m.ripTarget(g[0], 3, 7); removeThing = m.callTarget(g[0] + 7);
                if (wantArray && !e.array) for (Rva l : m.find(x > 0x100 ? x - 0x100 : 0, x, "48 8D 0D ?? ?? ?? ?? E8"))
                    if (m.callTarget(l + 7) == arrayGet && m.root(l) == m.root(x)) e.array = m.ripTarget(l, 3, 7);
            }
        };
        destroy("Destroying in-use actor", actor, false); destroy("Destroying not-in-use bullet", bullet, false);
        destroy("Destroying in-use object", object, true); destroy("Destroying not-in-use pickup", pickup, true);
        add("Map", map && removeThing, map); add("Objects", object.array && object.inUse, object.array); add("Pickups", pickup.array && pickup.inUse, pickup.array);
        // 銷毀角色時釋放的兩塊記憶體（子彈表、AI 狀態），倒流時要留著
        for (Rva x : m.refs("Destroying in-use actor")) {
            auto w = m.find(x, x + 0xA0, "C6 8? ?? ?? 00 00 00"); if (w.empty()) continue;
            std::vector<Rva> c; for (auto &k : m.calls) if (k.first > x && k.first < w[0]) c.push_back(k.first);
            if (c.size() == 5) {
                cFreeActor.push_back(c[1]); cFreeActor.push_back(c[4]);
                auto l = m.find(x + 7, c[1], "48 8D 8? ?? ?? 00 00"); if (!l.empty()) aAmmo = m.at<int>(l.back() + 3);
            }
        }
        add("ActorFree", !cFreeActor.empty() && aAmmo, cFreeActor.empty() ? 0 : cFreeActor[0]);
        for (Rva x : m.refs("invalid ThingId")) moveThing = m.root(x);
        add("MoveThing", moveThing, moveThing);

        // 傷害、衝刺、扣子彈
        Rva fInjure = 0; for (Rva x : m.refs("injured %d -(%d)-> %d")) fInjure = m.root(x);
        if (fInjure) { for (Rva r : m.findIn(fInjure, "89 8? ?? ?? 00 00")) { aHealth = m.at<int>(r + 2); break; } cInjure = m.callers(fInjure); }
        add("Injure", !cInjure.empty() && aHealth, fInjure);
        std::vector<Rva> sl; for (Rva r : m.find(m.text, m.textEnd, "C7 8? ?? ?? 00 00 32 00 00 00")) {
            if ((m.at<uint8_t>(r + 1) & 7) == 4) continue;                                       // [rsp+...] 是區域變數
            const int off = m.at<int>(r + 2);                                                    // 同一個函式要先檢查過這個欄位是不是 0
            for (Rva c : m.findIn(m.root(r), "83 ?? ?? ?? 00 00 00")) if (m.at<int>(c + 2) == off) { sl.push_back(r); break; }
        }
        Rva fSlide = one(sl) ? m.root(one(sl)) : 0; if (fSlide) { aSlide = m.at<int>(one(sl) + 2); cSlide = m.callers(fSlide); }
        add("Slide", cSlide.size() == 1, fSlide);
        for (Rva x : m.refs("ammo_low", true)) { auto n = m.find(x - 0x90, x, "41 F7 D8"); if (!n.empty()) cAmmo = m.callers(m.callTarget(m.callAfter(n.back()))); }
        add("Ammo", !cAmmo.empty(), cAmmo.empty() ? 0 : m.callTarget(cAmmo[0]));

        // 每回合更新：mov rax,[rbx+8] / add [rax+30h],esi 就是時間累加，所在函式就是每個 tick 的更新
        Rva t = one(m.find(m.text, m.textEnd, "48 8B 4? 08 01 ?? 30")), fUpdate = t ? m.root(t) : 0;
                // 取陣列元素後檢查 inUse 的那個 call，就是迴圈開頭
        auto loopHead = [&](Rva fn, const Entity &e) -> Rva {
            for (auto &c : m.callsIn(fn)) if (c.second == arrayGet && m.ripTarget(c.first - 7, 3, 7) == e.array && m.at<uint16_t>(c.first - 7) == 0x8D48)
                for (int k = 5; k < 14; ++k) if (m.at<int>(c.first + k) == e.inUse) return c.first;
            return 0;
        };
        Rva fBullet = 0; for (Rva x : m.refs("Cannot process bounces as client")) fBullet = m.root(x);
        auto up = fUpdate ? m.callsIn(fUpdate) : std::vector<std::pair<Rva, Rva>>();
        for (size_t i = 2; i < up.size() && !cLoopBullets; ++i) {
            bool callsBullet = false; for (auto &c : m.callsIn(up[i].second)) callsBullet |= c.second == fBullet && fBullet;
            if (!callsBullet) continue;
            for (Rva l : m.findIn(up[i].second, "48 8D 0D ?? ?? ?? ?? E8")) if (m.callTarget(l + 7) == arrayGet) { bullet.array = m.ripTarget(l, 3, 7); break; }
            cLoopBullets = loopHead(up[i].second, bullet); cLoopActors = loopHead(up[i - 2].second, actor);
        }
        // 敵人 AI 有兩個迴圈：每 4 個 tick 思考一次，其他時候重複上一個指令。慢動作兩個都要攔，計時器也要一起變慢
        for (auto &c : up) for (Rva r : m.findIn(c.second, "83 78 ?? 00 7D")) if (m.at<uint8_t>(r + 2) == aPlayer) { if (Rva h = loopHead(c.second, actor)) if (h != cLoopActors) cLoopAi.push_back(h); break; }
        if (fUpdate) for (Rva r : m.findIn(fUpdate, "29 91 ?? ?? 00 00")) { aiClock = m.at<int>(r + 2); break; }        // sub [rcx+AI 計時器],edx
        if (fUpdate && !aiClock) for (Rva r : m.findIn(fUpdate, "8B 81 ?? ?? 00 00 2B C2 89 81 ?? ?? 00 00")) { aiClock = m.at<int>(r + 2); break; }   // 舊版：讀出、相減、寫回
        add("Bullets", bullet.array && bullet.inUse, bullet.array); add("Loops", cLoopActors && cLoopBullets && cLoopAi.size() == 2 && aiClock, cLoopActors);

        // 玩家指令：從衝刺的函式一路往上找誰呼叫它，就會到 RunGameUpdate。新版中間多一層，舊版直接內嵌
        if (cSlide.size() == 1) {
            const Rva up1 = m.root(cSlide[0]); cSpecial = one(m.callers(up1));
            const Rva run = cSpecial ? m.root(cSpecial) : up1;                        // mov edx,[rsi] / mov r8d,1 / mov rcx,actor / call CommandActor
            if (Rva k = one(m.findIn(run, "8B 16 41 B8 01 00 00 00 48 8B C? E8"))) cCommand = k + 11;
            fRun = run;
        }
        add("Commands", cCommand, cCommand);
        // 每個 tick 的更新有兩個呼叫者，另一個是主選單背景的展示畫面，要選和玩家指令同一個函式的那個
        for (Rva c : fUpdate ? m.callers(fUpdate) : std::vector<Rva>()) if (fRun && m.root(c) == fRun) cUpdate = c;
        add("Update", cUpdate, fUpdate);
        // 時間累加的前一個 call 處理排隊的事件，第一個參數就是事件佇列
        if (t) for (Rva l : m.find(t - 12, t, "48 8D 0D ?? ?? ?? ?? E8")) events = m.ripTarget(l, 3, 7);
        add("Events", events, events);

        // HUD：印 "%d:%02d" 之前把時間除以 70 的那段
        Rva fHud = 0, tx = 0;
        for (Rva x : m.refs("%d:%02d", true)) { auto k = m.find(x - 0x80, x, "8B ?? ?? ?? ?? ?? B8 EB A0 0E EA"); if (!k.empty()) { mission = m.ripTarget(k.back(), 2, 6) - 0x30; fHud = m.root(x); tx = x; } }
        cHud = fHud ? one(m.callers(fHud)) : 0; add("Hud", cHud && mission, fHud);
        std::vector<Rva> fonts; for (Rva x : m.refs("invalid char %d")) fonts.push_back(m.root(x));
        for (Rva x : m.refs("Failed to render rect")) drawRect = m.root(x);
        if (tx) { Rva c = tx; for (int i = 0; i < 6 && !fontStrMask; ++i) { c = m.callAfter(c + 1); for (auto &k : m.callsIn(m.root(m.callTarget(c)))) if (std::count(fonts.begin(), fonts.end(), k.second)) fontStrMask = k.second; } }
        add("Draw", fontStrMask && drawRect, fontStrMask);
        if (fHud) for (Rva r : m.findIn(fHud, "48 8B 4? 08")) { for (int k = 4; k < 28 && !hudObjectives; ++k) if ((m.at<uint8_t>(r + k) == 0x39 || m.at<uint8_t>(r + k) == 0x83) && (m.at<uint8_t>(r + k + 1) & 0xC0) == 0x80 && m.at<int>(r + k + 2) > 0x40 && m.at<int>(r + k + 2) < 0x1000) hudObjectives = m.at<int>(r + k + 2) - 0x10; }
        add("Objectives", hudObjectives, hudObjectives);
    }
};
