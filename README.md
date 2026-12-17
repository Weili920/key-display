# key-display

A small Windows app that shows the keys you press and your mouse clicks on screen, for recording
tutorials and presentations. The interface is in English or Traditional Chinese (按鍵顯示器),
following Windows.

- **One exe, nothing installed.** About 310 KB, using the WebView2 that ships with Windows 11.
- **Shortcuts as key caps.** `Ctrl` + `Shift` + `S` in rounded caps over everything, clicks going
  through; pressed again it counts (`Ctrl` + `Z` ×3). Win, Esc, Enter, the arrows, F-keys and media
  keys show too, and a modifier pressed alone.
- **Typing only if you want.** By default what you type isn't shown, so a password typed while
  recording stays private. "Every key" shows typed text too, as the keyboard layout types it.
- **Mouse clicks and the wheel**, double-clicks, and modifiers with them (`Ctrl` + Left click).
- **Your look.** Six positions, the main screen or the one with the pointer, three sizes, 1–5
  seconds on screen; sharp on any DPI.
- **Never records anything.** Keys are drawn on screen and forgotten: nothing is saved or sent.
  Pause it from the tray, and it stops watching the keyboard altogether.

## Use

1. Download `key-display.exe` from [Releases](../../releases) and run it.
2. Choose what to show, where and how big; the preview follows. Press some keys to see it.
3. Close the window: Key Display keeps working from the notification area. Right-click its icon
   to pause or quit.

Windows SmartScreen may warn about an unknown publisher the first time, because the exe isn't
signed. Click "More info", then "Run anyway". Keys pressed in a program running as administrator
show only if Key Display runs as administrator too (Windows keeps them apart).

Settings are in `%LOCALAPPDATA%\KeyDisplay`. To uninstall, turn off "Start with Windows", quit it,
then delete the exe and that folder.

**Requirements:** Windows 10 or 11 (x64) with the
[Microsoft Edge WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/).
Windows 11 already has it.

## How it works

Low-level keyboard and mouse hooks pass each key and click to the app's main thread at once (a
slow hook would be dropped by Windows). The app names the key (the layout's character for
punctuation; `ToUnicodeEx` without touching the keyboard state for typed text), decides what shows
(combos, repeats, double-clicks, typing merged), and draws the bubbles into a click-through,
always-on-top layered window that never takes the focus.

See [docs/PLAN.md](docs/PLAN.md) for the details.

## Build

You need Visual Studio 2022 or later, or just the Build Tools, with the
**Desktop development with C++** workload. Then run:

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1        # out\key-display.exe
powershell -ExecutionPolicy Bypass -File build.ps1 -Test  # tests of src\core.h and src\render.h
node tests/core.test.js                                   # tests of the settings page
```

The script downloads the WebView2 SDK from nuget.org into `third_party\` the first time. The icon
is drawn by `tools\make-icon.ps1`.
