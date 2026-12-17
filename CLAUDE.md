# 按鍵顯示器（key-display）

錄教學影片時在畫面上顯示按了哪些鍵和滑鼠點擊。低階鍵盤／滑鼠 hook，泡泡畫在可穿透點擊、永遠在最上層的 layered window；常駐系統匣。只顯示、不記錄任何按鍵。功能與規則見 [docs/PLAN.md](docs/PLAN.md)。共用規則在上層的 `CLAUDE.md`，並行開發規則在 `../.automation/README.md`；這裡只寫本專案的結構和例外。

## 結構
- `src/main.cpp`：主視窗、WebView2、系統匣、hook（只 `PostMessage` 回主執行緒：`WM_APP+10` 按鍵、`WM_APP+11` 滑鼠）、`OnKey`／`OnMouse`（`ToUnicodeEx` 旗標 4 取打出的字）、`Redraw`（決定位置、畫、`UpdateLayeredWindow`）、暫停（拔掉 hook）、開機啟動
- `src/core.h`：settings.txt、按鍵名稱、`Feed`（哪些要顯示、組合鍵、重複計數、單按修飾鍵、打字合併、雙擊、淡出），`tests/core_test.cpp` 測
- `src/render.h`：用 GDI 把文字畫成灰階遮罩，圓角自己算，輸出預乘 BGRA，`tests/core_test.cpp` 測
- `src/ui.html`：設定頁和預覽；純函式區很少（字表、`SIZES` 要和 main.cpp 一致，測試會比對）
- 資料在 `%LOCALAPPDATA%\KeyDisplay`：`settings.txt`、`window.bin`、`EBWebView\`

## 建置與驗證
- 建置 → `out\key-display.exe`（約 308 KB）；視窗類別 `Weili920.KeyDisplay`、泡泡視窗 `Weili920.KeyDisplay.Overlay`
- 測試：`node tests/core.test.js`、`build.ps1 -Test`
- 實際 exe 測試：`--data <暫存資料夾> --tray`。這時 hook 有裝但忽略真的輸入（測試不會顯示或寫下使用者打的字），泡泡不上螢幕，改寫 `overlay.txt`（位置＋每個泡泡的文字）和 `overlay.bmp`；`hooks.txt` 記 hook 有沒有裝
  - 按鍵、滑鼠：對主視窗 `PostMessage(WM_APP+10/11)`，格式和 hook 送的一樣（見 PLAN）。PowerShell 每次 `Add-Type` 太慢，用一個小 C++ 工具一次送多個訊息
  - 系統匣選單：`PostMessage(WM_COMMAND, 1/2/3)`
  - 測試讀 settings.txt 太頻繁會撞到存檔的 `MoveFileEx`：`SaveData` 有重試，測試也別讀得比 60 ms 還密
- 自動測不到：真的按鍵經過 hook（不能對使用者的電腦送假按鍵）、泡泡真的出現在螢幕上、以系統管理員執行的程式、真的點系統匣

## 例外與注意
- 絕對不把按鍵寫進任何檔案（`--data` 的 overlay.txt 只在測試模式、而且測試模式不讀真的輸入）
- hook 回呼裡只做 `PostMessage`：慢的 hook 會被 Windows 拿掉
- 預設只顯示快捷鍵和特殊鍵；「所有按鍵」會顯示密碼，頁面要一直有警告

## 慣例
- 介面語言：英文和繁體中文（預設跟隨 Windows 慣用語言清單第一個，可切換）。頁面的字放 `WORDS`（兩種語言鍵要一致），HTML 用 `data-t`；main.cpp 自己說的字（系統匣、滑鼠字樣）放 `Words`（`kEnglish`／`kChinese`）；鍵帽名稱不翻譯
