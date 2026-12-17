// Draws the bubbles: rounded dark boxes with key caps (or typed text), as premultiplied BGRA for
// a layered window. GDI draws the text into a mask; the rest is drawn by hand for clean edges.
// tests/core_test.cpp checks it.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace render {

struct Item {
  std::vector<std::string> keys;  // caps
  std::string typed;              // or text
  int count = 1;
  double opacity = 1;
};

struct Picture {
  int w = 0, h = 0;
  std::vector<uint8_t> bgra;  // premultiplied, top row first
};

constexpr COLORREF kBubble = RGB(22, 24, 30), kCap = RGB(60, 64, 76), kInk = RGB(255, 255, 255), kPlus = RGB(150, 156, 168),
                   kCount = RGB(255, 196, 64);
constexpr double kBubbleAlpha = 0.88;

inline std::wstring Wide(const std::string& s) {
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}

// Blends a color with coverage `a` (0-1) onto a premultiplied pixel.
inline void Blend(Picture& p, int x, int y, COLORREF c, double a) {
  if (x < 0 || y < 0 || x >= p.w || y >= p.h || a <= 0) return;
  uint8_t* d = &p.bgra[((size_t)y * p.w + x) * 4];
  const double keep = 1 - a;
  d[0] = (uint8_t)std::lround(GetBValue(c) * a + d[0] * keep);
  d[1] = (uint8_t)std::lround(GetGValue(c) * a + d[1] * keep);
  d[2] = (uint8_t)std::lround(GetRValue(c) * a + d[2] * keep);
  d[3] = (uint8_t)std::lround(255 * a + d[3] * keep);
}

// A rounded rectangle, edges antialiased (4x4 samples a pixel).
inline void FillRound(Picture& p, double l, double t, double r, double b, double rad, COLORREF c, double alpha) {
  const auto inside = [&](double x, double y) {
    const double cx = std::clamp(x, l + rad, r - rad), cy = std::clamp(y, t + rad, b - rad);
    return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= rad * rad && x >= l && x <= r && y >= t && y <= b;
  };
  for (int y = (int)std::floor(t); y < (int)std::ceil(b); y++)
    for (int x = (int)std::floor(l); x < (int)std::ceil(r); x++) {
      int n = 0;
      for (int sy = 0; sy < 4; sy++)
        for (int sx = 0; sx < 4; sx++) n += inside(x + (sx + 0.5) / 4, y + (sy + 0.5) / 4);
      if (n) Blend(p, x, y, c, alpha * n / 16);
    }
}

struct Mask {
  int w = 0, h = 0;
  std::vector<uint8_t> a;
};

// Text drawn white on black with grayscale antialiasing: its coverage, w x h.
inline Mask TextMask(HDC dc, const std::wstring& s) {
  Mask m;
  SIZE sz{};
  GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &sz);
  TEXTMETRICW tm{};
  GetTextMetricsW(dc, &tm);
  m.w = std::max<int>(1, sz.cx);
  m.h = std::max<int>(1, tm.tmHeight);
  BITMAPINFO bi{};
  bi.bmiHeader = {sizeof(BITMAPINFOHEADER), m.w, -m.h, 1, 32, BI_RGB};
  void* bits = nullptr;
  HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
  if (!bmp || !bits) return m;
  HGDIOBJ old = SelectObject(dc, bmp);
  memset(bits, 0, (size_t)m.w * m.h * 4);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, RGB(255, 255, 255));
  TextOutW(dc, 0, 0, s.c_str(), (int)s.size());
  GdiFlush();
  m.a.resize((size_t)m.w * m.h);
  const uint8_t* px = static_cast<const uint8_t*>(bits);
  for (size_t i = 0; i < m.a.size(); i++) m.a[i] = std::max({px[i * 4], px[i * 4 + 1], px[i * 4 + 2]});
  SelectObject(dc, old);
  DeleteObject(bmp);
  return m;
}

inline void DrawMask(Picture& p, const Mask& m, int x, int y, COLORREF c, double alpha) {
  for (int yy = 0; yy < m.h; yy++)
    for (int xx = 0; xx < m.w; xx++)
      if (const uint8_t a = m.a[(size_t)yy * m.w + xx]) Blend(p, x + xx, y + yy, c, alpha * a / 255);
}

// The bubbles, one under another, each aligned left, center or right ('l', 'c', 'r'). `px` is
// the text height in pixels.
inline Picture Draw(const std::vector<Item>& items, int px, char align) {
  Picture p;
  if (items.empty() || px < 6) return p;
  HDC dc = CreateCompatibleDC(nullptr);
  HFONT font = CreateFontW(-px, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
  HGDIOBJ oldFont = SelectObject(dc, font);
  const int capPadX = std::lround(px * 0.45), capPadY = std::lround(px * 0.16), gap = std::lround(px * 0.3);
  const int pad = std::lround(px * 0.4), between = std::lround(px * 0.35);
  struct Part {
    Mask m;
    COLORREF color;
    bool cap;
  };
  struct Row {
    std::vector<Part> parts;
    int w = 0, h = 0;
    double opacity = 1;
  };
  std::vector<Row> rows;
  const Mask plus = TextMask(dc, L"+");
  int width = 0, height = 0;
  for (const Item& it : items) {
    Row row;
    row.opacity = std::clamp(it.opacity, 0.0, 1.0);
    if (!it.typed.empty()) row.parts.push_back({TextMask(dc, Wide(it.typed)), kInk, false});
    for (size_t i = 0; i < it.keys.size(); i++) {
      if (i) row.parts.push_back({plus, kPlus, false});
      row.parts.push_back({TextMask(dc, Wide(it.keys[i])), kInk, true});
    }
    if (it.count > 1) row.parts.push_back({TextMask(dc, L"×" + std::to_wstring(it.count)), kCount, false});
    int inner = 0, tall = 0;
    for (size_t i = 0; i < row.parts.size(); i++) {
      const Part& part = row.parts[i];
      inner += part.m.w + (part.cap ? capPadX * 2 : 0) + (i ? gap : 0);
      tall = std::max(tall, part.m.h + (part.cap ? capPadY * 2 : 0));
    }
    row.w = inner + pad * 2;
    row.h = tall + pad * 2;
    width = std::max(width, row.w);
    height += row.h + (rows.empty() ? 0 : between);
    rows.push_back(std::move(row));
  }
  p.w = width;
  p.h = height;
  p.bgra.assign((size_t)p.w * p.h * 4, 0);
  int y = 0;
  for (const Row& row : rows) {
    const int x0 = align == 'l' ? 0 : align == 'r' ? width - row.w : (width - row.w) / 2;
    FillRound(p, x0, y, x0 + row.w, y + row.h, px * 0.45, kBubble, kBubbleAlpha * row.opacity);
    int x = x0 + pad;
    for (size_t i = 0; i < row.parts.size(); i++) {
      const Part& part = row.parts[i];
      if (i) x += gap;
      const int ph = part.m.h + (part.cap ? capPadY * 2 : 0), py = y + (row.h - ph) / 2;
      if (part.cap) {
        FillRound(p, x, py, x + part.m.w + capPadX * 2, py + ph, px * 0.22, kCap, row.opacity);
        DrawMask(p, part.m, x + capPadX, py + capPadY, part.color, row.opacity);
        x += part.m.w + capPadX * 2;
      } else {
        DrawMask(p, part.m, x, py, part.color, row.opacity);
        x += part.m.w;
      }
    }
    y += row.h + between;
  }
  SelectObject(dc, oldFont);
  DeleteObject(font);
  DeleteDC(dc);
  return p;
}

}  // namespace render
