# browser_cleaner 彙整文件（規格、提示詞、UI 詳述、行為、建置）

整理日期：2026-12-22；更新日期：2026-12-23。本文把散在各處的說明與歷次提示詞集中在同一份，UI 部分以座標、顏色、狀態逐項描述。
細項文件仍各自保留：[spec.md](spec.md)（清理項目與假設）、[config.md](config.md)（XML）、[signing.md](signing.md)（簽章）。

## 目錄

1. 專案概要
2. 提示詞紀錄（含原始規格全文）
3. UI 詳細描述
4. 清理引擎與行為
5. CLI
6. 設定檔 browser_cleaner.xml
7. 排程、開機啟動、系統匣
8. 建置、測試、簽章
9. 假設與待驗證

---

## 1. 專案概要

| 項目 | 內容 |
| --- | --- |
| 名稱 | 瀏覽器與系統暫存清理工具（`browser_cleaner.exe`） |
| 技術 | MSVC C++17、Win32 API、GDI+、MSXML6、x64、`/MT`（靜態 CRT） |
| 目標 | Edge、Chrome、Brave、Opera、Firefox、使用者 `%TEMP%`、剪貼簿、資源回收筒 |
| 形態 | 單一 exe：無參數 = GUI，帶 `--run` / `--list` / `--help` = CLI |
| 作者 | 嘸用，https://github.com/mybobtw |
| 限制 | 全程禁用 PowerShell（建置腳本只用 cmd；憑證用 CryptoAPI 小程式建立） |

目錄：

```text
ccleaner/
├── README.md  AGENTS.md  CLAUDE.md  build.bat  .gitignore
├── assets/        icon.ico  logo.png  logo_source.jpeg(不進版控)
├── certs/         browser_cleaner_selfsigned.cer（本機公開憑證，不進版控）
├── docs/          all_in_one.md  spec.md  config.md  signing.md  prompts.md
├── src/           main  gui  ui_theme  tray  cleaner  process  sqlite_helper  scheduler  config_xml  util  app.rc
├── tests/         test_core.cpp
├── tools/         genver.cpp
└── build/         browser_cleaner.exe  browser_cleaner.xml  logs/   （皆不進版控）
```

| 模組 | 職責 |
| --- | --- |
| `main.cpp` | 參數解析、CLI、單一執行個體、GDI+/COM 初始化、啟動 GUI |
| `gui.cpp/.h` | 分層視窗、全自繪元件、Hit-Test、鍵盤、背景執行緒、進度 |
| `ui_theme.h` | 色彩、字型、尺寸常數 |
| `tray.cpp/.h` | 系統匣圖示、右鍵選單、氣泡通知 |
| `cleaner.cpp/.h` | 目標解析、刪除、SQLite/JSON 編輯、進度、摘要、記錄檔 |
| `process.cpp/.h` | 找程序、`WM_CLOSE` → `TerminateProcess` |
| `sqlite_helper.cpp/.h` | 以系統 `winsqlite3.dll` 安全修改資料庫 |
| `scheduler.cpp/.h` | 開機啟動（登錄檔）與工作排程器（`schtasks.exe`） |
| `config_xml.cpp/.h` | 設定模型與 MSXML6 讀寫 |
| `util.h` | UTF-8 轉換、路徑小工具 |

---

## 2. 提示詞紀錄

### 2.1 時間序列（使用者原話，本專案）

