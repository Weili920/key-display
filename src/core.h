// Key Display's logic that needs no Windows: settings.txt, key names, and the feed of bubbles
// (what shows, merged, repeated and faded). tests/core_test.cpp checks it.
// Nothing here writes keys anywhere: the feed only keeps the few bubbles on screen.
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace core {

inline bool IsWs(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

inline std::string_view Trim(std::string_view s) {
  while (!s.empty() && IsWs(s.front())) s.remove_prefix(1);
  while (!s.empty() && IsWs(s.back())) s.remove_suffix(1);
  return s;
}

inline std::vector<std::string_view> Lines(std::string_view s) {
  std::vector<std::string_view> v;
  while (!s.empty()) {
    const size_t nl = s.find('\n');
    v.push_back(s.substr(0, nl));
    if (nl == std::string_view::npos) break;
    s.remove_prefix(nl + 1);
  }
  return v;
}

inline void Json(std::string& o, std::string_view s) {
  static const char hex[] = "0123456789abcdef";
  o += '"';
  for (const char ch : s) {
    const unsigned char c = (unsigned char)ch;
    if (c == '"' || c == '\\') {
      o += '\\';
      o += ch;
    } else if (c == '\n') {
      o += "\\n";
    } else if (c == '\r') {
      o += "\\r";
    } else if (c == '\t') {
      o += "\\t";
    } else if (c < 0x20) {
      o += "\\u00";
      o += hex[c >> 4];
      o += hex[c & 15];
    } else {
      o += ch;
    }
  }
  o += '"';
}

// ---------- settings ----------
struct Settings {
  std::string lang = "auto";  // auto (follow Windows), en or zh-TW
  std::string show = "keys";  // keys: shortcuts and special keys only; all: typing too
  bool mouse = true;          // clicks and the wheel
  std::string pos = "bc";     // where: b/t (bottom, top) + l/c/r
  std::string screen = "main";  // main (the primary monitor) or mouse (where the pointer is)
  std::string size = "m";     // s, m or l
  int seconds = 2;            // how long a bubble stays, 1-5
  bool trayTip = false;       // the "still in the tray" note was shown once
};

inline bool SetValue(Settings& s, std::string_view k, std::string_view v) {
  k = Trim(k);
  v = Trim(v);
  const auto pick = [&](std::string& to, std::initializer_list<const char*> ok) {
    for (const char* o : ok)
      if (v == o) return to = std::string(v), true;
    return false;
  };
  if (k == "lang") {
    s.lang = v == "en" || v == "zh-TW" ? std::string(v) : "auto";
    return true;
  }
  if (k == "show") return pick(s.show, {"keys", "all"});
  if (k == "pos") return pick(s.pos, {"bl", "bc", "br", "tl", "tc", "tr"});
  if (k == "screen") return pick(s.screen, {"main", "mouse"});
  if (k == "size") return pick(s.size, {"s", "m", "l"});
  if (k == "seconds") {
    if (v.size() != 1 || v[0] < '1' || v[0] > '5') return false;
    s.seconds = v[0] - '0';
    return true;
  }
  if (k == "mouse" || k == "trayTip") {
    if (v != "0" && v != "1") return false;
    (k == "mouse" ? s.mouse : s.trayTip) = v == "1";
    return true;
  }
  return false;
}

inline Settings LoadSettings(std::string_view text) {
  Settings s;
  for (auto line : Lines(text)) {
    const size_t eq = line.find('=');
    if (eq != std::string_view::npos) SetValue(s, line.substr(0, eq), line.substr(eq + 1));
  }
  return s;
}

inline std::string SaveSettings(const Settings& s) {
  return "lang=" + s.lang + "\nshow=" + s.show + "\nmouse=" + (s.mouse ? "1" : "0") + "\npos=" + s.pos + "\nscreen=" + s.screen +
         "\nsize=" + s.size + "\nseconds=" + std::to_string(s.seconds) + "\ntrayTip=" + (s.trayTip ? "1" : "0") + "\n";
}

inline std::string SettingsJson(const Settings& s) {
  std::string o = "{\"lang\":";
  Json(o, s.lang);
  o += ",\"show\":";
  Json(o, s.show);
  o += std::string(",\"mouse\":") + (s.mouse ? "true" : "false") + ",\"pos\":";
  Json(o, s.pos);
  o += ",\"screen\":";
  Json(o, s.screen);
  o += ",\"size\":";
  Json(o, s.size);
  return o + ",\"seconds\":" + std::to_string(s.seconds) + "}";
}

// ---------- keys ----------
// Virtual-key codes used here (winuser.h), so this file needs no Windows headers.
enum Vk : int {
  kBack = 0x08, kTab = 0x09, kReturn = 0x0D, kShift = 0x10, kControl = 0x11, kMenu = 0x12, kPause = 0x13, kCapital = 0x14,
  kEscape = 0x1B, kSpace = 0x20, kPrior = 0x21, kNext = 0x22, kEnd = 0x23, kHome = 0x24, kLeft = 0x25, kUp = 0x26, kRight = 0x27,
  kDown = 0x28, kSnapshot = 0x2C, kInsert = 0x2D, kDelete = 0x2E, kLWin = 0x5B, kRWin = 0x5C, kApps = 0x5D, kNumpad0 = 0x60,
  kMultiply = 0x6A, kAdd = 0x6B, kSubtract = 0x6D, kDecimal = 0x6E, kDivide = 0x6F, kF1 = 0x70, kF24 = 0x87, kNumLock = 0x90,
  kScroll = 0x91, kLShift = 0xA0, kRShift = 0xA1, kLControl = 0xA2, kRControl = 0xA3, kLMenu = 0xA4, kRMenu = 0xA5,
  kBrowserBack = 0xA6, kBrowserHome = 0xAC, kVolumeMute = 0xAD, kVolumeDown = 0xAE, kVolumeUp = 0xAF, kNextTrack = 0xB0,
  kPrevTrack = 0xB1, kMediaStop = 0xB2, kPlayPause = 0xB3, kOem1 = 0xBA, kOem102 = 0xE2,
};

// Ctrl, Alt, Shift or Win: 1-4, else 0.
inline int Modifier(int vk) {
  switch (vk) {
    case kLControl: case kRControl: case kControl: return 1;
    case kLMenu: case kRMenu: case kMenu: return 2;
    case kLShift: case kRShift: case kShift: return 3;
    case kLWin: case kRWin: return 4;
  }
  return 0;
}

struct Mods {
  bool ctrl = false, alt = false, shift = false, win = false;
};

// Keys that type nothing: function, editing and moving keys, locks, media keys. Shown alone.
inline bool Special(int vk) {
  if (vk >= kF1 && vk <= kF24) return true;
  if (vk >= kPrior && vk <= kDown) return true;
  if (vk >= kBrowserBack && vk <= 0xB7) return true;  // browser, volume, media, mail, apps
  switch (vk) {
    case kBack: case kTab: case kReturn: case kPause: case kCapital: case kEscape: case kSnapshot: case kInsert:
    case kDelete: case kApps: case kNumLock: case kScroll:
      return true;
  }
  return false;
}

// What a key's cap says. `cap` is the character the keyboard layout puts on it (for letters and
// punctuation; may be empty).
inline std::string KeyName(int vk, std::string_view cap = {}) {
  if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return std::string(1, (char)vk);
  if (vk >= kF1 && vk <= kF24) return "F" + std::to_string(vk - kF1 + 1);
  if (vk >= kNumpad0 && vk <= kNumpad0 + 9) return "Num " + std::to_string(vk - kNumpad0);
  switch (vk) {
    case kBack: return "Backspace";
    case kTab: return "Tab";
    case kReturn: return "Enter";
    case kPause: return "Pause";
    case kCapital: return "Caps Lock";
    case kEscape: return "Esc";
    case kSpace: return "Space";
    case kPrior: return "Page Up";
    case kNext: return "Page Down";
    case kEnd: return "End";
    case kHome: return "Home";
    case kLeft: return "\xE2\x86\x90";   // ←
    case kUp: return "\xE2\x86\x91";     // ↑
    case kRight: return "\xE2\x86\x92";  // →
    case kDown: return "\xE2\x86\x93";   // ↓
    case kSnapshot: return "Print Screen";
    case kInsert: return "Insert";
    case kDelete: return "Delete";
    case kApps: return "Menu";
    case kMultiply: return "Num *";
    case kAdd: return "Num +";
    case kSubtract: return "Num -";
    case kDecimal: return "Num .";
    case kDivide: return "Num /";
    case kNumLock: return "Num Lock";
    case kScroll: return "Scroll Lock";
    case kVolumeMute: return "Mute";
    case kVolumeDown: return "Volume Down";
    case kVolumeUp: return "Volume Up";
    case kNextTrack: return "Next Track";
    case kPrevTrack: return "Previous Track";
    case kMediaStop: return "Stop";
    case kPlayPause: return "Play/Pause";
    case kBrowserBack: return "Back";
    case kBrowserBack + 1: return "Forward";
    case kBrowserHome: return "Browser Home";
  }
  if (int m = Modifier(vk)) {
    static const char* names[] = {"", "Ctrl", "Alt", "Shift", "Win"};
    return names[m];
  }
  if (!cap.empty()) return std::string(cap);
  static const char* oem[] = {";", "=", ",", "-", ".", "/", "`"};  // US layout: 0xBA-0xC0
  if (vk >= kOem1 && vk <= kOem1 + 6) return oem[vk - kOem1];
  if (vk >= 0xDB && vk <= 0xDE) return std::string(1, "[\\]'"[vk - 0xDB]);
  if (vk == kOem102) return "\\";
  char buf[16];
  std::snprintf(buf, sizeof buf, "Key %02X", vk & 0xFF);
  return buf;
}

// ---------- messages from the hooks ----------
// A key event packed in a window message, as the hook posts it (and tests can):
// wParam = vk | scan << 16; lParam bit 0 up, 1 extended, 2 Shift, 3 Ctrl, 4 Alt, 5 Win, 6 Caps Lock on.
inline long long PackKey(bool up, bool extended, Mods m, bool caps) {
  return (up ? 1 : 0) | (extended ? 2 : 0) | (m.shift ? 4 : 0) | (m.ctrl ? 8 : 0) | (m.alt ? 16 : 0) | (m.win ? 32 : 0) | (caps ? 64 : 0);
}
inline Mods UnpackMods(long long l) { return {(l & 8) != 0, (l & 16) != 0, (l & 4) != 0, (l & 32) != 0}; }

enum Button : int { kLeftButton = 1, kRightButton, kMiddleButton, kX1Button, kX2Button, kWheelUp, kWheelDown };

// ---------- the feed ----------
struct Bubble {
  std::vector<std::string> keys;  // key caps (a combo), or one label (a click)
  std::string typed;              // typing (show "all"): the text, no caps
  std::string id;                 // what a repeat must match
  int count = 1;                  // pressed again while showing: ×2, ×3...
  long long at = 0;               // last changed, ms
  int x = 0, y = 0;               // a click's place (for a double-click)
  bool dbl = false;
};

// Mouse words in the UI language.
struct MouseNames {
  std::string left = "Left click", right = "Right click", middle = "Middle click", x1 = "Back button", x2 = "Forward button";
  std::string dblLeft = "Double-click", dblRight = "Right double-click", dblMiddle = "Middle double-click";
  std::string wheelUp = "Wheel \xE2\x86\x91", wheelDown = "Wheel \xE2\x86\x93";
};

constexpr int kMaxBubbles = 3;
constexpr long long kFadeMs = 300;
constexpr size_t kMaxTyped = 40;  // characters of typing kept (the end)

class Feed {
 public:
  std::vector<Bubble> items;  // oldest first
  bool all = false;           // show typing too
  bool mouse = true;
  long long hold = 2000;      // how long a bubble shows, ms

  bool Showing(const Bubble& b, long long now) const { return now < b.at + hold; }

  // A key went down. `cap` is the layout's character for the key, `typed` what it types now
  // (UTF-8, empty for none). True if what shows changed.
  bool KeyDown(int vk, Mods m, std::string_view cap, std::string_view typed, long long now) {
    if (const int mod = Modifier(vk)) {
      if (!m.ctrl && !m.alt && !m.shift && !m.win) alone_ = mod;  // the first modifier down: maybe alone
      else if (alone_ != mod) alone_ = -1;                      // with another one: not a lone press
      return false;
    }
    alone_ = -1;
    const bool combo = m.ctrl || m.alt || m.win;
    bool printable = !typed.empty();
    for (const char c : typed)
      if ((unsigned char)c < 0x20 || c == 0x7f) printable = false;
    if (!combo && printable && !Special(vk)) {
      if (!all) return false;
      Bubble* last = items.empty() ? nullptr : &items.back();
      if (last && !last->typed.empty() && Showing(*last, now)) {
        last->typed += typed;
        TrimTyped(last->typed);
        last->at = now;
      } else {
        Bubble b;
        b.typed = std::string(typed);
        b.id = "\ttyping";
        b.at = now;
        Push(std::move(b));
      }
      return true;
    }
    if (!combo && !Special(vk) && !all) return false;  // Shift + something that types nothing
    Bubble b;
    b.keys = ModKeys(m);
    b.keys.push_back(KeyName(vk, cap));
    return Add(std::move(b), now);
  }

  // A key came up: a modifier pressed and let go alone shows by itself.
  bool KeyUp(int vk, long long now) {
    const int mod = Modifier(vk);
    if (!mod) return false;
    const bool lone = alone_ == mod;
    alone_ = 0;
    if (!lone) return false;
    Bubble b;
    b.keys.push_back(KeyName(vk));
    return Add(std::move(b), now);
  }

  // A mouse button went down (or the wheel turned). A second click of the same button at the same
  // place within `dblMs` becomes a double-click.
  bool Mouse(int button, Mods m, int x, int y, long long dblMs, long long now, const MouseNames& n) {
    if (!mouse) return false;
    alone_ = -1;
    const std::string* label = nullptr;
    switch (button) {
      case kLeftButton: label = &n.left; break;
      case kRightButton: label = &n.right; break;
      case kMiddleButton: label = &n.middle; break;
      case kX1Button: label = &n.x1; break;
      case kX2Button: label = &n.x2; break;
      case kWheelUp: label = &n.wheelUp; break;
      case kWheelDown: label = &n.wheelDown; break;
      default: return false;
    }
    Bubble b;
    b.keys = ModKeys(m);
    b.keys.push_back(*label);
    b.x = x, b.y = y;
    const bool click = button <= kMiddleButton;
    if (click && !items.empty()) {
      Bubble& last = items.back();
      const long long dx = last.x - x, dy = last.y - y;
      if (last.id == Id(b) && !last.dbl && now - last.at <= dblMs && dx * dx <= 16 && dy * dy <= 16 && Showing(last, now)) {
        last.keys.back() = button == kLeftButton ? n.dblLeft : button == kRightButton ? n.dblRight : n.dblMiddle;
        last.dbl = true;
        last.at = now;
        return true;
      }
    }
    if (click) return Push(Named(std::move(b), now)), true;
    return Add(std::move(b), now);
  }

  // Bubbles past their time go. True if any went.
  bool Expire(long long now) {
    const size_t before = items.size();
    std::vector<Bubble> keep;
    for (auto& b : items)
      if (Showing(b, now)) keep.push_back(std::move(b));
    items = std::move(keep);
    return items.size() != before;
  }

  // How visible a bubble is: 1, fading to 0 over its last 300 ms.
  double Opacity(const Bubble& b, long long now) const {
    const long long left = b.at + hold - now;
    if (left <= 0) return 0;
    return left >= kFadeMs ? 1.0 : (double)left / kFadeMs;
  }

  void Clear() {
    items.clear();
    alone_ = 0;
  }

  // A bubble as one line of text: "Ctrl + Shift + S ×2", or the typing.
  static std::string Text(const Bubble& b) {
    std::string s = b.typed;
    for (size_t i = 0; i < b.keys.size(); i++) s += (i ? " + " : "") + b.keys[i];
    if (b.count > 1) s += " \xC3\x97" + std::to_string(b.count);  // ×
    return s;
  }

 private:
  int alone_ = 0;  // a modifier (1-4) pressed with nothing else so far; -1 after another key

  static std::vector<std::string> ModKeys(Mods m) {
    std::vector<std::string> k;
    if (m.win) k.push_back("Win");
    if (m.ctrl) k.push_back("Ctrl");
    if (m.alt) k.push_back("Alt");
    if (m.shift) k.push_back("Shift");
    return k;
  }
  static std::string Id(const Bubble& b) {
    std::string id;
    for (const auto& k : b.keys) id += k + "\t";
    return id;
  }
  static Bubble Named(Bubble b, long long now) {
    b.id = Id(b);
    b.at = now;
    return b;
  }
  static void TrimTyped(std::string& s) {
    // Keep the last kMaxTyped characters (UTF-8 aware).
    size_t chars = 0, cut = s.size();
    for (size_t i = s.size(); i > 0; i--) {
      if (((unsigned char)s[i - 1] & 0xC0) != 0x80) {
        if (++chars > kMaxTyped) break;
        cut = i - 1;
      }
    }
    s.erase(0, cut);
  }
  void Push(Bubble b) {
    items.push_back(std::move(b));
    while (items.size() > (size_t)kMaxBubbles) items.erase(items.begin());
  }
  // A combo or the wheel: pressed again while the same one shows, it counts up.
  bool Add(Bubble b, long long now) {
    b = Named(std::move(b), now);
    if (!items.empty() && items.back().id == b.id && Showing(items.back(), now)) {
      items.back().count++;
      items.back().at = now;
      return true;
    }
    Push(std::move(b));
    return true;
  }
};

}  // namespace core
