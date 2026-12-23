// Multimeter for the DS203 (LA104 OS): DC and AC voltage, true RMS, peak to
// peak (CH A, CH B through the probes of the oscilloscope, the calibration
// of MINICAL.CFG), frequency, period and duty (CH A..D), with hold, relative
// reading, min / max / mean, a trend of the readings, a log in a CSV file and
// the web page (system/web: dmm).
//
// Measurement: one capture of 4096 samples (the first 200 skipped). Before
// the first reading (and when the signal changes) the sample rate is
// searched from 72 MS/s down: the first rate with 3 rising edges gives the
// frequency without aliasing; then the rate follows the signal (16..64
// samples per period, a capture of at most 0.27 s from 20 Hz). The mean and
// the RMS over whole periods; no edges: DC, the mean of 0.27 s. Auto range:
// V/div and the position follow the signal (the mean in the middle).
//
// Keys: Up / Down item, Left / Right change, F1 hold, F3 clear (min / max,
// the trend), F4 CSV of the trend, F2 exit. The item Trend off hides the
// trend (the log goes on) and shows the reading in large digits.

#include <library.h>
#include "dmm.h"
#include "../../67_freq/source/fra.h"
#include "../../65_minical/source/calib.h"
#include "../../common/lang.h"
#include "../../common/system.h"
#include "../../common/adchalf.h"

using namespace BIOS;

namespace
{
  const uint16_t clrBack = RGB565(000000);
  const uint16_t clrBar = RGB565(202060);
  const uint16_t clrText = RGB565(ffffff);
  const uint16_t clrDim = RGB565(808080);
  const uint16_t clrGrid = RGB565(303030);
  const uint16_t clrSel = RGB565(4060ff);
  const uint16_t clrOk = RGB565(40ff40);
  const uint16_t clrWarn = RGB565(ffc040);
  const uint16_t clrErr = RGB565(ff4040);
  const uint16_t clrHold = RGB565(ff9020);
  const uint16_t clrRel = RGB565(40e0ff);
  // the colors of the inputs as in the oscilloscope
  const uint16_t clrCh[4] = { RGB565(ffff00), RGB565(00ffff), RGB565(ff60ff), RGB565(40ff40) };

  const int W = 400, H = 240;
  const int TitleH = 16;
  const int LabelY = 18, BigX = 6;
  const int StatX = 296;
  // with the trend: the reading 44 pixels high, the statistics at its right,
  // the table under it; without: the reading 84 pixels high over the whole
  // width, the statistics and the table in rows under it
  const int TableY = 88, BigTableY = 158, BigStatY = 134;
  const int PlotX = 52, PlotW = 344, PlotY = 124, PlotH = 65;   // 4 divisions of 16 pixels; its title under it
  const int MenuY = 208;

  // ------------------------------------------------------------ settings
  int nSource = 0;                         // CH A, B, C, D
  int nFunc = Dmm::FDc;
  int nRange[2] = { -1, -1 };              // -1 auto, 0..7 50 mV .. 10 V/div
  bool bAc[2] = { false, false };
  int nProbe[2] = { 0, 0 };                // x1, x10
  const float arrLogStep[] = { 0.5f, 1, 2, 5, 10, 30, 60 };
  const int LogSteps = sizeof(arrLogStep) / sizeof(arrLogStep[0]);
  int nLogStep = 1;                        // 1 s
  bool bHold = false;
  bool bRel = false;
  float fRel = 0;
  bool bTrend = true;                      // the trend on the screen

  enum { ItSource, ItFunc, ItRange, ItCouple, ItProbe, ItTrend, ItRel, ItLog, Items };
  const int FirstRow2 = ItRel;
  int nItem = ItFunc;

  // ------------------------------------------------------------ data
  enum { Samples = 4096, Skip = Fra::SkipSamples, Used = Samples - Skip, MaxEdges = 2048, MaxPoints = 2000 };
  __attribute__((section(".bss_hi"))) uint8_t gX[Samples];
  __attribute__((section(".bss_hi"), aligned(4))) float gEdge[MaxEdges];
  float gLogBuf[MaxPoints];
  Dmm::TLog gLog = { gLogBuf, MaxPoints, 0, 0, 1 };
  uint32_t gLogT0 = 0, gLogNext = 0;       // ms
  bool gSaved = true;
  Dmm::TStat gStat;
  Dmm::TMeas gMeas;
  bool gHave = false;                      // a reading
  uint32_t gSeq = 0;                       // readings

  // the input now (auto range), the sample rate
  int gRange[2] = { 4, 4 }, gPos[2] = { 128, 128 };
  int gCapRange = 4, gCapPos = 128;       // the input of the last capture
  int gRate = Dmm::DcRate;
  bool gTrack = false;                     // the rate follows a known signal (or DC)
  float gLastF = 0;                        // 0: DC
  Cal::TData gCal;
  uint8_t gSector[512];
  char status[48] = "";
  uint16_t statusClr = clrText;
  bool gDirty = false;                     // settings to save

  bool Analog() { return nSource < 2; }
  int Ch() { return nSource & 1; }
  float Probe(int ch) { return nProbe[ch] ? 10.0f : 1.0f; }

  // ------------------------------------------------------------ text
  const char* T(const char* s) { return Lang::T(s); }
  // the symbols of DC and AC in the texts (the font of the OS has neither),
  // two characters wide (16 x 14): "\x01\x02" DC (a line over a dashed
  // line), "\x03\x04" AC (a sine); a row of 16 bits from the top, bit 15 at
  // the left
  const char SymDc[] = "\x01\x02", SymAc[] = "\x03\x04";
  const uint16_t glyphSym[2][14] = {
    { 0, 0, 0, 0, 0x7ffe, 0x7ffe, 0, 0, 0x7bde, 0x7bde, 0, 0, 0, 0 },
    { 0, 0, 0, 0x1800, 0x3c00, 0x6600, 0xc300, 0x8181, 0x00c3, 0x0066, 0x003c, 0x0018, 0, 0 } };
  inline bool IsSym(char c) { return c >= 1 && c <= 4; }

  // as LCD::Print, with the symbols; bg RGBTRANS: only the pixels of the text
  int PrintX(int x, int y, uint16_t fg, uint16_t bg, const char* s)
  {
    int x0 = x;
    char buf[80];
    while (*s)
    {
      if (IsSym(*s))
      {
        // the half of a symbol: 8 columns
        const uint16_t* g = glyphSym[(*s - 1) / 2];
        int shift = (*s - 1) % 2 ? 0 : 8;
        if (bg == RGBTRANS)
        {
          for (int r = 0; r < 14; r++)
            for (int c = 0; c < 8; c++)
              if ((g[r] >> shift) & (0x80 >> c)) LCD::PutPixel(x + c, y + r, fg);
        } else
        {
          // a column from the bottom (as the glyphs of the OS)
          LCD::BufferBegin(CRect(x, y, x + 8, y + 14));
          for (int c = 0; c < 8; c++)
          {
            uint16_t col[14];
            for (int k = 0; k < 14; k++) col[k] = ((g[13 - k] >> shift) & (0x80 >> c)) ? fg : bg;
            LCD::BufferWrite(col, 14);
          }
        }
        x += 8;
        s++;
        continue;
      }
      int n = 0;
      while (s[n] && !IsSym(s[n]) && n < (int)sizeof(buf) - 1) n++;
      memcpy(buf, s, n);
      buf[n] = 0;
      x += LCD::Print(x, y, fg, bg, buf);
      s += n;
    }
    return x - x0;
  }

