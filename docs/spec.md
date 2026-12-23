# 規格摘要、假設與待驗證項目

## 規格來源

由使用者提供的完整規格實作：MSVC C++17 / Win32 / GDI+ / x64、`/MT`、無數位簽章、禁用 PowerShell。
目錄結構與規格相同，另加 `src/util.h`（共用小工具）、`tests/test_core.cpp`、`build.bat`、`docs/config.md`。
`browser_cleaner.xml` 與 exe 放在同一目錄（`build\browser_cleaner.xml`），是執行時產生的使用者狀態，列入 `.gitignore`，格式見 [config.md](config.md)。

## 清理項目與預設

| id | 項目 | 預設 | Chromium 系 | Firefox |
| --- | --- | --- | --- | --- |
| metered | 計量暫存檔案 | 勾 | `GPUCache` `DawnCache` `DawnGraphiteCache` `DawnWebGPUCache`；根目錄 `ShaderCache` `GrShaderCache` `GraphiteDawnCache` | `shader-cache` `startupCache` `jumpListCache` |
| history | 網際網路歷程記錄 | 勾 | `Visited Links` `Top Sites` `Shortcuts` `Network Action Predictor` `Favicons` `Archived History` 刪檔；`History` 內 urls/visits 等表清空 | `places.sqlite` 清 `moz_historyvisits`、未被書籤引用的 `moz_places` 等 |
| cache | 網際網路快取 | 勾 | `Cache` `Code Cache` `Service Worker\CacheStorage` `Service Worker\ScriptCache` | `cache2` `OfflineCache` |
| session | 工作階段 | 勾 | `Sessions` `Session Storage` `Current/Last Session/Tabs` | `sessionstore*` `sessionCheckpoints.json` |
| siteprefs | 網站偏好設定 | 勾 | `Local Storage` `IndexedDB` `databases` `File System` | `content-prefs.sqlite` `webappsstore.sqlite` |
| crash | 當機報告 | 勾 | 根目錄 `Crashpad\reports/pending/attachments` | `Crash Reports\pending/submitted` |
| geoloc | 即時定位 | 勾 | `Preferences` 內 `"geolocation":{...}` 改為 `{}` | `permissions.sqlite` 的 `geo` 權限 |
| downloads | 下載歷程記錄 | 勾 | `History` 的 downloads 相關表 | `places.sqlite` 下載註記、`downloads.json` |
| lastdl | 最後下載位置 | 勾 | `Preferences` 的 `savefile.default_directory`、`selectfile.last_directory` | `prefs.js` 的 `browser.download.lastDir` |
| compact | 精簡資料庫 | 勾 | 對已知 SQLite 檔 `VACUUM`（最後一步執行） | 對 `*.sqlite` 已知檔 `VACUUM` |
| runmru | 「執行」歷史記錄 | 勾 | 與瀏覽器無關：刪除 `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\RunMRU` 的所有值（Win+R 對話框的下拉歷史，含 `MRUList`）；不動機碼本身 | 同左 |
| temp | 使用者暫存檔 | 勾 | `SystemPaths` 內路徑（預設 `%TEMP%`），保留根目錄 | 同左 |
| passwords | 儲存的密碼 | 不勾 | `Login Data*` | `logins.json` `logins-backup.json` `signons.sqlite` |
| forms | 儲存的表單資訊 | 不勾 | `Web Data` 的 autofill 表（不含信用卡） | `formhistory.sqlite` |
| bookmarkbak | 書籤備份 | 不勾 | `Bookmarks.bak` | `bookmarkbackups` |
| cookies | Cookie | 不勾 | `Network\Cookies`、`Cookies`，套用白名單 | `cookies.sqlite`，套用白名單 |
| clipboard | 剪貼簿 | 勾 | 與瀏覽器無關：清除目前的剪貼簿內容（不清 Win+V 剪貼簿歷程記錄） | 同左 |
| recyclebin | 資源回收筒 | 勾 | 與瀏覽器無關：清空所有磁碟的資源回收筒，無法復原 | 同左 |

舊設定檔沒有 `clipboard`、`recyclebin` 時視為勾選，下次清理（含排程）就會清除剪貼簿與資源回收筒。

## 行為

