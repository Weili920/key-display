// Key Display (按鍵顯示器): shows the keys pressed and the mouse clicks on screen, for recording
// tutorials. Low-level hooks hand each key to the main thread, the feed (core.h) decides what
// shows, render.h draws it into a click-through layered window. Lives in the tray; the settings
// window is src/ui.html in WebView2. Nothing pressed is written anywhere.
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <shlobj.h>
#include <wrl.h>

#include <algorithm>
#include <cstring>
#include <functional>
#include <memory>
#include <string>

#include "WebView2.h"
#include "core.h"
#include "render.h"
#include "version.h"

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace {

constexpr wchar_t kClass[] = L"Weili920.KeyDisplay";
constexpr wchar_t kOverlayClass[] = L"Weili920.KeyDisplay.Overlay";
constexpr wchar_t kMutex[] = L"Local\\Weili920.KeyDisplay";
constexpr wchar_t kDataName[] = L"KeyDisplay";  // %LOCALAPPDATA%\KeyDisplay
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"KeyDisplay";
constexpr COLORREF kBg = RGB(15, 17, 22);  // the page's background (--bg): no white flash
constexpr int kUiResource = 2;             // res/app.rc
// Client sizes in CSS pixels: on first opening, and the smallest the page lays out well in.
constexpr int kStartW = 600, kStartH = 680, kMinW = 460, kMinH = 480;

constexpr UINT WM_APP_RUN = WM_APP + 1;   // lParam: a std::function<void()>* to run on the UI thread
constexpr UINT WM_APP_SHOW = WM_APP + 2;  // another copy was started: show this one instead
constexpr UINT WM_APP_TRAY = WM_APP + 3;  // the tray icon's events
constexpr UINT WM_APP_KEY = WM_APP + 10;    // from the keyboard hook: wParam vk | scan << 16, lParam core::PackKey
constexpr UINT WM_APP_MOUSE = WM_APP + 11;  // from the mouse hook: wParam button | mods << 8, lParam x, y
constexpr UINT kTrayId = 1;
constexpr UINT_PTR kFadeTimer = 1;  // while bubbles show: fade and expire them
enum Menu : UINT { kMenuPause = 1, kMenuOpen, kMenuQuit };

// What this file says itself, in each UI language (src/ui.html's WORDS has the page's).
struct Words {
  const char* lang;  // as the page names it
  const wchar_t *appName, *needRuntime, *noWebView, *tipOn, *tipPaused, *menuPause, *menuOpen, *menuQuit, *hereTitle, *hereText;
  const char *left, *right, *middle, *x1, *x2, *dblLeft, *dblRight, *dblMiddle, *wheelUp, *wheelDown;  // UTF-8, on screen
};
constexpr Words kEnglish{"en",
                         L"Key Display",
                         L"Key Display needs the Microsoft Edge WebView2 Runtime (built into Windows 11). Install it, then open Key Display again.",
                         L"WebView2 couldn't start.",
                         L"Key Display: showing keys",
                         L"Key Display: paused",
                         L"Pause",
                         L"Open Key Display",
                         L"Quit",
                         L"Key Display is still here",
                         L"It keeps showing keys from the notification area. Right-click its icon to pause or quit.",
                         "Left click", "Right click", "Middle click", "Back button", "Forward button", "Double-click",
                         "Right double-click", "Middle double-click", "Wheel \xE2\x86\x91", "Wheel \xE2\x86\x93"};
constexpr Words kChinese{"zh-TW",
                         L"按鍵顯示器",
                         L"這個程式需要 Microsoft Edge WebView2 Runtime（Windows 11 已內建）。請先安裝，再重新開啟。",
                         L"WebView2 無法啟動。",
                         L"按鍵顯示器：顯示中",
                         L"按鍵顯示器：已暫停",
                         L"暫停",
                         L"開啟按鍵顯示器",
                         L"結束",
                         L"按鍵顯示器還在執行",
                         L"它會繼續在通知區域顯示按鍵。在圖示上按右鍵可以暫停或結束。",
                         "左鍵", "右鍵", "中鍵", "上一頁鍵", "下一頁鍵", "按兩下", "右鍵按兩下", "中鍵按兩下", "滾輪 \xE2\x86\x91", "滾輪 \xE2\x86\x93"};

HINSTANCE g_inst = nullptr;
HWND g_hwnd = nullptr, g_overlay = nullptr;
HICON g_iconBig = nullptr, g_iconSmall = nullptr, g_iconOff = nullptr;
NOTIFYICONDATAW g_nid{};
std::wstring g_dir;      // DataDir(), or --data
bool g_test = false;     // --data: hooks ignore real input, the overlay isn't shown (overlay.txt/.bmp instead), run.txt
bool g_showMax = false;  // the window was maximized when it was last closed
bool g_paused = false;   // not shown (and not hooked); not saved: each start shows keys
HHOOK g_keyHook = nullptr, g_mouseHook = nullptr;
core::Settings g_cfg;
core::Feed g_feed;
const Words* g_words = &kEnglish;
ComPtr<ICoreWebView2Controller> g_ctl;
ComPtr<ICoreWebView2> g_view;

void Fatal(const wchar_t* msg) { MessageBoxW(g_hwnd, msg, g_words->appName, MB_ICONERROR); }

int Scale(int css, UINT dpi) { return MulDiv(css, dpi, 96); }

std::wstring Wide(std::string_view s) {
  const int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(len, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), len);
  return w;
}

