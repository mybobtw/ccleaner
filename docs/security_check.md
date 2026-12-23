# 木馬行為檢查

檢查日期：2026-12-23。對象：加入剪貼簿、資源回收筒後的原始碼與簽署後的 `browser_cleaner.exe`。

## 結果

靜態檢查未發現木馬行為。這不是完整的安全保證：沒有防毒掃描，也沒有動態行為分析。

| 檢查 | 結果 |
| --- | --- |
| 匯入的 DLL（`dumpbin /imports`） | USER32、GDI32、gdiplus、SHELL32、ole32、OLEAUT32、ADVAPI32、Normaliz、KERNEL32；沒有網路 DLL |
| 網路、下載、程序注入、鍵盤掛鉤、密碼解密 API | 原始碼與匯入表都沒有 |
| Microsoft Defender 掃描 | **未完成**：建置電腦的 `WinDefend` 服務是停止狀態 |
| 簽章 | 簽署者指紋 `0EC8FB2AB6D15CCF570454BFF1DAB68746EF5EAD`（自簽，Windows 不視為受信任，見 [signing.md](signing.md)） |

## 敏感行為與用途

| 行為 | 位置 | 用途 |
| --- | --- | --- |
| `CreateProcessW` | `src/scheduler.cpp` | 只執行系統目錄的 `schtasks.exe`（排程） |
| 寫入 `HKCU\...\Run` | `src/scheduler.cpp` | 使用者勾選的開機啟動 |
| `TerminateProcess` | `src/process.cpp` | 清理前關閉瀏覽器，逾時才強制 |
| `LoadLibraryExW`／`GetProcAddress` | `src/sqlite_helper.cpp` | 只從 System32 載入 `winsqlite3.dll` |
| `GetKeyState` | `src/gui.cpp` | Shift+Tab 移動焦點 |
| `EmptyClipboard`、`SHEmptyRecycleBinW` | `src/cleaner.cpp` | 清理項目（預設勾選） |

## 驗證下載

比對 Release 附的 `browser_cleaner.exe.sha256`：

```bat
certutil -hashfile browser_cleaner.exe SHA256
```