  int Text(int x, int y, uint16_t c, const char* s) { return PrintX(x, y, c, RGBTRANS, s); }
  void Bar(int x1, int y1, int x2, int y2, uint16_t c)
  {
    if (x1 < 0) x1 = 0;
    if (x2 > W) x2 = W;
    if (y1 < 0) y1 = 0;
    if (y2 > H) y2 = H;
    if (x2 > x1 && y2 > y1)
      LCD::Bar(x1, y1, x2, y2, c);
  }
  char* Put(char* p, const char* s) { strcpy(p, s); return p + strlen(p); }

  // DC and AC as their symbols
  const char* const arrFunc[Dmm::Functions] = { "V \x01\x02", "V \x03\x04", "True RMS", "Vpp", "Frequency", "Period", "Duty" };
  const char* const arrShort[Dmm::Functions] = { "\x01\x02", "\x03\x04", "RMS", "pp", "f", "T", "D" };
  const char* const arrSrc[4] = { "CH A", "CH B", "CH C", "CH D" };

  // the digits of a function now (frequency, period: what the edges resolve)
  int Digits(int f) { return (f == Dmm::FFreq || f == Dmm::FPeriod) && gHave ? gMeas.fdig : Dmm::Digits(f); }

  // a value of a function with its unit (volts: the resolution of the
  // range, duty: 0.1 %)
  char* PutVal(char* p, float v, int f)
  {
    if (Dmm::IsVolt(f) && gHave) return Dmm::PutVolt(p, v, gMeas.vres);
    return Dmm::PutSI(p, v, Dmm::Unit(f), Digits(f), f == Dmm::FDuty ? 3 : -1);
  }

  // the V/div of a range with the probe
  char* PutVdiv(char* p, int ch, int range)
  {
    return Dmm::PutSI(p, Cal::RangeMv[range] / 1000.0f * Probe(ch), "V", 1);
  }

  // ------------------------------------------------------------ big digits
  // seven segments: a top, b top right, c bottom right, d bottom, e bottom
  // left, f top left, g middle
  struct TDigits { int w, h, seg, gap, dot, y; };
  const TDigits digSmall = { 24, 44, 5, 7, 9, 36 }, digBig = { 40, 84, 8, 10, 14, 38 };
  const TDigits* gDig = &digSmall;
  #define DigW (gDig->w)
  #define DigH (gDig->h)
  #define Seg (gDig->seg)
  #define DigGap (gDig->gap)
  #define DotW (gDig->dot)
  #define BigY (gDig->y)
  uint8_t SegMask(char c)
  {
    static const uint8_t num[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };
    if (c >= '0' && c <= '9') return num[c - '0'];
    if (c == '-') return 0x40;
    if (c == 'O') return 0x3f;
    if (c == 'L') return 0x38;
    return 0;
  }
  int BigWidth(const char* s)
  {
    int w = 0;
    for (; *s; s++) w += *s == '.' ? DotW : DigW + DigGap;
    return w;
  }
  // ------------------------------------------------------------ the reading
  // the value shown (relative when Rel is on); false: none
  bool Shown(float& v)
  {
    if (!gHave || !gMeas.ok[nFunc]) return false;
    v = gMeas.v[nFunc] - (bRel ? fRel : 0);
    return true;
  }

  // ------------------------------------------------------------ fields
  // Without flicker: nothing is cleared before it is drawn again. A text is
  // printed with its background and the rest of its field filled, and only
  // when it changed; the big digits draw the changed digits with all their
  // segments (the off ones in the background color); the trend is written
  // column by column into the LCD.
  enum { FTitle, FFlags, FLabel, FUnit, FStat, FTab = FStat + 4, FTrend = FTab + 8, FAxis, Fields = FAxis + 3 };
  char gField[Fields][72];
  uint16_t gFieldClr[Fields];

  // all fields and the digits again (the screen was cleared or the layout
  // changed)
  void Invalidate();

  // s in [x, x + w) on bg; align right: the text at the right end
  void Field(int id, int x, int y, int w, uint16_t fg, uint16_t bg, const char* s, bool right = false)
  {
    if (gFieldClr[id] == fg && strncmp(gField[id], s, sizeof(gField[0]) - 1) == 0 && gField[id][0] != 1)
      return;
    strncpy(gField[id], s, sizeof(gField[0]) - 1);
    gField[id][sizeof(gField[0]) - 1] = 0;
    gFieldClr[id] = fg;
    int tw = Lang::Width(s);
    if (tw > w) tw = w;
    int tx = right ? x + w - tw : x;
    if (tx > x) Bar(x, y, tx, y + 14, bg);
    if (*s) PrintX(tx, y, fg, bg, s);
    if (tx + tw < x + w) Bar(tx + tw, y, x + w, y + 14, bg);
  }

  void DrawTitle()
  {
    char s[96], *p = s;
    p = Put(p, T("Multimeter"));
    p = Put(p, "  ");
    p = Put(p, arrSrc[nSource]);
    if (Analog())
    {
      int ch = Ch();
      *p++ = ' ';
      p = PutVdiv(p, ch, gRange[ch]);
      p = Put(p, "/div");
      if (nRange[ch] < 0) { *p++ = ' '; p = Put(p, T("auto")); }
      if (bAc[ch]) { p = Put(p, " "); p = Put(p, SymAc); }
      if (nProbe[ch]) p = Put(p, " x10");
    }
    if (gField[FTitle][0] == 1)
      Bar(0, 0, W, TitleH, clrBar);        // after a clear: the whole bar once
    Field(FTitle, 4, 0, W - 84, clrText, clrBar, s);
    // the flags: HOLD and REL at the right (a field of their own)
    char f[4] = { (char)('0' + bHold), (char)('0' + bRel), 0 };
    if (gFieldClr[FFlags] != 1 || strcmp(gField[FFlags], f) || gField[FFlags][0] == 1)
    {
      strcpy(gField[FFlags], f);
      gFieldClr[FFlags] = 1;
      Bar(W - 80, 0, W, TitleH, clrBar);
      int x = W - 4;
      if (bRel) { x -= 8 * 3 + 6; Bar(x - 2, 1, x + 26, TitleH - 1, clrRel); Text(x + 1, 0, clrBack, "REL"); x -= 4; }
      if (bHold) { x -= 8 * 4 + 6; Bar(x - 2, 1, x + 34, TitleH - 1, clrHold); Text(x + 1, 0, clrBack, "HOLD"); }
    }
  }