- **關閉瀏覽器**：`WM_CLOSE` → 等 `GracefulTimeoutMs` → Toolhelp32 找到的剩餘程序 `TerminateProcess` → 等 `ForceTimeoutMs`。`--dry-run`、`--no-kill`、`KillBrowsers=false` 不關閉。
- **SQLite**：用系統 `winsqlite3.dll`（執行期載入，不需 SQLite 標頭／函式庫）。先建立同目錄 `<db>.tmp` 備份 → 單一交易執行；表或欄位不存在 (`no such ...`) 的語句略過；其他錯誤 → 還原備份。成功後刪 `.tmp`、`-wal`、`-shm`。鎖定 → 略過並計入「略過」。
- **刪除安全**：永不跟隨 junction／symlink；`%TEMP%` 類路徑中拒絕的路徑（先正規化：`/`、`.`、`..`、結尾的點、8.3 短檔名、junction、SUBST 磁碟）：磁碟根目錄；Windows（`Windows\Temp` 除外）與 Program Files 連同其子資料夾；使用者目錄、AppData（Local／Roaming／LocalLow）、ProgramData、Public、OneDrive、桌面／文件／下載／圖片／音樂／影片這些資料夾本身及其任何上層。其他子資料夾（含 `%LOCALAPPDATA%\Temp`）允許；`minAgeHours` 以最後修改時間判斷；`Exclude` 命中的檔案或資料夾整個跳過。
- **容量統計**：刪檔 = 檔案大小；SQLite = 操作前後檔案大小差（`compact` 之前的 DELETE 不縮檔，由 `VACUUM` 釋出）；JSON/prefs = 文字縮減量；`--dry-run` 只統計將刪除的檔案，不估算資料庫。
- **剪貼簿**：被其他程式占用時重試約 0.5 秒，仍無法開啟 → 略過。
- **資源回收筒**：先查詢，空的就不動作；項目數計入「檔案」（一個資料夾算一項），大小計入釋放容量；清空不顯示確認視窗。
- **剪貼簿／資源回收筒的預覽與排程**：預覽只查詢、不清除；排程執行需以登入中的使用者身分執行才有作用。
- **單一執行個體**：Mutex `Local\BrowserCleaner_SingleInstance_Mutex` 只由 GUI 持有，重複啟動 → 喚醒既有視窗（含縮在系統匣的）。另有 `Local\BrowserCleaner_Clean_Mutex`，只在清理（含預覽）進行中由 GUI 工作執行緒或 `--run` 持有；取不到時 `--run` 結束代碼 2，GUI 顯示「另一個清理正在進行」。GUI 閒置時 `--run` 照常執行。`--help`/`--list` 不受限。
- **僅預覽**：已儲存的 `DryRun=true` 對 GUI、`--run` 與排程一律只預覽，也不記錄 `RecentStats`。
- **Cookie 白名單**：`*.`、前後的點、`http://` 等前綴、路徑、port 會先去除，中文網域轉 punycode。保留該網域、其子網域與上層網域的 Cookie；不含點的項目另保留 `<名稱>.*`。任一項目無法辨識 → 完全不清 Cookie、計 1 次失敗（結束代碼 1），摘要行附原因。
- **設定檔寫入**：GUI 與 CLI 寫入前重新讀檔、只改自己的部分（GUI 改設定、清理改 `RecentStats`），並以 `Local\BrowserCleaner_Config_Mutex` 序列化。
- **開機啟動**：`HKCU\...\Run\BrowserCleaner` = `"<exe>" --tray`。
- **排程**：`schtasks.exe /Create /TN BrowserCleaner /TR "\"<exe>\" --run --quiet" /SC DAILY|WEEKLY [/D MON,...] /ST HH:MM /F`；停用時先 `/Query` 再 `/Delete`。只有按「儲存設定」才會套用；結束程式不補套用。
- **記錄**：`logs\cleaner_YYYYMMDD.log`（與設定檔同層，即 exe 同目錄），依 `LogRetentionDays` 清除舊檔。

## 假設