std::string Utf8(std::wstring_view w) {
  const int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(len, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), len, nullptr, nullptr);
  return s;
}

std::wstring Fill(const wchar_t* s, const std::wstring& a) {
  std::wstring o = s;
  const size_t at = o.find(L"%s");
  if (at != std::wstring::npos) o.replace(at, 2, a);
  return o;
}

// Runs `f` on the UI thread after the current message (a WebView2 event) returns: dialogs and
// ShellExecute inside a WebView2 callback can hang.
void Defer(std::function<void()> f) {
  auto* p = new std::function<void()>(std::move(f));
  if (!PostMessageW(g_hwnd, WM_APP_RUN, 0, reinterpret_cast<LPARAM>(p))) delete p;
}

// The UI language Windows asks for: the top of the user's preferred languages (not the display
// language). Traditional Chinese for zh-Hant, zh-TW, zh-HK and zh-MO; English for anything else.
const Words& WindowsWords() {
  constexpr wchar_t kKey[] = L"Control Panel\\International\\User Profile";
  std::wstring top;
  DWORD size = 0;
  if (RegGetValueW(HKEY_CURRENT_USER, kKey, L"Languages", RRF_RT_REG_MULTI_SZ, nullptr, nullptr, &size) == ERROR_SUCCESS &&
      size) {
    std::wstring list(size / sizeof(wchar_t) + 1, L'\0');
    if (RegGetValueW(HKEY_CURRENT_USER, kKey, L"Languages", RRF_RT_REG_MULTI_SZ, nullptr, list.data(), &size) ==
        ERROR_SUCCESS)
      top = list.c_str();  // the first of the list
  }
  if (top.empty()) {
    wchar_t name[LOCALE_NAME_MAX_LENGTH];
    if (LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), name, LOCALE_NAME_MAX_LENGTH, 0)) top = name;
  }
  const auto has = [&](const wchar_t* part) { return top.find(part) != std::wstring::npos; };
  const bool zh = top.rfind(L"zh", 0) == 0 && (top.size() == 2 || top[2] == L'-');
  return zh && !has(L"Hans") && (has(L"Hant") || has(L"-TW") || has(L"-HK") || has(L"-MO")) ? kChinese : kEnglish;
}

const Words& WordsFor(const std::string& setting) {
  if (setting == kEnglish.lang) return kEnglish;
  if (setting == kChinese.lang) return kChinese;
  return WindowsWords();
}

// ---------- files ----------
std::wstring DataDir() {
  PWSTR base = nullptr;
  std::wstring dir;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &base))) dir = std::wstring(base) + L"\\" + kDataName;
  CoTaskMemFree(base);
  return dir;
}

std::string ReadAll(const std::wstring& path) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return {};
  std::string s;
  LARGE_INTEGER size;
  if (GetFileSizeEx(f, &size) && size.QuadPart < (1 << 24)) {
    s.resize((size_t)size.QuadPart);
    DWORD got = 0;
    if (!ReadFile(f, s.data(), (DWORD)s.size(), &got, nullptr) || got != s.size()) s.clear();
  }
  CloseHandle(f);
  return s;
}

// Writes through a temporary file, so the old file stays whole if this fails halfway.
// COPY_ALLOWED: started from inside an MSIX app (such as the Claude app), %LOCALAPPDATA% is
// redirected and a plain move fails with ERROR_NOT_SAME_DEVICE.
bool SaveData(const wchar_t* name, const void* data, size_t n) {
  if (g_dir.empty()) return false;
  CreateDirectoryW(g_dir.c_str(), nullptr);
  const std::wstring path = g_dir + L"\\" + name, tmp = path + L".tmp";
  HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  DWORD put = 0;
  const bool ok = WriteFile(f, data, (DWORD)n, &put, nullptr) && put == n;
  CloseHandle(f);
  for (int i = 0; ok && i < 10; i++) {  // another program may have the file open for a moment
    if (MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) return true;
    Sleep(15);
  }
  DeleteFileW(tmp.c_str());
  return false;
}

void SaveCfg() {
  const std::string s = core::SaveSettings(g_cfg);
  SaveData(L"settings.txt", s.data(), s.size());
}

void SavePlacement() {
  WINDOWPLACEMENT wp{sizeof wp};
  if (GetWindowPlacement(g_hwnd, &wp)) SaveData(L"window.bin", &wp, sizeof wp);
}

// ---------- start with Windows ----------
// Under --data the Run key is left alone: run.txt holds what would be there.
bool Autostart() {
  if (g_test) return !ReadAll(g_dir + L"\\run.txt").empty();
  return RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}

