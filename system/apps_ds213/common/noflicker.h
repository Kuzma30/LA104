#pragma once
// Drawing without flicker (DS203 applications): every pixel of an area is
// written once per redraw, nothing is cleared before it is drawn again.
//
// Row: a line of texts on a background, from the left to the right; the
// gaps between the fields are filled, a text is printed with its background.
//
//   Row r(MenuY, 14, clrBack);
//   r.Text(3, clrDim, "Run");  r.Box(60, 2, clrText, clrSel, "Zoom");  r.End();
//
// Columns: a plot is built column by column in RAM (background, grid,
// curves) and each column is written once. The texts inside the plot are
// printed first with Label(), the columns leave their place out:
//
//   NoFlicker::Begin();  NoFlicker::Label(4, 20, clrDim, clrBack, "10 V");
//   NoFlicker::TColumn<H> c;  c.y0 = Top;  c.h = H;
//   for each x: c.Begin(x, clrBack);  c.Set(ya, yb, clr) ...;  c.End();
//
// Curves of any shape: TBitmap, one bit per pixel of the plot, drawn first
// (Set, Bar, Line), then copied into the columns.
#include <stdint.h>
#include <string.h>

namespace NoFlicker
{
  enum { GlyphH = 14, MaxLabels = 48 };
  struct TLabel { uint32_t x0 : 12, x1 : 12, y : 8; };   // on the screen
  inline TLabel arrLabel[MaxLabels];
  inline int nLabels = 0;

  inline void Begin() { nLabels = 0; }

  inline void Fill(int x0, int y0, int x1, int y1, uint16_t c)
  {
    // LCD::Bar asserts (halts) on an empty rectangle
    if (x1 > x0 && y1 > y0)
      BIOS::LCD::Bar(x0, y0, x1, y1, c);
  }

  // a text inside the area of the columns, pad pixels of its background at
  // both sides; returns its width
  inline int Label(int x, int y, uint16_t clr, uint16_t bg, const char* s, int pad = 0)
  {
    if (nLabels >= MaxLabels)
      return 0;
    int w = BIOS::LCD::Print(x, y, clr, bg, s);
    Fill(x - pad, y, x, y + GlyphH, bg);
    Fill(x + w, y, x + w + pad, y + GlyphH, bg);
    TLabel& l = arrLabel[nLabels++];
    l.x0 = x > pad ? x - pad : 0; l.x1 = x + w + pad; l.y = y;
    return w;
  }

  // the column x, rows y0 .. y1 - 1 (col[0]: row y1 - 1, as the LCD fills
  // a column), without the places of the labels
  inline void Column(int x, int y0, int y1, const uint16_t* col)
  {
    int y = y1;
    while (y > y0)
    {
      int top = y0, skip = y;
      for (int i = 0; i < nLabels; i++)
      {
        const int x0 = arrLabel[i].x0, x1 = arrLabel[i].x1, yl = arrLabel[i].y;
        if (x < x0 || x >= x1 || yl >= y)
          continue;
        if (yl + GlyphH >= y) { if (yl < skip) skip = yl; }
        else if (yl + GlyphH > top) top = yl + GlyphH;
      }
      if (skip < y) { y = skip; continue; }
      BIOS::LCD::BufferBegin(CRect(x, top, x + 1, y));
      BIOS::LCD::BufferWrite(col + (y1 - y), y - top);
      y = top;
    }
  }

  // a column of a plot (rows y0 .. y0 + h - 1) in RAM, written once
  template<int MaxH> struct TColumn
  {
    int x, y0, h;
    uint16_t px[MaxH];                  // px[0]: the lowest row
    void Begin(int _x, uint16_t c) { x = _x; for (int i = 0; i < h; i++) px[i] = c; }
    void Set(int ya, int yb, uint16_t c, int step = 1)
    {
      if (yb > y0 + h) yb = y0 + h;
      for (int y = ya; y < yb; y += step)
        if (y >= y0) px[y0 + h - 1 - y] = c;
    }
    void End() { Column(x, y0, y0 + h, px); }
  };

  template<int W, int H> struct TBitmap
  {
    uint8_t bits[W][(H + 7) / 8];
    void Clear() { memset(bits, 0, sizeof(bits)); }
    // the positions are those of the plot, outside: nothing
    void Set(int x, int y)
    {
      if (x >= 0 && x < W && y >= 0 && y < H)
        bits[x][y >> 3] |= 1 << (y & 7);
    }
    void Dot(int x, int y)              // 3 x 3
    {
      for (int i = 0; i < 9; i++) Set(x - 1 + i % 3, y - 1 + i / 3);
    }
    void Line(int x0, int y0, int x1, int y1)
    {
      int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
      int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
      int err = dx + dy;
      for (int n = 0; n < 2000; n++)
      {
        Set(x0, y0);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
      }
    }
    // the column x into the rows from top
    template<class TCol> void Draw(int x, TCol& col, int top, uint16_t c)
    {
      for (int k = 0; k < (H + 7) / 8; k++)
        for (int y = k * 8, b = bits[x][k]; b; b >>= 1, y++)
          if (b & 1) col.Set(top + y, top + y + 1, c);
    }
  };

  class Row
  {
    int x, y, h, right;
    uint16_t bg;
    // the text cell and what is under it
    void Print(uint16_t clr, uint16_t back, const char* s)
    {
      int w = BIOS::LCD::Print(x, y, clr, back, s);
      Fill(x, y + GlyphH, x + w, y + h, bg);
      x += w;
    }
  public:
    Row(int _y, int _h, uint16_t _bg, int _x = 0, int _right = BIOS::LCD::Width) : x(_x), y(_y), h(_h), right(_right), bg(_bg) {}
    int X() { return x; }
    void To(int x2) { if (x2 > x) { Fill(x, y, x2, y + h, bg); x = x2; } }
    void Text(int tx, uint16_t clr, const char* s) { To(tx); Print(clr, bg, s); }
    // a text on its own background, pad pixels wider at both sides (tx: of
    // the text)
    void Box(int tx, int pad, uint16_t clr, uint16_t back, const char* s)
    {
      To(tx - pad);
      int x0 = x;
      Fill(x0, y, tx, y + GlyphH, back);
      Fill(x0, y + GlyphH, tx, y + h, bg);
      x = tx;
      Print(clr, back, s);
      Fill(x, y, x + pad, y + GlyphH, back);
      Fill(x, y + GlyphH, x + pad, y + h, bg);
      x += pad;
    }
    void End() { To(right); }
  };
}