1. 「計量暫存檔案」無標準定義，解讀為 GPU／著色器快取等可重建的暫存。
2. `%TEMP%` 預設（`minAgeHours="0"`）清除所有可刪除的檔案，被其他程式鎖定的會略過。若要保留最近的檔案（避免誤刪進行中的安裝／解壓），把 `minAgeHours` 設成 24 之類的值（GUI「暫存檔天數」可直接選 `全部／1／3／7／14／30／60／90／180／365` 天，存成 天 × 24）。
3. 「最後下載位置」只動 `savefile.default_directory` 與 `selectfile.last_directory`，不動使用者設定的 `download.default_directory`。
4. Chromium `Preferences` 以 Chromium 的緊湊 JSON（無多餘空白）為前提做文字編輯；格式不符則不修改。
5. Opera 的 Profile 就是 `Opera Stable` 目錄本身（含 `Preferences` 時視為 Profile）；快取目錄另列於 `%LOCALAPPDATA%`。
6. GUI 為 `WINDOWS` 子系統；CLI 以 `AttachConsole(ATTACH_PARENT_PROCESS)` 輸出，重新導向時寫 UTF-8。cmd 不會等待 GUI 程式結束，所以 CLI 輸出完畢後會對父主控台補送一次 Enter，讓提示字元重新出現在輸出下方（重新導向時不補送）。要取得 `%errorlevel%` 仍需用 `start /wait`。
7. 精簡資料庫不對 `Login Data` 執行 `VACUUM`（效益小、風險相對高）。
8. 系統匣：最小化 = 縮到系統匣；X = 結束。氣泡通知在清理／預覽完成時顯示。
9. 額外的 CLI 旗標 `--tray` 不在原規格，供開機啟動使用。

## 已驗證（自動化／實測）

- 單元與夾具測試（`build.bat test`）：容量格式、萬用字元、危險路徑、JSON/prefs 編輯、Cookie SQL（含注入字元過濾）、白名單網域正規化、清理鎖、設定檔合併寫入、設定檔讀寫與異常、SQLite（成功、容錯、失敗還原、鎖定、VACUUM）、完整清理流程（含 `--dry-run`、Cookie 白名單、`minAgeHours`、`Exclude`、`--skip-temp`/`--include-temp`/`--browser`）、關閉程序（正常／強制）、`schtasks` 參數、剪貼簿與資源回收筒（以假物件做單元測試）。
- CLI：`--help`、`--list`、錯誤參數（結束代碼 3）、`--dry-run` 對實機唯讀掃描、持有 GUI 的 Mutex 或 GUI 閒置開著時 `--run` 回 0 並清理、持有清理 Mutex 時 `--run` 回 2 且不刪檔、`DryRun=true` 時 `--run` 不刪檔且不記錄、第二個 GUI 回 0 並喚醒既有視窗。
- GUI：截圖確認版面、勾選／按鈕互動、預覽流程（忙碌 → 摘要）、折線圖。

## 待驗證

- 剪貼簿與資源回收筒的**實際清除**：尚未在實機執行（只做過假物件測試與 `--dry-run`）。
- 排程執行（含鎖定畫面時）清除剪貼簿與資源回收筒是否正常。
- **對真實瀏覽器的實際刪除／修改**：尚未在真實 Profile 上執行（只做過 `--dry-run`）。Firefox `places.sqlite` 的直接 SQL 刪除、Chromium `Preferences` 編輯與 Cookie 白名單，建議先在測試 Profile 上驗證瀏覽器重啟後行為正常。
- 排程（`schtasks`）與開機啟動的實際建立／刪除：只測過參數組裝，未在實機建立工作。
- 多螢幕混合 DPI 拖曳（`WM_DPICHANGED` 重建快取）。
- 無 `winsqlite3.dll` 的環境（Windows 10 1809 以前）：資料庫操作會報錯並略過，其餘照常。
- Chromium 將來若更動 `History`/`Web Data`/`Cookies` 的結構，缺少的表會被略過，但新增的資料表不會被清到。

## 檔案版本資訊

每次 `build.bat` 建置時，由 `tools\genver.cpp` 依本機時間產生 `build\obj\version.h`，`src\app.rc` 以它填入 exe 的版本資源：

| 欄位 | 值 |
| --- | --- |
| 檔案版本／產品版本（字串） | `YYYYMMDD_HHMMSS`，例如 `20261222_112602` |
| 檔案版本（數值） | `YYYY.MMDD.HHMM.SS`（每段上限 65535） |
| 產品名稱 | `Browser Cleaner` |
| 檔案描述 | 瀏覽器與系統暫存清理工具 |
| 著作權 | 作者：嘸用 https://github.com/mybobtw |

檢視：檔案總管 → 內容 → 詳細資料。