| # | 提示 | 結果 |
| --- | --- | --- |
| 1 | 初始化資料夾 | `git init -b main`、`.gitignore`、`AGENTS.md`、`CLAUDE.md`，首個 commit |
| 2 | （完整規格，見 2.2 節） | 實作清理引擎、GUI、CLI、排程、設定檔與測試 |
| 3 | Gemini_Generated_Image_….jpeg，設成 tray icon and logo | `assets/logo.png`、`assets/icon.ico`，嵌入 exe |
| 4 | 如果 PC 上，沒有安裝 firefox，程式也會出現？ | 說明原本固定列出五個瀏覽器 |
| 5 | 灰色不可勾 | 未安裝的瀏覽器灰色、不可勾、加「(未安裝)」 |
| 6 | 相關設定要用 XML 儲存之 | 補存「僅預覽」與圖表範圍 |
| 7 | 按下「儲存設定」，並無產生 .xml | 查出檔案放在上一層；狀態列顯示完整路徑 |
| 8 | 排程功能，直接利用 windows 排程工作器 | 確認一律走 `schtasks.exe` |
| 9 | 維持按儲存 | 排程／開機啟動維持按「儲存設定」才套用 |
| 10 | xml 要與程式在同一目錄 | 設定檔固定放在 exe 同目錄 |
| 11 | 在 CLI 下 /?，要按兩、三下 Enter，才會跳到 C:（附截圖） | CLI 輸出後補送 Enter 重繪提示字元 |
| 12 | 清理過程，要有顯示進度，用百分比表示之、經測試 %TEMP% 內檔案，沒有清除 | 百分比進度；`minAgeHours` 預設改 0（全清） |
| 13 | 這功能（折線圖）是如何得知？記錄在那？（附截圖） | 說明 `<RecentStats>` |
| 14 | 針對執行檔加入簽章 | 自簽憑證 + `build.bat` 可選簽署（`SIGN_SHA1`） |
| 15 | 已關閉，請簽署 | 簽署 `build\browser_cleaner.exe` |
| 16 | 匯整所有文件及提示詞，尤其 UI 部份，更要詳細描敘 to .md | `docs/all_in_one.md` |
| 17 | xml 的主檔案，要與程式的檔名相同 | 設定檔改名為 `browser_cleaner.xml` |
| 18 | 檔案版本，以年月日_時分秒為主、產品名稱，請自動補上（附截圖） | exe 版本資源（建置時間、`Browser Cleaner`） |
| 19 | CLI 的指令要如何下？ | 說明 CLI 用法與結束代碼 |
| 20 | 建立 GitHub 遠端並 push | 建立私人倉庫 `mybobtw/ccleaner` 並推送 |
| 21 | `start /wait "" browser_cleaner.exe --run --quiet`，要再清理 %temp%，要如何改？ | 說明 `--include-temp`、`--browser temp` |
| 22 | CLI 加上進度顯示 | CLI 主控台即時進度條 |
| 23 | UI 中，清理暫存檔中，要能指定清理的日數 | GUI「暫存檔天數」（全部／1／3／…／365 天） |
| 24 | 預設是不管時間，全清除 | 確認預設本來就是「全部」 |
| 25 | CLI 也加上天數參數 | `--temp-days <N>` |
| 26 | 紅框內的文字沒有置中（附截圖） | 天數數值置中 |
| 27 | 刪除不必要的檔案，並重新上傳到 github | 刪除多餘圖檔與編譯中間檔；倉庫已同步 |
| 28 | upload github and public | 倉庫改為公開 |
| 29 | .exe upload github | 建立 GitHub Release 並附上簽署的 exe |
| 30 | MIT LICENSE 是啥？ | 說明 MIT 授權 |
| 31 | 加上 MIT license | 新增 `license`，README 加授權一節 |
| 32 | 把 README 更新到最新功能 | README 加功能清單、簽署、範例 |
| 33 | 發布新版 Release 附上最新 exe | 發布新版 Release |
| 34 | 刪除舊版 Release v20261222_114340 | 刪除該 Release 與標籤 |
| 35 | add hash aes256 | 澄清後改為 SHA-256：`build.bat` 產生 `.sha256`，Release 附上 |
| 36 | 刪除舊版 Release v20261222_120314 | 刪除該 Release 與標籤 |
| 37 | 刪除不必要的檔案 | 刪除 `build\obj` |
| 38 | 加一個清理的項目：要能清除「執行」中的歷史記錄（附截圖） | 新增項目 `runmru`（清除 Win+R 的 RunMRU） |
| 39 | 清理項目，強制按下「儲存設定」，方生效，如果只是任一勾選項目，沒有最終的，按下「儲存設定」，則相關設定就不會生效 | 所有設定按「儲存設定」才生效；立即清理只用已儲存設定 |
| 40 | 預設會清理：「執行」歷史記錄 | 確認預設本來就勾選 |
| 41 | 發布新版 Release 附上最新 exe | 發布 `v20261222_135400` |
| 42 | 刪除舊版 Release v20261222_120444 | 刪除該 Release 與標籤 |
| 43 | 再試一次模擬點擊驗證儲存才生效 | 被自動模式擋下；改由使用者授權／手動驗證 |
| 44 | 整理所有提示詞並儲存成 .md | 本文 |
| 45 | 分析 | 分析架構與缺陷 |
| 46 | 修第 1 到 4 項 | 排程可與 GUI 並存；Cookie 白名單、僅預覽、路徑防護修正（commit `35b878a`） |
| 47 | 檢查是否有木馬程式的行為？ | 原始碼與匯入表檢查未見木馬行為；未做防毒掃描 |
| 48 | push 到 GitHub | 推送 `35b878a` |
| 49 | 修掉 docs/all_in_one.md 的清理項目數量 15→16 | 更正數量（commit `f18b8bb`） |
| 50 | push 到 GitHub | 推送 `f18b8bb` |
| 51 | 修掉第 272 行的「變更立即存檔」 | 改為按「儲存設定」才生效（commit `9daf576`） |
| 52 | commit and push github , release | 發布 `v20261223_081945` |
| 53 | 更新相關文件，並寫入 .md | 本次文件更新 |
| 54 | 加入清理功能目標：剪貼簿、資源回收筒 | 新增項目 `clipboard`、`recyclebin`（預設不勾） |
| 55 | 剪貼簿、資源回收筒，預設要打勾 | `clipboard`、`recyclebin` 改為預設勾選 |
| 56 | 不得使用 PowerShell；編譯、簽章、檔案資訊、SHA-256、木馬行為檢查 | 只用 cmd／bash；`build.bat` 停用 VS 遙測（原本會啟動 PowerShell）；結果見 [security_check.md](security_check.md) |
| 57 | 整理目錄、更新文件、刪除不必要檔案、commit、push、release | 刪除建置中間檔；發布新版 |

完整版（含工作規範與原規格差異）見 [prompts.md](prompts.md)。

### 2.2 原始規格（使用者提供，全文）

````text
請依據以下完整規格，在本機專案目錄建立並實作 Windows 瀏覽器與系統暫存清理工具（MSVC C++ / Win32 API / GDI+ / x64）。

## 1. 語言、規範與交付限制
- 回覆、說明與註解一律使用正體中文（台灣慣用語）；程式碼、指令、識別碼、錯誤訊息與 Commit Message 保持英文原樣。
- 嚴禁使用任何 PowerShell 指令或功能。
- 檔案名稱全小寫（僅保留 `README.md`、`AGENTS.md`、`CLAUDE.md`、`GEMINI.md`、`SKILL.md`）。
- 除根目錄 `README.md` 外，所有 `.md` 文件放 `\docs`；編譯後 `.exe` 放 `\build\browser_cleaner.exe`。
- 單一執行個體防呆（Named Mutex：`Local\BrowserCleaner_SingleInstance_Mutex`），GUI 重複啟動喚醒既有視窗，CLI 回傳結束代碼 `2`。
- 不需要數位簽章；作者：嘸用，GitHub：`https://github.com/mybobtw`。

## 2. 專案目錄結構
```text
browser_cleaner/
├── README.md
├── config.xml
├── build/
│   └── browser_cleaner.exe
├── docs/
│   └── spec.md
└── src/
    ├── main.cpp
    ├── ui_theme.h
    ├── gui.h / gui.cpp
    ├── tray.h / tray.cpp
    ├── cleaner.h / cleaner.cpp
    ├── process.h / process.cpp
    ├── sqlite_helper.h / sqlite_helper.cpp
    ├── scheduler.h / scheduler.cpp
    └── config_xml.h / config_xml.cpp
```

