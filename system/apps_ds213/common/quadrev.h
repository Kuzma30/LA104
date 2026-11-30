#pragma once
// Quadrature encoder helpers shared by the oscilloscope (58_gabmini: FPGA
// counters and the sample buffer) and the logic analyzer (66_logic). No
// hardware access (host test: common/test/test_quadrev.cpp).
//
// TRevTracker: steps per revolution from the positions at the index Z.
//   Z is short (often one step of 1000 and more per revolution): at a slow
//   sampling it is missed now and then, the distance between two seen Z is
//   then 2, 3 .. revolutions. The rotation may be uneven, stop, or go back
//   over the index: only positions are used, never times.
//   - a distance of k revolutions (k >= 2, within a tolerance) counts k - 1
//     missed Z, the revolution is distance / k
//   - a distance shorter than MinRev steps is the shaft standing or rocking
//     at the index (the same revolution)
//   - when a shorter distance n comes and the known one is a multiple of it,
//     the known one was already several revolutions: n is taken
//   - other distances are odd Z (noise on Z): counted and ignored; two odd Z
//     a whole number of revolutions apart: the earlier Z was the odd one,
//     the counting goes on from them
//   - the revolution is confirmed after two equal distances, it stays then
//   - the position in the revolution is the position since the last Z modulo
//     the revolution (right also after a missed Z)
//
// TQuadShape: duty of A and B and the phase of B against A, from the times of
//   their edges (samples). Every value is taken per period (from a rising
//   edge to the next one) and the median of the periods is reported, so a
//   pause, a slower or faster part or a change of direction spoils only some
//   periods, not the result. Good encoder: duty about 50 %, phase 90 deg
//   (forward, A leads B) or -90 deg.

#include <stdint.h>
#include <string.h>

namespace Quad
{
  enum { MinRev = 8 };

  // tolerance of a revolution of n steps: the index edge moves by a few steps
  // with the sampling and the width of Z
  inline int64_t RevTol(int64_t n) { int64_t t = n / 64; return t < 3 ? 3 : t; }

  struct TRevTracker
  {
    bool haveZ, haveRev, confirmed;
    int64_t lastZ;              // position at the last Z
    int64_t rev;                // steps of a revolution (> 0)
    int8_t dir;                 // sign of the last revolution
    uint32_t missed, odd;       // Z not seen (corrected), Z out of step
    bool haveOdd;
    int64_t lastOdd;            // position of the last odd Z

    void Reset() { haveZ = haveRev = confirmed = haveOdd = false; lastZ = rev = lastOdd = 0; dir = 1; missed = odd = 0; }

    // a whole number (>= 1) of revolutions
    bool Whole(int64_t a, int64_t& k) const
    {
      k = (a + rev / 2) / rev;
      return k >= 1 && Abs(a - k * rev) <= RevTol(rev) * k;
    }

    // a Z at the position pos (nNew: Z counted since the previous call, the
    // FPGA may see more between two readings; 1 otherwise)
    void Z(int64_t pos, uint32_t nNew = 1)
    {
      if (!haveZ) { haveZ = true; lastZ = pos; return; }
      int64_t d = pos - lastZ;
      int64_t a = d < 0 ? -d : d;
      if (a < MinRev) { lastZ = pos; return; }      // standing / rocking at the index
      if (!haveRev)
      {
        // the first distance; several Z between the readings: their mean
        rev = nNew > 1 ? (a + nNew / 2) / nNew : a;
        haveRev = true;
        dir = d < 0 ? -1 : 1;
        lastZ = pos;
        return;
      }
      int64_t k;
      if (Whole(a, k))
      {
        // k revolutions: k - 1 Z were not seen
        // the revolution of the encoder does not change: once two distances
        // agree it stays (the index edge moves by some steps)
        int64_t n = (a + k / 2) / k;
        bool same = Abs(n - rev) <= RevTol(rev);
        if (!confirmed) rev = n;
        confirmed = confirmed || same;
        if ((uint32_t)k > nNew) missed += (uint32_t)k - nNew;
        dir = d < 0 ? -1 : 1;
        haveOdd = false;
      }
      else if (a < rev && a >= MinRev)
      {
        int64_t m = (rev + a / 2) / a;
        if (m >= 2 && Abs(rev - m * a) <= RevTol(a) * m)
        {
          // the known revolution was m of them: the earlier counts were
          // several revolutions with Z missed
          missed += (uint32_t)(m - 1);
          rev = a;
          confirmed = false;
          dir = d < 0 ? -1 : 1;
          haveOdd = false;
        }
        else { OddZ(pos); return; }
      }
      else { OddZ(pos); return; }
      lastZ = pos;
    }

