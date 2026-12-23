# 瀏覽器與系統暫存清理工具 (browser_cleaner)

<img src="assets/logo.png" alt="logo" width="128">

Windows 原生工具（MSVC C++17 / Win32 / GDI+ / x64）。清理 Edge、Chrome、Brave、Opera、Firefox、使用者 `%TEMP%`、剪貼簿與資源回收筒。
GUI 與 CLI 共用同一個 `browser_cleaner.exe`。

- 作者：嘸用
- GitHub：https://github.com/mybobtw
- 下載：[Releases](https://github.com/mybobtw/ccleaner/releases)（已用自簽憑證簽署，Windows 不會視為受信任）

## 功能

- 18 個清理項目（歷程、快取、工作階段、Cookie、密碼、當機報告、「執行」(Win+R) 歷史記錄、剪貼簿、資源回收筒…），可個別勾選；預設值見 [spec](docs/spec.md)。
- 剪貼簿與資源回收筒預設勾選。舊設定檔沒有 `clipboard`、`recyclebin` 時視為勾選，下次清理（含排程）就會清除剪貼簿與資源回收筒。清空資源回收筒包含所有磁碟，無法復原；剪貼簿只清目前內容，不清 Win+V 剪貼簿歷程記錄。
- 多 Profile（Chromium 系 `Default`／`Profile *`、Firefox 全部）與自訂路徑；未安裝的瀏覽器灰色不可勾。
- `%TEMP%` 清理可指定「暫存檔天數」（全部／1／3／7／14／30／60／90／180／365 天），預設全清。
- 清理中顯示百分比進度（GUI 進度條、CLI 主控台進度條）。
- 僅預覽（dry-run）、Cookie 白名單、SQLite 安全操作（先備份，失敗自動還原）。
- 每日／每週排程（Windows 工作排程器）與開機自動啟動（系統匣）。
- 近期清理量折線圖（近 7／14 次）。
- 設定寫入與 exe 同名的 `browser_cleaner.xml`（同目錄）。**所有設定（清理項目、瀏覽器、排程、開機啟動、僅預覽、圖表範圍）都要按「儲存設定」才生效**；未儲存的變更不會被「立即清理」、系統匣或排程使用，關閉程式時也會被捨棄。按鈕會顯示「儲存設定 *」提示有未儲存的變更。
- exe 內含版本資訊：檔案版本為建置時間 `YYYYMMDD_HHMMSS`。

## 驗證下載

Release 附有 `browser_cleaner.exe.sha256`。下載兩個檔案放同一資料夾後比對：

```bat
certutil -hashfile browser_cleaner.exe SHA256
type browser_cleaner.exe.sha256
```

兩者的雜湊值必須相同。

## 建置

需要 Visual Studio Build Tools（C++ x64 工具集）與 Windows SDK。

```bat
build.bat
```

輸出：`build\browser_cleaner.exe` 與雜湊檔 `build\browser_cleaner.exe.sha256`（SHA-256，格式同 `sha256sum`）。可選簽署：先設定環境變數 `SIGN_SHA1=<憑證指紋>` 再執行，見 [signing](docs/signing.md)。`build.bat` 會自動用 `vswhere` 找 MSVC；若已在 x64 Native Tools 命令提示字元，可直接：

```bat
cl /nologo /O2 /MT /W4 /EHsc /utf-8 /std:c++17 /DUNICODE /D_UNICODE ^
   src\main.cpp src\gui.cpp src\tray.cpp src\scheduler.cpp src\config_xml.cpp src\cleaner.cpp src\process.cpp src\sqlite_helper.cpp ^
   /Fe:build\browser_cleaner.exe /link /SUBSYSTEM:WINDOWS /MACHINE:X64 user32.lib gdi32.lib gdiplus.lib shell32.lib ole32.lib oleaut32.lib advapi32.lib
```

單元／夾具測試：

```bat
build.bat test
```

測試只在 `%TEMP%\bc_test_<pid>` 內建立夾具，不碰真實瀏覽器資料與真實 `%TEMP%`；剪貼簿與資源回收筒以假物件（fake）取代。

## 使用

不帶參數啟動 GUI。重複啟動會喚醒既有視窗。最小化按鈕縮到系統匣；右上 X 結束程式。GUI 開著或縮在系統匣時，`--run` 與排程照常可用；同一時間只會有一個清理在進行。

CLI：

| 選項 | 說明 |
| --- | --- |
| （無參數） | 啟動 GUI |
| `--run` | 依 `browser_cleaner.xml` 執行清理；已儲存「僅預覽」時只預覽、不刪除 |
| `--list` | 列出目標瀏覽器、Profile 與清理項目 |
| `--browser <id,...>` | 只處理指定目標：`edge,chrome,brave,opera,firefox,temp,runmru,clipboard,recyclebin` 或自訂名稱 |
| `--config <path>` | 指定設定檔 |
| `--no-kill` | 不關閉瀏覽器，被鎖定的檔案略過 |
| `--dry-run` | 只統計，不刪除、不修改 |
| `--include-temp` / `--skip-temp` | 強制清理／略過 `%TEMP%` |
| `--temp-days <N>` | 只清除 N 天前（最後修改時間）的暫存檔；`0` = 全部；只影響這一次，不改設定檔 |
| `--quiet` | 不印逐行記錄，只留進度條與摘要行（重新導向時進度條不輸出） |
| `--tray` | GUI 啟動後直接縮到系統匣（開機啟動用） |
| `--help` | 說明 |

範例：

```bat
start /wait "" browser_cleaner.exe --run --quiet --browser temp --temp-days 7
```

結束代碼：`0` 成功、`1` 部分失敗（含 Cookie 白名單有無法辨識的項目）、`2` 另一個清理正在進行、`3` 參數或 XML 異常。

`browser_cleaner.exe` 是 GUI 子系統程式。在 cmd 內若要等待結束並取得 `%errorlevel%`：

```bat
start /wait "" build\browser_cleaner.exe --run --dry-run
echo %errorlevel%
```

## 文件

- [彙整文件：提示詞、UI 詳述、行為與建置](docs/all_in_one.md)
- [提示詞紀錄](docs/prompts.md)
- [規格、假設與待驗證項目](docs/spec.md)
- [設定檔 browser_cleaner.xml](docs/config.md)
- [數位簽章](docs/signing.md)
- [木馬行為檢查](docs/security_check.md)

## 授權

[MIT License](license)，作者：嘸用。
