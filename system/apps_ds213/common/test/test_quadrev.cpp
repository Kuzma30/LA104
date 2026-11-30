// host test of common/quadrev.h: g++ -std=c++17 test_quadrev.cpp && ./a.out
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <vector>
#include "../quadrev.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %d: %s\n", __LINE__, #c); fails++; } } while (0)

// a shaft of N lines (x4 steps 4N per revolution): the position in steps over
// the time, uneven, with pauses and a change of direction; sampled every
// sample: A, B, Z levels (Z high for one step at step 0 of the revolution)
struct TSim
{
  int lines = 1000, zWidth = 1;     // Z high for zWidth steps
  double duty = 0.5, phaseDeg = 90;
  std::vector<double> pos;          // position in lines (fractional) per sample
  void Levels(int i, int& a, int& b, int& z)
  {
    double p = pos[i];
    double fa = p - floor(p);
    a = fa < duty;
    double pb = p - phaseDeg / 360.0;
    double fb = pb - floor(pb);
    b = fb < duty;
    long step = (long)floor(p * 4);
    long inRev = ((step % (4L * lines)) + 4L * lines) % (4L * lines);
    z = inRev < zWidth;
  }
};

int main()
{
  srand(7);
  // ---- revolutions with missed Z: A / B counted by the pins of the FPGA
  // (exact), Z sampled so slowly that the one step wide Z is seen only
  // sometimes
  {
    TSim s;
    double p = 0.3;
    for (int i = 0; i < 400000; i++)
    {
      // 0.15 .. 0.3 lines per sample, a pause now and then, a reversal
      double v = 0.2 + 0.4 * (rand() % 100) / 100.0;       // 0.8 .. 2.4 steps per sample
      if (i % 50000 > 47000) v = 0;
      if (i > 300000 && i < 310000) v = -v;
      p += v;
      s.pos.push_back(p);
    }
    Quad::TRevTracker t; t.Reset();
    int a0, b0, z0;
    s.Levels(0, a0, b0, z0);
    static const uint8_t ph[4] = { 0, 3, 1, 2 };
    int ab = a0 << 1 | b0, z = z0;
    int64_t pos = 0;
    int seen = 0, real = 0;
    long lastRev = (long)floor(s.pos[0]);
    for (size_t i = 1; i < s.pos.size(); i++)
    {
      int a, b, zz;
      s.Levels((int)i, a, b, zz);
      (void)a; (void)b; (void)ab; (void)ph;
      pos = (int64_t)floor(s.pos[i] * 4) - (int64_t)floor(s.pos[0] * 4);   // the pin counters
      long rev = (long)floor(s.pos[i] / s.lines);
      if (rev != lastRev) { real++; lastRev = rev; }
      if (zz && !z) { t.Z(pos); seen++; }
      z = zz;
    }
    printf("revolutions %d, Z seen %d, missed %u, odd %u, rev %lld, confirmed %d\n",
           real, seen, t.missed, t.odd, (long long)t.rev, t.confirmed);
    CHECK(seen < real);
    CHECK(t.haveRev && t.rev == 4000);
    CHECK(t.confirmed);
    CHECK(t.odd == 0);
    int64_t in;
    CHECK(t.InRev(pos, in) && in >= 0 && in < 4000);
  }
  // ---- the first distance is two revolutions, then one
  {
    Quad::TRevTracker t; t.Reset();
    t.Z(10); t.Z(10 + 8000); t.Z(10 + 12000); t.Z(10 + 16001);
    CHECK(t.rev == 4000 || t.rev == 4001);
    CHECK(t.missed == 1);
    t.Z(10 + 16001 + 5);                // rocking at the index
    CHECK(t.missed == 1 && t.odd == 0);
    t.Z(10 + 16001 + 1234);             // noise on Z
    CHECK(t.odd == 1);
    t.Z(10 + 20001);                    // next real Z
    CHECK(t.rev >= 3999 && t.rev <= 4001 && t.odd == 1);
    t.Z(10 + 12001);                    // backwards two revolutions
    CHECK(t.PerRev() <= -3999 && t.PerRev() >= -4001 && t.missed == 2);
  }
  // ---- duty and phase with uneven speed and pauses
  for (int k = 0; k < 3; k++)
  {
    TSim s;
    s.duty = k == 2 ? 0.40 : 0.5;
    double expect = k == 1 ? -90 : 90;  // backwards: B leads A
    double p = 0;
    for (int i = 0; i < 200000; i++)
    {
      double v = 0.01 + 0.02 * (rand() % 100) / 100.0;
      if (i % 20000 > 17000) v = 0;     // pauses
      p += k == 1 ? -v : v;
      s.pos.push_back(p);
    }
    Quad::TQuadShape q; q.Reset();
    int a, b, z, la, lb;
    s.Levels(0, la, lb, z);
    for (size_t i = 1; i < s.pos.size(); i++)
    {
      s.Levels((int)i, a, b, z);
      if (a != la) q.Edge(0, (int64_t)i, a);
      if (b != lb) q.Edge(1, (int64_t)i, b);
      la = a; lb = b;
    }
    int dA, dB, ph;
    bool ok = q.Duty(0, dA) && q.Duty(1, dB) && q.Phase(ph);
    printf("duty %.1f %% / %.1f %%, phase %.1f deg (set %.0f %%, expected %.0f deg)\n", dA / 10.0, dB / 10.0, ph / 10.0, s.duty * 100, expect);
    CHECK(ok && q.Resolved());
    // backwards the second half of the period of B is first: 1 - duty
    CHECK(abs(dA - (int)(s.duty * 1000)) <= 30);
    CHECK(abs(dB - (int)(s.duty * 1000)) <= 30);
    CHECK(abs(ph - (int)(expect * 10)) <= 60);
  }
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
