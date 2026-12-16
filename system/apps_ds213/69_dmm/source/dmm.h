#pragma once
// Multimeter: the numbers of one capture (whole periods, the mean, the RMS,
// the extremes, the frequency and the duty), the choice of the sample rate,
// the text of a value and the log of the readings. No hardware access (host
// test in ../test).

#include <stdint.h>
#include <string.h>
#include "../../68_ftime/source/ftime.h"

namespace Dmm
{
  inline float Abs(float x) { return x < 0 ? -x : x; }

  inline float Sqrt(float v)
  {
    if (v <= 0) return 0;
    float r = v > 1 ? v : 1;
    for (int i = 0; i < 40; i++)
    {
      float n = 0.5f * (r + v / r);
      if (Abs(n - r) <= r * 1e-7f) return n;
      r = n;
    }
    return r;
  }

  // ------------------------------------------------------------ functions
  enum { FDc, FAc, FTrms, FVpp, FFreq, FPeriod, FDuty, Functions };
  // voltage functions need an analog input (CH A, CH B)
  inline bool IsVolt(int f) { return f <= FVpp; }
  inline const char* Unit(int f) { return f == FFreq ? "Hz" : f == FPeriod ? "s" : f == FDuty ? "%" : "V"; }

  // ------------------------------------------------------------ one capture
  // x[0..n): samples (analog 0..255, digital 0 / 255). The mean and the RMS
  // are taken over the whole periods (from the first to the last rising
  // edge) when there are at least two edges, else over all samples; the
  // extremes over all samples.
  struct TRaw
  {
    int n;                 // samples used for the mean / RMS
    float mean;            // in ADC steps
    float dev;             // RMS of the deviation from the mean (AC), steps
    int mn, mx;            // extremes, steps
    int edges;             // rising edges
    float spc;             // samples per period (0: none)
    float duty;            // 0..1 of the period above the middle (-1: none)
  };

  inline TRaw Analyze(const uint8_t* x, int n, bool digital, float* edge, int maxEdges)
  {
    TRaw r;
    int pp;
    r.edges = Ft::Edges(x, n, digital, edge, maxEdges, pp);
    r.mn = 255; r.mx = 0;
    for (int i = 0; i < n; i++)
    {
      if (x[i] < r.mn) r.mn = x[i];
      if (x[i] > r.mx) r.mx = x[i];
    }
    int i0 = 0, i1 = n;
    r.spc = 0;
    r.duty = -1;
    if (r.edges >= 2)
    {
      float e0 = edge[0], e1 = edge[r.edges - 1];
      r.spc = (e1 - e0) / (r.edges - 1);
      i0 = (int)e0 + 1;              // the first sample after the edge
      i1 = (int)e1 + 1;              // up to the sample after the last edge
      if (i1 > n) i1 = n;
      if (i1 - i0 < 2) { i0 = 0; i1 = n; }
    }
    // the sums relative to the middle: the float stays exact over 4096 samples
    float mid = (r.mn + r.mx) * 0.5f;
    float s = 0, s2 = 0;
    int above = 0;
    for (int i = i0; i < i1; i++)
    {
      float d = x[i] - mid;
      s += d;
      s2 += d * d;
      if (x[i] > mid) above++;
    }
    r.n = i1 - i0;
    float m = s / r.n;
    r.mean = mid + m;
    float var = s2 / r.n - m * m;
    r.dev = Sqrt(var > 0 ? var : 0);
    if (r.edges >= 2)
      r.duty = (float)above / r.n;
    return r;
  }

  // ------------------------------------------------------------ the reading
  // the values of one measurement (volts after the calibration and the
  // probe; f in Hz, duty 0..100 %): valid flags per function
  struct TMeas
  {
    float v[Functions];
    float vmin, vmax;
    bool ok[Functions];
    bool over;             // clipped at the highest range: OL
    int fdig;              // the digits of the frequency and the period (3..6)
    int vres;              // the resolution of the volts: 10^vres (VoltRes)
  };