## 3. 目標瀏覽器與關閉策略
- 支援目標：Edge Chromium (`msedge.exe`)、Google Chrome (`chrome.exe`)、Brave (`brave.exe`)、Opera (`opera.exe`)、Firefox (`firefox.exe`)，以及 `%TEMP%`（保留根目錄）。
- 支援 Chromium 系多 Profile（`Default`、`Profile *`）、Firefox 多子目錄，以及 `config.xml` 的 `<CustomPaths>`。
- 關閉流程：先送 `WM_CLOSE` 等待 `GracefulTimeoutMs`（預設 `3000 ms`）→ 仍未結束再以 Toolhelp32 + `TerminateProcess` 強制關閉（上限 `ForceTimeoutMs` 預設 `5000 ms`）。

## 4. 清理項目與預設勾選（皆保留 CheckBox）
- **預設不清除（`checked="false"`）**：儲存的密碼、儲存的表單資訊、書籤備份、Cookie（手動勾選清除時套用 `<CookieWhitelist>`）。
- **預設清除（`checked="true"`）**：計量暫存檔案、網際網路歷程記錄、網際網路快取、工作階段、網站偏好設定、當機報告、即時定位、下載歷程記錄、最後下載位置、精簡資料庫、使用者暫存檔（`%TEMP%`）、「執行」歷史記錄（Win+R，刪除 `HKCU\...\Explorer\RunMRU` 的所有值）。
- SQLite 安全操作：修改或 `VACUUM` 前建立同目錄 `.tmp` 備份；失敗自動還原；成功後移除 `.tmp`、`-wal`、`-shm`。遇鎖定檔略過並計數。

## 5. UI 視覺與繪圖規格（方案 A：全自繪 + Hit-Test）
- 單一無邊框分層視窗（`WS_POPUP | WS_CLIPCHILDREN`、`WS_EX_LAYERED`、`UpdateLayeredWindow`），四周預留 `12px` 畫外圍暖琥珀黃半透明光暈。
- 背景：深海軍藍 `RGB(15, 30, 54)`（`#0F1E36`）微幅漸層、`16px` 圓角、`1px` 邊框 `ARGB(31, 255, 255, 255)`。
- 配色：主數字/強調 `RGB(255, 209, 102)`（`#FFD166`）、輔助文字 `RGB(203, 213, 225)`（`#CBD5E1`）、折線圖 `RGB(96, 165, 250)`（`#60A5FA`）。
- 字型：中文標籤/按鈕/說明用 `Microsoft JhengHei UI` `14px`；容量/數值/耗時/座標軸用等寬 `Cascadia Mono`（fallback `Consolas`）`14px`，主摘要釋放容量特例 `24px` 粗體。
- 繪圖：GDI+ `SmoothingModeAntiAlias`、三層 Bitmap 快取（底圖快取、影格緩衝、單次輸出）、`WM_ERASEBKGND` 回傳 `1`、`SetTimer`（`50ms`–`100ms`）節流、Per-Monitor DPI Aware v2、`WM_DPICHANGED` / `WM_SIZE` 重排、RAII 釋放所有 GDI+ 資源。
- 互動：自繪 CheckBox/按鈕/折線圖按鈕（`DrawCurve`）+ Hit-Test + 鍵盤（`Tab`/`Space`/`Enter`）+ 拖曳（`WM_NCHITTEST`）+ 系統匣（`Shell_NotifyIconW`，右鍵「顯示視窗 / 立即清理 / 結束」）。
- 完成提示：主摘要顯示此次清除容量（1024 進位自動轉 `B/KB/MB/GB`），狀態列與系統匣氣泡通知顯示完整摘要，並寫入 `<RecentStats>` 更新折線圖。

## 6. CLI、排程與 XML 設定
- CLI 啟動呼叫 `SetConsoleOutputCP(CP_UTF8)`，固定欄寬對齊 `--help` 畫面；支援 `--run`、`--list`、`--browser`、`--config`、`--no-kill`、`--dry-run`、`--include-temp`、`--skip-temp`、`--quiet`、`--help`。
- 結束代碼：`0` 成功、`1` 部分失敗、`2` 重複執行、`3` 參數或 XML 異常。
- 清理結束固定輸出摘要行（含 `--dry-run` 區分）。
- 開機啟動寫入 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`；每日/每週排程透過 Task Scheduler COM API 或 `schtasks.exe` 呼叫 `--run --quiet`。
- `config.xml` 以 MSXML6 讀寫，包含 `<General>`（含 `<LogRetentionDays>`）、`<Schedule>`、`<Browsers>`、`<CustomPaths>`、`<CookieWhitelist>`、`<SystemPaths>`（含 `minAgeHours` 與 `<Exclude>`）、`<Items>`、`<RecentStats>`。

請先輸出完整程式碼與建置指令（`cl.exe` / `msbuild`），並附上已知假設與待驗證項目。
````

與原規格的差異（皆由後續提示決定）：

- 規格要求 `browser_cleaner.xml` 在專案根目錄；第 10 項提示改為「與 exe 同目錄」（`build\browser_cleaner.xml`）。
- 規格寫「不需要數位簽章」；第 14 項提示要求後加入可選的自簽章。
- 額外加入 `--tray`（開機啟動用）、`util.h`、`tests/`、`build.bat`。

---

## 3. UI 詳細描述

座標單位為「邏輯像素」（96 DPI 下 = 實際像素），原點是**卡片左上角**（不含外圍光暈）。實際繪製時乘上 `dpi/96`，並加上 12 px 光暈邊界。

### 3.1 視窗

| 項目 | 值 |
| --- | --- |
| 視窗類別 | `BrowserCleanerWnd` |
| 樣式 | `WS_POPUP \| WS_CLIPCHILDREN`；擴充 `WS_EX_LAYERED \| WS_EX_APPWINDOW`（工作列會出現） |
| 卡片大小 | 780 × 660 |
| 視窗大小 | (780 + 2×12) × (660 + 2×12) = **804 × 684**（100% DPI） |
| 初始位置 | 主螢幕工作區置中 |
| 標題列 | 卡片 y = 0–48；除按鈕外的區域回傳 `HTCAPTION`，可拖曳；其餘回傳 `HTCLIENT`；光暈外緣透明處由分層視窗的 alpha 自動穿透 |
| 圖示 | 視窗類別大圖示、系統匣小圖示，皆來自內嵌 `icon.ico`（資源 ID 1） |
| 關閉 | 右上 ✕ = 結束程式（捨棄未儲存的變更，不存檔、不套用）；`–` = 隱藏到系統匣 |

### 3.2 色彩

| 用途 | 值 |
| --- | --- |
| 卡片底色（上→下漸層） | `RGB(20,38,66)` → `RGB(15,30,54)`（`#0F1E36`） |
| 卡片邊框 | `ARGB(31,255,255,255)`，1 px |
| 強調／主要數字／標題 | `#FFD166` = `RGB(255,209,102)` |
| 輔助文字 | `#CBD5E1` = `RGB(203,213,225)` |
| 折線、次要按鈕 | `#60A5FA` = `RGB(96,165,250)` |
| 光暈 | `RGB(255,176,60)`，alpha 見 3.4 |
| 關閉鈕 hover | `ARGB(210,239,68,68)` |
| 面板底 / 邊 | `ARGB(16,255,255,255)` / `ARGB(28,255,255,255)` |
| 停用狀態 | 元件原 alpha × 0.42 |