// Starts this exe, in the tray only, when the user signs in to Windows.
bool SetAutostart(bool on) {
  wchar_t exe[MAX_PATH];
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  const std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --tray";
  if (g_test) {
    const std::string s = on ? Utf8(cmd) : std::string();
    return SaveData(L"run.txt", s.data(), s.size());
  }
  if (!on) {
    const LSTATUS s = RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue);
    return s == ERROR_SUCCESS || s == ERROR_FILE_NOT_FOUND;
  }
  return RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, REG_SZ, cmd.c_str(), (DWORD)((cmd.size() + 1) * sizeof(wchar_t))) ==
         ERROR_SUCCESS;
}

// ---------- the page ----------
void PostJson(const std::string& json) {
  if (g_view) g_view->PostWebMessageAsJson(Wide(json).c_str());
}

void SendBoot() {
  PostJson("{\"t\":\"boot\",\"ui\":\"" + std::string(g_words->lang) + "\",\"version\":\"" APP_VERSION "\",\"settings\":" +
           core::SettingsJson(g_cfg) + ",\"paused\":" + (g_paused ? "true" : "false") + ",\"hooked\":" +
           (g_keyHook && g_mouseHook ? "true" : "false") + ",\"autostart\":" + (Autostart() ? "true" : "false") +
           ",\"test\":" + (g_test ? "true" : "false") + "}");
}

void Toast(const char* key) { PostJson(std::string("{\"t\":\"toast\",\"key\":\"") + key + "\"}"); }

// ---------- tray ----------
void TrayAdd() {
  g_nid = {sizeof g_nid};
  g_nid.hWnd = g_hwnd;
  g_nid.uID = kTrayId;
  g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
  g_nid.uCallbackMessage = WM_APP_TRAY;
  g_nid.hIcon = g_paused ? g_iconOff : g_iconSmall;
  wcsncpy_s(g_nid.szTip, g_paused ? g_words->tipPaused : g_words->tipOn, _TRUNCATE);
  Shell_NotifyIconW(NIM_ADD, &g_nid);
  g_nid.uVersion = NOTIFYICON_VERSION_4;
  Shell_NotifyIconW(NIM_SETVERSION, &g_nid);
}

