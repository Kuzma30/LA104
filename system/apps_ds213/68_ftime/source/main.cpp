// Frequency over time for the DS203 (LA104 OS): a plot of the frequency of
// one input against the time.
//
// Capture: one capture of 4096 samples (the span chosen), the frequency in
//   windows of the step along it (from 1 sample): the start of a motor, a
//   VCO or a PLL, a frequency modulation. Repeated while running.
// Log: one frequency every step (0.1 s .. 10 min), a capture with a sample
//   rate that follows the signal, the mean of its whole periods; the last
//   3000 points: the drift of an oscillator, the speed over hours.
//
// Sources CH1, CH2 (analog: the threshold in the middle of the signal, the
// V/div follows it) and CH3, CH4 (digital).
// Keys: Up / Down item, Left / Right change (Cursor: move over the points),
// F1 run / stop, F3 one capture (Capture) / clear (Log), F4 save CSV,
// F2 exit.

#include <library.h>
#include "ftime.h"
#include "hw.h"
#include "../../67_freq/source/fra.h"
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
  const uint16_t clrCurve = RGB565(ffff00);
  const uint16_t clrCur = RGB565(ff6060);
  const uint16_t clrOk = RGB565(40ff40);
  const uint16_t clrWarn = RGB565(ffc040);
  const uint16_t clrErr = RGB565(ff4040);

  const int W = 400, H = 240;
  const int TitleH = 16;
  const int ZoomY = TitleH + 2, ZoomH = 6;                       // the zoom bar
  const int PlotX = 58, PlotW = 334, PlotY = 30, PlotH = 145;   // 8 divisions of 18
  const int InfoY = PlotY + PlotH + 14;                          // below the time labels
  const int MenuY = InfoY + 15;                                  // two rows of items

  // ------------------------------------------------------------ settings
  enum { ModeCapture, ModeLog };
  int nMode = ModeCapture;
  int nSource = 0;                 // CH1 .. CH4
  bool bAc = true;
  // capture: the sample rate (Fra::RateDiv), the step in samples of 1-2-5
  // of the time (at least one sample)
  int nRate = 7;                   // 50 us/div: 1.44 MS/s
  const float arrStep[] = { 100e-9f, 200e-9f, 500e-9f, 1e-6f, 2e-6f, 5e-6f, 10e-6f, 20e-6f,
    50e-6f, 100e-6f, 200e-6f, 500e-6f, 1e-3f, 2e-3f, 5e-3f, 10e-3f, 20e-3f, 50e-3f, 0.1f,
    0.2f, 0.5f, 1, 2, 5, 10 };
  const int Steps = sizeof(arrStep) / sizeof(arrStep[0]);
  int nStep = 11;                  // 500 us
  // log: the step
  const float arrLogStep[] = { 0.1f, 0.2f, 0.5f, 1, 2, 5, 10, 20, 30, 60, 120, 300, 600 };
  const int LogSteps = sizeof(arrLogStep) / sizeof(arrLogStep[0]);
  int nLogStep = 3;                // 1 s

  enum { ItMode, ItSource, ItCouple, ItVdiv, ItSpan, ItStep, ItMeth, ItZoom, ItMove, ItCursor, Items };
  const int FirstRow2 = ItZoom;    // the items of the second row
  int nItem = ItStep;

  // ------------------------------------------------------------ data
  enum { Samples = 4096, Skip = Fra::SkipSamples, Used = Samples - Skip,
    MaxEdges = 2048, MaxPoints = 4000 };
  __attribute__((section(".bss_hi"))) uint8_t gX[Samples];
  __attribute__((section(".bss_hi"), aligned(4))) float gEdge[MaxEdges];
  float gVal[MaxPoints];           // Hz, 0: none
  int gCount = 0;                  // points
  // the time of point k: capture (k + 0.5) * gStepT, log k * gStepT; the
  // log stops when full (MaxPoints * step)
  float gStepT = 0;
  float gSpanT = 0;                // capture: the length of the capture
  int nCursor = -1;                // -1: the last point (follows it)
  // the view (zoom): 1 / 2^nZoom of the whole axis from gViewT0
  int nZoom = 0;
  bool bFit = false;               // Zoom fit (between all and x2): the recorded part
  float gViewT0 = 0;
  bool bRun = false;
  // log: the start, the next point
  uint32_t gLogT0 = 0, gLogNext = 0, gLogDeadline = 0;
  int gLogRate = 10;               // the sample rate that follows the signal
  bool gSaved = true;              // the log is in a CSV (or empty)
  // log: the frequency from the ADC captures (0) or the edge counters of
  // the FPGA (1, dated by the cycle counter: the CPU only reads them)
  int nMeth = 1;
  bool gHwReady = false;           // counting (threshold set, fast clock)
  uint64_t gHwAcc = 0, gCycAcc = 0;   // the counter and the clock, 64 bits
  uint32_t gHwLast = 0, gCycLast = 0;
  uint64_t gHwC0 = 0, gHwT0 = 0;   // the start of the step: an edge
  float gHwF = 0;                  // the last frequency (the wait for an edge)

  // the input: V/div -1 auto (follows the signal), 0..7 fixed 50 mV .. 10 V
  int nVdiv = -1;
  int gRange = 4;                  // 1 V/div: the range now
  const char* const arrVdiv[8] = { "50mV", "100mV", "200mV", "500mV", "1V", "2V", "5V", "10V" };
  char status[48] = "";
  uint16_t statusClr = clrText;
  uint8_t gSector[512];

  // ------------------------------------------------------------ text
  char* PutU(char* p, uint32_t n)
  {
    char t[12]; int i = 0;
    do { t[i++] = '0' + n % 10; n /= 10; } while (n);
    while (i) *p++ = t[--i];
    *p = 0;
    return p;
  }

  // v with an SI prefix and 'digits' significant digits (3 .. 6)
  char* PutSI(char* p, float v, const char* unit, int digits = 3)
  {
    static const char* const pre[] = { "n", "u", "m", "", "k", "M", "G" };
    if (v < 0) { *p++ = '-'; v = -v; }
    int e = 3;
    if (v != 0)
    {
      while (v >= 999.9995f && e < 6) { v /= 1000; e++; }
      while (v < 0.9999995f && e > 0) { v *= 1000; e--; }
    }
    int intDigits = v >= 100 ? 3 : v >= 10 ? 2 : 1;
    int dec = digits - intDigits;
    if (dec < 0) dec = 0;
    float scale = 1;
    for (int i = 0; i < dec; i++) scale *= 10;
    uint32_t n = (uint32_t)(v * scale + 0.5f);
    uint32_t s = (uint32_t)scale;
    p = PutU(p, n / s);
    if (dec)
    {
      *p++ = '.';
      uint32_t f = n % s;
      for (uint32_t d = s / 10; d; d /= 10) { *p++ = '0' + f / d; f %= d; }
      *p = 0;
    }
    strcpy(p, pre[e]); p += strlen(p);
    strcpy(p, unit); p += strlen(p);
    return p;
  }

  // time: s below 100 s (no zeros at the end: 10us, 1.5s), then 1m05s,
  // 1h05m
  char* PutTime(char* p, float t)
  {
    if (t < 99.95f)
    {
      char* b = p;
      p = PutSI(p, t, "");
      char* dot = strchr(b, '.');
      if (dot)
      {
        // the digits end before the prefix
        char* end = dot + 1;
        while (*end >= '0' && *end <= '9') end++;
        char* z = end;
        while (z > dot + 1 && z[-1] == '0') z--;
        if (z == dot + 1) z = dot;
        memmove(z, end, strlen(end) + 1);
        p = b + strlen(b);
      }
      strcpy(p, "s");
      return p + 1;
    }
    uint32_t s = (uint32_t)(t + 0.5f);
    if (s >= 3600) { p = PutU(p, s / 3600); *p++ = 'h'; s %= 3600; *p++ = '0' + s / 600; *p++ = '0' + s / 60 % 10; *p++ = 'm'; *p = 0; return p; }
    p = PutU(p, s / 60); *p++ = 'm';
    *p++ = '0' + s % 60 / 10; *p++ = '0' + s % 10; *p++ = 's'; *p = 0;
    return p;
  }

  void Bar(int x1, int y1, int x2, int y2, uint16_t c)
  {
    if (x1 < 0) x1 = 0;
    if (x2 > W) x2 = W;
    if (y1 < 0) y1 = 0;
    if (y2 > H) y2 = H;
    if (x2 > x1 && y2 > y1)
      LCD::Bar(x1, y1, x2, y2, c);
  }

  int Text(int x, int y, uint16_t c, const char* s) { return LCD::Print(x, y, c, RGBTRANS, s); }

  void Line(int x0, int y0, int x1, int y1, uint16_t c)
  {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (int n = 0; n < 2000; n++)
    {
      if (x0 >= PlotX && x0 < PlotX + PlotW && y0 >= PlotY && y0 < PlotY + PlotH)
        LCD::PutPixel(x0, y0, c);
      if (x0 == x1 && y0 == y1) break;
      int e2 = 2 * err;
      if (e2 >= dy) { err += dy; x0 += sx; }
      if (e2 <= dx) { err += dx; y0 += sy; }
    }
  }

  // ------------------------------------------------------------ points
  float SampleTime(int rate) { return Fra::RateDiv[rate] / 72e6f; }
  bool Digital() { return nSource >= 2; }

  // the value of the i-th point and its time
  float Val(int i) { return gVal[i]; }
  float LogStepT() { return arrLogStep[nLogStep]; }
  float TimeOf(int i)
  {
    if (nMode == ModeLog)
      return i * LogStepT();
    return (i + 0.5f) * gStepT;
  }
  // the whole time axis: 0 .. span (capture), 0 .. the longest log (as the
  // paper of a chart recorder)
  float AxisLen()
  {
    if (nMode == ModeCapture)
      return gSpanT > 0 ? gSpanT : Used * SampleTime(nRate);
    return MaxPoints * LogStepT();
  }
  // the time of one point (the shortest view: 8 of them)
  float PointT() { return nMode == ModeLog ? LogStepT() : gStepT > 0 ? gStepT : arrStep[nStep]; }
  int MaxZoom()
  {
    int z = 0;
    while (z < 16 && AxisLen() / (1 << (z + 1)) >= 8 * PointT()) z++;
    return z;
  }
  float ViewLen()
  {
    if (bFit && !nZoom)
    {
      // the recorded points (at least 8), growing with the log
      if (nMode == ModeCapture) return AxisLen();
      float l = (gCount > 8 ? gCount : 8) * LogStepT();
      return l < AxisLen() ? l : AxisLen();
    }
    return AxisLen() / (1 << nZoom);
  }
  void ClampView()
  {
    if (bFit && !nZoom) { gViewT0 = 0; return; }
    if (nZoom > MaxZoom()) nZoom = MaxZoom();
    float w = ViewLen(), len = AxisLen();
    if (gViewT0 > len - w) gViewT0 = len - w;
    if (gViewT0 < 0) gViewT0 = 0;
  }

  int CursorIndex()
  {
    if (!gCount) return -1;
    return nCursor < 0 || nCursor >= gCount ? gCount - 1 : nCursor;
  }

  // the view follows the cursor (and the last point while it follows that)
  void FollowCursor()
  {
    ClampView();
    int c = CursorIndex();
    // capture without a moved cursor: the view stays
    if (c < 0 || (nMode == ModeCapture && nCursor < 0)) return;
    float t = TimeOf(c), w = ViewLen();
    if (t < gViewT0) gViewT0 = t - w * 0.05f;
    else if (t > gViewT0 + w) gViewT0 = t - w * (nCursor < 0 ? 0.9f : 0.95f);
    ClampView();
  }

  // the points in the view (and one more on each side)
  void VisibleRange(int& i0, int& i1)
  {
    float pt = nMode == ModeLog ? LogStepT() : gStepT;
    if (pt <= 0 || !gCount) { i0 = 0; i1 = -1; return; }
    float off = nMode == ModeLog ? 0 : 0.5f;
    i0 = (int)(gViewT0 / pt - off) - 1;
    i1 = (int)((gViewT0 + ViewLen()) / pt - off) + 1;
    if (i0 < 0) i0 = 0;
    if (i1 > gCount - 1) i1 = gCount - 1;
  }

  // ------------------------------------------------------------ drawing
  float gBottom = 0, gDiv = 1;     // the frequency axis

  // a label: v / 1000^(e-3) with dec decimals and the prefix e
  char* Label(char* p, float v, int e, int dec)
  {
    static const char* const pre[] = { "n", "u", "m", "", "k", "M", "G" };
    float scale = 1;
    for (int i = 3; i < e; i++) scale *= 1000;
    for (int i = e; i < 3; i++) scale /= 1000;
    v /= scale;
    if (v < 0) { *p++ = '-'; v = -v; }
    float m = 1;
    for (int i = 0; i < dec; i++) m *= 10;
    uint32_t n = (uint32_t)(v * m + 0.5f), im = (uint32_t)m;
    p = PutU(p, n / im);
    if (dec)
    {
      *p++ = '.';
      uint32_t f = n % im;
      for (uint32_t k = im / 10; k; k /= 10) { *p++ = '0' + f / k; f %= k; }
    }
    strcpy(p, pre[e]);
    return p + strlen(p);
  }

  // the prefix and the decimals of the shortest labels of top .. bottom
  // with the step div; returns their length
  int LabelPlan(float top, float bottom, float div, int& e, int& dec)
  {
    int best = 99;
    e = 3; dec = 0;
    for (int ee = 2; ee <= 6; ee++)
    {
      float scale = 1;
      for (int i = 3; i < ee; i++) scale *= 1000;
      for (int i = ee; i < 3; i++) scale /= 1000;
      float big = Ft::Abs(top) > Ft::Abs(bottom) ? Ft::Abs(top) : Ft::Abs(bottom);
      if (big / scale >= 1e7f) continue;          // too many digits
      int dd = 0;
      for (float r = div / scale; r < 0.9999f && dd < 6; r *= 10) dd++;
      char s[24];
      int l1 = Label(s, top, ee, dd) - s, l2 = Label(s, bottom, ee, dd) - s;
      int l = l1 > l2 ? l1 : l2;
      if (l < best) { best = l; e = ee; dec = dd; }
    }
    return best;
  }

  void UpdateScale()
  {
    float mn = 0, mx = 0;
    bool any = false;
    int i0, i1;
    VisibleRange(i0, i1);
    for (int i = i0; i <= i1; i++)
    {
      float v = Val(i);
      if (v <= 0) continue;
      if (!any) { mn = mx = v; any = true; }
      if (v < mn) mn = v;
      if (v > mx) mx = v;
    }
    if (!any) { gBottom = 0; gDiv = 1; return; }
    gDiv = Ft::Scale(mn, mx, 8, gBottom);
  }

  int YOf(float f) { return PlotY + PlotH - 1 - (int)((f - gBottom) / (gDiv * 8) * (PlotH - 1) + 0.5f); }
  int XOf(float t)
  {
    return PlotX + (int)((t - gViewT0) / ViewLen() * (PlotW - 1) + 0.5f);
  }

  // the zoom bar: the whole axis, the recorded part, the view (the frame) and
  // the cursor
  void DrawZoomBar()
  {
    Bar(0, TitleH, W, PlotY - 2, clrBack);
    int x0 = PlotX, w = PlotW;
    float len = AxisLen();
    Bar(x0, ZoomY, x0 + w, ZoomY + ZoomH, RGB565(303040));
    if (gCount)
    {
      float tEnd = nMode == ModeLog ? gCount * LogStepT() : len;
      int xe = x0 + (int)(tEnd / len * w + 0.5f);
      Bar(x0, ZoomY + 1, xe, ZoomY + ZoomH - 1, RGB565(707020));
    }
    int v0 = x0 + (int)(gViewT0 / len * w), v1 = x0 + (int)((gViewT0 + ViewLen()) / len * w + 0.5f);
    if (v1 <= v0) v1 = v0 + 1;
    Bar(v0, ZoomY - 1, v1, ZoomY, clrText);
    Bar(v0, ZoomY + ZoomH, v1, ZoomY + ZoomH + 1, clrText);
    Bar(v0, ZoomY - 1, v0 + 1, ZoomY + ZoomH + 1, clrText);
    Bar(v1 - 1, ZoomY - 1, v1, ZoomY + ZoomH + 1, clrText);
    int c = CursorIndex();
    if (c >= 0)
    {
      int xc = x0 + (int)(TimeOf(c) / len * w);
      Bar(xc, ZoomY - 1, xc + 1, ZoomY + ZoomH + 1, clrCur);
    }
    // the zoom
    if (bFit && !nZoom) Text(4, ZoomY - 5, clrDim, "fit");
    if (nZoom)
    {
      char s[8] = "x";
      PutU(s + 1, 1u << nZoom);
      Text(4, ZoomY - 5, clrDim, s);
    }
  }

  void DrawTitle()
  {
    Bar(0, 0, W, TitleH, clrBar);
    char s[60], *p = s;
    strcpy(p, "Freq vs time  "); p += strlen(p);
    strcpy(p, nMode == ModeLog ? "Log" : "Capture"); p += strlen(p);
    // the input and its V/div now
    strcpy(p, "  CH"); p += 4; *p++ = '1' + nSource; *p = 0;
    if (!Digital())
    {
      *p++ = ' ';
      strcpy(p, arrVdiv[gRange]); p += strlen(p);
      strcpy(p, "/div"); p += 4;
      if (nVdiv < 0) { strcpy(p, " auto"); p += 5; }
    }
    Text(4, 0, clrText, s);
    const char* st = bRun ? "RUN" : "STOP";
    int w = strlen(st) * 8;
    Bar(W - w - 8, 1, W - 2, TitleH - 1, bRun ? clrOk : clrWarn);
    Text(W - w - 5, 0, clrBack, st);
  }

  void DrawGrid()
  {
    Bar(0, PlotY - 2, W, InfoY, clrBack);
    // the frequency: 8 divisions, the labels with the digits the step needs
    float top = gBottom + 8 * gDiv;
    // the labels: one prefix for all, the decimals that show the step, the
    // prefix of the shortest labels; longer than 7 characters: the labels
    // relative to the middle line (written at the top: "Hz +10.0123M")
    int e, dec;
    float base = 0;
    int len = LabelPlan(top, gBottom, gDiv, e, dec);
    if (len > 7)
    {
      base = top - 4 * gDiv;
      LabelPlan(4 * gDiv, -4 * gDiv, gDiv, e, dec);
    }
    for (int d = 0; d <= 8; d++)
    {
      int y = PlotY + d * (PlotH - 1) / 8;
      for (int x = PlotX; x < PlotX + PlotW; x += 3)
        LCD::PutPixel(x, y, clrGrid);
      if (gCount && (d % 2 == 0))
      {
        char s[24];
        float v = top - d * gDiv - base;
        char* q = s;
        if (base != 0 && v > 0) *q++ = '+';
        Label(q, v, e, dec);
        Text(PlotX - 1 - strlen(s) * 8, y - 7, clrCurve, s);
      }
    }
    if (base != 0)
    {
      char s[32];
      strcpy(s, "Hz +");
      PutSI(s + 4, base, "", 9);
      Text(PlotX + 3, PlotY + 1, clrDim, s);
    } else
    Text(PlotX + 3, PlotY + 1, clrDim, "Hz");
    // the time: 10 divisions, labels at 0, 5, 10
    float t0 = gViewT0, t1 = gViewT0 + ViewLen();
    for (int d = 0; d <= 10; d++)
    {
      int x = PlotX + d * (PlotW - 1) / 10;
      for (int y = PlotY; y < PlotY + PlotH; y += 3)
        LCD::PutPixel(x, y, clrGrid);
      if (d % 5 == 0)
      {
        char s[16];
        PutTime(s, t0 + (t1 - t0) * d / 10);
        int w = strlen(s) * 8;
        int tx = d == 0 ? x : d == 10 ? x - w + 1 : x - w / 2;
        Text(tx, PlotY + PlotH - 1, clrDim, s);
      }
    }
  }

  void DrawCurve()
  {
    int px = -1, py = 0;
    int i0, i1;
    VisibleRange(i0, i1);
    int nDots = (i1 - i0) * 3 <= PlotW;   // few points: marks
    for (int i = i0; i <= i1; i++)
    {
      // the measured points joined by lines, also over a point without a
      // frequency (a missed step, no signal there)
      float v = Val(i);
      if (v <= 0) continue;
      int x = XOf(TimeOf(i)), y = YOf(v);
      if (px >= 0)
        Line(px, py, x, y, clrCurve);
      else
        Line(x, y, x, y, clrCurve);
      if (nDots && y >= PlotY && y < PlotY + PlotH && x >= PlotX && x < PlotX + PlotW)
        Bar(x - 1, y - 1, x + 2, y + 2, clrCurve);
      px = x; py = y;
    }
    int c = CursorIndex();
    if (c >= 0)
    {
      int x = XOf(TimeOf(c));
      for (int y = PlotY; y < PlotY + PlotH; y += 3)
        if (x >= PlotX && x < PlotX + PlotW)
          LCD::PutPixel(x, y, clrCur);
    }
  }

  void DrawInfo()
  {
    Bar(0, InfoY, W, InfoY + 14, clrBar);
    int c = CursorIndex();
    if (c < 0)
    {
      Text(4, InfoY - 1, clrDim, nMode == ModeLog ? "F1: start the log" : "F1: run, F3: one capture");
      return;
    }
    // the cursor (while it follows the last point of a log: the value
    // now), then the mean and the peak to peak of the points on the screen
    char s[80], *q = s;
    q = PutTime(q, TimeOf(c)); *q++ = ' ';
    float v = Val(c);
    if (v > 0) q = PutSI(q, v, "Hz", 6); else { strcpy(q, "--"); q += 2; }
    float mn = 0, mx = 0;
    double sum = 0;
    int n = 0;
    int i0, i1;
    VisibleRange(i0, i1);
    for (int i = i0; i <= i1; i++)
    {
      float f = Val(i);
      if (f <= 0) continue;
      if (!n || f < mn) mn = f;
      if (!n || f > mx) mx = f;
      sum += f;
      n++;
    }
    if (n)
    {
      strcpy(q, "  avg "); q += 6; q = PutSI(q, (float)(sum / n), "", 7);
      strcpy(q, " pp "); q += 4; q = PutSI(q, mx - mn, "", 3);
    }
    Text(4, InfoY - 1, bRun && nMode == ModeLog && nCursor < 0 ? clrCurve : clrText, s);
  }

  void ItemText(int it, char* s)
  {
    switch (it)
    {
      case ItMode: strcpy(s, nMode == ModeLog ? "Log" : "Capture"); break;
      case ItSource: strcpy(s, "CH"); s[2] = '1' + nSource; s[3] = 0; break;
      case ItCouple: strcpy(s, Digital() ? "--" : bAc ? "AC" : "DC"); break;
      case ItVdiv:
        // the range now is in the title
        strcpy(s, Digital() ? "--" : nVdiv < 0 ? "Auto" : arrVdiv[nVdiv]);
        break;
      case ItSpan:
        // log: the longest record (all points * step)
        if (nMode == ModeLog) { strcpy(s, "Max "); PutTime(s + 4, MaxPoints * LogStepT()); }
        else { strcpy(s, "Span "); PutTime(s + 5, Used * SampleTime(nRate)); }
        break;
      case ItStep:
      {
        strcpy(s, "Step ");
        PutTime(s + 5, nMode == ModeLog ? arrLogStep[nLogStep] : arrStep[nStep]);
        break;
      }
      case ItZoom:
        strcpy(s, "Zoom ");
        if (!nZoom) strcpy(s + 5, bFit ? "fit" : "all"); else { s[5] = 'x'; PutU(s + 6, 1u << nZoom); }
        break;
      case ItMove: strcpy(s, "Move"); break;
      // the method in use; FPGA chosen without its counters: "ADC!"
      case ItMeth:
        strcpy(s, nMode != ModeLog || !nMeth ? "ADC" : Hw::Level() >= (nSource < 2 ? 2 : 1) ? "FPGA" : "ADC!");
        break;
      case ItCursor: strcpy(s, "Cursor"); break;
    }
  }

  void DrawMenu()
  {
    Bar(0, MenuY, W, H, clrBack);
    int x = 3, y = MenuY;
    for (int it = 0; it < Items; it++)
    {
      if (it == FirstRow2) { x = 3; y = MenuY + 15; }
      char s[24];
      ItemText(it, s);
      int w = strlen(s) * 8;
      bool sel = it == nItem;
      bool off = ((it == ItCouple || it == ItVdiv) && Digital()) || (it == ItSpan && nMode == ModeLog) ||
                 (it == ItMove && !nZoom) || (it == ItMeth && nMode != ModeLog);
      if (sel) Bar(x - 2, y + 1, x + w + 2, y + 14, clrSel);
      Text(x, y, sel ? clrText : off ? RGB565(505050) : clrDim, s);
      x += w + 6;
    }
    // the keys, or a status
    int w = strlen(status) * 8;
    if (w) Text(W - w - 2, MenuY + 15, statusClr, status);
    else
    {
      const char* k = nMode == ModeLog ? "F1 run F3 clear F4 CSV" : "F1 run F3 single F4 CSV";
      Text(W - strlen(k) * 8 - 2, MenuY + 15, clrDim, k);
    }
  }

  void Status(uint16_t c, const char* s)
  {
    statusClr = c;
    strncpy(status, s, sizeof(status) - 1);
    status[sizeof(status) - 1] = 0;
    DrawMenu();
  }

  void DrawPlot()
  {
    DrawTitle();                  // the V/div may have changed
    FollowCursor();
    DrawZoomBar();
    UpdateScale();
    DrawGrid();
    DrawCurve();
    DrawInfo();
  }

  void DrawAll()
  {
    DrawTitle();
    DrawPlot();
    DrawMenu();
  }

  // ------------------------------------------------------------ capture
  KEY::EKey gPendingKey = KEY::None;

  // one capture of the source at the rate: false when F1 / F2 stopped it or
  // the ADC did not fill the buffer
  bool Capture(int rate)
  {
    if (!Digital())
      ADC::ConfigureInput(nSource == 0 ? ADC::EInput::CH1 : ADC::EInput::CH2,
                          bAc ? ADC::ECouple::AC : ADC::ECouple::DC, (ADC::EResolution)gRange, 128 * 4);
    ADC::ConfigureTimebase(Fra::RateTime[rate]);
    ADC::ConfigureTrigger(0, 0, ADC::ETriggerType::None, ADC::EInput::CH1);
    AdcHalf::Set(rate == 0);
    ADC::Restart(0);
    uint32_t timeout = (uint32_t)(Samples * SampleTime(rate) * 1500.0f) + 300;
    uint32_t t0 = SYS::GetTick();
    while (ADC::GetState() != ADC::EState::Full)
    {
      // a key: handled after the capture; F1 / F2 stop it now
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

  // the edges of the samples after the stale ones; the V/div follows the
  // signal (analog): a small signal a lower range, all samples at one end
  // a higher one. Returns the edges
  int Analyze(bool& rangeChanged)
  {
    int pp;
    rangeChanged = false;
    int n = Ft::Edges(gX + Skip, Used, Digital(), gEdge, MaxEdges, pp);
    if (Digital())
      return n;
    int mn = 255, mx = 0;
    for (int i = Skip; i < Samples; i++)
    {
      if (gX[i] < mn) mn = gX[i];
      if (gX[i] > mx) mx = gX[i];
    }
    if (nVdiv >= 0)
      return n;                             // fixed V/div
    if ((mn >= 250 || mx <= 5) && gRange < 7) { gRange++; rangeChanged = true; }
    else if (pp < 40 && gRange > 0 && mn > 5 && mx < 250) { gRange--; rangeChanged = true; }
    return n;
  }

  // ------------------------------------------------------------ capture mode
  void CaptureOnce()
  {
    for (int tries = 0; tries < 4; tries++)
    {
      if (!Capture(nRate))
      {
        if (gPendingKey == KEY::None) Status(clrErr, "ADC timeout");
        return;
      }
      bool changed;
      int n = Analyze(changed);
      if (changed && tries < 3)
        continue;
      float ts = SampleTime(nRate);
      float stepS = arrStep[nStep] / ts;
      if (stepS < 1) stepS = 1;
      gStepT = stepS * ts;
      gSpanT = Used * ts;
      if (nCursor >= MaxPoints) nCursor = -1;
      gCount = Ft::Windows(gEdge, n, 0, Used, stepS, gVal, MaxPoints);
      int valid = 0;
      for (int i = 0; i < gCount; i++)
      {
        if (gVal[i] > 0) valid++;
        gVal[i] /= ts;              // cycles per sample -> Hz
      }
      if (n < 2) Status(clrWarn, "no signal: longer span");
      else if (Used / (float)n < 4) Status(clrWarn, "< 4 samples/period");
      else if (!gCount) Status(clrWarn, "step > span");
      else if (gCount == MaxPoints && stepS * gCount < Used - stepS) Status(clrWarn, "4000 points");
      else if (!valid) Status(clrWarn, "no period");
      else if (status[0]) { status[0] = 0; DrawMenu(); }
      return;
    }
  }

  // ------------------------------------------------------------ log mode
  // the slowest rate for a capture within the time budget
  int SlowestRate(float budget)
  {
    int r = 0;
    for (int i = 0; i < Fra::Rates; i++)
      if (Samples * SampleTime(i) <= budget) r = i;
    return r;
  }

  // one frequency: captures at a rate that follows the signal (16 .. 64
  // samples per period, at least 3 edges), the mean over the capture; 0:
  // no signal
  float MeasureLog()
  {
    float step = arrLogStep[nLogStep];
    float budget = step * 0.8f;
    if (budget > 20) budget = 20;
    int slow = SlowestRate(budget);
    if (gLogRate > slow) gLogRate = slow;
    for (int tries = 0; tries < 8; tries++)
    {
      if (!Capture(gLogRate))
        return -1;
      bool changed;
      int n = Analyze(changed);
      if (changed)
        continue;
      if (n < 3)
      {
        // too few periods: slower
        if (gLogRate < slow) { gLogRate++; continue; }
        return 0;
      }
      float c = Ft::Mean(gEdge, n);        // cycles per sample
      float spp = 1 / c;
      if (spp < 8 && gLogRate > 0) { gLogRate--; continue; }
      // more captures at this rate within half of the step: the mean of
      // all (an edge is +-1/2 sample: the resolution of one capture is about
      // 1 / 3900 of the frequency)
      double sumC = (double)c * (gEdge[n - 1] - gEdge[0]), sumT = gEdge[n - 1] - gEdge[0];
      // until half of the step after its planned start (the drawing and
      // the next point must fit in the step)
      uint32_t capMs = (uint32_t)(Samples * SampleTime(gLogRate) * 1000) + 1;
      for (int more = 0; more < 100 && (int32_t)(gLogDeadline - (SYS::GetTick() + capMs)) > 0; more++)
      {
        if (!Capture(gLogRate))
          break;
        bool ch;
        int m = Analyze(ch);
        if (ch || m < 3)
          break;
        float span = gEdge[m - 1] - gEdge[0];
        sumC += (double)(m - 1);
        sumT += span;
      }
      c = (float)(sumC / sumT);
      float f = c / SampleTime(gLogRate);
      // the next time: the fastest rate with <= 64 samples per period
      // (more periods), within the budget
      int want = gLogRate;
      for (int i = 0; i < Fra::Rates; i++)
        if (72e6f / Fra::RateDiv[i] / f <= 64.0f) { want = i; break; }
      if (want > slow) want = slow;
      gLogRate = want;
      return f;
    }
    return 0;
  }

  // ------------------------------------------------------------ counters
  int HwNeed() { return nSource < 2 ? 2 : 1; }
  bool HwUse() { return nMode == ModeLog && nMeth && Hw::Level() >= HwNeed(); }

  // the counter and the clock extended to 64 bits (called often: the clock
  // wraps after 59.6 s, a counter at 36 MHz after 119 s)
  void HwPoll()
  {
    uint32_t c = Hw::Count(nSource);
    uint32_t t = Hw::Cycles();
    gHwAcc += (uint32_t)(c - gHwLast);
    gCycAcc += (uint32_t)(t - gCycLast);
    gHwLast = c;
    gCycLast = t;
  }

  void HwRestart()
  {
    gHwLast = Hw::Count(nSource);
    gCycLast = Hw::Cycles();
  }

  // an edge: the counter and the time in the middle between the read before
  // the change and the read with it; false: no edge within the wait (the
  // time of the last read); -1 in key: stopped by F1 / F2
  int HwDate(float waitS, uint64_t& c, uint64_t& t)
  {
    HwPoll();
    uint64_t c0 = gHwAcc, tPrev = gCycAcc;
    uint64_t tEnd = gCycAcc + (uint64_t)(waitS * 72e6f);
    uint32_t keyT = SYS::GetTick();
    while (gCycAcc < tEnd)
    {
      HwPoll();
      if (gHwAcc != c0)
      {
        c = gHwAcc;
        t = (tPrev + gCycAcc) / 2;
        return 1;
      }
      tPrev = gCycAcc;
      if (SYS::GetTick() - keyT > 20)
      {
        keyT = SYS::GetTick();
        KEY::EKey k = KEY::GetKey();
        if (k != KEY::None) gPendingKey = k;
        if (k == KEY::F1 || k == KEY::Escape) return -1;
      }
    }
    c = gHwAcc;
    t = gCycAcc;
    return 0;
  }

  // one frequency from the counters: whole periods between the edge at the
  // start of the step and the one at its end. The first step (and after
  // one without edges) measures with the ADC: the V/div, the threshold of
  // CH1 / CH2 from that capture, then the FPGA counts at 36 MHz
  float MeasureHw()
  {
    float step = LogStepT();
    float wait = gHwF > 0 ? 2.5f / gHwF : step * 0.2f;
    if (wait > step * 0.2f) wait = step * 0.2f;
    if (wait < 0.002f) wait = 0.002f;
    if (!gHwReady)
    {
      float f = MeasureLog();
      if (f <= 0)
        return f;
      if (nSource < 2)
      {
        int mn = 255, mx = 0;
        for (int i = Skip; i < Samples; i++)
        {
          if (gX[i] < mn) mn = gX[i];
          if (gX[i] > mx) mx = gX[i];
        }
        int hys = (mx - mn) / 8;
        if (hys < 2) hys = 2;
        Hw::SetThreshold(nSource, (uint8_t)((mn + mx) / 2), (uint8_t)hys);
      }
      ADC::ConfigureTimebase(Fra::RateTime[1]);   // 36 MS/s: up to 18 MHz exact
      HwRestart();
      gHwF = f;
      wait = 2.5f / f;
      if (wait > step * 0.2f) wait = step * 0.2f;
      if (HwDate(wait, gHwC0, gHwT0) < 0)
        return -1;
      gHwReady = true;
      return f;
    }
    uint64_t c, t;
    int r = HwDate(wait, c, t);
    if (r < 0)
      return -1;
    uint64_t dc = c - gHwC0;
    int per = Hw::EdgesPerPeriod(nSource);
    if (r > 0 && per == 2 && (dc & 1))
    {
      // both edges counted: whole periods end at an edge of the same kind
      r = HwDate(wait, c, t);
      if (r < 0) return -1;
      dc = c - gHwC0;
    }
    float f = 0;
    if (dc >= (uint64_t)per && t > gHwT0)
      f = (float)((double)(dc / per) * 72e6 / (double)(t - gHwT0));
    else
      gHwReady = false;                   // no edges: the threshold again
    gHwC0 = c;
    gHwT0 = t;
    gHwF = f;
    return f;
  }

  void LogClear()
  {
    gCount = 0;
    nCursor = -1;
    gViewT0 = 0;
    gStepT = LogStepT();
  }

  void Stop();

  void LogStep()
  {
    uint32_t now = SYS::GetTick();
    if ((int32_t)(now - gLogNext) < 0)
    {
      if (gHwReady && HwUse())
        HwPoll();                           // the counter and the clock: 64 bits
      return;
    }
    gLogDeadline = gLogNext + (uint32_t)(LogStepT() * 500);
    float f = HwUse() ? MeasureHw() : MeasureLog();
    if (f < 0)
      return;                               // stopped by a key
    uint32_t stepMs = (uint32_t)(LogStepT() * 1000 + 0.5f);
    // the points missed (a capture longer than the step): gaps
    uint32_t k = (now - gLogT0) / stepMs;
    while ((uint32_t)gCount < k && gCount < MaxPoints)
      gVal[gCount++] = 0;
    if (gCount < MaxPoints)
      gVal[gCount++] = f;
    gSaved = false;
    gLogNext = gLogT0 + gCount * stepMs;
    if (gCount >= MaxPoints)
    {
      // the record is full: the time of all points
      char s[24];
      strcpy(s, "full ");
      PutTime(s + 5, MaxPoints * LogStepT());
      Stop();
      Status(clrWarn, s);
    }
    else if (f <= 0) Status(clrWarn, "no signal");
    else if (status[0]) status[0] = 0, DrawMenu();
    DrawPlot();
  }

  // ------------------------------------------------------------ confirm
  // a log not saved is not lost by one key: the key (F1 a new log, F3
  // clear, a new step or mode) must be pressed again within 3 s
  int gConfirm = -1;
  uint32_t gConfirmT = 0;

  bool Confirm(int what, const char* text)
  {
    if (nMode != ModeLog || !gCount || gSaved)
      return true;
    uint32_t now = SYS::GetTick();
    if (gConfirm == what && now - gConfirmT < 3000)
    {
      gConfirm = -1;
      return true;
    }
    gConfirm = what;
    gConfirmT = now;
    Status(clrWarn, text);
    return false;
  }

  // ------------------------------------------------------------ run
  void Start()
  {
    bRun = true;
    ADC::Enable(true);
    gHwReady = false;
    gHwF = 0;
    if (nMode == ModeLog && nMeth && Hw::Level() < HwNeed())
      Status(clrWarn, nSource < 2 ? "ADC: no FPGA 2.66" : "ADC: no FPGA 2.62");
    if (nMode == ModeLog)
    {
      LogClear();
      gLogT0 = SYS::GetTick();
      gLogNext = gLogT0;
    }
    if (!(nMode == ModeLog && nMeth && Hw::Level() < HwNeed()))
      status[0] = 0;
    DrawAll();
  }

  void Stop()
  {
    bRun = false;
    DrawTitle();
    DrawMenu();
  }

  // ------------------------------------------------------------ CSV
  bool SaveCsv()
  {
    if (!gCount) { Status(clrWarn, "no data"); return false; }
    char name[16];
    int i;
    for (i = 0; i < 1000; i++)
    {
      char* p = name;
      strcpy(p, "FT"); p += 2;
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
    put("t_s;f_Hz\n");
    for (int k = 0; k < gCount && ok; k++)
    {
      char s[48], *q = s;
      // the time in s with 9 significant digits (as an exponent)
      float t = TimeOf(k);
      int e = 0;
      while (t >= 10) { t /= 10; e++; }
      while (t > 0 && t < 1) { t *= 10; e--; }
      uint32_t m = (uint32_t)(t * 1e6f + 0.5f);
      q = PutU(q, m / 1000000); *q++ = '.';
      for (uint32_t d = 100000, r = m % 1000000; d; d /= 10) { *q++ = '0' + r / d; r %= d; }
      *q++ = 'e'; if (e < 0) { *q++ = '-'; e = -e; } q = PutU(q, e);
      *q++ = ';';
      float f = Val(k);
      if (f > 0)
      {
        // Hz with 3 decimals
        uint32_t hz = (uint32_t)f;
        q = PutU(q, hz); *q++ = '.';
        uint32_t fr = (uint32_t)((f - hz) * 1000 + 0.5f);
        if (fr >= 1000) fr = 999;
        *q++ = '0' + fr / 100; *q++ = '0' + fr / 10 % 10; *q++ = '0' + fr % 10;
      }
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
    Status(ok ? clrOk : clrErr, ok ? name : "save error");
    return ok;
  }

  // ------------------------------------------------------------ keys
  void Change(int d)
  {
    // the input or the method changed: the counting starts again
    if (nItem == ItSource || nItem == ItCouple || nItem == ItVdiv || nItem == ItMeth)
      gHwReady = false;
    switch (nItem)
    {
      case ItMeth:
        if (nMode != ModeLog) return;
        nMeth = !nMeth;
        if (nMeth && Hw::Level() < HwNeed())
          Status(clrWarn, nSource < 2 ? "no FPGA 2.66: ADC" : "no FPGA 2.62: ADC");
        break;
      case ItMode:
        if (!Confirm(100 + ItMode, "again: lose the log")) return;
        nMode = nMode == ModeLog ? ModeCapture : ModeLog;
        bRun = false;
        gCount = 0; nCursor = -1; gSpanT = 0; gViewT0 = 0; nZoom = 0; bFit = false;
        gStepT = nMode == ModeLog ? LogStepT() : 0;
        break;
      case ItSource: nSource = (nSource + d + 4) % 4; break;
      case ItCouple: if (!Digital()) bAc = !bAc; break;
      case ItVdiv:
        // Auto, 50mV .. 10V
        if (Digital()) return;
        nVdiv = max(-1, min(7, nVdiv + d));
        if (nVdiv >= 0) gRange = nVdiv;
        break;
      case ItSpan:
        if (nMode == ModeLog) return;
        nRate = max(0, min(Fra::Rates - 1, nRate + d));
        gCount = 0; gSpanT = 0; nCursor = -1;
        ClampView();
        break;
      case ItStep:
        if (nMode == ModeLog)
        {
          if (!Confirm(100 + ItStep + d * 10, "again: new log")) return;
          nLogStep = max(0, min(LogSteps - 1, nLogStep + d));
          // a new log with the new step
          if (bRun) Start(); else LogClear();
        } else
        {
          nStep = max(0, min(Steps - 1, nStep + d));
          gCount = 0; nCursor = -1;
        }
        ClampView();
        break;
      case ItZoom:
      {
        // around the cursor (or the middle of the view)
        int c = CursorIndex();
        bool bCur = c >= 0 && (nMode == ModeLog || nCursor >= 0);
        float tc = bCur ? TimeOf(c) : gViewT0 + ViewLen() / 2;
        // all, fit, x2, x4 ...
        if (d > 0)
        {
          if (!nZoom && !bFit) bFit = true;
          else if (nZoom < MaxZoom()) { bFit = false; nZoom++; }
        } else
        {
          if (nZoom == 1) { nZoom = 0; bFit = true; }
          else if (nZoom > 1) nZoom--;
          else bFit = false;
        }
        // the last point of a log (followed) at the right, else in the middle
        gViewT0 = tc - ViewLen() * (nMode == ModeLog && nCursor < 0 ? 0.9f : 0.5f);
        ClampView();
        DrawPlot();
        DrawMenu();
        return;
      }
      case ItMove:
      {
        // the window by a division (1/10 of the screen); the cursor keeps
        // its place on the screen (a log follows its last point again when
        // the cursor gets there)
        if (!nZoom) return;
        float old = gViewT0;
        gViewT0 += d * ViewLen() / 10;
        ClampView();
        float shift = gViewT0 - old;
        int c = CursorIndex();
        if (c >= 0 && shift != 0)
        {
          float pt = nMode == ModeLog ? LogStepT() : gStepT;
          float off = nMode == ModeLog ? 0 : 0.5f;
          float tc = (nMode == ModeCapture && nCursor < 0) ? gViewT0 + ViewLen() / 2 - shift : TimeOf(c);
          int k = (int)((tc + shift) / pt - off + 0.5f);
          // inside the view
          int i0, i1;
          VisibleRange(i0, i1);
          if (k < i0 + 1) k = i0 + 1;
          if (k > i1 - 1) k = i1 - 1;
          if (k < 0) k = 0;
          if (k > gCount - 1) k = gCount - 1;
          nCursor = (nMode == ModeLog && k == gCount - 1) ? -1 : k;
        }
        DrawPlot();
        DrawMenu();
        return;
      }
      case ItCursor:
        if (gCount)
        {
          // a step of a pixel of the view (at least one point)
          float pt = nMode == ModeLog ? LogStepT() : gStepT;
          int jump = pt > 0 ? (int)(ViewLen() / PlotW / pt) : 1;
          if (jump < 1) jump = 1;
          int c = CursorIndex();
          if (nMode == ModeCapture && nCursor < 0)
          {
            // the first move in a capture: from the middle of the view
            float pt2 = gStepT > 0 ? gStepT : 1;
            c = (int)((gViewT0 + ViewLen() / 2) / pt2);
            if (c > gCount - 1) c = gCount - 1;
          }
          c += d * jump;
          nCursor = max(0, min(gCount - 1, c));
          if (nMode == ModeLog && nCursor == gCount - 1) nCursor = -1;   // follows the last
        }
        DrawPlot();
        return;
    }
    DrawAll();
  }

  bool OnKey(KEY::EKey key)
  {
    switch (key)
    {
      case KEY::Up: nItem = (nItem + Items - 1) % Items; DrawMenu(); break;
      case KEY::Down: nItem = (nItem + 1) % Items; DrawMenu(); break;
      case KEY::Left: Change(-1); break;
      case KEY::Right: Change(1); break;
      case KEY::F1:
        if (bRun) Stop();
        else if (Confirm(1, "F1 again: new log")) Start();
        break;
      case KEY::F3:
        if (nMode == ModeLog)
        {
          if (!Confirm(3, "F3 again: clear")) break;
          LogClear(); gLogT0 = SYS::GetTick(); gLogNext = gLogT0;
          status[0] = 0;
          DrawPlot(); DrawMenu();
        }
        else { if (bRun) Stop(); ADC::Enable(true); CaptureOnce(); DrawAll(); }
        break;
      case KEY::F4: SaveCsv(); break;
      case KEY::Escape: return false;
      default: break;
    }
    return true;
  }

  // ------------------------------------------------------------ web page
  // the page of the OS WebUSB module (BIOS::WEB, app 4, system/web: ftime):
  // FT::Get(id) / Set(id, value) the items (0 mode, 1 source, 2 AC, 3 V/div
  // -1 auto, 4 span (rate), 5 step (capture or log), 6 method; read only:
  // 7 run, 8 points, 9 range now, 10 capture step, 11 span, 12 log step (the
  // float bits), 13 log age ms), FT::Run(on), FT::Clear() (log: clear,
  // capture: one capture), FT::Read(from, n): the points, floats in Hz
  int FloatBits(float f) { int i; memcpy(&i, &f, 4); return i; }
  int WebGet(int id)
  {
    switch (id)
    {
      case 0: return nMode;
      case 1: return nSource;
      case 2: return bAc;
      case 3: return nVdiv;
      case 4: return nRate;
      case 5: return nMode == ModeLog ? nLogStep : nStep;
      case 6: return nMeth;
      case 7: return bRun;
      case 8: return gCount;
      case 9: return gRange;
      case 10: return FloatBits(gStepT);
      case 11: return FloatBits(gSpanT);
      case 12: return FloatBits(LogStepT());
      case 13: return nMode == ModeLog && gCount ? (int)(SYS::GetTick() - gLogT0) : 0;
    }
    return -1;
  }
  int WebSet(int id, int v)
  {
    static const uint8_t item[7] = { ItMode, ItSource, ItCouple, ItVdiv, ItSpan, ItStep, ItMeth };
    if (id < 0 || id > 6) return -1;
    if (id == 0 || id == 2 || id == 6) v = v != 0;
    int save = nItem;
    nItem = item[id];
    // the page asked before it loses a log
    for (int i = 0; i < 32 && WebGet(id) != v; i++)
    {
      int old = WebGet(id);
      gSaved = true;
      Change(v > old ? 1 : -1);
      if (WebGet(id) == old) break;     // not possible now
    }
    nItem = save;
    DrawMenu();
    return WebGet(id);
  }
  int WebRun(int on)
  {
    if (on && !bRun) Start();
    if (!on && bRun) Stop();
    return bRun;
  }
  int WebClear()
  {
    if (nMode == ModeLog)
    {
      LogClear(); gLogT0 = SYS::GetTick(); gLogNext = gLogT0;
      DrawPlot();
    }
    else { if (bRun) Stop(); ADC::Enable(true); CaptureOnce(); DrawAll(); }
    return 0;
  }
  int s_from, s_byte;
  int WebRead(int from, int n)
  {
    if (from < 0) from = 0;
    if (from > gCount) from = gCount;
    if (n > gCount - from) n = gCount - from;
    if (n < 0) n = 0;
    WEB::Print("{bulk:%d,bps:24}", n * 4);
    s_from = from; s_byte = 0;
    return WEB::Bulk(n * 4, [](uint8_t* buf, int bytes)
    {
      for (int i = 0; i < bytes; i++)
      {
        buf[i] = ((uint8_t*)&gVal[s_from])[s_byte];
        if (++s_byte == 4) { s_byte = 0; s_from++; }
      }
    }) ? 0 : -1;
  }
  const WEB::TProc arrWeb[] = {
    { "FT::Get", (uintptr_t)WebGet }, { "FT::Set", (uintptr_t)WebSet },
    { "FT::Run", (uintptr_t)WebRun }, { "FT::Clear", (uintptr_t)WebClear },
    { "FT::Read", (uintptr_t)WebRead },
  };
}

#ifdef _ARM
__attribute__((__section__(".entry")))
#endif
int _main(void)
{
  LCD::Clear(clrBack);
  DrawAll();
  WEB::Start(4, arrWeb, sizeof(arrWeb) / sizeof(arrWeb[0]));
  while (true)
  {
    WEB::Poll();
    KEY::EKey key = gPendingKey != KEY::None ? gPendingKey : KEY::GetKey();
    gPendingKey = KEY::None;
    if (key != KEY::None && !OnKey(key))
      break;
    if (!bRun)
      continue;
    if (nMode == ModeLog)
      LogStep();
    else
    {
      CaptureOnce();
      if (gPendingKey == KEY::None)
        DrawPlot();
    }
  }
  WEB::Stop();
  return 0;
}

void _HandleAssertion(const char* file, int line, const char* cond)
{
  BIOS::DBG::Print("Assertion failed in ");
  BIOS::DBG::Print(file);
  BIOS::DBG::Print(" [%d]: %s\n", line, cond);
  while (1);
}