### 3.3 字型（皆 `UnitPixel`，乘 DPI 縮放）

| 用途 | 字型 | 大小 |
| --- | --- | --- |
| 標籤、按鈕、說明、狀態列 | `Microsoft JhengHei UI` | 14 px（標題與區段標題用粗體） |
| 容量、數值、耗時、座標軸、時間欄 | `Cascadia Mono`，找不到則 `Consolas` | 14 px |
| 主摘要（釋放容量／百分比） | 同上等寬 | **24 px 粗體** |

文字用 `TextRenderingHintAntiAlias`（分層視窗的 PARGB 不適用 ClearType），`StringFormat::GenericTypographic` + `NoWrap`。

### 3.4 繪圖管線（三層快取）

1. **底圖快取 `base`**（`Bitmap`，32bpp PARGB）：僅在建立／DPI 變更時重畫。內容依序為：光暈 → 卡片漸層 → 邊框 → logo → 標題 → 兩條分隔線（y=48、y=618）→ 區段標題 → 兩個面板底框 → 圖表標題 → 圖表格線。
2. **影格緩衝 `frame`**（`Bitmap`，32bpp PARGB）：每影格先以 `CompositingModeSourceCopy` 貼上 `base`，再切回 `SourceOver` 疊上動態內容（摘要、折線圖、所有元件、狀態列）。
3. **單次輸出 `dib`**（`CreateDIBSection` 32bpp 由上而下）：把 `frame` 以 `LockBits` 逐列 `memcpy` 進 DIB，呼叫一次 `UpdateLayeredWindow(ULW_ALPHA, AC_SRC_ALPHA)` 完成輸出。

其他繪圖規則：

- `SmoothingModeAntiAlias`；`WM_ERASEBKGND` 回傳 1；`WM_PAINT` 只做 Begin/EndPaint。
- **節流**：`SetTimer(60 ms)`。任何狀態變化只設 `dirty` 旗標，計時器觸發才重畫；清理進行中每個 tick 都重畫（進度條）。視窗隱藏時不繪製。
- **光暈**：12 圈由內而外的圓角矩形描邊，每圈外擴 1×scale、線寬 2×scale，alpha = `46·t² + 2`（`t` 由 1 漸減到 0），疊在卡片之下。
- **DPI**：Per-Monitor DPI Aware v2（程式啟動時 `SetProcessDpiAwarenessContext`）。`WM_DPICHANGED` 重建三層快取與字型並依建議矩形移動；`WM_SIZE` 標記重繪。
- **資源釋放**：GDI+ 物件皆為區域變數或 `unique_ptr`（RAII）；結束時依序釋放 `base`/`frame`/字型/字型家族、DIB、記憶體 DC、圖示、logo。

### 3.5 版面（邏輯座標）

```text
x:  0 ........ 20 ........................ 440 ................... 780
y=0    ┌ 標題列 (logo 16,10 28×28；標題 x=54；–  696,8 32×32；✕ 736,8 32×32) ┐
y=48   ├──────────────────────────── 分隔線 ───────────────────────────────┤
y=56   │ ▌清理項目                         ▌目標瀏覽器                      │
y=84   │ [18 個勾選項 兩欄 x=20 / x=220]    [5 個瀏覽器 x=440]               │
y=230  │                                    ▌排程與啟動                      │
y=262  │                                    [啟用排程] [每日|每週]           │
y=292  │                                    時間 [-]HH[+] : [-]MM[+]        │
y=322  │ [全選][全不選][預設值] (y=354)       [一][二][三][四][五][六][日]    │
y=356  │                                    [開機自動啟動] [僅預覽]          │
y=392  │ ┌ 本次釋放容量 (20,392 360×170) ┐   ┌ 近期清理量 (400,392 360×170) ┐ │
y=574  │ [立即清理] [儲存設定]                                              │
y=618  ├──────────────────────────── 分隔線 ───────────────────────────────┤
y=624  │ 狀態列 (x=20, 740×28)                                              │
y=660  └─────────────────────────────────────────────────────────────────────┘
```

#### 區段標題

左側 3×16 的琥珀色圓角直條，文字在 x+12，粗體 14 px。三個：「清理項目」(20,56)、「目標瀏覽器」(440,56)、「排程與啟動」(440,230)。

#### 清理項目（18 個 CheckBox，每個 196×26）

左欄 x=20、右欄 x=220，列高 26，第 `i` 項 y = 84 + 26·(i 於欄內的列數)。順序：