void TrayUpdate() {
  g_nid.hIcon = g_paused ? g_iconOff : g_iconSmall;
  wcsncpy_s(g_nid.szTip, g_paused ? g_words->tipPaused : g_words->tipOn, _TRUNCATE);
  g_nid.uFlags = NIF_ICON | NIF_TIP | NIF_SHOWTIP;
  Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

void Notify(const std::wstring& title, const std::wstring& text) {
  NOTIFYICONDATAW n = g_nid;
  n.uFlags = NIF_INFO;
  n.dwInfoFlags = NIIF_USER | NIIF_LARGE_ICON;
  n.hBalloonIcon = g_iconBig;
  wcsncpy_s(n.szInfoTitle, title.c_str(), _TRUNCATE);
  wcsncpy_s(n.szInfo, text.c_str(), _TRUNCATE);
  Shell_NotifyIconW(NIM_MODIFY, &n);
}

// The app's small icon in gray, for "paused".
HICON GrayIcon(HICON from) {
  ICONINFO ii{};
  if (!from || !GetIconInfo(from, &ii)) return nullptr;
  BITMAP bm{};
  GetObjectW(ii.hbmColor, sizeof bm, &bm);
  const int w = bm.bmWidth, h = bm.bmHeight;
  BITMAPINFO bi{};
  bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
  std::vector<uint8_t> px((size_t)w * h * 4);
  HDC dc = GetDC(nullptr);
  HICON out = nullptr;
  if (GetDIBits(dc, ii.hbmColor, 0, h, px.data(), &bi, DIB_RGB_COLORS) == h) {
    for (size_t i = 0; i + 3 < px.size(); i += 4) {
      const uint32_t g = (114u * px[i] + 587u * px[i + 1] + 299u * px[i + 2]) / 1000 * 70 / 100;
      px[i] = px[i + 1] = px[i + 2] = (uint8_t)g;
      px[i + 3] = (uint8_t)(px[i + 3] * 70 / 100);
    }
    void* bits = nullptr;
    HBITMAP color = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (color && bits) {
      std::memcpy(bits, px.data(), px.size());
      ICONINFO gi{TRUE, 0, 0, ii.hbmMask, color};
      out = CreateIconIndirect(&gi);
    }
    if (color) DeleteObject(color);
  }
  ReleaseDC(nullptr, dc);
  DeleteObject(ii.hbmColor);
  DeleteObject(ii.hbmMask);
  return out ? out : CopyIcon(from);
}

// ---------- the overlay ----------
long long NowMs() { return (long long)GetTickCount64(); }

core::MouseNames MouseWords() {
  core::MouseNames n;
  n.left = g_words->left, n.right = g_words->right, n.middle = g_words->middle, n.x1 = g_words->x1, n.x2 = g_words->x2;
  n.dblLeft = g_words->dblLeft, n.dblRight = g_words->dblRight, n.dblMiddle = g_words->dblMiddle;
  n.wheelUp = g_words->wheelUp, n.wheelDown = g_words->wheelDown;
  return n;
}

void WriteBmp(const render::Picture& p) {  // tests: what the overlay shows, 32-bit with alpha
  BITMAPFILEHEADER fh{0x4D42};
  BITMAPINFOHEADER ih{sizeof ih, p.w, -p.h, 1, 32, BI_RGB};
  fh.bfOffBits = sizeof fh + sizeof ih;
  fh.bfSize = fh.bfOffBits + (DWORD)p.bgra.size();
  std::string f(reinterpret_cast<const char*>(&fh), sizeof fh);
  f.append(reinterpret_cast<const char*>(&ih), sizeof ih);
  f.append(reinterpret_cast<const char*>(p.bgra.data()), p.bgra.size());
  SaveData(L"overlay.bmp", f.data(), f.size());
}

// Draws what the feed has now and puts it on screen: where the settings say, on the main monitor or
// the one with the pointer, sized for its DPI. Hidden when nothing shows.
void Redraw() {
  const long long now = NowMs();
  g_feed.Expire(now);
  std::vector<render::Item> items;
  std::string text;
  for (const auto& b : g_feed.items) {
    items.push_back({b.keys, b.typed, b.count, g_feed.Opacity(b, now)});
    text += core::Feed::Text(b) + "\n";
  }
  if (items.empty()) {
    KillTimer(g_hwnd, kFadeTimer);
    if (g_overlay) ShowWindow(g_overlay, SW_HIDE);
    if (g_test) SaveData(L"overlay.txt", "", 0);
    return;
  }
  SetTimer(g_hwnd, kFadeTimer, 40, nullptr);
  POINT pt{0, 0};
  if (g_cfg.screen == "mouse") GetCursorPos(&pt);
  HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
  MONITORINFO mi{sizeof mi};
  GetMonitorInfoW(mon, &mi);
  UINT dx = 96, dy = 96;
  GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy);
  const int base = g_cfg.size == "s" ? 16 : g_cfg.size == "l" ? 32 : 22;
  const char align = g_cfg.pos[1];
  const render::Picture pic = render::Draw(items, MulDiv(base, dx, 96), align);
  const RECT wa = mi.rcWork;
  const int margin = MulDiv(28, dx, 96);
  const int x = align == 'l' ? wa.left + margin : align == 'r' ? wa.right - margin - pic.w : (wa.left + wa.right - pic.w) / 2;
  const int y = g_cfg.pos[0] == 't' ? wa.top + margin : wa.bottom - margin - pic.h;
  if (g_test) {
    const std::string s = "rect=" + std::to_string(x - wa.left) + "," + std::to_string(y - wa.top) + "," + std::to_string(pic.w) + "," +
                          std::to_string(pic.h) + "\n" + text;
    SaveData(L"overlay.txt", s.data(), s.size());
    WriteBmp(pic);
    return;  // tests don't put anything on the user's screen
  }
  if (!g_overlay) return;
  BITMAPINFO bi{};
  bi.bmiHeader = {sizeof(BITMAPINFOHEADER), pic.w, -pic.h, 1, 32, BI_RGB};
  void* bits = nullptr;
  HDC screen = GetDC(nullptr);
  HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
  if (bmp && bits) {
    std::memcpy(bits, pic.bgra.data(), pic.bgra.size());
    HDC mem = CreateCompatibleDC(screen);
    HGDIOBJ old = SelectObject(mem, bmp);
    POINT dst{x, y}, src{0, 0};
    SIZE size{pic.w, pic.h};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_overlay, screen, &dst, &size, mem, &src, 0, &blend, ULW_ALPHA);
    SelectObject(mem, old);
    DeleteDC(mem);
    SetWindowPos(g_overlay, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
  }
  if (bmp) DeleteObject(bmp);
  ReleaseDC(nullptr, screen);
}

// A key from the hook (or a test): what the keyboard layout of the window in front makes of it.
void OnKey(WPARAM w, LPARAM l) {
  if (g_paused) return;
  const int vk = (int)(w & 0xFFFF);
  const UINT scan = (UINT)(w >> 16) & 0xFFFF;
  const core::Mods m = core::UnpackMods((long long)l);
  const long long now = NowMs();
  bool changed;
  if (l & 1) {
    changed = g_feed.KeyUp(vk, now);
  } else {
    const HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), nullptr));
    std::string cap, typed;
    const UINT ch = MapVirtualKeyExW(vk, MAPVK_VK_TO_CHAR, layout) & 0x7FFF;
    if (ch > 0x20) cap = Utf8(std::wstring(1, (wchar_t)ch));
    if (!m.ctrl && !m.alt && !m.win) {
      BYTE state[256] = {};
      if (m.shift) state[VK_SHIFT] = 0x80;
      if (l & 64) state[VK_CAPITAL] = 1;
      wchar_t buf[8] = {};
      const int n = ToUnicodeEx(vk, scan, state, buf, 8, 0x4 /* leave the keyboard state alone */, layout);
      if (n > 0) typed = Utf8(std::wstring(buf, n));
    }
    changed = g_feed.KeyDown(vk, m, cap, typed, now);
  }
  if (changed) Redraw();
}