  // the big digits drawn: their text, color, layout and left edge
  char gBigNum[24];
  uint16_t gBigClr;
  const TDigits* gBigDig;
  int gBigX = -1;

  // one character cell: all segments on or off (a dot cell: the dot)
  void BigCell(int x, int y, char ch, uint16_t c)
  {
    if (ch == '.')
    {
      Bar(x + 1, y + DigH - Seg, x + 1 + Seg, y + DigH, c);
      return;
    }
    // the segments overlap at their ends: the off ones first, then the on
    // ones over them
    uint8_t m = SegMask(ch);
    int h2 = DigH / 2;
    for (int on = 0; on < 2; on++)
    {
      auto seg = [&](uint8_t bit, int x1, int y1, int x2, int y2) { if (!(m & bit) == !on) Bar(x1, y1, x2, y2, on ? c : clrBack); };
      seg(0x01, x + 1, y, x + DigW - 1, y + Seg);
      seg(0x02, x + DigW - Seg, y + 1, x + DigW, y + h2);
      seg(0x04, x + DigW - Seg, y + h2 + 1, x + DigW, y + DigH - 1);
      seg(0x08, x + 1, y + DigH - Seg, x + DigW - 1, y + DigH);
      seg(0x10, x, y + h2 + 1, x + Seg, y + DigH - 1);
      seg(0x20, x, y + 1, x + Seg, y + h2);
      seg(0x40, x + 1, y + h2 - Seg / 2, x + DigW - 1, y + h2 - Seg / 2 + Seg);
    }
  }

  // the number from x: the cells that changed; a new layout (other x, the
  // point elsewhere, another length): the field cleared once
  void BigNumber(int x, int xr, const char* num, uint16_t c)
  {
    bool same = gBigDig == gDig && gBigX == x && strlen(num) == strlen(gBigNum);
    for (int i = 0; same && num[i]; i++)
      if ((num[i] == '.') != (gBigNum[i] == '.')) same = false;
    if (!same)
      Bar(BigX, BigY, xr, BigY + DigH, clrBack);
    int cx = x;
    for (int i = 0; num[i]; i++)
    {
      if (!same || num[i] != gBigNum[i] || c != gBigClr)
        BigCell(cx, BigY, num[i], c);
      cx += num[i] == '.' ? DotW : DigW + DigGap;
    }
    strncpy(gBigNum, num, sizeof(gBigNum) - 1);
    gBigNum[sizeof(gBigNum) - 1] = 0;
    gBigClr = c;
    gBigDig = gDig;
    gBigX = x;
  }

  int TableTop() { return bTrend ? TableY : BigTableY; }

  // the big symbol over the unit: 1 DC, 2 AC, 3 both (true RMS), 0 none;
  // drawn again only when it, its color or the layout changed
  int gSymKind = -1, gSymX = -1;
  // one period of a sine in [x, x + w) x [y, y + h), lines t thick: two
  // parabolas (no sinf), a column a pixel
  void Sine(int x, int y, int w, int h, int t, uint16_t c)
  {
    int amp = h / 2 - t / 2 - 1, half = w / 2, py = -1;
    for (int i = 0; i < w; i++)
    {
      int j = i < half ? i : i - half;           // in the half period
      int u = 2 * j - half;                       // -half..half
      int k = amp - amp * u * u / (half * half);  // 0 at the ends, amp in the middle
      int yy = y + h / 2 - (i < half ? k : -k);
      // the column from the previous point: the steep parts as thick
      int y1 = py < 0 || py > yy ? yy : py, y2 = py < 0 || py < yy ? yy : py;
      Bar(x + i, y1 - t / 2, x + i + (i + 1 < w ? 2 : 1), y2 - t / 2 + t, c);   // 2 pixels wide
      py = yy;
    }
  }
  uint16_t gSymClr;
  void BigSymbol(int kind, int x, int y, int w, int h, uint16_t c)
  {
    if (kind == gSymKind && c == gSymClr && x == gSymX) return;
    gSymKind = kind; gSymClr = c; gSymX = x;
    Bar(x, y, x + w, y + h, clrBack);
    int t = h >= 30 ? 4 : 3;                  // the thickness of the lines
    if (kind == 3)
    {
      // AC over DC, each in half the height
      int h2 = h / 2;
      kind = 0;
      Sine(x, y, w, h2, t, c);
      y += h2;
      h -= h2;
      kind = 1;
    }
    if (kind == 1)
    {
      // a line, under it three dashes
      int y1 = y + h / 2 - t - 1;
      Bar(x, y1, x + w, y1 + t, c);
      int y2 = y + h / 2 + 2;
      int d = (w - 2 * t) / 3;
      for (int i = 0; i < 3; i++)
        Bar(x + i * (d + t), y2, x + i * (d + t) + d, y2 + t, c);
    }
    else if (kind == 2)
      Sine(x, y, w, h, t, c);
  }

  void DrawBig()
  {
    gDig = bTrend ? &digSmall : &digBig;
    uint16_t c = clrCh[nSource];
    char s[80], *p = s;
    p = Put(p, T(arrFunc[nFunc]));
    if (bRel) { p = Put(p, "  "); p = Put(p, T("relative")); }
    int right = bTrend ? StatX - 4 : W;
    Field(FLabel, BigX, LabelY, right - BigX, c, clrBack, s);
    float v;
    char num[24], unit[8];
    if (gHave && gMeas.over && Dmm::IsVolt(nFunc))
    {
      strcpy(num, " OL");
      unit[0] = 0;
    }
    else if (Shown(v) && Dmm::IsVolt(nFunc))
    {
      // the number and the unit (mV / V) apart
      PutVal(num, v, nFunc);
      char* u = num + strlen(num);
      while (u > num && ((u[-1] >= 'a' && u[-1] <= 'z') || (u[-1] >= 'A' && u[-1] <= 'Z'))) u--;
      strcpy(unit, u);
      *u = 0;
    }
    else if (Shown(v))
      Dmm::Split(v, nFunc, num, unit, Digits(nFunc));
    else
    {
      strcpy(num, "----");
      strcpy(unit, Dmm::Unit(nFunc));
    }
    // the number from the right edge of its field, the unit after it
    int xr = bTrend ? StatX - 60 : W - 40;
    int w = BigWidth(num);
    int x = xr - w;
    if (x < BigX) x = BigX;
    uint16_t cn = bHold ? clrHold : c;
    BigNumber(x, xr, num, cn);
    Field(FUnit, xr, BigY + DigH - 14, right - xr, cn, clrBack, unit);
    // over the unit the symbol of DC / AC / both, as on a meter
    int kind = nFunc == Dmm::FDc ? 1 : nFunc == Dmm::FAc ? 2 : nFunc == Dmm::FTrms ? 3 : 0;
    if (bTrend) BigSymbol(kind, xr + 4, BigY, 32, DigH - 16, cn);
    else BigSymbol(kind, xr + 2, BigY + 10, 34, 44, cn);
  }