| 左欄（y=84…292） | 右欄（y=84…292） |
| --- | --- |
| 計量暫存檔案、網際網路歷程記錄、網際網路快取、工作階段、網站偏好設定、當機報告、即時定位、下載歷程記錄、最後下載位置 | 精簡資料庫、使用者暫存檔(%TEMP%)、「執行」歷史記錄、儲存的密碼、儲存的表單資訊、書籤備份、Cookie、剪貼簿、資源回收筒 |

預設：前 12 項與最後 2 項（剪貼簿、資源回收筒）勾選，中間 4 項（密碼、表單、書籤備份、Cookie）不勾。舊設定檔沒有 `clipboard`、`recyclebin` 時視為勾選，下次清理（含排程）就會清除剪貼簿與資源回收筒。

右欄清單下方一列（y=320）是「暫存檔天數」：標籤 (224,320,76×28)、`-` (302, 24×28)、數值 (330, 52×28，置中)、`+` (384, 24×28)。數值依序在 `全部、1、3、7、14、30、60、90、180、365 天` 之間切換（`全部` = 0 = 不看檔案年齡）；只清除最後修改時間早於 N 天前的暫存檔。換算成 XML 的 `SystemPaths@minAgeHours`（天 × 24）。「使用者暫存檔」未勾選時，兩個按鈕灰化。變更後要按「儲存設定」才存檔並生效。

清單下方（y=354，各 92×30，次要樣式）：「全選」(20)、「全不選」(120)、「預設值」(220)。

#### 目標瀏覽器（5 個 CheckBox，150×28，x=440，y=84+28·i）

Edge、Chrome、Brave、Opera、Firefox。啟動時偵測各瀏覽器資料夾是否存在：
**不存在 → 灰色、不可勾（Hit-Test 與 Tab 皆略過）、勾選畫為未勾、文字加「 (未安裝)」**；設定檔中的啟用值不被改動，之後安裝了會自動恢復。

#### 排程與啟動

| 列 | 元件 |
| --- | --- |
| y=262 | CheckBox「啟用排程」(440, 110×28)；晶片「每日／每週」(560, 70×28)，點擊切換 |
| y=292 | 標籤「時間」(440, 44)；`-`(490, 24×28)、`HH`(516, 30)、`+`(548, 24)、`:`(574, 10)、`-`(588)、`MM`(614, 30)、`+`(646)。小時 ±1（循環 0–23），分鐘 ±5（循環 0–55） |
| y=322 | 7 個星期晶片 一…日，x=440+44·i，40×28；**僅「每週」時可點**（每日時灰化）；至少保留一天（取消最後一天無效） |
| y=356 | CheckBox「開機自動啟動」(440, 140×28)、「僅預覽 (dry-run)」(590, 170×28) |

#### 摘要面板（20,392，360×170，圓角 10）

| 位置 | 內容 |
| --- | --- |
| (36,398) 330×26 | 說明（粗體）：待機「本次釋放容量」；預覽完成「預覽：可釋放容量（未刪除）」；執行中「處理中…」 |
| (36,426) 330×44 | **主數字**（24 px 粗體等寬、琥珀色）：尚未執行 `—`；完成 = `FormatBytes`（1024 進位，B/KB/MB/GB/TB，KB 以上兩位小數）；**執行中 = `NN%`** |
| 執行中 (36,486) 328×6 | **確定式進度條**：灰底圓角軌道，琥珀色填滿寬度 = 百分比 |
| 完成後 y=480 / 504 / 528 | 等寬三行：`檔案 N  略過 N`、`失敗 N  資料庫/設定 N`、`耗時 x.xx s` |
| 尚未執行 | 「尚未執行」淡色字 |

#### 折線圖面板（400,392，360×170）

| 位置 | 內容 |
| --- | --- |
| (416,396) | 標題「近期清理量」 |
| (664,398) 88×24 | 範圍晶片「近 14 次／近 7 次」，點擊切換；按「儲存設定」才存檔 |
| plot (484,428) 260×104 | 繪圖區；水平格線在 y=428、480、532（`ARGB(26,255,255,255)`） |
| Y 軸 | 右對齊於 x=404、寬 76：上端 = 區間最大值，下端 `0 B`（等寬 14 px） |
| X 軸 | y=536：左為第一筆月-日、右為最後一筆（只有一筆則只顯示一個） |
| 曲線 | ≥3 點：`Graphics::DrawCurve`（張力 0.4，圓角連接，藍色 2.2 px）；2 點：直線；1 點：只畫點；裁剪於 plot ±8 px，避免曲線過衝跑出面板 |
| 資料點 | 直徑 8 的琥珀圓點 + 1.5 px 海軍藍外環 |
| 無資料 | 「尚無清理紀錄」置中淡色 |

資料來源：`browser_cleaner.xml` 的 `<RecentStats>`（見 6.3）；Y 軸以區間最大值為頂，因此最大那筆永遠貼頂。

#### 動作按鈕（y=574，高 40）與狀態列

| 元件 | 位置 | 樣式 |
| --- | --- | --- |
| 立即清理 | (20, 150×40) | 主要（琥珀實心、海軍藍粗體字）；執行中文字改「清理中…」且停用 |
| 儲存設定 | (182, 120×40) | 次要（藍色半透明填色 + 藍框） |
| 狀態列 | (20,624) 740×28 | 單行、超長以「…」截斷；顯示最新一行記錄、完成摘要、儲存結果（含 `browser_cleaner.xml` 完整路徑）、錯誤訊息 |

### 3.6 元件外觀與狀態

