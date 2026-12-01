#pragma once
// Frequency over time: edges of a captured signal, the frequency in windows
// of a step, the mean frequency, a scale of the axis. No hardware access
// (host test in ../test).

#include <stdint.h>

namespace Ft
{
  inline float Abs(float x) { return x < 0 ? -x : x; }

  // ------------------------------------------------------------ edges
  // the rising edges of x[0..n): analog (0..255) with the threshold in the
  // middle of min..max and a hysteresis of 1/8 of it (at least 3 steps), the
  // time of an edge interpolated between the samples around the threshold;
  // digital (0 / 255) at the middle between the samples. Times in samples
  // (from x[0]). Returns the number of edges (at most maxEdges); pp: the
  // peak to peak (0..255) of the samples
  inline int Edges(const uint8_t* x, int n, bool digital, float* edges, int maxEdges, int& pp)
  {
    int mn = 255, mx = 0;
    for (int i = 0; i < n; i++)
    {
      if (x[i] < mn) mn = x[i];
      if (x[i] > mx) mx = x[i];
    }
    pp = mx - mn;
    if (n < 2 || pp < (digital ? 1 : 6))
      return 0;
    float mid = (mn + mx) * 0.5f;
    int hyst = digital ? 0 : (pp / 8 > 3 ? pp / 8 : 3);
    int lo = (int)mid - hyst, hi = (int)mid + hyst;
    // the state: low after a sample <= lo, high after one >= hi
    int state = x[0] >= mid ? 1 : 0;
    int lastBelow = x[0] < mid ? 0 : -1;    // the last sample below the middle
    int count = 0;
    for (int i = 1; i < n; i++)
    {
      int v = x[i];
      if (v < mid) lastBelow = i;
      if (state == 0 && (digital ? v > mid : v >= hi))
      {
        state = 1;
        if (lastBelow < 0) continue;
        // the crossing of the middle: between lastBelow and the sample after
        // it (the first one at or above the middle)
        int a = lastBelow, b = lastBelow + 1;
        float t;
        if (digital)
          t = a + 0.5f;
        else
        {
          float va = x[a], vb = x[b];
          t = vb > va ? a + (mid - va) / (vb - va) : a + 0.5f;
        }
        if (count < maxEdges)
          edges[count++] = t;
        else
          break;
      } else
      if (state == 1 && (digital ? v < mid : v <= lo))
        state = 0;
    }
    return count;
  }

  // the mean frequency over all edges in cycles per sample; 0: < 2 edges
  inline float Mean(const float* e, int count)
  {
    if (count < 2 || e[count - 1] <= e[0])
      return 0;
    return (count - 1) / (e[count - 1] - e[0]);
  }

  // ------------------------------------------------------------ windows
  // the frequency (cycles per sample) in windows of 'step' samples from
  // 'start' (the first window starts there) up to n samples: with two or
  // more edges in the window the whole periods between the first and the
  // last one, with fewer the period around the middle of the window (the
  // edges before and after it). out[k] = 0: no period there. Returns the
  // number of windows (at most maxOut)
  inline int Windows(const float* e, int count, float start, int n, float step, float* out, int maxOut)
  {
    if (step <= 0)
      return 0;
    int k = 0;
    int j = 0;              // the first edge of the window
    for (float t = start; t + step <= n + 1e-3f && k < maxOut; t += step, k++)
    {
      float t2 = t + step;
      while (j < count && e[j] < t) j++;
      int j2 = j;
      while (j2 < count && e[j2] < t2) j2++;
      int m = j2 - j;       // edges in [t, t2)
      if (m >= 2)
      {
        out[k] = (m - 1) / (e[j2 - 1] - e[j]);
        continue;
      }
      // the period around the middle of the window
      float c = t + step * 0.5f;
      int p = j;
      while (p > 0 && e[p - 1] > c) p--;
      while (p < count && e[p] <= c) p++;
      // e[p - 1] <= c < e[p]
      out[k] = p >= 1 && p < count && e[p] > e[p - 1] ? 1.0f / (e[p] - e[p - 1]) : 0;
    }
    return k;
  }

  // ------------------------------------------------------------ scale
  // an axis of 'div' divisions over mn..mx: step 1, 2 or 5 * 10^k, the
  // values in the middle; returns the step, bottom = the value of the
  // lowest line
  inline float Scale(float mn, float mx, int div, float& bottom)
  {
    if (mx < mn) { float t = mn; mn = mx; mx = t; }
    float span = mx - mn;
    float ref = Abs(mx) > Abs(mn) ? Abs(mx) : Abs(mn);
    // a flat curve: a span of 1e-4 of the value (or 1)
    if (span < ref * 1e-5f || span <= 0)
      span = ref > 0 ? ref * 1e-4f : 1.0f;
    float raw = span * 1.15f / div;
    float p = 1;
    while (p * 10 <= raw) p *= 10;
    while (p > raw) p /= 10;
    float step = p;
    if (step < raw) step = 2 * p;
    if (step < raw) step = 5 * p;
    if (step < raw) step = 10 * p;
    // the bottom line: a multiple of the step under the middle - div/2
    for (int tries = 0; tries < 4; tries++)
    {
      float mid = (mn + mx) * 0.5f;
      float b = mid - step * div * 0.5f;
      long q = (long)(b / step);
      if (q * step > b) q--;
      bottom = q * step;
      // the steps are long: a float of 1e7 Hz and 1 Hz steps still fits
      if (bottom <= mn && bottom + step * div >= mx)
        return step;
      // the rounding moved it: one line higher or the next step
      if (bottom + step <= mn && bottom + step * (div + 1) >= mx) { bottom += step; return step; }
      step = step == p ? 2 * p : step == 2 * p ? 5 * p : 10 * p;
      if (step == 10 * p) p *= 10;
    }
    return step;
  }
}
