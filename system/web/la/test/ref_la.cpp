// g++ -O2 -o /tmp/ref_la ref_la.cpp && /tmp/ref_la > ref_la.txt (in web/la/test)
// Reference values of the C++ code of the device for the page tests
// (web/test/test_la.js): the thresholds of A / B (66_logic Analog with the
// default calibration of 65_minical calib.h), the square plan (66_logic
// gen.h SquarePlan) and the decoding of run length words (la.h).
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../../../apps_ds213/65_minical/source/calib.h"
#include "../../../apps_ds213/66_logic/source/la.h"

static int RangeFor(int32_t mv) { int32_t a = mv < 0 ? -mv : mv; return a <= 6000 ? 4 : a <= 13000 ? 5 : 6; }

int main()
{
  Cal::TData cal;
  Cal::Default(cal);
  const int mvs[] = { 0, 500, 1400, 1650, 2500, 3300, 5000, -2000, 8000, 12000 };
  for (int mv : mvs)
    for (int ch = 0; ch < 2; ch++)
    {
      int range = RangeFor(mv);
      const Cal::TCurve& c = cal.c[ch][range];
      int pos = 0; float best = 1e9f;
      for (int p = 0; p < 256; p++) { float d = Cal::Zero(c, p) - 24.0f; if (d < 0) d = -d; if (d < best) { best = d; pos = p; } }
      float perVolt = 65536.0f / (c.k * (Cal::RangeMv[range] / 1000.0f));
      float raw = Cal::Zero(c, pos) + mv / 1000.0f * perVolt;
      int thr = (int)(raw + 0.5f); if (thr < 9) thr = 9; if (thr > 246) thr = 246;
      int hys = (int)(0.1f * perVolt + 0.5f); if (hys < 2) hys = 2; if (hys > 8) hys = 8;
      printf("analog %d %d %d %d %d %d\n", ch, mv, range, pos, thr, hys);
    }
  const uint32_t fs[] = { 1, 50, 1000, 12345, 100000, 1000000, 7000000, 18000000 };
  for (uint32_t f : fs)
  {
    const uint32_t Clock = 72000000;
    uint32_t total = (Clock + f / 2) / f;
    uint32_t psc = (total - 1) / 65536 + 1;
    uint32_t arr = (total + psc / 2) / psc;
    if (arr < 4) arr = 4;
    printf("square %u %u %u\n", f, psc, arr);
  }
  // words: a pseudo random sequence
  uint32_t words[600], ev[600], end, trig;
  uint32_t x = 12345;
  for (int i = 0; i < 600; i++) { x = x * 1103515245u + 12345u; words[i] = ((x >> 8) & 0x3ffff); if (i % 7 == 0) words[i] = (words[i] & 0x3c000) | 16383; }
  int n = La::Decode(words, 600, 150, ev, end, trig);
  printf("decode %d %u %u", n, end, trig);
  for (int i = 0; i < n; i += 37) printf(" %u", ev[i]);
  printf("\n");
  return 0;
}
