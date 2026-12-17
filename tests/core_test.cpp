// Tests of src/core.h and src/render.h. Run from the repo root: powershell -ExecutionPolicy Bypass -File build.ps1 -Test
#include <cstdio>

#include "core.h"
#include "render.h"

static int g_fail = 0, g_pass = 0;

#define CHECK(...)                                                      \
  do {                                                                  \
    if (__VA_ARGS__) {                                                  \
      g_pass++;                                                         \
    } else {                                                            \
      g_fail++;                                                         \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #__VA_ARGS__); \
    }                                                                   \
  } while (0)

using namespace core;

static std::string Shown(const Feed& f) {
  std::string s;
  for (const auto& b : f.items) s += Feed::Text(b) + "|";
  return s;
}
static const Mods mNone{}, mCtrl{true}, mCtrlShift{true, false, true}, mShift{false, false, true}, mWin{false, false, false, true};

static void SettingsFile() {
  const Settings d = LoadSettings("");
  CHECK(d.lang == "auto" && d.show == "keys" && d.mouse && d.pos == "bc" && d.screen == "main" && d.size == "m" && d.seconds == 2 && !d.trayTip);
  CHECK(LoadSettings("show=all").show == "all" && LoadSettings("show=everything").show == "keys");
  CHECK(LoadSettings("pos=tr").pos == "tr" && LoadSettings("pos=middle").pos == "bc");
  CHECK(LoadSettings("seconds=5").seconds == 5 && LoadSettings("seconds=0").seconds == 2 && LoadSettings("seconds=10").seconds == 2);
  CHECK(!LoadSettings("mouse=0").mouse && LoadSettings("mouse=off").mouse);
  Settings s;
  s.lang = "zh-TW", s.show = "all", s.mouse = false, s.pos = "tl", s.screen = "mouse", s.size = "l", s.seconds = 4, s.trayTip = true;
  const Settings r = LoadSettings(SaveSettings(s));
  CHECK(r.lang == "zh-TW" && r.show == "all" && !r.mouse && r.pos == "tl" && r.screen == "mouse" && r.size == "l" && r.seconds == 4 && r.trayTip);
  CHECK(SettingsJson(s) == "{\"lang\":\"zh-TW\",\"show\":\"all\",\"mouse\":false,\"pos\":\"tl\",\"screen\":\"mouse\",\"size\":\"l\",\"seconds\":4}");
  CHECK(!SetValue(s, "keys", "abc"));  // nothing typed is ever kept
}

static void Keys() {
  CHECK(KeyName('A') == "A" && KeyName('7') == "7" && KeyName(kF1) == "F1" && KeyName(kF24) == "F24");
  CHECK(KeyName(kReturn) == "Enter" && KeyName(kEscape) == "Esc" && KeyName(kSpace) == "Space" && KeyName(kDelete) == "Delete");
  CHECK(KeyName(kLeft) == "\xE2\x86\x90" && KeyName(kNumpad0 + 5) == "Num 5" && KeyName(kSnapshot) == "Print Screen");
  CHECK(KeyName(kLControl) == "Ctrl" && KeyName(kRMenu) == "Alt" && KeyName(kRShift) == "Shift" && KeyName(kLWin) == "Win");
  CHECK(KeyName(kOem1) == ";" && KeyName(kOem1, "\xC3\xB6") == "\xC3\xB6" && KeyName(0xDB) == "[" && KeyName(0xDE) == "'");
  CHECK(KeyName(0xFF) == "Key FF");
  CHECK(Special(kF1 + 4) && Special(kReturn) && Special(kTab) && Special(kLeft) && Special(kVolumeUp) && Special(kEscape));
  CHECK(!Special('A') && !Special(kSpace) && !Special(kOem1) && !Special(kNumpad0) && !Special(kLShift));
  CHECK(Modifier(kLControl) == 1 && Modifier(kMenu) == 2 && Modifier(kRShift) == 3 && Modifier(kRWin) == 4 && Modifier('A') == 0);
  const long long packed = PackKey(true, true, Mods{true, false, true, true}, true);
  CHECK(packed == (1 | 2 | 4 | 8 | 32 | 64));
  const Mods m = UnpackMods(packed);
  CHECK(m.ctrl && !m.alt && m.shift && m.win);
}