  void DrawStat()
  {
    char s[48], *p;
    const char* name[3] = { "min", "max", "avg" };
    // with the trend: a column at the right of the reading; without: a row
    auto at = [](int i, const char* s) {
      if (bTrend) Field(FStat + i, StatX, LabelY + 2 + i * 15, W - StatX, clrDim, clrBack, s);
      else Field(FStat + i, 4 + i * 112, BigStatY, i < 3 ? 112 : W - 4 - 3 * 112, clrDim, clrBack, s);   // 14, 14, 14, 7 characters
    };
    for (int i = 0; i < 3; i++)
    {
      p = s;
      p = Put(p, T(name[i]));
      *p++ = ' ';
      if (gStat.n)
      {
        // a digit less than the reading (the panel is 13 characters wide)
        float v = i == 0 ? gStat.mn : i == 1 ? gStat.mx : Dmm::StatMean(gStat);
        if (Dmm::IsVolt(nFunc)) p = PutVal(p, v, nFunc);
        else p = Dmm::PutSI(p, v, Dmm::Unit(nFunc), Digits(nFunc) - (nFunc == Dmm::FDuty || Digits(nFunc) <= 4 ? 0 : 1), nFunc == Dmm::FDuty ? 3 : -1);
      } else p = Put(p, "--");
      at(i, s);
    }
    p = s;
    p = Put(p, "n ");
    Dmm::PutU(p, gStat.n);
    at(3, s);
  }

  // all values of the input: 4 columns, 2 rows
  void DrawTable()
  {
    static const int8_t order[8] = { Dmm::FDc, Dmm::FAc, Dmm::FTrms, Dmm::FVpp, -1, -2, Dmm::FFreq, Dmm::FDuty };
    for (int k = 0; k < 8; k++)
    {
      int f = order[k];
      char s[48], *p = s;
      p = Put(p, f == -1 ? T("min") : f == -2 ? T("max") : arrShort[f]);
      *p++ = ' ';
      bool volt = f < 0 || Dmm::IsVolt(f);
      bool ok = gHave && (f < 0 ? gMeas.ok[Dmm::FVpp] : gMeas.ok[f]);
      if (volt && !Analog()) p = Put(p, "--");
      else if (!ok) p = Put(p, gHave && gMeas.over && volt ? "OL" : "--");
      else
      {
        float v = f == -1 ? gMeas.vmin : f == -2 ? gMeas.vmax : gMeas.v[f];
        if (volt) p = Dmm::PutVolt(p, v, gMeas.vres + (f < 0 ? 1 : 0));   // min / max: a digit less
        else p = Dmm::PutSI(p, v, Dmm::Unit(f), f == Dmm::FFreq ? (Digits(f) < 5 ? Digits(f) : 5) : 3, f == Dmm::FDuty ? 3 : -1);
      }
      bool sel = f == nFunc || (nFunc == Dmm::FPeriod && f == Dmm::FFreq);
      int x = 4 + (k % 4) * 99;
      Field(FTab + k, x, TableTop() + (k / 4) * 15, k % 4 < 3 ? 99 : W - x, sel ? clrCh[nSource] : clrDim, clrBack, s);
    }
  }

  // ------------------------------------------------------------ trend
  float gBottom = 0, gDiv = 1;

  void DrawTrend()
  {
    if (!bTrend) return;                   // hidden (the log goes on)
    float mn = 0, mx = 0, mean = 0;
    bool any = Dmm::LogStat(gLog, 0, gLog.count, mn, mx, mean);
    // the labels: one prefix, the decimals of the step; longer than 6
    // characters: relative to the middle line (its value in the title)
    int e = 3, dec = 0;
    float base = 0;
    if (any)
    {
      gDiv = Ft::Scale(mn, mx, 4, gBottom);
      Dmm::AxisPlan(gBottom, gBottom + 4 * gDiv, 2 * gDiv, e, dec);
      char t[24];
      int l1 = Dmm::PutFix(t, gBottom, e, dec, "") - t, l2 = Dmm::PutFix(t, gBottom + 4 * gDiv, e, dec, "") - t;
      if (l1 > 6 || l2 > 6)
      {
        base = gBottom + 2 * gDiv;
        Dmm::AxisPlan(-2 * gDiv, 2 * gDiv, 2 * gDiv, e, dec);
      }
    }
    for (int d = 0; d <= 4; d += 2)
    {
      char s[16], *q = s;
      *q = 0;
      if (any)
      {
        float v = gBottom + (4 - d) * gDiv - base;
        if (base != 0 && v > gDiv * 0.5f) *q++ = '+';
        if (base != 0 && v < gDiv * 0.5f && v > -gDiv * 0.5f) v = 0;
        Dmm::PutFix(q, v, e, dec, "");
      }
      int y = PlotY + d * (PlotH - 1) / 4 - 7;
      if (y + 14 > PlotY + PlotH + 6) y = PlotY + PlotH + 6 - 14;
      Field(FAxis + d / 2, 0, y, PlotX - 2, clrDim, clrBack, s, true);
    }
    // the time of the whole width: the points so far, at least the width
    // in steps; a point a pixel or the minimum / maximum of a column
    int n = gLog.count;
    int span = n > PlotW ? n : PlotW;
    char s[96], *p = s;
    p = Put(p, T("trend"));
    *p++ = ' ';
    p = Dmm::PutSI(p, span * gLog.step, "s", 3);
    p = Put(p, ", ");
    p = Put(p, T("step"));
    *p++ = ' ';
    p = Dmm::PutSI(p, gLog.step, "s", 2);
    if (any && base != 0) { p = Put(p, ", 0 = "); PutVal(p, base, nFunc); }
    Field(FTrend, PlotX, PlotY + PlotH + 1, W - PlotX, clrDim, clrBack, s);
    float range = gDiv * 4;
    auto yOf = [&](float v) { int k = (int)((v - gBottom) / range * (PlotH - 1) + 0.5f);   // from the bottom
      return k < 0 ? 0 : k > PlotH - 1 ? PlotH - 1 : k; };
    // a column: the background, the grid, the values (index 0 at the bottom)
    uint16_t col[PlotH];
    int pk = -1;
    for (int x = 0; x < PlotW; x++)
    {
      bool vline = x == 0 || x == PlotW / 2 || x == PlotW - 1;
      for (int k = 0; k < PlotH; k++)
      {
        bool hline = x % 3 == 0 && (k % ((PlotH - 1) / 4) == 0);
        col[k] = (vline && k % 3 == 0) || hline ? clrGrid : clrBack;
      }
      int i0 = x * span / PlotW, i1 = (x + 1) * span / PlotW;
      if (i1 <= i0) i1 = i0 + 1;
      float a = 0, b = 0, m;
      if (any && i0 < n && Dmm::LogStat(gLog, i0, i1, a, b, m))
      {
        int ka = yOf(a), kb = yOf(b);
        if (pk >= 0) { if (pk < ka) ka = pk; if (pk > kb) kb = pk; }
        for (int k = ka; k <= kb; k++) col[k] = clrCh[nSource];
        pk = yOf(m);
      }
      else pk = -1;
      LCD::BufferBegin(CRect(PlotX + x, PlotY, PlotX + x + 1, PlotY + PlotH));
      LCD::BufferWrite(col, PlotH);
    }
  }

