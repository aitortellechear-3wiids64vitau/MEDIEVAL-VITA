#pragma once
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <cmath>

constexpr int SCREEN_W = 960;
constexpr int SCREEN_H = 544;

inline constexpr uint32_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
  return ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
}

inline uint32_t blendColor(uint32_t dst, uint32_t src, uint8_t alpha) {
  if (alpha == 0) return dst;
  if (alpha == 255) return src | 0xFF000000U;
  uint32_t dr = dst & 0xFFU, dg = (dst >> 8) & 0xFFU, db = (dst >> 16) & 0xFFU;
  uint32_t sr = src & 0xFFU, sg = (src >> 8) & 0xFFU, sb = (src >> 16) & 0xFFU;
  uint32_t inv = 255U - alpha;
  uint32_t r = (dr * inv + sr * alpha) >> 8;
  uint32_t g = (dg * inv + sg * alpha) >> 8;
  uint32_t b = (db * inv + sb * alpha) >> 8;
  return 0xFF000000U | (b << 16) | (g << 8) | r;
}

inline void drawRect(uint32_t* fb, int x, int y, int w, int h, uint32_t col, uint8_t alpha = 255) {
  int x0 = std::max(0, x);
  int y0 = std::max(0, y);
  int x1 = std::min(SCREEN_W, x + w);
  int y1 = std::min(SCREEN_H, y + h);
  if (x0 >= x1 || y0 >= y1) return;
  if (alpha == 255) {
    uint32_t solid = col | 0xFF000000U;
    for (int py = y0; py < y1; ++py) {
      uint32_t* row = fb + py * SCREEN_W;
      for (int px = x0; px < x1; ++px) row[px] = solid;
    }
  } else {
    for (int py = y0; py < y1; ++py) {
      uint32_t* row = fb + py * SCREEN_W;
      for (int px = x0; px < x1; ++px) row[px] = blendColor(row[px], col, alpha);
    }
  }
}

inline void drawLine2D(uint32_t* fb, int x0, int y0, int x1, int y1, uint32_t col) {
  int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  while (true) {
    if (x0 >= 0 && x0 < SCREEN_W && y0 >= 0 && y0 < SCREEN_H) {
      fb[y0 * SCREEN_W + x0] = col | 0xFF000000U;
    }
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

inline void drawCircle2D(uint32_t* fb, int cx, int cy, int r, uint32_t col) {
  int r2 = r * r;
  for (int dy = -r; dy <= r; ++dy) {
    int py = cy + dy;
    if (py < 0 || py >= SCREEN_H) continue;
    for (int dx = -r; dx <= r; ++dx) {
      if (dx * dx + dy * dy <= r2) {
        int px = cx + dx;
        if (px >= 0 && px < SCREEN_W) fb[py * SCREEN_W + px] = col | 0xFF000000U;
      }
    }
  }
}

inline void drawBoxBorder(uint32_t* fb, int x, int y, int w, int h, uint32_t fill, uint32_t border, uint8_t fillAlpha = 232) {
  drawRect(fb, x, y, w, h, fill, fillAlpha);
  drawRect(fb, x, y, w, 2, border, 255);
  drawRect(fb, x, y + h - 2, w, 2, border, 255);
  drawRect(fb, x, y, 2, h, border, 255);
  drawRect(fb, x + w - 2, y, 2, h, border, 255);
}

inline void drawMedievalPanel(uint32_t* fb, int x, int y, int w, int h,
                              uint32_t fill, uint32_t outerBorder, uint32_t innerAccent, uint8_t alpha = 236) {
  drawBoxBorder(fb, x, y, w, h, fill, outerBorder, alpha);
  if (w > 8 && h > 8) {
    drawRect(fb, x + 3, y + 3, w - 6, 1, innerAccent, 220);
    drawRect(fb, x + 3, y + h - 4, w - 6, 1, innerAccent, 220);
    // Gold corner studs
    drawRect(fb, x, y, 5, 5, outerBorder, 255);
    drawRect(fb, x + w - 5, y, 5, 5, outerBorder, 255);
    drawRect(fb, x, y + h - 5, 5, 5, outerBorder, 255);
    drawRect(fb, x + w - 5, y + h - 5, 5, 5, outerBorder, 255);
  }
}

// Compact 5x7 ASCII + Spanish uppercase/symbol bitmap font
struct Glyph5x7 {
  char ch;
  uint8_t rows[7];
};

inline const uint8_t* lookupGlyph(char c) {
  if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
  static const uint8_t kSpace[7] = {0,0,0,0,0,0,0};
  static const Glyph5x7 kTable[] = {
    {'A', {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}},
    {'B', {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}},
    {'C', {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}},
    {'D', {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E}},
    {'E', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}},
    {'F', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}},
    {'G', {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}},
    {'H', {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}},
    {'I', {0x1F,0x04,0x04,0x04,0x04,0x04,0x1F}},
    {'J', {0x07,0x02,0x02,0x02,0x12,0x12,0x0C}},
    {'K', {0x11,0x12,0x14,0x18,0x14,0x12,0x11}},
    {'L', {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}},
    {'M', {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}},
    {'N', {0x11,0x19,0x15,0x13,0x11,0x11,0x11}},
    {'O', {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}},
    {'P', {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}},
    {'Q', {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}},
    {'R', {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}},
    {'S', {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}},
    {'T', {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}},
    {'U', {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}},
    {'V', {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}},
    {'W', {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}},
    {'X', {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}},
    {'Y', {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}},
    {'Z', {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}},
    {'0', {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}},
    {'1', {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}},
    {'2', {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}},
    {'3', {0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E}},
    {'4', {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}},
    {'5', {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}},
    {'6', {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}},
    {'7', {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}},
    {'8', {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}},
    {'9', {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}},
    {':', {0x00,0x04,0x04,0x00,0x04,0x04,0x00}},
    {'.', {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}},
    {',', {0x00,0x00,0x00,0x00,0x04,0x04,0x08}},
    {'-', {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}},
    {'+', {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}},
    {'/', {0x01,0x02,0x02,0x04,0x08,0x08,0x10}},
    {'(', {0x02,0x04,0x08,0x08,0x08,0x04,0x02}},
    {')', {0x08,0x04,0x02,0x02,0x02,0x04,0x08}},
    {'[', {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}},
    {']', {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}},
    {'!', {0x04,0x04,0x04,0x04,0x04,0x00,0x04}},
    {'?', {0x0E,0x11,0x02,0x04,0x04,0x00,0x04}},
    {'%', {0x19,0x1A,0x02,0x04,0x08,0x0B,0x13}},
    {'#', {0x0A,0x0A,0x1F,0x0A,0x1F,0x0A,0x0A}},
    {'*', {0x00,0x15,0x0E,0x1F,0x0E,0x15,0x00}},
    {'|', {0x04,0x04,0x04,0x04,0x04,0x04,0x04}},
    {'<', {0x02,0x04,0x08,0x10,0x08,0x04,0x02}},
    {'>', {0x08,0x04,0x02,0x01,0x02,0x04,0x08}},
    {'=', {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}},
  };
  for (const auto& g : kTable) {
    if (g.ch == c) return g.rows;
  }
  return kSpace;
}

