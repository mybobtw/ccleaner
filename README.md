# 瀏覽器與系統暫存清理工具 (browser_cleaner)

<img src="assets/logo.png" alt="logo" width="128">

Windows 原生工具（MSVC C++17 / Win32 / GDI+ / x64）。清理 Edge、Chrome、Brave、Opera、Firefox 與使用者 `%TEMP%`。
GUI 與 CLI 共用同一個 `browser_cleaner.exe`。

- 作者：嘸用
- GitHub：https://github.com/mybobtw

## 建置

需要 Visual Studio Build Tools（C++ x64 工具集）與 Windows SDK。

```bat
build.bat
```

輸出：`build\browser_cleaner.exe`。`build.bat` 會自動用 `vswhere` 找 MSVC；若已在 x64 Native Tools 命令提示字元，可直接：

```bat
cl /nologo /O2 /MT /W4 /EHsc /utf-8 /std:c++17 /DUNICODE /D_UNICODE ^
   src\main.cpp src\gui.cpp src\tray.cpp src\scheduler.cpp src\config_xml.cpp src\cleaner.cpp src\process.cpp src\sqlite_helper.cpp ^
   /Fe:build\browser_cleaner.exe /link /SUBSYSTEM:WINDOWS /MACHINE:X64 user32.lib gdi32.lib gdiplus.lib shell32.lib ole32.lib oleaut32.lib advapi32.lib
```

單元／夾具測試：

```bat
build.bat test
```

測試只在 `%TEMP%\bc_test_<pid>` 內建立夾具，不碰真實瀏覽器資料與真實 `%TEMP%`。

## 使用

不帶參數啟動 GUI。重複啟動會喚醒既有視窗。最小化按鈕縮到系統匣；右上 X 結束程式。

CLI：

| 選項 | 說明 |
| --- | --- |
| `--run` | 依 `browser_cleaner.xml` 執行清理 |
| `--list` | 列出目標瀏覽器、Profile 與清理項目 |
| `--browser <id,...>` | 只處理指定目標：`edge,chrome,brave,opera,firefox,temp` 或自訂名稱 |
| `--config <path>` | 指定設定檔 |
| `--no-kill` | 不關閉瀏覽器，被鎖定的檔案略過 |
| `--dry-run` | 只統計，不刪除、不修改 |
| `--include-temp` / `--skip-temp` | 強制清理／略過 `%TEMP%` |
| `--temp-days <N>` | 只清除 N 天前（最後修改時間）的暫存檔；`0` = 全部；只影響這一次，不改設定檔 |
| `--quiet` | 不印逐行記錄，只留進度條與摘要行（重新導向時進度條不輸出） |
| `--tray` | GUI 啟動後直接縮到系統匣（開機啟動用） |
| `--help` | 說明 |

結束代碼：`0` 成功、`1` 部分失敗、`2` 重複執行、`3` 參數或 XML 異常。

`browser_cleaner.exe` 是 GUI 子系統程式。在 cmd 內若要等待結束並取得 `%errorlevel%`：

```bat
start /wait "" build\browser_cleaner.exe --run --dry-run
echo %errorlevel%
```

## 文件

- [彙整文件：提示詞、UI 詳述、行為與建置](docs/all_in_one.md)
- [規格、假設與待驗證項目](docs/spec.md)
- [設定檔 browser_cleaner.xml](docs/config.md)

## 授權

[MIT License](license)，作者：嘸用。