void OnMouse(WPARAM w, LPARAM l) {
  if (g_paused) return;
  const core::Mods m = core::UnpackMods((long long)((w >> 8) & 0xFF) << 2);
  if (g_feed.Mouse((int)(w & 0xFF), m, (short)LOWORD(l), (short)HIWORD(l), GetDoubleClickTime(), NowMs(), MouseWords())) Redraw();
}

core::Mods ModsNow() {
  const auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
  return {down(VK_CONTROL), down(VK_MENU), down(VK_SHIFT), down(VK_LWIN) || down(VK_RWIN)};
}

// The hooks only pass events on to the main thread, at once: Windows drops a hook that is slow.
// Under --data they ignore real input, so a test never shows (or writes) what the user types.
LRESULT CALLBACK KeyHook(int code, WPARAM w, LPARAM l) {
  if (code == HC_ACTION && !g_test) {
    const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(l);
    const bool up = w == WM_KEYUP || w == WM_SYSKEYUP;
    PostMessageW(g_hwnd, WM_APP_KEY, k->vkCode | (WPARAM)(k->scanCode & 0xFFFF) << 16,
                 (LPARAM)core::PackKey(up, (k->flags & LLKHF_EXTENDED) != 0, ModsNow(), (GetKeyState(VK_CAPITAL) & 1) != 0));
  }
  return CallNextHookEx(nullptr, code, w, l);
}

LRESULT CALLBACK MouseHook(int code, WPARAM w, LPARAM l) {
  if (code == HC_ACTION && !g_test) {
    const auto* ms = reinterpret_cast<const MSLLHOOKSTRUCT*>(l);
    int button = 0;
    switch (w) {
      case WM_LBUTTONDOWN: button = core::kLeftButton; break;
      case WM_RBUTTONDOWN: button = core::kRightButton; break;
      case WM_MBUTTONDOWN: button = core::kMiddleButton; break;
      case WM_XBUTTONDOWN: button = HIWORD(ms->mouseData) == XBUTTON1 ? core::kX1Button : core::kX2Button; break;
      case WM_MOUSEWHEEL: button = (short)HIWORD(ms->mouseData) > 0 ? core::kWheelUp : core::kWheelDown; break;
    }
    if (button) {
      const core::Mods m = ModsNow();
      const WPARAM mods = (m.shift ? 1 : 0) | (m.ctrl ? 2 : 0) | (m.alt ? 4 : 0) | (m.win ? 8 : 0);
      PostMessageW(g_hwnd, WM_APP_MOUSE, button | mods << 8, MAKELPARAM(ms->pt.x, ms->pt.y));
    }
  }
  return CallNextHookEx(nullptr, code, w, l);
}

void Hook(bool on) {
  if (on) {
    if (!g_keyHook) g_keyHook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyHook, g_inst, 0);
    if (!g_mouseHook) g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, MouseHook, g_inst, 0);
  } else {
    if (g_keyHook) UnhookWindowsHookEx(g_keyHook);
    if (g_mouseHook) UnhookWindowsHookEx(g_mouseHook);
    g_keyHook = g_mouseHook = nullptr;
  }
  if (g_test) {
    const std::string s = std::string("keyboard=") + (g_keyHook ? "1" : "0") + "\nmouse=" + (g_mouseHook ? "1" : "0") + "\n";
    SaveData(L"hooks.txt", s.data(), s.size());
  }
}

// Paused: no hooks at all, nothing on screen.
void SetPaused(bool p) {
  g_paused = p;
  Hook(!p);
  g_feed.Clear();
  Redraw();
  TrayUpdate();
  PostJson(std::string("{\"t\":\"paused\",\"paused\":") + (g_paused ? "true" : "false") + "}");
}

void ApplySettings() {
  g_feed.all = g_cfg.show == "all";
  g_feed.mouse = g_cfg.mouse;
  g_feed.hold = g_cfg.seconds * 1000LL;
  Redraw();
}

// ---------- the main window ----------
void ShowMain() {
  if (!IsWindowVisible(g_hwnd)) {
    ShowWindow(g_hwnd, g_showMax ? SW_SHOWMAXIMIZED : SW_SHOW);
    g_showMax = false;
  }
  if (IsIconic(g_hwnd)) ShowWindow(g_hwnd, SW_RESTORE);
  SetForegroundWindow(g_hwnd);
  if (g_ctl) {
    g_ctl->put_IsVisible(TRUE);
    g_ctl->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
  }
}

// Closing the window: it goes to the tray, where it keeps showing keys. The first time, a note.
void HideMain() {
  if (!IsWindowVisible(g_hwnd)) return;
  SavePlacement();
  ShowWindow(g_hwnd, SW_HIDE);
  if (g_ctl) g_ctl->put_IsVisible(FALSE);
  if (!g_cfg.trayTip && !g_test) {
    g_cfg.trayTip = true;
    SaveCfg();
    Notify(g_words->hereTitle, g_words->hereText);
  }
}

