// Smooth text for the plant cards and the title bar (2026-12-24). Glyphs are 4-bit coverage masks
// (UiFontData.h), blended against the background they are drawn on. Everything here writes into a
// row of pixels in memory; the caller sends finished rows to the panel, so text never flashes.
#pragma once
#include <Arduino.h>

struct UiGlyph
{
  uint16_t code;      // Unicode
  uint16_t offset;    // into UiFont::bits
  uint8_t w, h;
  int8_t left, top;   // of the mask, from the pen position on the baseline
  uint8_t advance;
};

struct UiFont
{
  const uint8_t* bits;     // two pixels a byte, each row padded to a whole byte
  const UiGlyph* glyphs;   // sorted by code
  uint16_t count;
  uint8_t ascent, descent; // rows above and below the baseline that ordinary text can touch
};

// fg over bg, alpha 0-15.
static inline uint16_t uiBlend(uint16_t fg, uint16_t bg, uint8_t alpha)
{
  if (alpha >= 15) return fg;
  if (alpha == 0) return bg;
  const uint32_t rest = 15U - alpha;
  const uint32_t r = ((fg >> 11) * alpha + (bg >> 11) * rest + 7) / 15;
  const uint32_t g = (((fg >> 5) & 63) * alpha + ((bg >> 5) & 63) * rest + 7) / 15;
  const uint32_t b = ((fg & 31) * alpha + (bg & 31) * rest + 7) / 15;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

// Next character of UTF-8 text; 0 at the end. A broken sequence reads as '?'.
static uint16_t uiNextChar(const char*& text)
{
  const uint8_t lead = (uint8_t)*text;
  if (lead == 0) return 0;
  text++;
  if (lead < 0x80) return lead;
  const uint8_t extra = lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2 : lead >= 0xC0 ? 1 : 0;
  uint32_t code = lead & (0x3F >> extra);
  for (uint8_t i = 0; i < extra; i++)
  {
    if (((uint8_t)*text & 0xC0) != 0x80) return '?';
    code = (code << 6) | ((uint8_t)*text++ & 0x3F);
  }
  return extra == 0 || code > 0xFFFF ? '?' : (uint16_t)code;
}

static const UiGlyph* uiFindGlyph(const UiFont& font, uint16_t code)
{
  int low = 0;
  int high = (int)font.count - 1;
  while (low <= high)
  {
    const int middle = (low + high) / 2;
    if (font.glyphs[middle].code == code) return &font.glyphs[middle];
    if (font.glyphs[middle].code < code) low = middle + 1;
    else high = middle - 1;
  }
  return code == '?' ? nullptr : uiFindGlyph(font, '?');
}

static int uiTextWidth(const UiFont& font, const char* text)
{
  int width = 0;
  while (const uint16_t code = uiNextChar(text))
  {
    const UiGlyph* glyph = uiFindGlyph(font, code);
    if (glyph != nullptr) width += glyph->advance;
  }
  return width;
}

// Shortens text to maxWidth, ending in an ellipsis. Never cuts a character in half.
static void uiTruncate(const UiFont& font, char* text, size_t size, int maxWidth)
{
  if (uiTextWidth(font, text) <= maxWidth) return;
  static const char ELLIPSIS[] = "\xE2\x80\xA6";
  size_t length = strlen(text);
  while (length > 0)
  {
    do length--; while (length > 0 && ((uint8_t)text[length] & 0xC0) == 0x80);
    while (length > 0 && text[length - 1] == ' ') length--;
    text[length] = '\0';
    if (length + sizeof(ELLIPSIS) > size) continue;
    strcpy(text + length, ELLIPSIS);
    if (uiTextWidth(font, text) <= maxWidth) return;
    text[length] = '\0';
  }
}

// Blends the part of one text line that falls on panel row y into out, whose first pixel is panel
// column left. x is the pen position and baseline the row the letters stand on.
static void uiComposeText(const UiFont& font, const char* text, int x, int baseline, uint16_t color, int y, int left, int right, uint16_t* out)
{
  while (const uint16_t code = uiNextChar(text))
  {
    const UiGlyph* glyph = uiFindGlyph(font, code);
    if (glyph == nullptr) continue;
    const int row = y - baseline - glyph->top;
    if (row >= 0 && row < glyph->h)
    {
      const int glyphLeft = x + glyph->left;
      const uint8_t* bits = font.bits + glyph->offset + row * ((glyph->w + 1) / 2);
      for (int column = max(0, left - glyphLeft); column < glyph->w && glyphLeft + column < right; column++)
      {
        const uint8_t pair = pgm_read_byte(&bits[column / 2]);
        const uint8_t alpha = (column & 1) ? (pair & 15) : (pair >> 4);
        uint16_t& pixel = out[glyphLeft + column - left];
        pixel = uiBlend(color, pixel, alpha);
      }
    }
    x += glyph->advance;
    if (x > right + 8) return;
  }
}