  // ------------------------------------------------------------ menu
  void ItemText(int it, char* s)
  {
    char* p = s;
    switch (it)
    {
      case ItSource: Put(p, arrSrc[nSource]); break;
      case ItFunc: Put(p, T(arrFunc[nFunc])); break;
      case ItRange:
        if (!Analog()) { Put(p, "--"); break; }
        if (nRange[Ch()] < 0) Put(p, T("Auto"));
        else { p = PutVdiv(p, Ch(), nRange[Ch()]); Put(p, "/div"); }
        break;
      case ItCouple: Put(p, !Analog() ? "--" : bAc[Ch()] ? SymAc : SymDc); break;
      case ItProbe: Put(p, !Analog() ? "--" : nProbe[Ch()] ? "x10" : "x1"); break;
      case ItRel: p = Put(p, "Rel "); Put(p, bRel ? T("on") : T("off")); break;
      case ItLog: p = Put(p, T("Step")); *p++ = ' '; Dmm::PutSI(p, arrLogStep[nLogStep], "s", 2); break;
      case ItTrend: p = Put(p, T("Trend")); *p++ = ' '; Put(p, bTrend ? T("on") : T("off")); break;
    }
  }

  void DrawMenu()
  {
    Bar(0, MenuY, W, H, clrBack);
    int x = 3, y = MenuY;
    for (int it = 0; it < Items; it++)
    {
      if (it == FirstRow2) { x = 3; y = MenuY + 15; }
      char s[48];
      ItemText(it, s);
      int w = Lang::Width(s);
      bool sel = it == nItem;
      bool off = !Analog() && (it == ItRange || it == ItCouple || it == ItProbe);
      if (sel) Bar(x - 2, y + 1, x + w + 2, y + 14, clrSel);
      Text(x, y, sel ? clrText : off ? RGB565(505050) : clrDim, s);
      x += w + 8;
    }
    const char* k = status[0] ? status : T("F1 hold F3 clear F4 CSV");
    int w = Lang::Width(k);
    Text(W - w - 2, MenuY + 15, status[0] ? statusClr : clrDim, k);
  }

  void Status(uint16_t c, const char* s)
  {
    statusClr = c;
    strncpy(status, T(s), sizeof(status) - 1);
    status[sizeof(status) - 1] = 0;
    DrawMenu();
  }

  void Invalidate()
  {
    for (int i = 0; i < Fields; i++) { gField[i][0] = 1; gFieldClr[i] = 0; }
    gBigX = -1;
    gSymKind = -1;
  }
  void DrawReading() { DrawTitle(); DrawBig(); DrawStat(); DrawTable(); }
  void DrawAll() { DrawReading(); DrawTrend(); DrawMenu(); }

  // ------------------------------------------------------------ input
  float VoltsPerStep(int ch, int range)
  {
    const Cal::TCurve& c = gCal.c[ch][range];
    return c.k * (Cal::RangeMv[range] / 1000.0f) / 65536.0f;
  }

  int PosFor(int ch, int range, float z)
  {
    const Cal::TCurve& c = gCal.c[ch][range];
    int best = 128;
    float bd = 1e9f;
    for (int p = 0; p < 256; p++)
    {
      float d = Dmm::Abs(Cal::Zero(c, p) - z);
      if (d < bd) { bd = d; best = p; }
    }
    return best;
  }

  void LoadCalibration()
  {
    Cal::Default(gCal);
    if (FAT::Open(Cal::FileName, FAT::IoRead) == FAT::EOk)
    {
      if (FAT::Read(gSector) == FAT::EOk)
        Cal::Read(gCal, gSector);
      FAT::Close();
    }
  }

  // the range and the position for the capture: fixed ranges 0 V in the
  // middle; auto keeps what it found
  void FixRange(int ch)
  {
    if (nRange[ch] >= 0)
    {
      gRange[ch] = nRange[ch];
      gPos[ch] = PosFor(ch, gRange[ch], 128);
    }
  }

  // auto range after a capture (as 67_freq): all samples at one end a
  // higher range, a signal that fits a lower one with margin a lower one;
  // the mean in the middle (DC). true: changed
  bool Adjust(int ch, const Dmm::TRaw& r)
  {
    if (nRange[ch] >= 0) return false;
    int& range = gRange[ch];
    int& pos = gPos[ch];
    float zero = Cal::Zero(gCal.c[ch][range], pos);
    float meanV = (r.mean - zero) * VoltsPerStep(ch, range);
    int pp = r.mx - r.mn;
    int nr = range;
    if (r.mn <= 2 || r.mx >= 253)
    {
      if (range < 7) nr = range + 1;
    }
    else if (range > 0)
    {
      float ratio = (float)Cal::RangeMv[range] / Cal::RangeMv[range - 1];
      if (pp * ratio < 170 && Dmm::Abs(meanV) / VoltsPerStep(ch, range - 1) < 90)
        nr = range - 1;
    }
    float zTarget = 128 - (bAc[ch] ? 0 : meanV / VoltsPerStep(ch, nr));
    int np = PosFor(ch, nr, zTarget);
    bool changed = nr != range || np - pos > 6 || pos - np > 6;
    range = nr;
    pos = np;
    return changed;
  }

  KEY::EKey gPendingKey = KEY::None;

  // one capture at a rate: false when F1 / F2 stopped it or no data
  bool Capture(int rate)
  {
    if (Analog())
    {
      int ch = Ch();
      ADC::ConfigureInput(ch ? ADC::EInput::CH2 : ADC::EInput::CH1, bAc[ch] ? ADC::ECouple::AC : ADC::ECouple::DC,
                          (ADC::EResolution)gRange[ch], gPos[ch] * 4);
      gCapRange = gRange[ch];
      gCapPos = gPos[ch];
    }
    ADC::ConfigureTimebase(Fra::RateTime[rate]);
    ADC::ConfigureTrigger(0, 0, ADC::ETriggerType::None, ADC::EInput::CH1);
    AdcHalf::Set(rate == 0);
    ADC::Restart(0);
    uint32_t timeout = (uint32_t)(Samples * (Fra::RateDiv[rate] / 72e6f) * 1500.0f) + 300;
    uint32_t t0 = SYS::GetTick();
    while (ADC::GetState() != ADC::EState::Full)
    {
      KEY::EKey k = KEY::GetKey();
      if (k != KEY::None)
        gPendingKey = k;
      if (k == KEY::F1 || k == KEY::Escape)
        return false;
      if (SYS::GetTick() - t0 > timeout)
        return false;
    }
    for (int i = 0; i < Samples; i++)
    {
      uint32_t v = ADC::Get();
      uint8_t b;
      switch (nSource)
      {
        case 0: b = v & 0xff; break;
        case 1: b = (v >> 8) & 0xff; break;
        case 2: b = (v >> 16) & 1 ? 255 : 0; break;
        default: b = (v >> 17) & 1 ? 255 : 0; break;
      }
      gX[i] = b;
    }
    return true;
  }