    void OddZ(int64_t pos)
    {
      odd++;
      int64_t k, a = pos - lastOdd;
      if (haveOdd && Whole(a < 0 ? -a : a, k)) { lastZ = pos; haveOdd = false; return; }
      lastOdd = pos;
      haveOdd = true;
    }

    // signed steps of a revolution (the direction of the last one)
    int64_t PerRev() const { return dir * rev; }

    // position in the revolution, 0 .. rev - 1 forward (also after missed Z)
    bool InRev(int64_t pos, int64_t& in) const
    {
      if (!haveZ) return false;
      in = pos - lastZ;
      if (haveRev && rev > 0) { in %= rev; if (in < 0) in += rev; }
      return true;
    }

    static int64_t Abs(int64_t v) { return v < 0 ? -v : v; }
  };

  // ---------------------------------------------------------------- shape
  enum { MaxPeriods = 64 };

  struct TMedian
  {
    int16_t v[MaxPeriods];
    uint8_t n;
    void Add(int x) { if (n < MaxPeriods) v[n++] = (int16_t)x; }
    // median, false when there are less than 3 values
    bool Get(int& m)
    {
      if (n < 3) return false;
      for (int i = 1; i < n; i++)
      {
        int16_t x = v[i];
        int j = i - 1;
        while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; }
        v[j + 1] = x;
      }
      m = v[n / 2];
      return true;
    }
  };

  struct TQuadShape
  {
    // per input: the last rising edge, the falling edge after it
    int64_t rise[2], fall[2];
    bool haveRise[2], haveFall[2];
    int64_t bRise;              // the last rising edge of B
    bool haveBRise;
    TMedian duty[2], phase, period;

    void Reset() { memset(this, 0, sizeof(*this)); }

    // an edge of A (ch 0) or B (ch 1) at the sample t, level after it
    void Edge(int ch, int64_t t, int level)
    {
      if (!level) { if (haveRise[ch]) { fall[ch] = t; haveFall[ch] = true; } return; }
      if (haveRise[ch])
      {
        int64_t per = t - rise[ch];
        if (per > 0)
        {
          if (ch == 0) period.Add(per > 32767 ? 32767 : (int)per);
          if (haveFall[ch] && fall[ch] > rise[ch])
            duty[ch].Add((int)((fall[ch] - rise[ch]) * 1000 / per));
          // B rose inside this period of A: the phase of B in it
          if (ch == 0 && haveBRise && bRise >= rise[0] && bRise < t)
            phase.Add((int)((bRise - rise[0]) * 3600 / per));
        }
      }
      rise[ch] = t;
      haveRise[ch] = true;
      haveFall[ch] = false;
      if (ch == 1) { bRise = t; haveBRise = true; }
    }

    // duty in 0.1 %, false: less than 3 periods
    bool Duty(int ch, int& permille) { return duty[ch].Get(permille); }
    // phase of B against A in 0.1 deg, -1800 .. 1799 (90 deg: A leads B)
    bool Phase(int& tenths)
    {
      if (!phase.Get(tenths)) return false;
      if (tenths >= 1800) tenths -= 3600;
      return true;
    }
    // at least 8 samples in the median period of A: the values are meaningful
    bool Resolved() { int m; return period.Get(m) && m >= 8; }
  };
}
