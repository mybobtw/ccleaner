# browser_cleaner.xml

預設路徑：與 exe 同一目錄的 `browser_cleaner.xml`（例如 `build\browser_cleaner.xml`）。可用 `--config` 覆寫。
檔案不存在時使用預設值；按「儲存設定」或清理完成寫入記錄時才會建立。以 MSXML6 讀寫，編碼 UTF-8，寫入採「寫暫存檔 → 取代」。

```xml
<?xml version="1.0" encoding="UTF-8"?>
<BrowserCleaner version="1">
  <General>
    <GracefulTimeoutMs>3000</GracefulTimeoutMs>   <!-- 先送 WM_CLOSE 的等待時間 -->
    <ForceTimeoutMs>5000</ForceTimeoutMs>         <!-- TerminateProcess 後的等待上限 -->
    <LogRetentionDays>30</LogRetentionDays>       <!-- logs\cleaner_YYYYMMDD.log 保留天數，0 = 不刪 -->
    <Autostart>false</Autostart>                  <!-- GUI 以登錄檔實際狀態為準 -->
    <KillBrowsers>true</KillBrowsers>             <!-- false = 等同永遠 --no-kill -->
    <DryRun>false</DryRun>                        <!-- GUI「僅預覽」勾選狀態；true 時 GUI、--run 與排程都只預覽 -->
    <ChartPoints>14</ChartPoints>                 <!-- GUI 折線圖範圍：7 或 14 -->
  </General>
  <Schedule enabled="false" type="daily" time="03:00" days="MON"/>  <!-- type: daily|weekly；days: MON..SUN 以逗號分隔 -->
  <Browsers>
    <Browser id="edge" enabled="true"/>           <!-- edge chrome brave opera firefox -->
  </Browsers>
  <CustomPaths>
    <Path name="Vivaldi" type="chromium" exe="vivaldi.exe" enabled="true">C:\Users\me\AppData\Local\Vivaldi\User Data</Path>
  </CustomPaths>
  <CookieWhitelist>
    <Domain>example.com</Domain>                  <!-- 可寫 example.com、*.example.com、網址或中文網域；保留該網域、子網域與上層網域 Cookie -->
  </CookieWhitelist>
  <SystemPaths minAgeHours="0">                   <!-- 只刪超過 N 小時未修改的檔案；0 = 全部（預設） -->
    <Path>%TEMP%</Path>                         <!-- 危險路徑一律拒絕，見 docs/spec.md -->
    <Exclude>*.lock</Exclude>                     <!-- 萬用字元 * ?，比對檔名或完整路徑 -->
  </SystemPaths>
  <Items>
    <Item id="history" checked="true"/>           <!-- 18 個項目，見 docs/spec.md -->
  </Items>
  <RecentStats>
    <Run time="2026-12-22T10:00:00" bytes="123456"/>  <!-- 最近 30 次，折線圖用 -->
  </RecentStats>
</BrowserCleaner>
```

驗證規則：布林只接受 `true/false/1/0`；數值超出範圍會被夾住；格式錯誤、未知的 `type`、DTD、根節點不是 `BrowserCleaner` 一律視為異常
（CLI 結束代碼 3；GUI 使用預設值並把原檔備份為 `browser_cleaner.xml.bad`）。未出現的節點沿用預設值。舊設定檔沒有 `clipboard`、`recyclebin` 時視為勾選，下次清理（含排程）就會清除剪貼簿與資源回收筒。
`CookieWhitelist` 只要有任一項目無法辨識，本次完全不清 Cookie，並計 1 次失敗。