  // the digits that the edges resolve: the time of an edge is known to
  // about 1/20 of a sample (analog, interpolated) or half a sample
  // (digital); over 'span' samples of whole periods
  inline int FreqDigits(float span, bool analog)
  {
    if (span <= 0) return 3;
    float rel = (analog ? 0.05f : 0.5f) / span;
    int d = 1;
    for (float r = 1; r > rel * 10 && d < 6; r /= 10) d++;
    return d < 3 ? 3 : d;
  }

  // volts = a + b * steps (the calibration line of the range and position
  // and the probe factor); fs: the sample rate
  inline TMeas Reading(const TRaw& r, bool analog, float a, float b, float fs, bool clip)
  {
    TMeas m;
    for (int i = 0; i < Functions; i++) { m.v[i] = 0; m.ok[i] = false; }
    m.vmin = m.vmax = 0;
    m.over = analog && clip;
    m.fdig = 3;
    m.vres = -3;
    if (analog)
    {
      float dc = a + b * r.mean, ac = Abs(b) * r.dev;
      m.v[FDc] = dc;
      m.v[FAc] = ac;
      m.v[FTrms] = Sqrt(dc * dc + ac * ac);
      m.vmin = a + b * r.mn;
      m.vmax = a + b * r.mx;
      if (m.vmin > m.vmax) { float t = m.vmin; m.vmin = m.vmax; m.vmax = t; }
      m.v[FVpp] = m.vmax - m.vmin;
      for (int i = FDc; i <= FVpp; i++) m.ok[i] = !m.over;
    }
    if (r.edges >= 3 && r.spc > 0)
    {
      m.v[FFreq] = fs / r.spc;
      m.v[FPeriod] = r.spc / fs;
      m.ok[FFreq] = m.ok[FPeriod] = true;
      m.fdig = FreqDigits(r.spc * (r.edges - 1), analog);
      if (r.duty >= 0) { m.v[FDuty] = r.duty * 100; m.ok[FDuty] = true; }
    }
    return m;
  }

  // ------------------------------------------------------------ sample rate
  // the rates of the time bases: 72 MHz / RateDiv (index 0: 72 MS/s)
  enum { SearchEnd = 13, DcRate = 12 };    // 6 kS/s (0.68 s), 15 kS/s (0.27 s)

  // the slowest rate with at least 16 samples per period, at most 64 when
  // possible; the capture not longer than DcRate (0.27 s, 5 periods and
  // more from 20 Hz), lower frequencies SearchEnd; f in Hz
  inline int RateFor(float f, const uint32_t* div, int rates)
  {
    int best = 0, last = f >= 20 ? DcRate : SearchEnd;
    for (int i = 0; i < rates && i <= last; i++)
    {
      float spc = 72e6f / div[i] / f;
      if (spc >= 16) best = i;
      if (spc <= 64) break;
    }
    return best;
  }

  // ------------------------------------------------------------ text
  inline char* PutU(char* p, uint32_t n)
  {
    char t[12]; int i = 0;
    do { t[i++] = '0' + n % 10; n /= 10; } while (n);
    while (i) *p++ = t[--i];
    *p = 0;
    return p;
  }

  // v with an SI prefix (u .. M) and 'digits' significant digits; the
  // prefix of a fixed 'e' (-1: the best one; 0 n, 1 u, 2 m, 3 none, 4 k, 5 M)
  inline char* PutSI(char* p, float v, const char* unit, int digits, int e = -1)
  {
    static const char* const pre[] = { "n", "u", "m", "", "k", "M", "G" };
    if (v < 0) { *p++ = '-'; v = -v; }
    if (e < 0)
    {
      e = 3;
      if (v != 0)
      {
        // the value rounded to its digits stays below 1000
        while (v >= 999.5f && e < 6) { v /= 1000; e++; }
        while (v < 0.9995f && e > 0) { v *= 1000; e--; }
      }
    } else
    {
      for (int i = 3; i < e; i++) v /= 1000;
      for (int i = e; i < 3; i++) v *= 1000;
    }
    int intDigits = v >= 99.95f ? 3 : v >= 9.995f ? 2 : 1;
    if (v >= 999.5f) intDigits = v >= 99999.5f ? 6 : v >= 9999.5f ? 5 : 4;
    int dec = digits - intDigits;
    if (dec < 0) dec = 0;
    if (dec > 6) dec = 6;
    uint32_t scale = 1;
    for (int i = 0; i < dec; i++) scale *= 10;
    uint32_t n = (uint32_t)(v * scale + 0.5f);
    p = PutU(p, n / scale);
    if (dec)
    {
      *p++ = '.';
      uint32_t f = n % scale;
      for (uint32_t d = scale / 10; d; d /= 10) { *p++ = '0' + f / d; f %= d; }
      *p = 0;
    }
    strcpy(p, pre[e]); p += strlen(p);
    strcpy(p, unit); p += strlen(p);
    return p;
  }