  Dmm::TRaw Analyze() { return Dmm::Analyze(gX + Skip, Used, !Analog(), gEdge, MaxEdges); }
  float Fs(int rate) { return 72e6f / Fra::RateDiv[rate]; }

  // the rate of a frequency: 16..64 samples per period, the duty 8 times
  // more (its resolution)
  int WantRate(float f) { return Dmm::RateFor(nFunc == Dmm::FDuty ? f * 8 : f, Fra::RateDiv, Fra::Rates); }

  // the signal changed (input, range by hand): the rate is searched again
  void Retrack() { gTrack = false; gLastF = 0; gHave = false; }

  // one reading; false: stopped by a key or the ADC
  bool Measure()
  {
    Dmm::TRaw r;
    int rate = gRate;                        // the rate of r
    bool freqOk = true, capture = true;
    if (!gTrack)
    {
      // the first rate from the fastest with 3 edges: no aliasing
      int found = -1;
      for (int i = 0; i <= Dmm::SearchEnd; i++)
      {
        if (!Capture(i)) return false;
        r = Analyze();
        if (r.edges >= 3) { found = i; break; }
      }
      gTrack = true;
      if (found < 0)
      {
        // DC (or slower than 3 periods in 0.68 s): this capture is the reading
        gLastF = 0;
        gRate = Dmm::DcRate;
        rate = Dmm::SearchEnd;
        capture = false;
        if (Analog() && Adjust(Ch(), r))
          gTrack = false;                    // the range changed: search again
      }
      else
      {
        gLastF = Fs(found) / r.spc;
        gRate = WantRate(gLastF);
      }
    }
    // a capture at the rate of the signal; again after a change of the range
    // or of the rate
    for (int tries = 0; capture && tries < 5; tries++)
    {
      if (!Capture(gRate)) return false;
      r = Analyze();
      rate = gRate;
      if (Analog() && Adjust(Ch(), r) && tries < 4) continue;
      if (r.edges >= 3)
      {
        float f = Fs(gRate) / r.spc;
        if (gLastF <= 0)
        {
          // edges where there was DC (a smaller range, a new signal): the
          // frequency only after a search
          gTrack = false;
          freqOk = false;
          break;
        }
        int want = WantRate(f);
        if (want != gRate && tries < 4) { gRate = want; gLastF = f; continue; }
        if (r.spc < 8 || Dmm::Abs(f - gLastF) > 0.3f * gLastF) { gTrack = false; freqOk = false; }
        gLastF = f;
      }
      else
      {
        // the signal went away (or slower): a search next time; DC with an
        // edge and a larger signal: maybe a slow signal
        if (gLastF > 0 || (r.edges >= 1 && r.mx - r.mn >= 16)) gTrack = false;
        gLastF = 0;
      }
      break;
    }
    // the volts of the input as it was for this capture
    float a = 0, b = 1;
    int ch = Ch();
    bool clip = false;
    if (Analog())
    {
      const Cal::TCurve& c = gCal.c[ch][gCapRange];
      float scale = Cal::RangeMv[gCapRange] / 1000.0f / 65536.0f * Probe(ch);
      a = Cal::Q(c, gCapPos) * scale;
      b = c.k * scale;
      clip = r.mn <= 2 || r.mx >= 253;
      // clipped while the auto range still goes up: no reading yet
      if (clip && nRange[ch] < 0 && gCapRange < 7)
        return true;
    }
    gMeas = Dmm::Reading(r, Analog(), a, b, Fs(rate), clip);
    if (Analog()) gMeas.vres = Dmm::VoltRes(Cal::RangeMv[gCapRange] / 1000.0f * Probe(ch));
    if (!freqOk) gMeas.ok[Dmm::FFreq] = gMeas.ok[Dmm::FPeriod] = gMeas.ok[Dmm::FDuty] = false;
    gHave = true;
    gSeq++;
    float v;
    if (Shown(v)) Dmm::StatAdd(gStat, v);
    return true;
  }

  // ------------------------------------------------------------ log
  void LogRestart()
  {
    Dmm::LogClear(gLog, arrLogStep[nLogStep]);
    gLogT0 = gLogNext = SYS::GetTick();
    gSaved = true;
  }

  void ClearAll()
  {
    Dmm::StatClear(gStat);
    LogRestart();
  }

  // a point every step (none while held); the time of point k is
  // t0 + k * step: the steps missed (a hold, a long capture) become empty
  // points first, the reading goes to the step of now
  bool LogTick()
  {
    uint32_t now = SYS::GetTick();
    if ((int32_t)(now - gLogNext) < 0) return false;
    uint32_t stepMs = (uint32_t)(gLog.step * 1000 + 0.5f);
    float v;
    float nan = __builtin_nanf("");
    while ((int32_t)(now - (gLogNext + stepMs)) >= 0) { Dmm::LogAdd(gLog, nan); gLogNext += stepMs; }
    Dmm::LogAdd(gLog, Shown(v) ? v : nan);
    gSaved = false;
    gLogNext += stepMs;
    return true;
  }

  // ------------------------------------------------------------ CSV
  bool SaveCsv()
  {
    if (!gLog.count) { Status(clrWarn, "no data"); return false; }
    char name[16];
    int i;
    for (i = 0; i < 1000; i++)
    {
      char* p = name;
      p = Put(p, "DMM");
      *p++ = '0' + i / 100; *p++ = '0' + (i / 10) % 10; *p++ = '0' + i % 10;
      strcpy(p, ".CSV");
      if (FAT::Open(name, FAT::IoRead) == FAT::EOk) { FAT::Close(); continue; }
      break;
    }
    if (i == 1000 || FAT::Open(name, FAT::IoWrite) != FAT::EOk) { Status(clrErr, "file error"); return false; }
    int n = 0;
    uint32_t total = 0;
    bool ok = true;
    auto put = [&](const char* s) {
      while (*s)
      {
        gSector[n++] = *s++;
        total++;
        if (n == 512) { if (FAT::Write(gSector) != FAT::EOk) ok = false; n = 0; }
      }
    };
    static const char* const col[Dmm::Functions] = { "DC_V", "AC_V", "TRMS_V", "Vpp_V", "f_Hz", "T_s", "duty_pct" };
    char s[48], *q = s;
    q = Put(q, "t_s;");
    q = Put(q, arrSrc[nSource] + 3);
    *q++ = '_';
    q = Put(q, col[nFunc]);
    if (bRel) q = Put(q, "_rel");
    q = Put(q, "\n");
    put(s);
    for (int k = 0; k < gLog.count && ok; k++)
    {
      q = Dmm::PutExp(s, gLog.t0 + k * gLog.step);
      *q++ = ';';
      if (Dmm::IsNum(gLog.v[k])) q = Dmm::PutExp(q, gLog.v[k]);
      *q++ = '\n'; *q = 0;
      put(s);
    }
    if (n)
    {
      memset(gSector + n, 0, 512 - n);
      if (FAT::Write(gSector) != FAT::EOk) ok = false;
    }
    ok = FAT::Close(total) == FAT::EOk && ok;
    if (ok) gSaved = true;
    if (ok) { statusClr = clrOk; strcpy(status, name); DrawMenu(); }
    else Status(clrErr, "save error");
    return ok;
  }