| 元件 | 一般 | hover | 按下 | 停用 | 備註 |
| --- | --- | --- | --- | --- | --- |
| **CheckBox** | 18×18、圓角 4、框 `Text2(150)`、底 `ARGB(26,255,255,255)` | 框與文字轉琥珀 | – | 整體 ×0.42 | 勾選：琥珀底 + 海軍藍 2.4 px 圓頭勾；文字距方框 30 px |
| **主要按鈕** | 琥珀 alpha 235 | 琥珀 255 | 較深琥珀 | ×0.42 | 文字海軍藍、粗體 |
| **次要按鈕/晶片** | 藍 alpha 38 + 藍框 | alpha 70 | alpha 90 | ×0.42 | 文字淡藍 `RGB(219,234,254)` |
| **幽靈按鈕** | 白 alpha 14 + 灰框 | alpha 30 | alpha 40 | ×0.42 | 全選／全不選／預設值／`+` `-` |
| **星期晶片** | 白 alpha 14 + 灰框 | alpha 34 | – | 每日時 ×0.42 | 勾選：琥珀實心、海軍藍字 |
| **標題鈕** | 灰色線條圖示 | 關閉：紅底白 ✕；最小化：白 alpha 40 底 | – | – | 圖示線寬 1.8、圓頭 |
| **標籤**（時間欄等） | 等寬或一般字、輔助色 | – | – | – | 不參與 Hit-Test 與 Tab |

**焦點框**：鍵盤焦點所在元件外圍畫琥珀 alpha 170、1.2 px 的虛線圓角框（CheckBox 框住整列）。滑鼠按下會清除焦點框。

### 3.7 互動規則

- **Hit-Test**：把滑鼠位置換算成邏輯座標（扣光暈、除 DPI），由後往前比對可用元件矩形；停用與標籤不命中。
- **滑鼠**：`WM_MOUSEMOVE` 更新 hover（`TrackMouseEvent(TME_LEAVE)` 負責離開）；按下記錄目標並 `SetCapture`；**放開時仍在同一元件上才觸發**。hover 於元件時游標為手形。
- **鍵盤**：`Tab` / `Shift+Tab` 在可用元件間循環；`Space` 觸發焦點元件；`Enter`：焦點在按鈕/晶片時觸發它，否則等於「立即清理」。
- **拖曳**：標題列空白處（`WM_NCHITTEST` → `HTCAPTION`）。
- **儲存才生效**：畫面上的勾選、時間、天數、僅預覽、圖表範圍只改「工作中」的設定；按「儲存設定」才寫入 `browser_cleaner.xml`，並套用排程與開機啟動。未儲存時按鈕顯示「儲存設定 *」，狀態列提示「有未儲存的變更，按「儲存設定」才會生效」。「立即清理」、系統匣「立即清理」與排程只使用**已儲存**的設定；結束程式會捨棄未儲存的變更（不會自動存、也不會套用排程）。清理完成後重新讀檔、只附加 `<RecentStats>`（未儲存的變更不會寫入，CLI 的記錄也不會被蓋掉）。
- **清理執行**：在背景執行緒進行；GUI 以計時器重畫。進度回報由 `RunClean` 的 `ProgressFn` 傳回；`WM_APP+2` 通知完成，主執行緒再更新摘要、`RecentStats`、記錄檔、氣泡。
- **單一執行個體**：重複啟動 → 對既有視窗送註冊訊息 `BrowserCleaner_ShowMe`，既有視窗顯示並取得前景（即使縮在系統匣）。另有清理鎖 `Local\BrowserCleaner_Clean_Mutex`，GUI 與 `--run` 同一時間只有一個能清理；取不到時 GUI 顯示提示、不執行。
- **`--tray`**：啟動後只建立系統匣圖示，不顯示視窗（開機啟動用）。

### 3.8 系統匣

| 項目 | 行為 |
| --- | --- |
| 圖示 | 內嵌 `icon.ico` 小尺寸；提示文字「瀏覽器與系統暫存清理工具」 |
| 左鍵 | 顯示視窗並取得前景 |
| 右鍵選單 | 「顯示視窗」「立即清理」（分隔線）「結束」 |
| 氣泡 | 清理／預覽完成時顯示摘要行 |
| 重建 | 收到 `TaskbarCreated` 時重新加入（檔案總管重啟後） |

### 3.9 圖示與 logo

來源為使用者提供的 Gemini 圖（`assets/logo_source.jpeg`，2048×2048，圓角方塊內含掃帚＋地球）。以 GDI+ 裁出卡片範圍、套 12.5% 圓角遮罩（四角透明），輸出：

- `assets/logo.png`：256×256，作為 RCDATA 資源（ID 2）內嵌，GUI 標題列以 28×28 高品質縮放繪製，README 也使用。
- `assets/icon.ico`：16、24、32、48、64、128、256（PNG-in-ICO），作為 ICON 資源（ID 1）：exe 檔案圖示、視窗圖示、系統匣圖示。

---

## 4. 清理引擎與行為

### 4.1 流程（`RunClean`）

1. 決定是否清 `%TEMP%`：`--skip-temp` 否；`--include-temp` 是；有 `--browser` 時看是否列了 `temp`；否則看「使用者暫存檔」項目是否勾選。
2. 篩出目標：`--browser` 指定的，或設定檔啟用的；且資料夾存在、且至少勾了一個瀏覽器項目。
3. 計算總步數（用於百分比）：每個「目標 × 已勾項目」一步 + `%TEMP%` 路徑最上層每個項目一步。
4. 若非 `--dry-run`、非 `--no-kill`、`KillBrowsers=true`：關閉執行中的目標瀏覽器（`WM_CLOSE` → 等 `GracefulTimeoutMs` → `TerminateProcess` → 等 `ForceTimeoutMs`）。
5. 逐瀏覽器、逐 Profile、依項目順序處理；「精簡資料庫」永遠最後（讓 `VACUUM` 縮掉前面刪除留下的空間）。
6. 清「執行」歷史記錄（有 `--browser` 時看是否列了 `runmru`；否則看是否勾選）。
7. 清剪貼簿（`clipboard`，判斷方式同上；有內容才清）。
8. 清空資源回收筒（`recyclebin`，判斷方式同上；先查詢，空的就不動作）。
9. 清 `%TEMP%`（及 `SystemPaths` 其他路徑）。
10. 回傳摘要；進度固定結尾到 100%。

