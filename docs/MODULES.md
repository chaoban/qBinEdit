# qBinEdit 模組地圖與回歸檢查

目的：每次修改功能或修 bug 時，確認**每一個模組**仍正常（避免改 A 壞 B），並讓之後可以一個模組一個模組地優化。

- 模組與檔案的對應、相依關係、要跑的測試，以 `scripts/affected_modules.py` 裡的 `MODULES` 表為準；本文件是它的說明。
- 自動測試全部跑完約 3 秒，**每次提交前一律全跑**；手動檢查則依影響範圍挑選。

---

## 1. 分層架構

```mermaid
graph TD
    subgraph core["src/core（不依賴 GUI，只用 Qt6::Core）"]
        formats[formats<br/>Intel HEX / S-Record / 格式判斷]
        checksums[checksums<br/>Sum / CRC / Adler]
        search[search<br/>BMH 位元組搜尋]
    end
    textutil[textutil<br/>parseNumber / parseHexBytes / 複製為文字]
    document[document<br/>資料、載入/存檔、復原、變更追蹤、gap mask]
    hexview[hexview<br/>2/8/16 進位顯示、游標、選取、輸入]
    dialogs[dialogs<br/>跳至位址、插入/填入]
    find[find<br/>搜尋/取代對話框]
    inspector[inspector<br/>資料檢視器]
    checksumdlg[checksumdlg<br/>檢查碼對話框（背景執行緒）]
    compare[compare<br/>分頁：編輯頁、兩檔比較]
    settings[settings<br/>設定、啟動、語言]
    about[about<br/>關於 / 授權]
    mainwindow[mainwindow<br/>選單、動作、分頁、檔案/編輯/搜尋流程]

    document --> formats
    hexview --> document
    dialogs --> textutil
    find --> textutil
    inspector --> document
    checksumdlg --> checksums
    checksumdlg --> document
    checksumdlg --> textutil
    compare --> document
    compare --> hexview
    compare --> formats
    mainwindow --> search
    mainwindow --> checksums
    mainwindow --> dialogs
    mainwindow --> find
    mainwindow --> inspector
    mainwindow --> checksumdlg
    mainwindow --> compare
    mainwindow --> settings
    mainwindow --> about
    mainwindow --> hexview
```

箭頭 = 「依賴於」。被越多模組依賴的（formats、document、textutil），改動時影響面越大；`mainwindow` 依賴 13 個模組，任何模組改動都可能影響它。

---

## 2. 模組清單

| 模組 | 檔案（行數） | 職責 | 依賴 | 自動測試（ctest 名稱） | 手動檢查（TESTING.md E） |
|---|---|---|---|---|---|
| **formats** | `core/formats.*`（513） | 格式判斷；Intel HEX / S-Record 解析、展開（flatten + gap mask）、寫出 | — | `formats` | E-4、E-9 |
| **checksums** | `core/checksums.*`（434） | CRC 目錄、slicing-by-8、Sum/XOR/Adler、多執行緒 `computeAll` | — | `checksums` | E-6、E-13 |
| **search** | `core/search.*`（185） | 不複製緩衝區的 BMH 搜尋；ASCII 不分大小寫 | — | `search` | E-8、E-12 |
| **textutil** | `dialogs.*` 的自由函式（≈130） | 數字/十六進位位元組解析；複製為十六進位 / 二進位 / C 陣列 | — | `ui_textutil`、`document_hexview` | E-16 |
| **document** | `document.*`（584） | 載入/存檔、undo 指令、`replaceAll`、變更區間追蹤（epoch）、gap mask、唯讀 | formats | `document_hexview` | E-7、E-9、E-11、E-12 |
| **hexview** | `hexview.*`（1176） | 繪製、位址欄、2/8/16 進位、8/16/32-bit、大小端序、游標/選取、鍵盤輸入、比較/搜尋標示 | document | `document_hexview` | E-1～E-4、E-7、E-11 |
| **dialogs** | `dialogs.*` 的對話框（≈180） | 跳至位移/位址（含 ± 相對跳躍）、插入/填入位元組 | textutil | `ui_dialogs` | Ctrl+G、Ins、Ctrl+Shift+L |
| **find** | `finddialog.*`（198） | 搜尋/取代對話框；十六進位 / ASCII / UTF-16LE 編碼 | textutil | `ui_find` | E-8、E-12 |
| **inspector** | `datainspector.*`（188） | 游標處 uint/int/float/字元解讀，大小端序切換 | document | `ui_inspector` | Ctrl+I |
| **checksumdlg** | `checksumdialog.*`（255） | 範圍選擇、`QThread` 背景計算、進度、取消 | checksums、document、textutil | `ui_checksumdlg` | E-6、E-13 |
| **compare** | `tabpages.*`（423） | 編輯分頁；兩檔比較（差異區塊、同步捲動、F8） | document、hexview、formats | `ui_compare` | E-5 |
| **settings** | `appsettings.*`、`main.cpp`（123） | 登錄檔 / 可攜 INI、語言載入、命令列 | — | `ui_settings` | 可攜模式、語言切換、命令列 |
| **about** | `aboutdialog.*`、`appinfo.h`（292） | 關於視窗（淺/深色 Logo）、授權檢視 | — | （無） | 說明 → 關於 |
| **mainwindow** | `mainwindow.*`（1843） | 動作/選單/工具列/狀態列、分頁管理、開檔（重複開檔判斷）、存檔、最近檔案、複製貼上、搜尋取代流程、檢視設定 | 上述 13 個模組 | `ui_mainwindow` | E-1、E-2、E-10、E-14～E-16 |
| **i18n** | `resources/i18n/*`、`tools/fill_zh_tw.py` | zh_TW 翻譯 | — | （無） | 切換繁中檢查新字串 |
| **build** | `CMakeLists.txt`、`resources/*`、`packaging/*`、`scripts/*`、`tools/package_portable.sh` | 版本號、資源、可攜版、MSIX | — | 全部 | TESTING A～D |

