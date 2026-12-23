# 提示詞紀錄

整理日期：2026-12-22；更新日期：2026-12-23。專案：`browser_cleaner`（瀏覽器與系統暫存清理工具）。
依發問順序列出所有使用者提示，並附上當次的結果。括號內是我補的說明，不是提示原文。

## 1. 工作規範（每次都適用）

- 回覆使用正體中文，程式碼、指令、識別碼、錯誤訊息維持英文。
- 不得在提交、PR、檔案或對外請求中放入使用者姓名、電子郵件；不得猜測代名詞。
- 文字風格：結論先行，不寒暄、不重述、不結尾客套。
- `AGENTS.md`：每次變更都要 Conventional Commits（英文）、測試要寫要跑、檔名全小寫（`README.md`、`AGENTS.md`、`CLAUDE.md`、`GEMINI.md`、`SKILL.md` 例外）、`.md` 文件放 `docs/`、不得提交機密。
- 規格限制：嚴禁使用 PowerShell；`.exe` 放 `build\browser_cleaner.exe`。

## 2. 提示時間表

| # | 提示 | 結果 |
| --- | --- | --- |
| 1 | 初始化資料夾 | `git init -b main`、`.gitignore`、`AGENTS.md`、`CLAUDE.md`，首個 commit |
| 2 | （完整規格，見第 3 節） | 實作清理引擎、GUI、CLI、排程、設定檔與測試 |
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

自動模式的權限授權（你貼的「Permission granted for this exact command only…」）不算提示，沒有列入。第 2 項的原始規格見下一節。

## 3. 原始規格（第 2 項，全文）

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

## 4. 與原規格的差異

後續提示改變了原規格的幾項決定：

- 設定檔位置：原規格是專案根目錄的 `config.xml`；改為與 exe 同目錄、同檔名的 `browser_cleaner.xml`（第 10、17 項）。
- 簽章：原規格「不需要」；後來加入可選的自簽章（第 14、15 項）。
- 設定生效方式：原本每次變更即時存檔；改為按「儲存設定」才生效（第 39 項）。
- `%TEMP%` 預設清理範圍：改為全部檔案，並新增天數選項（第 12、23、25 項）。
- 單一執行個體：原規格 CLI 回傳 `2`；改為只有另一個清理進行中才回傳 `2`（第 46 項）。
- 新增項目：「執行」歷史記錄（第 38 項）、剪貼簿與資源回收筒（第 54 項）；新增 `--temp-days`、進度條、SHA-256 雜湊檔、版本資訊、MIT 授權。

其餘文件：[all_in_one.md](all_in_one.md)（完整彙整與 UI 詳述）、[spec.md](spec.md)、[config.md](config.md)、[signing.md](signing.md)。
