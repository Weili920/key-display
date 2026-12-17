# AGENTS.md

Project notes for coding agents. The full notes (in Traditional Chinese) are in [CLAUDE.md](CLAUDE.md);
the shared rules for every project here are in the parent folder's `CLAUDE.md`, and the rules for
parallel Codex/Claude work in `../.automation/README.md`.

- A C++ Win32 + WebView2 tray app: `build.ps1` -> `out\key-display.exe`; `build.ps1 -Test` runs
  `tests/core_test.cpp` (settings, key names, the bubble feed, drawing).
- Low-level hooks only post to the main thread; `core::Feed` decides what shows; `render.h` draws
  into a click-through layered window.
- Never write keys anywhere. Under `--data` (tests) the hooks ignore real input and the overlay goes
  to `overlay.txt` / `overlay.bmp` instead of the screen.
- Every word is in `WORDS.en` and `WORDS['zh-TW']` (page) and `kEnglish` / `kChinese` (main.cpp);
  key cap names stay English.
- UI language: English and Traditional Chinese, following Windows, switchable.
- Real-exe tests: `--data <folder> --tray`, post `WM_APP+10` / `WM_APP+11` (see docs/PLAN.md) and
  `WM_COMMAND` 1-3 for the tray menu, with remote debugging for the page.