inline void drawText(uint32_t* fb, int x, int y, const char* txt, uint32_t col, int scale = 2, bool shadow = true) {
  int cx = x;
  for (const char* p = txt; *p; ++p) {
    uint8_t ch = (uint8_t)*p;
    if (ch == 0xC3 && p[1]) {
      uint8_t b2 = (uint8_t)p[1];
      ++p;
      if (b2 == 0xA1 || b2 == 0x81) ch = 'A';
      else if (b2 == 0xA9 || b2 == 0x89) ch = 'E';
      else if (b2 == 0xAD || b2 == 0x8D) ch = 'I';
      else if (b2 == 0xB3 || b2 == 0x93) ch = 'O';
      else if (b2 == 0xBA || b2 == 0x9A || b2 == 0xBC || b2 == 0x9C) ch = 'U';
      else if (b2 == 0xB1 || b2 == 0x91) ch = 'N';
      else ch = ' ';
    }
    const uint8_t* rows = lookupGlyph((char)ch);
    for (int ry = 0; ry < 7; ++ry) {
      uint8_t bits = rows[ry];
      for (int rx = 0; rx < 5; ++rx) {
        if (bits & (1 << (4 - rx))) {
          if (shadow) drawRect(fb, cx + rx * scale + 1, y + ry * scale + 1, scale, scale, rgba(12, 8, 5));
          drawRect(fb, cx + rx * scale, y + ry * scale, scale, scale, col);
        }
      }
    }
    cx += 6 * scale;
  }
}

inline int measureTextWidth(const char* txt, int scale = 2) {
  int count = 0;
  for (const unsigned char* p = (const unsigned char*)txt; *p; ++p) {
    if (*p == 0xC3 && p[1]) ++p;
    ++count;
  }
  return count > 0 ? (count * 6 - 1) * scale : 0;
}

inline void drawTextCentered(uint32_t* fb, int cx, int y, const char* txt, uint32_t col, int scale = 2) {
  int w = measureTextWidth(txt, scale);
  drawText(fb, cx - w / 2, y, txt, col, scale, true);
}

inline void drawVitaButtonIcon(uint32_t* fb, int x, int y, char sym, uint32_t col) {
  drawCircle2D(fb, x + 9, y + 9, 9, rgba(24, 18, 13));
  drawBoxBorder(fb, x, y, 18, 18, rgba(32, 24, 17), col, 255);
  if (sym == 'X') {
    drawLine2D(fb, x + 4, y + 4, x + 13, y + 13, col);
    drawLine2D(fb, x + 13, y + 4, x + 4, y + 13, col);
  } else if (sym == 'O') {
    drawRect(fb, x + 4, y + 4, 10, 2, col);
    drawRect(fb, x + 4, y + 12, 10, 2, col);
    drawRect(fb, x + 4, y + 4, 2, 10, col);
    drawRect(fb, x + 12, y + 4, 2, 10, col);
  } else if (sym == 'T') {
    drawLine2D(fb, x + 9, y + 4, x + 4, y + 13, col);
    drawLine2D(fb, x + 9, y + 4, x + 14, y + 13, col);
    drawRect(fb, x + 4, y + 13, 11, 2, col);
  } else if (sym == 'S') {
    drawRect(fb, x + 4, y + 4, 10, 10, col);
    drawRect(fb, x + 6, y + 6, 6, 6, rgba(32, 24, 17));
  }
}