### 4.2 刪除與安全

- 永不跟隨 junction／symlink；唯讀屬性會先清除；鎖定或拒絕存取 → 計入「略過」，其他錯誤 → 計入「失敗」。
- `%TEMP%` 類路徑中拒絕的路徑（先正規化：`/`、`.`、`..`、結尾的點、8.3 短檔名、junction、SUBST 磁碟）：磁碟根目錄；Windows（`Windows\Temp` 除外）與 Program Files 連同其子資料夾；使用者目錄、AppData（Local／Roaming／LocalLow）、ProgramData、Public、OneDrive、桌面／文件／下載／圖片／音樂／影片這些資料夾本身及其任何上層。其他子資料夾（含 `%LOCALAPPDATA%\Temp`）允許。
- Cookie 白名單：可寫網域、`*.網域`、網址或中文網域；保留該網域、子網域與上層網域。任一項目無法辨識 → 完全不清 Cookie、計 1 次失敗。
- `minAgeHours`（預設 **0** = 所有檔案；設 24 則只刪 24 小時以上未修改者）以最後修改時間判斷；`<Exclude>` 萬用字元（`*` `?`，不分大小寫）比對檔名或完整路徑，命中的檔案或資料夾整個跳過；根目錄保留。
- 剪貼簿：只清目前內容，不清 Win+V 剪貼簿歷程記錄；被占用時重試約 0.5 秒，仍失敗 → 略過。
- 資源回收筒：包含所有磁碟，無法復原，不顯示確認視窗；項目數計入「檔案」（一個資料夾算一項），大小計入釋放容量；清空後仍留下的項目計入「略過」，呼叫失敗計入「失敗」。
- 預覽（`--dry-run`／僅預覽）對剪貼簿與資源回收筒只查詢、不清除。

### 4.3 SQLite

用系統 `winsqlite3.dll`（執行期載入）。先處理待合併的 WAL，再複製 `<db>.tmp` 備份；單一交易執行；表／欄位不存在（`no such …`）的語句略過；其他錯誤 → 還原備份；鎖定 → 略過；成功 → 刪除 `.tmp`、`-wal`、`-shm`。

### 4.4 各項目對應檔案

見 [spec.md](spec.md) 的對照表（Chromium 系與 Firefox 各自的檔案、資料表）。

### 4.5 摘要行

```text
摘要: 已釋放 12.34 MB | 檔案 120 | 略過 3 | 失敗 0 | 資料庫/設定 4 | 耗時 1.23 s
[DRY-RUN] 摘要: 可釋放 12.34 MB | …
```

記錄檔：`logs\cleaner_YYYYMMDD.log`（與設定檔同目錄），依 `LogRetentionDays` 清除舊檔。

---

## 5. CLI

| 選項 | 說明 |
| --- | --- |
| （無參數） | 啟動 GUI |
| `--run` | 依設定檔清理；已儲存「僅預覽」時只預覽 |
| `--list` | 列出目標、Profile、是否已安裝、是否執行中，以及 18 個項目的預設與目前勾選 |
| `--browser <id,...>` | 只處理指定目標：`edge chrome brave opera firefox temp runmru clipboard recyclebin` 或自訂名稱（小寫、空白換底線） |
| `--config <path>` | 指定設定檔 |
| `--no-kill` | 不關閉瀏覽器 |
| `--dry-run` | 只統計，不刪除、不修改（已儲存「僅預覽」時不加也一樣） |
| `--include-temp` / `--skip-temp` | 強制清／略過 `%TEMP%`（不可同時） |
| `--temp-days <N>` | 只清除 N 天前（最後修改時間）的暫存檔；`0` = 全部；只影響這一次，不改設定檔 |
| `--quiet` | 只輸出摘要行 |
| `--tray` | GUI 啟動後縮到系統匣 |
| `--help` / `-h` / `/?` | 說明 |

- 輸出：呼叫 `SetConsoleOutputCP(CP_UTF8)`；`--help` 以顯示寬度（CJK 算 2 欄）對齊；每行記錄前綴 `[ 45%]` 進度（`--quiet` 不輸出）。
- 結束代碼：`0` 成功；`1` 部分失敗（有錯誤，含 Cookie 白名單有無法辨識的項目）；`2` 另一個清理正在進行（GUI 閒置開著不算）；`3` 參數錯誤（含 `--temp-days` 不是 0–365 的整數）、`--include-temp` 與 `--skip-temp` 並用、修飾選項未搭配 `--run`、未知目標 ID、XML 異常。
- 修飾選項（`--dry-run` 等）必須搭配 `--run`（`--list` 容許 `--browser`）。
- **GUI 子系統**：用 `AttachConsole(ATTACH_PARENT_PROCESS)` 輸出；cmd 不會等待，所以輸出完畢後對父主控台補送一次 Enter 讓提示字元重繪（重新導向時不補送）。要取得 `%errorlevel%` 請用 `start /wait "" browser_cleaner.exe --run`。

---

## 6. 設定檔 browser_cleaner.xml

### 6.1 位置

固定在 **exe 同一目錄，檔名與 exe 相同**（`build\browser_cleaner.xml`）；`--config` 可覆寫。不存在時用預設值；按「儲存設定」或清理完成寫入記錄時建立。寫入採「寫 `.tmp` → `MoveFileEx` 取代」。損毀（XML 錯誤、數值／列舉不合法、DTD、根節點錯誤）：CLI 結束代碼 3；GUI 用預設值並把原檔備份成 `browser_cleaner.xml.bad`。

### 6.2 結構