  // ------------------------------------------------------------ settings
  // DMM.CFG: "DMM1" and the bytes of the settings
  // notrend: 0 in the files without it (the rest of the sector is zero)
  struct TCfg { uint32_t magic; int8_t src, func, range[2], ac[2], probe[2], log, notrend; };
  enum { CfgMagic = 0x314d4d44 };
  void LoadCfg()
  {
    if (FAT::Open("DMM.CFG", FAT::IoRead) != FAT::EOk) return;
    bool ok = FAT::Read(gSector) == FAT::EOk;
    FAT::Close();
    TCfg c;
    memcpy(&c, gSector, sizeof(c));
    if (!ok || c.magic != CfgMagic) return;
    nSource = c.src & 3;
    nFunc = c.func >= 0 && c.func < Dmm::Functions ? c.func : 0;
    if (nSource >= 2 && Dmm::IsVolt(nFunc)) nFunc = Dmm::FFreq;
    for (int k = 0; k < 2; k++)
    {
      nRange[k] = c.range[k] >= -1 && c.range[k] <= 7 ? c.range[k] : -1;
      bAc[k] = c.ac[k] != 0;
      nProbe[k] = c.probe[k] != 0;
    }
    nLogStep = c.log >= 0 && c.log < LogSteps ? c.log : 1;
    bTrend = c.notrend == 0;
  }
  void SaveCfg()
  {
    TCfg c = { CfgMagic, (int8_t)nSource, (int8_t)nFunc, { (int8_t)nRange[0], (int8_t)nRange[1] },
      { (int8_t)bAc[0], (int8_t)bAc[1] }, { (int8_t)nProbe[0], (int8_t)nProbe[1] }, (int8_t)nLogStep, (int8_t)!bTrend };
    memset(gSector, 0, sizeof(gSector));
    memcpy(gSector, &c, sizeof(c));
    if (FAT::Open("DMM.CFG", FAT::IoWrite) != FAT::EOk) return;
    FAT::Write(gSector);
    FAT::Close(sizeof(c));
  }

  // ------------------------------------------------------------ keys
  void Change(int d)
  {
    int ch = Ch();
    switch (nItem)
    {
      case ItSource:
        nSource = (nSource + d + 4) % 4;
        if (!Analog() && Dmm::IsVolt(nFunc)) nFunc = Dmm::FFreq;
        bRel = false;
        ClearAll();
        Retrack();
        break;
      case ItFunc:
      {
        int lo = Analog() ? 0 : Dmm::FFreq;
        int n = Dmm::Functions - lo;
        nFunc = lo + (nFunc - lo + d + n) % n;
        bRel = false;
        ClearAll();
        break;
      }
      case ItRange:
        if (!Analog()) return;
        nRange[ch] = max(-1, min(7, nRange[ch] + d));
        FixRange(ch);
        Retrack();
        break;
      case ItCouple:
        if (!Analog()) return;
        bAc[ch] = !bAc[ch];
        Retrack();
        break;
      case ItProbe:
        if (!Analog()) return;
        nProbe[ch] = !nProbe[ch];
        bRel = false;
        ClearAll();
        break;
      case ItRel:
        // Right: the reading now is the reference (again: a new one), Left: off
        if (d > 0 && gHave && gMeas.ok[nFunc]) { bRel = true; fRel = gMeas.v[nFunc]; }
        else if (d < 0) bRel = false;
        else { Status(clrWarn, "no reading"); return; }
        Dmm::StatClear(gStat);
        LogRestart();
        break;
      case ItLog:
        nLogStep = max(0, min(LogSteps - 1, nLogStep + d));
        LogRestart();
        break;
      case ItTrend:
        // the layout changes: all again
        bTrend = d > 0;
        LCD::Clear(clrBack);
        Invalidate();
        break;
    }
    gDirty = true;
    status[0] = 0;
    DrawAll();
  }

  void SetHold(bool on)
  {
    bHold = on;
    // the steps of the hold become empty points at the next LogTick, so
    // the time of point k stays t0 + k * step
    DrawReading();
  }

  bool OnKey(KEY::EKey key)
  {
    switch (key)
    {
      case KEY::Up: nItem = (nItem + Items - 1) % Items; DrawMenu(); break;
      case KEY::Down: nItem = (nItem + 1) % Items; DrawMenu(); break;
      case KEY::Left: Change(-1); break;
      case KEY::Right: Change(1); break;
      case KEY::F1: SetHold(!bHold); break;
      case KEY::F3: ClearAll(); status[0] = 0; DrawAll(); break;
      case KEY::F4: SaveCsv(); break;
      case KEY::Escape: return false;
      default: break;
    }
    return true;
  }

