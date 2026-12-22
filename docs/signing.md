# 數位簽章

`build.bat` 在環境變數 `SIGN_SHA1` 有值時，用 Windows SDK 的 `signtool.exe` 簽署 `browser_cleaner.exe`
（SHA-256，不加時間戳記伺服器，避免對外連線）。

```bat
set SIGN_SHA1=<憑證指紋>
build.bat
```

## 目前使用的憑證

- 主體：`CN=Browser Cleaner (self-signed)`，自簽，RSA 3072 / SHA-256，用途為程式碼簽署，效期 5 年。
- 指紋 (SHA-1)：`0EC8FB2AB6D15CCF570454BFF1DAB68746EF5EAD`
- 私密金鑰存在建置電腦的 `CurrentUser\My`，不可匯出，**不得**放進版控。
- 公開憑證：[certs/browser_cleaner_selfsigned.cer](../certs/browser_cleaner_selfsigned.cer)。

## 限制

自簽憑證不在 Windows 的受信任根憑證內，所以：

- `signtool verify /pa` 與檔案內容的「數位簽章」頁籤會顯示「憑證鏈結終止於不受信任的根憑證」。簽章本身（檔案未被竄改、簽署者指紋）仍可驗證。
- SmartScreen 不會因為這個簽章而信任此程式。
- 要讓某台電腦信任，需自行把 `.cer` 匯入該電腦的「受信任的根憑證授權單位」（會改動該機的信任設定，請自行評估）。
- 對外發佈請改用 CA 簽發的程式碼簽署憑證，只需把 `SIGN_SHA1` 換成新憑證的指紋。

## 驗證

```bat
signtool verify /pa /v build\browser_cleaner.exe
```

比對輸出中的簽署者與指紋是否等於上列值。