```xml
<?xml version="1.0" encoding="UTF-8"?>
<BrowserCleaner version="1">
  <General>
    <GracefulTimeoutMs>3000</GracefulTimeoutMs>
    <ForceTimeoutMs>5000</ForceTimeoutMs>
    <LogRetentionDays>30</LogRetentionDays>
    <Autostart>false</Autostart>
    <KillBrowsers>true</KillBrowsers>
    <DryRun>false</DryRun>
    <ChartPoints>14</ChartPoints>
  </General>
  <Schedule enabled="false" type="daily" time="03:00" days="MON"/>
  <Browsers><Browser id="edge" enabled="true"/> … </Browsers>
  <CustomPaths><Path name="…" type="chromium|firefox" exe="…" enabled="true">路徑</Path></CustomPaths>
  <CookieWhitelist><Domain>example.com</Domain></CookieWhitelist>
  <SystemPaths minAgeHours="0"><Path>%TEMP%</Path><Exclude>*.lock</Exclude></SystemPaths>
  <Items><Item id="history" checked="true"/> … 共 18 個 …</Items>
  <RecentStats><Run time="2026-12-22T11:08:04" bytes="5874991829"/></RecentStats>
</BrowserCleaner>
```

欄位說明見 [config.md](config.md)。

### 6.3 折線圖資料（`<RecentStats>`）

- 每次**真正清理**完成（GUI「立即清理」或 CLI `--run`）新增一筆：`time` = 完成時間（本地時間 ISO）、`bytes` = 釋放容量。
- `--dry-run`／「僅預覽」不記錄。
- 寫入前重新讀檔再附加，GUI 與 CLI 的記錄、設定互不覆蓋。
- 最多保留 30 筆（超過刪最舊）；圖上畫最後 7 或 14 筆（`ChartPoints`）。
- 重置圖表：刪掉 `<Run>` 行或整個 `browser_cleaner.xml`。

---

## 7. 排程、開機啟動、系統匣

| 功能 | 實作 | 時機 |
| --- | --- | --- |
| 開機啟動 | `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\BrowserCleaner` = `"<exe>" --tray` | 按「儲存設定」 |
| 每日／每週排程 | 直接使用 Windows **工作排程器**：`schtasks.exe /Create /TN BrowserCleaner /TR "\"<exe>\" --run --quiet" /SC DAILY\|WEEKLY [/D MON,…] /ST HH:MM /F` | 同上 |
| 停用排程 | `/Query` 確認存在後 `/Delete /TN BrowserCleaner /F` | 同上 |

設定值（勾選、時間、星期）只有按「儲存設定」才寫入 XML 並套用到 Windows（建立／更新／刪除工作與登錄值）；結束程式不再自動補套用。GUI 啟動時以登錄檔的實際狀態顯示「開機自動啟動」。

---

## 8. 建置、測試、簽章

```bat
build.bat                 rem 產出 build\browser_cleaner.exe
build.bat test            rem 編譯並執行 tests\test_core.cpp
set SIGN_SHA1=<指紋> & build.bat   rem 建置後簽署
```

- `build.bat`：`vswhere` 找 MSVC → `vcvars64`；`rc` 編 `src\app.rc`；`cl /O2 /MT /W4 /EHsc /utf-8 /std:c++17 /DUNICODE /D_UNICODE`；連結 `/SUBSYSTEM:WINDOWS`；若 exe 正在執行會拒絕建置。檔案為 CRLF、訊息為 ASCII。
- `build.bat` 設定 `VSCMD_SKIP_SENDTELEMETRY=1`，避免 `VsDevCmd.bat` 啟動 `powershell.exe` 傳送遙測。
- 測試：容量格式、萬用字元、危險路徑、JSON／prefs 編輯、Cookie SQL（含注入字元過濾）、白名單網域正規化、清理鎖、設定檔合併寫入、已儲存的僅預覽、設定檔讀寫與異常、SQLite（成功、容錯、失敗還原、鎖定、VACUUM）、完整清理（dry-run、Cookie 白名單、`minAgeHours`、`Exclude`、`--skip-temp`/`--include-temp`/`--browser`、危險路徑）、進度單調且終於 100、關閉程序（正常／強制／`--no-kill`）、`schtasks` 參數、剪貼簿與資源回收筒（假物件：預覽不清除、清除結果統計、失敗與略過、`--browser` 篩選、取消、舊設定檔預設勾選、明確 `checked="false"` 維持不勾）。測試只在 `%TEMP%\bc_test_<pid>` 的夾具內操作。
- 簽章：自簽憑證 `CN=Browser Cleaner (self-signed)`（RSA 3072／SHA-256／5 年，指紋 `0EC8FB2AB6D15CCF570454BFF1DAB68746EF5EAD`，私鑰不可匯出），`signtool` 簽署、不加時間戳記。自簽憑證不被 Windows 信任，驗證會顯示「不受信任的根憑證」。詳見 [signing.md](signing.md)。

---

## 9. 假設與待驗證

假設（完整列表見 [spec.md](spec.md)）：

1. 「計量暫存檔案」解讀為 GPU／著色器快取。
2. `%TEMP%` 預設 `minAgeHours=0`；鎖定檔略過。
3. 「最後下載位置」只動 `savefile.default_directory` 與 `selectfile.last_directory`。
4. Chromium `Preferences` 以緊湊 JSON 為前提做文字編輯。
5. GUI 為 Windows 子系統；`--tray` 為規格外增設。
6. 最小化 = 縮到系統匣；✕ = 結束。
7. `browser_cleaner.xml` 與 exe 同目錄（覆蓋原規格的「專案根目錄」）。

待驗證：

- 剪貼簿與資源回收筒的實際清除，以及排程執行（含鎖定畫面時）是否正常。
- 排程（`schtasks`）與開機啟動的實機建立／刪除：只測過參數組裝，未在實機建立工作。
- 多螢幕混合 DPI 拖曳（`WM_DPICHANGED` 重建）。
- Firefox `places.sqlite` 直接 SQL 刪除與 Chromium `Preferences` 編輯在瀏覽器重啟後的行為（建議先用測試 Profile）。
- 無 `winsqlite3.dll` 的舊系統（Windows 10 1809 以前）。
- 系統匣圖示的實際外觀與氣泡通知（只確認資源已嵌入）。