static void Feeding() {
  Feed f;  // shortcuts only
  CHECK(!f.KeyDown('H', mNone, "H", "h", 0));  // typing: not shown
  CHECK(!f.KeyDown('H', mShift, "H", "H", 10));
  CHECK(!f.KeyDown(kSpace, mNone, "", " ", 20));
  CHECK(f.items.empty());
  CHECK(f.KeyDown('S', mCtrlShift, "S", "", 100) && Shown(f) == "Ctrl + Shift + S|");
  CHECK(f.KeyDown('Z', mCtrl, "Z", "", 200) && f.KeyDown('Z', mCtrl, "Z", "", 300) && f.KeyDown('Z', mCtrl, "Z", "", 400));
  CHECK(Shown(f) == "Ctrl + Shift + S|Ctrl + Z \xC3\x97" "3|");
  CHECK(f.KeyDown(kTab, mShift, "", "", 500) && f.KeyDown(kF1 + 4, mNone, "", "", 600));
  CHECK(Shown(f) == "Ctrl + Z \xC3\x97" "3|Shift + Tab|F5|");  // three at most
  CHECK(f.KeyDown(kSpace, mWin, "", " ", 700) && f.items.back().keys.size() == 2 && f.items.back().keys[0] == "Win");
  // The same combo after it has gone starts over.
  f.Clear();
  f.KeyDown('C', mCtrl, "C", "", 0);
  CHECK(f.KeyDown('C', mCtrl, "C", "", 2500) && Shown(f) == "Ctrl + C|Ctrl + C|");
  // Expiring and fading.
  CHECK(f.Opacity(f.items[0], 1000) == 1.0 && f.Opacity(f.items[0], 1850) == 0.5 && f.Opacity(f.items[0], 2000) == 0);
  CHECK(f.Expire(2001) && Shown(f) == "Ctrl + C|");
  CHECK(!f.Expire(2002));
  // A modifier alone shows when let go with nothing else pressed.
  f.Clear();
  CHECK(!f.KeyDown(kLWin, mNone, "", "", 0) && !f.KeyDown(kLWin, mNone, "", "", 50));  // held: repeats
  CHECK(f.KeyUp(kLWin, 100) && Shown(f) == "Win|");
  f.Clear();
  f.KeyDown(kLControl, mNone, "", "", 0);
  f.KeyDown('V', mCtrl, "V", "", 10);
  CHECK(!f.KeyUp(kLControl, 20) && Shown(f) == "Ctrl + V|");
  f.Clear();
  f.KeyDown(kLControl, mNone, "", "", 0);
  f.KeyDown(kLShift, mCtrl, "", "", 5);
  CHECK(!f.KeyUp(kLShift, 10) && !f.KeyUp(kLControl, 20) && f.items.empty());  // two modifiers: nothing
  CHECK(!f.KeyUp('A', 30));
  // After other keys (typing, a combo), Win alone still shows.
  f.Clear();
  f.KeyDown('A', mNone, "A", "a", 0);
  f.KeyDown(kReturn, mNone, "", "\r", 10);
  CHECK(!f.KeyDown(kLWin, mNone, "", "", 20) && f.KeyUp(kLWin, 30) && f.items.back().keys[0] == "Win");
  f.KeyDown(kLWin, mNone, "", "", 40);
  f.KeyDown(kLWin, mWin, "", "", 50);  // held: it repeats, now seen as down
  CHECK(f.KeyUp(kLWin, 60) && f.items.back().count == 2);
}

static void Typing() {
  Feed f;
  f.all = true;
  CHECK(f.KeyDown('H', mShift, "H", "H", 0) && f.KeyDown('I', mNone, "I", "i", 100) && f.KeyDown(kSpace, mNone, "", " ", 200));
  CHECK(f.KeyDown(0xBA, mShift, ";", ":", 300) && Shown(f) == "Hi :|");
  CHECK(f.KeyDown(kReturn, mNone, "", "\r", 400) && Shown(f) == "Hi :|Enter|");  // Enter types \r: a key
  CHECK(f.KeyDown('X', mNone, "X", "x", 500) && Shown(f) == "Hi :|Enter|x|");  // after a key: new typing
  CHECK(f.KeyDown(kNumpad0, mNone, "", "", 600) && Shown(f) == "Enter|x|Num 0|");  // all: even keys that type nothing
  f.Clear();
  for (int i = 0; i < 60; i++) f.KeyDown('A' + i % 26, mNone, "", std::string(1, (char)('a' + i % 26)), i);
  CHECK(f.items.size() == 1 && f.items[0].typed.size() == kMaxTyped && f.items[0].typed.back() == 'h');
  f.Clear();
  for (int i = 0; i < 45; i++) f.KeyDown('A', mNone, "", "\xE4\xB8\xAD", i);  // 中 x45: cut whole characters
  CHECK(f.items[0].typed.size() == kMaxTyped * 3);
  f.Clear();
  f.KeyDown('A', mNone, "", "a", 0);
  f.KeyDown('B', mNone, "", "b", 2500);  // the first has gone: a new one
  CHECK(Shown(f) == "a|b|");
}