### 自動測試執行檔

| 執行檔 | 涵蓋 | 依模組單獨執行 |
|---|---|---|
| `qbe_tests` | checksums、search、formats（不需 GUI） | `qbe_tests formats` |
| `qbe_view_tests` | document + hexview + textutil（輸入、復原、變更標示、全部取代、gap mask、複製為文字） | 一次全跑 |
| `qbe_ui_tests`（本次新增） | textutil、dialogs、find、inspector、checksumdlg、compare、settings、mainwindow | `qbe_ui_tests compare inspector` |

`ctest` 每個模組一個項目，並有標籤：

```
ctest                     # 全部（提交前必跑）
ctest -L core             # 只跑 core 三個模組
ctest -R "ui_compare"     # 只跑單一模組
```

`qbe_ui_tests` 的設定寫在 `qBinEditTests` 這個獨立名稱下（不會碰到正式版的登錄檔），結束時清除；若測試中意外跳出對話框，看門狗會關掉它並記為失敗，不會卡住。

---

## 3. 每次修改的流程

1. **看影響範圍**：
   ```
   python scripts/affected_modules.py            # 依 git 變更
   python scripts/affected_modules.py src/hexview.cpp
   ```
   會列出：直接修改的模組、因相依而受影響的模組、相關自動測試、要做的手動檢查清單。
2. **建置並跑全部自動測試**：`ctest --output-on-failure`（Windows：`scripts/build_windows.ps1` 已改為跑全部 ctest）。任何一項失敗就不提交。
3. **做清單上的手動檢查**（只做受影響的那幾項）。
4. **補測試**：
   - 修 bug：先寫一個會失敗的測試放進該模組的測試群組，修好後變綠（本次 GotoDialog 就是這樣抓到的）。
   - 新功能：在對應模組的群組加測試；新模組則在 `MODULES` 表、`CMakeLists.txt` 的 ctest 清單、本文件三處登錄。
5. **文件**：改了 UI 字串 → lupdate → `tools/fill_zh_tw.py` → lrelease；更新 `CHANGELOG.md`；手動檢查項目有變就更新 `TESTING.md` E 節。

---

## 4. 測試覆蓋現況

| 模組 | 覆蓋 | 尚未自動化 |
|---|---|---|
| formats、checksums、search | 高（含對照參考實作、隨機測試） | — |
| document | 高（隨機編輯 vs 位元組模型、undo/redo、gap mask、存檔後 epoch） | S-Record 存檔經 Document 的路徑 |
| hexview | 中（輸入、游標、選取、格式化） | **繪製結果**（顏色、灰底空隙、紅字）、滑鼠、捲動、縮放 |
| textutil、find、dialogs | 中（解析與編碼） | 插入/填入對話框 |
| inspector、checksumdlg、compare | 中（數值與結果） | 比較頁同步捲動 |
| settings | 低（讀寫） | 可攜 INI 模式、語言切換 |
| mainwindow | 中（開檔、重複開檔、檢視切換、搜尋、編輯/復原、全部取代、HEX 位址/空隙、比較、F8） | 另存新檔、最近檔案、剪貼簿、拖放、關閉時詢問儲存 |
| about、i18n、build | 無 | 全部手動 |

---

## 5. 逐模組優化建議（掃描時觀察到的）

依「回歸風險 × 效益」排序，供之後一次處理一個模組：

1. **mainwindow（1843 行、依賴 13 個模組）**：風險最集中。可拆出「檔案流程」（開檔/存檔/最近檔案/重複開檔判斷 `sameFile`）與「搜尋流程」；匿名命名空間裡的 `sameFile`、`repeatPattern` 目前測不到，搬出來就能單元測試。
2. **dialogs.cpp 混合兩種東西**：純文字函式（textutil）和對話框放在同一檔，導致改對話框也被判定動到 textutil。建議把 textutil 移到 `src/core/textutil.*`，即可放進不需 GUI 的 `qbe_tests`。
3. **compare 的差異計算寫在 widget 裡**（`ComparePage::computeDiffs`）：抽到 core（兩個位元組陣列的差異區塊），可做大檔效能測試，畫面只負責顯示。
4. **hexview 繪製沒有自動驗證**：可用現有 `tools/shots.cpp` 產生固定截圖，和基準圖比對（golden image），防止顏色/排版回歸。
5. **檔案內容（Alt+Enter）在 UI 執行緒算整檔 CRC-32**：slicing-by-8 很快，256 MiB 約零點幾秒，優先度低；若之後支援更大檔案再改背景計算。

---

## 6. 掃描發現並修正的問題（1.0.2 發行）

- **跳至位址對話框（dialogs）**：開啟時「十六進位 / 十進位」兩個選項都沒選取。原因是四個 radio button 在加入 `QButtonGroup` 前同屬一個 parent，會自動互斥，勾選「檔案位移/位址」時把「十六進位」取消了。結果是輸入值被當成十進位：輸入 `1F00`（對話框提示的範例）顯示「不是有效的數字」，輸入 `804` 會跳到 0x324。修正：先建立群組再勾選。回歸測試：`ui_dialogs` 的「goto: Hexadecimal selected by default」。
