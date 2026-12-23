// A 24-bit BMP of the display for GET /screenshot: the header, and one row with the top layer
// (page dots, notices, the sleep cover) blended over the screen. Header-only and Arduino-free, so
// the native tests check it.
#pragma once

#include <cstddef>
#include <cstdint>

constexpr size_t BMP_HEADER_SIZE = 54;

// Bytes per BMP row: 3 per pixel, padded to a multiple of 4.
inline size_t bmpRowSize(int width) { return ((size_t)width * 3 + 3) & ~(size_t)3; }
inline size_t bmpFileSize(int width, int height) { return BMP_HEADER_SIZE + bmpRowSize(width) * height; }

inline void bmpPut32(uint8_t *p, uint32_t v) {
  for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}

// BITMAPFILEHEADER + BITMAPINFOHEADER; a negative height means rows run top to bottom.
inline void bmpHeader(int width, int height, uint8_t out[BMP_HEADER_SIZE]) {
  for (size_t i = 0; i < BMP_HEADER_SIZE; i++) out[i] = 0;
  out[0] = 'B';
  out[1] = 'M';
  bmpPut32(out + 2, (uint32_t)bmpFileSize(width, height));
  bmpPut32(out + 10, BMP_HEADER_SIZE);  // pixel data offset
  bmpPut32(out + 14, 40);               // info header size
  bmpPut32(out + 18, (uint32_t)width);
  bmpPut32(out + 22, (uint32_t)-height);
  out[26] = 1;   // planes
  out[28] = 24;  // bits per pixel
  bmpPut32(out + 34, (uint32_t)(bmpRowSize(width) * height));
  bmpPut32(out + 38, 2835);  // 72 dpi
  bmpPut32(out + 42, 2835);
}

// One row: screen and top are LVGL ARGB8888 pixels (bytes B, G, R, A); the top layer is blended
// over the screen by its alpha. out gets bmpRowSize(width) bytes, B G R per pixel.
inline void bmpRow(const uint8_t *screen, const uint8_t *top, int width, uint8_t *out) {
  size_t o = 0;
  for (int x = 0; x < width; x++) {
    const uint8_t *s = screen + 4 * x, *t = top ? top + 4 * x : nullptr;
    unsigned a = t ? t[3] : 0;
    for (int c = 0; c < 3; c++) out[o++] = (uint8_t)(((t ? t[c] * a : 0) + s[c] * (255 - a) + 127) / 255);
  }
  while (o < bmpRowSize(width)) out[o++] = 0;
}
