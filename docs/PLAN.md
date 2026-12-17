# key-display — plan

Key Display (按鍵顯示器) shows the keys pressed and the mouse clicks in bubbles on screen, for
recording tutorials. It lives in the notification area. It only draws: nothing pressed is saved
or sent.

## v0.1 (2026-12-17)

### What shows
- **Shortcuts and special keys** (default): keys pressed with Ctrl, Alt or Win (`Ctrl + Shift + S`,
  `Win + Space`), and keys that type nothing — F1–F24, Esc, Enter, Tab, Backspace, Delete, Insert,
  Home/End/Page Up/Page Down, the arrows (← ↑ → ↓), Print Screen, Pause, the locks, Menu, browser,
  volume and media keys — with Shift too (`Shift + Tab`). Keys that type something, Shift + a
  character included, don't show.
- **Every key**: also what is typed, merged into one bubble while it shows (the last 40
  characters), as the keyboard layout of the window in front types it (`ToUnicodeEx` with flag 4,
  which leaves the keyboard state alone so dead keys keep working). Other keys show as caps
  (`Num 0`). The page warns that passwords would show too.
- A modifier pressed and let go alone shows by itself (`Win`); two modifiers together without
  another key show nothing.
- Mouse (default on): Left / Right / Middle click, Back / Forward button, Wheel ↑ / ↓, with the
  modifiers held (`Ctrl + Left click`). A second click of the same button within the Windows
  double-click time and 4 px becomes "Double-click".
- Caps: letters and digits as on the key, punctuation as the layout has it (US names when there's
  none), modifiers in the order Win, Ctrl, Alt, Shift.
- Pressed again while its bubble shows, a combo or wheel turn counts: `Ctrl + Z ×3`.

### On screen
- Up to 3 bubbles, the newest nearest the screen's edge; each stays the time chosen (1–5 s,
  default 2) from its last change and fades over its last 300 ms.
- Position: top or bottom, left, center or right (default bottom center), 28 px (at 100%) from the
  work area's edges; on the main screen (default) or the one with the pointer.
- Size: small / medium / large, text 16 / 22 / 32 px at 100%, scaled to the screen's DPI.
- Drawing: dark bubble (88% opaque), key caps lighter, `+` between them in gray, the count in
  amber, typed text plain. Text is drawn by GDI into a grayscale mask; shapes antialiased by hand;
  premultiplied BGRA into a layered window: topmost, click-through (`WS_EX_TRANSPARENT`,
  `HTTRANSPARENT`), never active, not in the taskbar or Alt+Tab. Hidden when nothing shows.

### Watching keys
- `WH_KEYBOARD_LL` and `WH_MOUSE_LL` hooks post each event to the main thread (vk, scan code,
  key up, extended, modifiers from `GetAsyncKeyState`, Caps Lock; mouse button, modifiers, place)
  and return at once. Injected input shows too.
- Pause (the page or the tray menu) removes both hooks and clears the screen; Resume sets them
  again. Each start is unpaused. If Windows refuses the hooks, the page says so.

### Window and tray
- Settings window: status (Showing keys / Paused, Pause/Resume), what to show, mouse, position
  grid, screen, size, seconds with a live preview, Start with Windows. Opens centered at 600×680
  CSS px, then where it was last closed; minimum 460×480. Closing it (or Esc) hides it in the tray;
  the first time a balloon says so. Starting it again shows the running copy's window.
- Tray: the app's icon (gray while paused), tooltip "Key Display: showing keys" / "paused". Click:
  the window. Right-click: Pause (checked while paused), Open Key Display, Quit.
- Start with Windows: `HKCU\...\Run`, value `KeyDisplay`: `"<exe>" --tray`, rewritten at start if
  on.

### Language
- Same as Windows (the first of the preferred languages: Traditional Chinese for
  zh-Hant/TW/HK/MO, else English), English or 繁體中文; the mouse words on screen and the tray
  follow. Key caps stay as printed on keyboards.

### Files
- `%LOCALAPPDATA%\KeyDisplay`: `settings.txt` (`lang`, `show` keys/all, `mouse` 1/0, `pos`
  bl/bc/br/tl/tc/tr, `screen` main/mouse, `size` s/m/l, `seconds` 1–5, `trayTip`), `window.bin`,
  WebView2's cache. Nothing pressed is ever written.
- `--tray`: only the tray icon. `--data <folder>` (tests): everything there, runs alongside a normal
  copy, the hooks are set but ignore real input, the overlay isn't shown: `overlay.txt` (its place
  in the work area and each bubble's text) and `overlay.bmp` (the picture) instead; `hooks.txt`
  says which hooks are set; `run.txt` instead of the Run key. Tests post `WM_APP+10` (wParam
  `vk | scan << 16`, lParam bit 0 up, 1 extended, 2 Shift, 3 Ctrl, 4 Alt, 5 Win, 6 Caps Lock) and
  `WM_APP+11` (wParam `button | mods << 8`: buttons 1–5 left, right, middle, back, forward, 6/7
  wheel up/down; mods 1 Shift, 2 Ctrl, 4 Alt, 8 Win; lParam x, y), the same messages the hooks
  post, and `WM_COMMAND` with a tray item's id (1 Pause, 2 Open, 3 Quit).

### Page ↔ app messages
- Page to app (strings): `ready`, `lang:<auto|en|zh-TW>`, `set:<key>=<value>` (settings.txt keys
  but `lang` and `trayTip`), `pause:<0|1>`, `autostart:<0|1>`, `hide`, `quit`.
- App to page (JSON, field `t`): `boot` (`ui`, `version`, `settings`, `paused`, `hooked`,
  `autostart`, `test`), `paused` (`paused`), `autostart` (`on`), `toast` (`key`: autostartFail).