static void Mouse() {
  Feed f;
  const MouseNames n;
  CHECK(f.Mouse(kLeftButton, mNone, 10, 10, 500, 0, n) && Shown(f) == "Left click|");
  CHECK(f.Mouse(kLeftButton, mNone, 12, 9, 500, 300, n) && Shown(f) == "Double-click|");
  CHECK(f.Mouse(kLeftButton, mNone, 12, 9, 500, 400, n) && Shown(f) == "Double-click|Left click|");  // a third: new
  CHECK(f.Mouse(kLeftButton, mNone, 50, 9, 500, 500, n) && Shown(f) == "Double-click|Left click|Left click|");  // moved: not double
  f.Clear();
  f.Mouse(kRightButton, mCtrl, 0, 0, 500, 0, n);
  CHECK(Shown(f) == "Ctrl + Right click|");
  CHECK(f.Mouse(kRightButton, mCtrl, 0, 0, 500, 900, n) && Shown(f) == "Ctrl + Right click|Ctrl + Right click|");  // too slow
  f.Clear();
  CHECK(f.Mouse(kWheelDown, mNone, 0, 0, 500, 0, n) && f.Mouse(kWheelDown, mNone, 0, 0, 500, 50, n));
  CHECK(Shown(f) == "Wheel \xE2\x86\x93 \xC3\x97" "2|");
  CHECK(f.Mouse(kX1Button, mNone, 0, 0, 500, 60, n) && f.items.back().keys[0] == "Back button");
  CHECK(!f.Mouse(99, mNone, 0, 0, 500, 70, n));
  f.mouse = false;
  CHECK(!f.Mouse(kLeftButton, mNone, 0, 0, 500, 80, n));
  // A click between a modifier going down and up: no lone modifier.
  f.mouse = true;
  f.Clear();
  f.KeyDown(kLControl, mNone, "", "", 0);
  f.Mouse(kLeftButton, mCtrl, 0, 0, 500, 10, n);
  CHECK(!f.KeyUp(kLControl, 20) && Shown(f) == "Ctrl + Left click|");
}

static int Alpha(const render::Picture& p, int x, int y) { return p.bgra[((size_t)y * p.w + x) * 4 + 3]; }

static void Render() {
  CHECK(render::Draw({}, 22, 'c').w == 0);
  render::Item a;
  a.keys = {"Ctrl", "Shift", "S"};
  const render::Picture one = render::Draw({a}, 22, 'c');
  CHECK(one.w > 100 && one.h > 30 && one.h < 70 && one.bgra.size() == (size_t)one.w * one.h * 4);
  CHECK(Alpha(one, 0, 0) == 0 && Alpha(one, one.w - 1, one.h - 1) == 0);  // round corners
  const int mid = Alpha(one, 4, one.h / 2);
  CHECK(mid >= 220 && mid <= 226);  // the bubble: 88%
  int white = 0;
  for (size_t i = 0; i < one.bgra.size(); i += 4) white += one.bgra[i] > 240 && one.bgra[i + 1] > 240 && one.bgra[i + 2] > 240 && one.bgra[i + 3] > 240;
  CHECK(white > 30);  // text
  for (size_t i = 0; i < one.bgra.size(); i += 4) {
    const uint8_t al = one.bgra[i + 3];
    if (one.bgra[i] > al || one.bgra[i + 1] > al || one.bgra[i + 2] > al) {  // premultiplied: never above alpha
      CHECK(false);
      break;
    }
  }
  render::Item b;
  b.keys = {"Ctrl", "Shift", "Alt", "Delete"};
  b.count = 3;
  render::Item t;
  t.typed = "hello 中文";
  t.opacity = 0.5;
  const render::Picture three = render::Draw({a, b, t}, 22, 'r');
  CHECK(three.w > one.w && three.h > one.h * 3 - 10);
  const int faded = Alpha(three, three.w - 4, three.h - 8);
  CHECK(faded >= 108 && faded <= 114);  // half of 88%
  CHECK(Alpha(three, 0, 8) == 0);  // right-aligned: the narrower first bubble leaves the left empty
  const render::Picture big = render::Draw({a}, 36, 'c');
  CHECK(big.w > one.w * 3 / 2 && big.h > one.h * 3 / 2);
}

int main() {
  SettingsFile();
  Keys();
  Feeding();
  Typing();
  Mouse();
  Render();
  std::printf("core: %d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