  // the labels of an axis from 'bottom' in steps of 'div': one prefix for all
  // (of the largest value), the decimals that show the step; e and dec out
  inline void AxisPlan(float bottom, float top, float div, int& e, int& dec)
  {
    float big = Abs(top) > Abs(bottom) ? Abs(top) : Abs(bottom);
    e = 3;
    float scale = 1;
    while (big / scale >= 999.5f && e < 6) { scale *= 1000; e++; }
    while (big / scale < 0.9995f && big > 0 && e > 0) { scale /= 1000; e--; }
    dec = 0;
    for (float r = div / scale; r < 0.9999f && dec < 5; r *= 10) dec++;
  }

  // v with the prefix e and dec decimals (a label of an axis)
  inline char* PutFix(char* p, float v, int e, int dec, const char* unit)
  {
    static const char* const pre[] = { "n", "u", "m", "", "k", "M", "G" };
    for (int i = 3; i < e; i++) v /= 1000;
    for (int i = e; i < 3; i++) v *= 1000;
    if (v < 0) { *p++ = '-'; v = -v; }
    uint32_t m = 1;
    for (int i = 0; i < dec; i++) m *= 10;
    uint32_t n = (uint32_t)(v * m + 0.5f);
    p = PutU(p, n / m);
    if (dec)
    {
      *p++ = '.';
      uint32_t f = n % m;
      for (uint32_t d = m / 10; d; d /= 10) { *p++ = '0' + f / d; f %= d; }
      *p = 0;
    }
    strcpy(p, pre[e]); p += strlen(p);
    strcpy(p, unit);
    return p + strlen(p);
  }

  // the resolution of the volts of a range, as a meter: 4 digits of the
  // full scale (5 divisions of V/div); its exponent (-4: 0.1 mV)
  inline int VoltRes(float vdiv)
  {
    float fs = 5 * vdiv;
    int e = 0;                       // floor(log10(fs))
    float d = 1;
    while (fs >= d * 10 && e < 6) { d *= 10; e++; }
    while (fs < d * 0.9999f && e > -6) { d /= 10; e--; }
    return e - 3;
  }

  // volts with the resolution 10^res: mV below 1 mV steps, else V
  inline char* PutVolt(char* p, float v, int res)
  {
    static const char* const unit[2] = { "mV", "V" };
    int m = res < -3 ? 0 : 1;
    if (!m) { v *= 1000; res += 3; }
    int dec = res < 0 ? -res : 0;
    float step = 1;
    for (int i = 0; i < dec; i++) step /= 10;
    // rounded to the resolution (no -0.000)
    float q = v / step;
    int32_t n = (int32_t)(q < 0 ? q - 0.5f : q + 0.5f);
    for (int i = res; i > 0; i--) n = n / 10 * 10;   // above 1 V steps: zeros
    if (n < 0) { *p++ = '-'; n = -n; }
    uint32_t sc = 1;
    for (int i = 0; i < dec; i++) sc *= 10;
    p = PutU(p, (uint32_t)n / sc);
    if (dec)
    {
      *p++ = '.';
      uint32_t f = (uint32_t)n % sc;
      for (uint32_t d = sc / 10; d; d /= 10) { *p++ = '0' + f / d; f %= d; }
    }
    strcpy(p, unit[m]);
    return p + strlen(p);
  }

  // the digits of a function: volts 4, frequency and period 6, duty 3
  inline int Digits(int f) { return f == FFreq || f == FPeriod ? 6 : f == FDuty ? 3 : 4; }