void OnMenu(UINT cmd) {
  if (cmd == kMenuPause) SetPaused(!g_paused);
  if (cmd == kMenuOpen) ShowMain();
  if (cmd == kMenuQuit) DestroyWindow(g_hwnd);
}

void TrayMenu(int x, int y) {
  HMENU m = CreatePopupMenu();
  AppendMenuW(m, MF_STRING | (g_paused ? MF_CHECKED : 0), kMenuPause, g_words->menuPause);
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING, kMenuOpen, g_words->menuOpen);
  AppendMenuW(m, MF_STRING, kMenuQuit, g_words->menuQuit);
  SetMenuDefaultItem(m, kMenuOpen, FALSE);
  SetForegroundWindow(g_hwnd);  // so the menu closes when the user clicks elsewhere
  const UINT align = GetSystemMetrics(SM_MENUDROPALIGNMENT) ? TPM_RIGHTALIGN : TPM_LEFTALIGN;
  const int cmd = TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | align, x, y, g_hwnd, nullptr);
  PostMessageW(g_hwnd, WM_NULL, 0, 0);
  DestroyMenu(m);
  if (cmd > 0) OnMenu((UINT)cmd);
}

// ---------- page messages ----------
// Messages from the page, handled after the WebView2 event returns. A new verb: here and in the
// page's send() calls, and in docs/PLAN.md's message list.
void OnPage(const std::string& m) {
  const size_t colon = m.find(':');
  const std::string verb = m.substr(0, colon), arg = colon == std::string::npos ? "" : m.substr(colon + 1);
  if (verb == "ready") {
    SendBoot();
  } else if (verb == "lang") {
    g_cfg.lang = arg == "en" || arg == "zh-TW" ? arg : "auto";
    g_words = &WordsFor(g_cfg.lang);
    SaveCfg();
    SetWindowTextW(g_hwnd, g_words->appName);
    TrayUpdate();
    g_feed.Clear();
    Redraw();
    SendBoot();
  } else if (verb == "set") {  // set:<key>=<value>, as in settings.txt; the page already shows it
    const size_t eq = arg.find('=');
    if (eq != std::string::npos && arg.substr(0, eq) != "lang" && core::SetValue(g_cfg, arg.substr(0, eq), arg.substr(eq + 1))) {
      SaveCfg();
      ApplySettings();
    }
  } else if (verb == "pause") {
    SetPaused(arg == "1");
  } else if (verb == "autostart") {
    if (!SetAutostart(arg == "1")) Toast("autostartFail");
    PostJson(std::string("{\"t\":\"autostart\",\"on\":") + (Autostart() ? "true" : "false") + "}");
  } else if (verb == "hide") {
    HideMain();
  } else if (verb == "quit") {
    DestroyWindow(g_hwnd);
  }
}

HRESULT OnPageMessage(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* e) {
  LPWSTR raw = nullptr;
  if (FAILED(e->TryGetWebMessageAsString(&raw)) || !raw) return S_OK;
  std::string m = Utf8(raw);
  CoTaskMemFree(raw);
  Defer([m = std::move(m)] { OnPage(m); });
  return S_OK;
}

// Only text fields get a context menu (cut, copy, paste), as in a native app.
HRESULT OnContextMenu(ICoreWebView2*, ICoreWebView2ContextMenuRequestedEventArgs* e) {
  ComPtr<ICoreWebView2ContextMenuTarget> target;
  BOOL editable = FALSE;
  if (SUCCEEDED(e->get_ContextMenuTarget(&target))) target->get_IsEditable(&editable);
  if (!editable) e->put_Handled(TRUE);
  return S_OK;
}

// The page stays the page: no new windows, no navigating away.
HRESULT OnNewWindow(ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* e) {
  e->put_Handled(TRUE);
  return S_OK;
}

HRESULT OnNavigationStarting(ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* e) {
  LPWSTR uri = nullptr;
  if (SUCCEEDED(e->get_Uri(&uri)) && uri) {
    if (wcsncmp(uri, L"http", 4) == 0 || wcsncmp(uri, L"file:", 5) == 0) e->put_Cancel(TRUE);
    CoTaskMemFree(uri);
  }
  return S_OK;
}

std::wstring LoadUi() {
  HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(kUiResource), RT_RCDATA);
  HGLOBAL mem = res ? LoadResource(nullptr, res) : nullptr;
  const char* p = mem ? static_cast<const char*>(LockResource(mem)) : nullptr;
  if (!p) return {};
  int n = (int)SizeofResource(nullptr, res);
  if (n >= 3 && std::memcmp(p, "\xEF\xBB\xBF", 3) == 0) {
    p += 3;
    n -= 3;
  }
  return Wide(std::string_view(p, n));
}

