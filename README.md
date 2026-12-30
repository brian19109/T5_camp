# CampSuper

C-Dogs SDL 的逆向練習作品。命數、時間、血量、子彈、衝刺五個修改，加上時間倒流、追蹤子彈、慢動作、自動破關和透視，全部在同一個 DLL，不綁定遊戲版本。

對象是開源的單機遊戲 [C-Dogs SDL](https://github.com/cxong/cdogs-sdl)，只改執行中的記憶體，不動遊戲檔案。拿來研究單機遊戲用的，不要用在連線對戰。

![九項全開，紅框是看得到的敵人，橘框是牆後面的，藍點是路線](docs/super_all_on.png)

## 編譯

需要支援 C++17 的 x64 MinGW，我用的是 [w64devkit](https://github.com/skeeto/w64devkit)。g++ 在 PATH 裡就直接執行：

```
super\build.bat
```

不在的話先設定位置，例如 `set W64DEVKIT=D:\tools\w64devkit`。

## 怎麼用

執行 `super\CampSuper.exe`。第一次會請你選遊戲的執行檔，之後記在 `CampSuper.ini`。它會打開遊戲，等視窗出現後注入，進關卡就看得到選單。遊戲已經開著的話，會直接注入到那個遊戲。

防毒軟體可能會攔，因為它用的是 `CreateRemoteThread` 注入。

| 按鍵 | 功能 |
|---|---|
| F1 到 F5 | 命數 99、時間 100:00、不扣血、無限子彈、無限衝刺 |
| F6 | 追蹤子彈 |
| F7 | 慢動作，敵人和敵人的子彈變成四分之一速 |
| F8 | 自動破關 |
| F9 | 透視和導航路線 |
| 按住 R | 時間倒流，最多 10 秒 |
| F12 | 全部打開，再按一次全部關掉 |
| Home | 隱藏選單 |

卸載是 `CampSuper.exe --eject`，遊戲會恢復原狀，不用重開。

![按住 R 倒流中](docs/super_rewind.png)

## 支援的版本

官方五個 64-bit 版本：2.0.0、2.1.0、2.3.0、2.3.1、2.3.2。

- 2.4.0 和 2.5.0 只有 32-bit 版，不能用
- 2.0.0 和 2.1.0 的 64-bit 壓縮檔少放了 SDL 的 DLL，要從 2.3.0 複製過去才開得起來
- 2.3.0 過關後會停在結算畫面，這是遊戲本身的問題，2.3.1 修好了

![同一個 DLL 在五個版本上，標題列有版本號](docs/versions.png)

## 檔案

- `super/resolver.h`：跨版本定位。不寫死位址，從錯誤訊息的字串和指令的特徵找出 19 個項目
- `super/game.h`：把定位結果包成好用的存取 function
- `super/super.cpp`：改接遊戲的 `call`、五個修改、追蹤子彈、慢動作、透視和選單
- `super/rewind.h`：時間倒流
- `super/autopilot.h`：自動破關，找路、選目標、決定按鍵
- `super/launcher.cpp`：啟動遊戲、注入、卸載
- `super/resolve_check.cpp`：離線檢查，不用開遊戲就能看某個版本找不找得到
- `src/camp.h`：特徵碼搜尋和改指令的共用程式
- `src/injector.cpp`：單純的注入器，載入防護模組用
- `blue/guard.cpp`：防護模組，說明在下面
- `blue/attack_external.py`、`blue/attack_parent.py`：拿來測防護的兩種攻擊
- `super/test_*`、`tools/`：測試用的 script，需要 Python 和 Pillow

想看某個執行檔的 19 個位址：

```
super\resolve_check.exe --list <遊戲執行檔> [其他版本 ...]
```

## 防護模組

`blue/` 是換到遊戲方的角度寫的，看前面這種工具要怎麼擋、怎麼抓。做成 `guard.dll` 先載入遊戲，當作遊戲自己的一部分，全部是 user mode，沒有用 driver，也沒有改遊戲檔案。

```
blue\build.bat
```

開好遊戲之後，把要開的功能寫進 `blue\guard.cfg`，用空白隔開，再載入：

```
cd blue
echo watch dacl cig> guard.cfg
.\injector.exe guard.dll
```

- `dacl`：拿掉別的程式對遊戲的寫入權限
- `cig`：只准再載入微軟簽章的 DLL
- `acg`：不准再產生或修改可執行的記憶體
- `watch`：偵測，發現異常就寫進 `guard.log`，並在視窗標題加上 `MODIFIED RUN`

實測的結果，每次只開一種：

| 攻擊 | dacl | cig | acg |
|---|---|---|---|
| 注入改程式碼的 DLL | 擋下 | 擋下 | 擋下 |
| 注入 CampSuper | 擋下 | 擋下 | 擋下 |
| 注入只用硬體斷點的 DLL | 擋下 | 擋下 | 擋不住 |
| 從外部改記憶體 | 擋下 | 擋不住 | 擋不住 |
| 附加 debugger | 擋下 | 擋不住 | 擋不住 |

`dacl` 不是萬用的。遊戲如果是外掛自己啟動的，一開始就會拿到完整權限的 handle，之後再改也收不回來，`attack_parent.py` 就是示範這件事。以系統管理員執行又開了 `SeDebugPrivilege` 的程式也能略過它，這個沒有測。

這只是原型，數值檢查（命數、時間）的位址只認 2.3.2，`injector.exe` 也只找 `cdogs-sdl_no_rebase.exe` 這個檔名。

![只注入一個沒有改程式碼的 DLL，標題還是被標成 MODIFIED RUN](docs/blue_tainted.png)

## 已知的限制

- 自動破關只跑過 Sand 前兩關，救人的任務有寫但沒有測
- 倒流不包含門的開關、血跡和敵人腦中的想法，所以倒流之後敵人不一定會做一樣的事
- 槍口前面沒有空間的時候，子彈來不及轉彎，追蹤不會有作用
- 透視和導航只支援單人，分割畫面不會顯示
- 沒有在連線對戰測過