  // a reading for the display: the number (with its sign and point) and the
  // unit with its prefix apart (the big digits and the unit beside them)
  inline void Split(float v, int f, char* num, char* unit, int digits = 0)
  {
    char s[24];
    if (f == FDuty)
    {
      PutSI(s, v, "", 3, 3);
      strcpy(num, s);
      strcpy(unit, "%");
      return;
    }
    PutSI(s, v, "", digits > 0 ? digits : Digits(f));
    // the prefix is the last character when it is a letter
    int n = strlen(s);
    unit[0] = 0;
    if (n && ((s[n - 1] >= 'a' && s[n - 1] <= 'z') || (s[n - 1] >= 'A' && s[n - 1] <= 'Z')))
    {
      unit[0] = s[n - 1]; unit[1] = 0;
      s[n - 1] = 0;
    }
    strcpy(num, s);
    strcat(unit, Unit(f));
  }

  // ------------------------------------------------------------ the log
  // points every 'step' seconds from t0; full: the older half is dropped
  // (t0 moves on), so the log goes on as a chart recorder
  struct TLog
  {
    float* v;              // NaN: no reading (hold, overload)
    int max, count;
    float t0, step;
  };

  inline void LogClear(TLog& l, float step) { l.count = 0; l.t0 = 0; l.step = step; }

  inline void LogAdd(TLog& l, float v)
  {
    if (l.count >= l.max)
    {
      int half = l.max / 2;
      memmove(l.v, l.v + half, (l.max - half) * sizeof(float));
      l.count = l.max - half;
      l.t0 += half * l.step;
    }
    l.v[l.count++] = v;
  }

  inline bool IsNum(float v) { return v == v; }

  // min, max and mean of the points with a value; false: none
  inline bool LogStat(const TLog& l, int i0, int i1, float& mn, float& mx, float& mean)
  {
    // the sum relative to the first value: the float keeps the digits
    int n = 0;
    float s = 0, ref = 0;
    for (int i = i0 < 0 ? 0 : i0; i < i1 && i < l.count; i++)
    {
      float v = l.v[i];
      if (!IsNum(v)) continue;
      if (!n) { mn = mx = ref = v; }
      if (v < mn) mn = v;
      if (v > mx) mx = v;
      s += v - ref;
      n++;
    }
    if (n) mean = ref + s / n;
    return n > 0;
  }

  // ------------------------------------------------------------ statistics
  // min / max / mean of the readings since the last clear
  // (the sum relative to the first reading, compensated: the float keeps
  // the digits of a long run)
  struct TStat { float mn, mx, ref, sum, err; uint32_t n; };
  inline void StatClear(TStat& s) { s.mn = s.mx = s.ref = s.sum = s.err = 0; s.n = 0; }
  inline void StatAdd(TStat& s, float v)
  {
    if (!s.n) s.mn = s.mx = s.ref = v;
    if (v < s.mn) s.mn = v;
    if (v > s.mx) s.mx = v;
    float y = (v - s.ref) - s.err, t = s.sum + y;
    s.err = (t - s.sum) - y;
    s.sum = t;
    s.n++;
  }
  inline float StatMean(const TStat& s) { return s.n ? s.ref + s.sum / s.n : 0; }

  // ------------------------------------------------------------ CSV numbers
  // v as d.dddddde[-]x (7 significant digits)
  inline char* PutExp(char* p, float v)
  {
    if (v < 0) { *p++ = '-'; v = -v; }
    int e = 0;
    if (v != 0)
    {
      while (v >= 10) { v /= 10; e++; }
      while (v < 1) { v *= 10; e--; }
    }
    uint32_t m = (uint32_t)(v * 1e6f + 0.5f);
    if (m >= 10000000) { m /= 10; e++; }
    p = PutU(p, m / 1000000);
    *p++ = '.';
    for (uint32_t d = 100000, r = m % 1000000; d; d /= 10) { *p++ = '0' + r / d; r %= d; }
    *p++ = 'e';
    if (e < 0) { *p++ = '-'; e = -e; }
    return PutU(p, e);
  }
}