  // ------------------------------------------------------------ web page
  // the page of the OS WebUSB module (BIOS::WEB, app 5, system/web: dmm):
  // DMM::Get(id) / Set(id, value): 0 source, 1 function, 2 range (-1 auto)
  // and 3 AC and 4 probe x10 of the analog input, 5 rel (on: the reading now
  // is the reference), 6 log step, 7 hold; read only: 8 log points, 9 range
  // now, 10 readings, 11 log t0 (float bits, s), 12 the reference (float
  // bits), 13 sample rate; 14 the trend on the screen (read and set).
  // DMM::Meas(): 16 floats (the 7 values, min, max,
  // the valid functions as bits 0..6, the digits of the frequency from
  // bit 8, the resolution of the volts + 8 from bit 12, overload, the min / max / mean / count of
  // the readings, the value shown), DMM::Read(from, n): the log (floats,
  // NaN: none), DMM::Clear()
  int FloatBits(float f) { int i; memcpy(&i, &f, 4); return i; }
  int WebGet(int id)
  {
    int ch = Ch();
    switch (id)
    {
      case 0: return nSource;
      case 1: return nFunc;
      case 2: return nRange[ch];
      case 3: return bAc[ch];
      case 4: return nProbe[ch];
      case 5: return bRel;
      case 6: return nLogStep;
      case 7: return bHold;
      case 8: return gLog.count;
      case 9: return gRange[ch];
      case 10: return (int)gSeq;
      case 11: return FloatBits(gLog.t0);
      case 12: return FloatBits(fRel);
      case 13: return gRate;
      case 14: return bTrend;
    }
    return -1;
  }
  int WebSet(int id, int v)
  {
    static const uint8_t item[7] = { ItSource, ItFunc, ItRange, ItCouple, ItProbe, ItRel, ItLog };
    if (id == 7) { SetHold(v != 0); return bHold; }
    if (id == 14)
    {
      int save = nItem;
      nItem = ItTrend;
      Change(v ? 1 : -1);
      nItem = save;
      DrawMenu();
      return bTrend;
    }
    if (id < 0 || id > 6) return -1;
    if (id == 3 || id == 4 || id == 5) v = v != 0;
    int save = nItem;
    nItem = item[id];
    if (id == 5) Change(v ? 1 : -1);
    else
      for (int i = 0; i < 16 && WebGet(id) != v; i++)
      {
        int old = WebGet(id);
        Change(v > old ? 1 : -1);
        if (WebGet(id) == old) break;
      }
    nItem = save;
    DrawMenu();
    return WebGet(id);
  }
  float gMeasOut[16];
  int s_mpos;
  int WebMeas()
  {
    for (int i = 0; i < 7; i++) gMeasOut[i] = gMeas.v[i];
    gMeasOut[7] = gMeas.vmin;
    gMeasOut[8] = gMeas.vmax;
    int bits = 0;
    for (int i = 0; i < Dmm::Functions; i++) if (gHave && gMeas.ok[i]) bits |= 1 << i;
    bits |= (gHave ? gMeas.fdig : 0) << 8;           // the digits of f and T
    bits |= (gHave ? gMeas.vres + 8 : 0) << 12;      // the resolution of the volts
    gMeasOut[9] = (float)bits;
    gMeasOut[10] = gHave && gMeas.over ? 1.0f : 0.0f;
    gMeasOut[11] = gStat.mn;
    gMeasOut[12] = gStat.mx;
    gMeasOut[13] = Dmm::StatMean(gStat);
    gMeasOut[14] = (float)gStat.n;
    float v;
    gMeasOut[15] = Shown(v) ? v : __builtin_nanf("");
    WEB::Print("{bulk:%d,bps:24}", 64);
    s_mpos = 0;
    return WEB::Bulk(64, [](uint8_t* buf, int bytes)
    {
      for (int i = 0; i < bytes && s_mpos < 64; i++) buf[i] = ((uint8_t*)gMeasOut)[s_mpos++];
    }) ? 0 : -1;
  }
  int s_from, s_byte;
  int WebRead(int from, int n)
  {
    if (from < 0) from = 0;
    if (from > gLog.count) from = gLog.count;
    if (n > gLog.count - from) n = gLog.count - from;
    if (n < 0) n = 0;
    WEB::Print("{bulk:%d,bps:24}", n * 4);
    s_from = from; s_byte = 0;
    return WEB::Bulk(n * 4, [](uint8_t* buf, int bytes)
    {
      for (int i = 0; i < bytes; i++)
      {
        buf[i] = ((uint8_t*)&gLog.v[s_from])[s_byte];
        if (++s_byte == 4) { s_byte = 0; s_from++; }
      }
    }) ? 0 : -1;
  }
  int WebClear() { ClearAll(); DrawAll(); return 0; }
  const WEB::TProc arrWeb[] = {
    { "DMM::Get", (uintptr_t)WebGet }, { "DMM::Set", (uintptr_t)WebSet },
    { "DMM::Meas", (uintptr_t)WebMeas }, { "DMM::Read", (uintptr_t)WebRead },
    { "DMM::Clear", (uintptr_t)WebClear },
  };
}

#ifdef _ARM
__attribute__((__section__(".entry")))
#endif
int _main(void)
{
  // the translation (scratch: the capture buffers, empty at the start)
  Lang::Init("DMM", (uint8_t*)gEdge, sizeof(gEdge));
  System::Load();
  LoadCalibration();
  LoadCfg();
  FixRange(0);
  FixRange(1);
  Dmm::StatClear(gStat);
  LogRestart();
  LCD::Clear(clrBack);
  Invalidate();
  if (Lang::Status()[0]) Status(clrWarn, Lang::Status());
  DrawAll();
  ADC::Enable(true);
  WEB::Start(5, arrWeb, sizeof(arrWeb) / sizeof(arrWeb[0]));
  uint32_t lastTrend = 0;
  while (true)
  {
    WEB::Poll();
    KEY::EKey key = gPendingKey != KEY::None ? gPendingKey : KEY::GetKey();
    gPendingKey = KEY::None;
    if (key != KEY::None && !OnKey(key))
      break;
    if (bHold)
      continue;
    if (!Measure())
      continue;
    DrawReading();
    if (LogTick() || SYS::GetTick() - lastTrend > 2000)
    {
      DrawTrend();
      lastTrend = SYS::GetTick();
    }
  }
  WEB::Stop();
  if (gDirty) SaveCfg();
  return 0;
}

void _HandleAssertion(const char* file, int line, const char* cond)
{
  BIOS::DBG::Print("Assertion failed in ");
  BIOS::DBG::Print(file);
  BIOS::DBG::Print(" [%d]: %s\n", line, cond);
  while (1);
}

#if defined(__arm__)
// Small versions of the string functions: those of the library are tuned
// for speed (1.9 KB), the multimeter has 22 KB of flash
extern "C" {
__attribute__((optimize("no-tree-loop-distribute-patterns")))
void* memset(void* d, int c, size_t n) { uint8_t* p = (uint8_t*)d; while (n--) *p++ = (uint8_t)c; return d; }
__attribute__((optimize("no-tree-loop-distribute-patterns")))
void* memcpy(void* d, const void* s, size_t n) { uint8_t* p = (uint8_t*)d; const uint8_t* q = (const uint8_t*)s; while (n--) *p++ = *q++; return d; }
__attribute__((optimize("no-tree-loop-distribute-patterns")))
void* memmove(void* d, const void* s, size_t n)
{
  uint8_t* p = (uint8_t*)d; const uint8_t* q = (const uint8_t*)s;
  if (p < q) while (n--) *p++ = *q++;
  else { p += n; q += n; while (n--) *--p = *--q; }
  return d;
}
int memcmp(const void* a, const void* b, size_t n)
{
  const uint8_t* p = (const uint8_t*)a; const uint8_t* q = (const uint8_t*)b;
  for (; n; n--, p++, q++) if (*p != *q) return *p - *q;
  return 0;
}
size_t strlen(const char* s) { const char* p = s; while (*p) p++; return p - s; }
__attribute__((optimize("no-tree-loop-distribute-patterns")))
char* strcpy(char* d, const char* s) { char* p = d; while ((*p++ = *s++)) {} return d; }
char* strcat(char* d, const char* s) { strcpy(d + strlen(d), s); return d; }
__attribute__((optimize("no-tree-loop-distribute-patterns")))
char* strncpy(char* d, const char* s, size_t n)
{
  char* p = d;
  for (; n && *s; n--) *p++ = *s++;
  for (; n; n--) *p++ = 0;
  return d;
}
int strcmp(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return (uint8_t)*a - (uint8_t)*b; }
int strncmp(const char* a, const char* b, size_t n)
{
  for (; n; n--, a++, b++) if (*a != *b || !*a) return (uint8_t)*a - (uint8_t)*b;
  return 0;
}
}
#endif