void OnController(HRESULT hr, ICoreWebView2Controller* raw) {
  if (SUCCEEDED(hr) && raw) {
    g_ctl = raw;
    g_ctl->get_CoreWebView2(&g_view);
  }
  if (!g_view) {
    Fatal(g_words->noWebView);
    DestroyWindow(g_hwnd);
    return;
  }
  ComPtr<ICoreWebView2Controller2> c2;
  if (SUCCEEDED(g_ctl.As(&c2))) c2->put_DefaultBackgroundColor({255, GetRValue(kBg), GetGValue(kBg), GetBValue(kBg)});
  ComPtr<ICoreWebView2Controller4> c4;
  if (SUCCEEDED(g_ctl.As(&c4))) c4->put_AllowExternalDrop(FALSE);  // a dropped file would replace the page
  ComPtr<ICoreWebView2Settings> s;
  if (SUCCEEDED(g_view->get_Settings(&s))) {
    s->put_AreDevToolsEnabled(FALSE);
    s->put_IsStatusBarEnabled(FALSE);
    s->put_IsZoomControlEnabled(FALSE);
    ComPtr<ICoreWebView2Settings3> s3;  // no F5, Ctrl+F, Ctrl+P...; copy and paste still work
    if (SUCCEEDED(s.As(&s3))) s3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
  }
  EventRegistrationToken token;
  ComPtr<ICoreWebView2_11> v11;
  if (SUCCEEDED(g_view.As(&v11)))
    v11->add_ContextMenuRequested(Callback<ICoreWebView2ContextMenuRequestedEventHandler>(OnContextMenu).Get(), &token);
  g_view->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(OnPageMessage).Get(), &token);
  g_view->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(OnNewWindow).Get(), &token);
  g_view->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(OnNavigationStarting).Get(), &token);
  RECT rc;
  GetClientRect(g_hwnd, &rc);
  g_ctl->put_Bounds(rc);
  g_ctl->put_IsVisible(IsWindowVisible(g_hwnd));
  g_view->NavigateToString(LoadUi().c_str());
}

void StartView() {
  const HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
      nullptr, g_dir.empty() ? nullptr : g_dir.c_str(), nullptr,
      Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
          [](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
            if (SUCCEEDED(hr) && env)
              hr = env->CreateCoreWebView2Controller(
                  g_hwnd, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                              [](HRESULT hr, ICoreWebView2Controller* c) -> HRESULT {
                                OnController(hr, c);
                                return S_OK;
                              })
                              .Get());
            if (FAILED(hr)) {
              Fatal(g_words->needRuntime);
              DestroyWindow(g_hwnd);
            }
            return S_OK;
          })
          .Get());
  if (FAILED(hr)) {
    Fatal(g_words->needRuntime);
    DestroyWindow(g_hwnd);
  }
}

LRESULT CALLBACK OverlayProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_NCHITTEST) return HTTRANSPARENT;  // clicks go through to what's under it
  return DefWindowProcW(h, m, w, l);
}

LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  static const UINT taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
  if (m == taskbarCreated && taskbarCreated) {  // Explorer restarted: the tray icon is gone
    TrayAdd();
    return 0;
  }
  switch (m) {
    case WM_APP_RUN: {
      const std::unique_ptr<std::function<void()>> f(reinterpret_cast<std::function<void()>*>(l));
      (*f)();
      return 0;
    }
    case WM_APP_SHOW:
      ShowMain();
      return 0;
    case WM_APP_KEY:
      OnKey(w, l);
      return 0;
    case WM_APP_MOUSE:
      if (g_cfg.mouse) OnMouse(w, l);
      return 0;
    case WM_APP_TRAY:
      switch (LOWORD(l)) {
        case NIN_SELECT:
        case NIN_KEYSELECT:
        case NIN_BALLOONUSERCLICK:
          ShowMain();
          break;
        case WM_CONTEXTMENU: TrayMenu((short)LOWORD(w), (short)HIWORD(w)); break;
      }
      return 0;
    case WM_COMMAND:  // the tray menu's items (and tests posting them)
      if (HIWORD(w) == 0 && LOWORD(w) >= kMenuPause && LOWORD(w) <= kMenuQuit) OnMenu(LOWORD(w));
      return 0;
    case WM_TIMER:
      if (w == kFadeTimer) Redraw();
      return 0;
    case WM_SIZE:
      if (g_ctl) {
        if (IsWindowVisible(h)) g_ctl->put_IsVisible(w != SIZE_MINIMIZED);
        RECT rc;
        GetClientRect(h, &rc);
        g_ctl->put_Bounds(rc);
      }
      return 0;
    case WM_MOVE:  // keeps the page's popups (a select's list) by the window
      if (g_ctl) g_ctl->NotifyParentWindowPositionChanged();
      return 0;
    case WM_SETFOCUS:
      if (g_ctl) g_ctl->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
      return 0;
    case WM_GETMINMAXINFO: {
      const UINT dpi = GetDpiForWindow(h);
      RECT r{0, 0, Scale(kMinW, dpi), Scale(kMinH, dpi)};
      AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
      reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize = {r.right - r.left, r.bottom - r.top};
      return 0;
    }
    case WM_DPICHANGED: {
      const RECT* r = reinterpret_cast<const RECT*>(l);
      SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
      return 0;
    }
    case WM_DISPLAYCHANGE:
      Redraw();
      return 0;
    case WM_CLOSE:  // to the tray, where it keeps showing keys
      HideMain();
      return 0;
    case WM_ENDSESSION:
      if (w) SavePlacement();
      return 0;
    case WM_DESTROY:
      if (IsWindowVisible(h)) SavePlacement();
      Hook(false);
      KillTimer(h, kFadeTimer);
      if (g_overlay) DestroyWindow(g_overlay);
      Shell_NotifyIconW(NIM_DELETE, &g_nid);
      if (g_ctl) g_ctl->Close();
      g_ctl.Reset();
      g_view.Reset();
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(h, m, w, l);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  g_inst = inst;

  // --tray: started with Windows, only the tray icon. For tests: --data <folder> keeps everything
  // there, runs alongside a normal copy, ignores real input (tests post WM_APP_KEY / WM_APP_MOUSE)
  // and writes the overlay to overlay.txt / overlay.bmp instead of showing it.
  bool trayOnly = false;
  int argc = 0;
  if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
    for (int i = 1; i < argc; i++) {
      if (wcscmp(argv[i], L"--tray") == 0) trayOnly = true;
      if (wcscmp(argv[i], L"--data") == 0 && i + 1 < argc) {
        wchar_t full[MAX_PATH];
        if (GetFullPathNameW(argv[++i], MAX_PATH, full, nullptr)) g_dir = full;
        g_test = true;
      }
    }
    LocalFree(argv);
  }

  // One copy at a time: a second start shows the first one's window. A test copy runs alongside.
  if (!g_test) {
    CreateMutexW(nullptr, FALSE, kMutex);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
      if (HWND other = FindWindowW(kClass, nullptr)) {
        DWORD pid = 0;
        GetWindowThreadProcessId(other, &pid);
        AllowSetForegroundWindow(pid);
        PostMessageW(other, WM_APP_SHOW, 0, 0);
      }
      return 0;
    }
  }
  if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;

  if (g_dir.empty()) g_dir = DataDir();
  if (!g_dir.empty()) g_cfg = core::LoadSettings(ReadAll(g_dir + L"\\settings.txt"));
  g_words = &WordsFor(g_cfg.lang);

  g_iconBig = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
  g_iconSmall = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                  GetSystemMetrics(SM_CYSMICON), 0);
  g_iconOff = GrayIcon(g_iconSmall);
  WNDCLASSEXW wc{sizeof wc};
  wc.lpfnWndProc = WndProc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hIcon = g_iconBig;
  wc.hIconSm = g_iconSmall;
  wc.hbrBackground = CreateSolidBrush(kBg);
  wc.lpszClassName = kClass;
  RegisterClassExW(&wc);
  WNDCLASSEXW oc{sizeof oc};
  oc.lpfnWndProc = OverlayProc;
  oc.hInstance = inst;
  oc.lpszClassName = kOverlayClass;
  RegisterClassExW(&oc);

  // Centered in the primary monitor's work area, shrunk to fit it.
  const UINT dpi = GetDpiForSystem();
  RECT r{0, 0, Scale(kStartW, dpi), Scale(kStartH, dpi)};
  AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
  RECT work{0, 0, r.right - r.left, r.bottom - r.top};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  const int w = std::min<int>(r.right - r.left, work.right - work.left);
  const int h = std::min<int>(r.bottom - r.top, work.bottom - work.top);
  g_hwnd = CreateWindowExW(0, kClass, g_words->appName, WS_OVERLAPPEDWINDOW, work.left + (work.right - work.left - w) / 2,
                           work.top + (work.bottom - work.top - h) / 2, w, h, nullptr, nullptr, inst, nullptr);
  if (!g_hwnd) return 1;
  BOOL dark = TRUE;
  DwmSetWindowAttribute(g_hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
  COLORREF caption = kBg;  // Windows 11: the title bar takes the page's color
  DwmSetWindowAttribute(g_hwnd, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof caption);
  // The bubbles' window: on top, never active, clicks go through, not in the taskbar or Alt+Tab.
  if (!g_test)
    g_overlay = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kOverlayClass,
                                L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, inst, nullptr);

  // Where it was last closed (Windows pulls it onto a screen if that one is gone), still hidden.
  const std::string place = g_dir.empty() ? std::string() : ReadAll(g_dir + L"\\window.bin");
  WINDOWPLACEMENT wp{};
  if (place.size() == sizeof wp) std::memcpy(&wp, place.data(), sizeof wp);
  if (wp.length == sizeof wp) {
    g_showMax = wp.showCmd == SW_SHOWMAXIMIZED;
    wp.showCmd = SW_HIDE;
    wp.flags = 0;
    SetWindowPlacement(g_hwnd, &wp);
  }

  ApplySettings();
  Hook(true);
  TrayAdd();
  if (!g_test && Autostart()) SetAutostart(true);  // follows the exe if it was moved
  StartView();
  if (!trayOnly) ShowMain();

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0)) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  return (int)msg.wParam;
}
