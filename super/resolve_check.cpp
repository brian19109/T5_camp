// 離線檢查：不啟動遊戲，直接對任意版本的 exe 跑定位引擎。用法: resolve_check.exe <exe> [exe ...]
// 加 --list 會把 19 個項目逐一印出來，一行一個，多個 exe 並排比較
#include "resolver.h"
#include <cstdio>
int wmain(int argc, wchar_t **argv) {
    int bad = 0;
    if (argc == 3 && !wcscmp(argv[1], L"--raw")) {                          // 給測試腳本用
        Image m; Game g; if (!m.load(argv[2])) return 1;
        g.resolve(m); printf("%u %u %u %u %u %u %d %d %d\n", g.players, g.actor.array, g.bullet.array, g.object.array, g.map, g.mission, g.actor.inUse, g.actor.thing, g.bullet.inUse); return 0;
    }
    if (argc >= 3 && !wcscmp(argv[1], L"--list")) {
        std::vector<Game> v; for (int i = 2; i < argc; ++i) { Image m; Game g; if (!m.load(argv[i])) return 1; g.resolve(m); v.push_back(g); }
        for (size_t k = 0; k < v[0].report.size(); ++k) { printf("%2zu %-11s", k + 1, v[0].report[k].name); for (auto &g : v) { bad += !g.report[k].ok; printf(" %8X %s", g.report[k].where, g.report[k].ok ? "ok" : "--"); } puts(""); }
        return bad;
    }
    for (int i = 1; i < argc; ++i) {
        Image m; Game g; if (!m.load(argv[i])) { printf("cannot load %ls\n", argv[i]); ++bad; continue; }
        g.resolve(m); printf("%-60ls %d/%zu\n", wcslen(argv[i]) > 60 ? argv[i] + wcslen(argv[i]) - 60 : argv[i], g.found(), g.report.size());
        for (auto &r : g.report) if (!r.ok) { printf("    MISSING %s\n", r.name); ++bad; }
        printf("    lives+%X health+%X slide+%X ammo+%X uid+%X/%X | actor thing+%X use+%X | bullet thing+%X use+%X | object thing+%X use+%X | pickup thing+%X use+%X | obj+%X\n", g.pLives, g.aHealth, g.aSlide, g.aAmmo, g.aPlayer, g.aUid,
               g.actor.thing, g.actor.inUse, g.bullet.thing, g.bullet.inUse, g.object.thing, g.object.inUse, g.pickup.thing, g.pickup.inUse, g.hudObjectives);
        printf("    arrays P%X A%X B%X O%X K%X map%X mission%X | fn get%X font%X rect%X move%X rm%X | call upd%X hud%X spc%X cmd%X loops %X %X ai%zu clock+%X free%zu inj%zu ammo%zu\n", g.players, g.actor.array, g.bullet.array, g.object.array, g.pickup.array, g.map, g.mission,
               g.arrayGet, g.fontStrMask, g.drawRect, g.moveThing, g.removeThing, g.cUpdate, g.cHud, g.cSpecial, g.cCommand, g.cLoopActors, g.cLoopBullets, g.cLoopAi.size(), g.aiClock, g.cFreeActor.size(), g.cInjure.size(), g.cAmmo.size());
    }
    return bad;
}
