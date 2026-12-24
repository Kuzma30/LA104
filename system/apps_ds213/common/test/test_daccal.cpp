// g++ -std=c++17 test_daccal.cpp && ./a.out: common/daccal.h against the
// file written by MiniCal (65_minical/source/calib.h)
#include <stdio.h>
#include <stdlib.h>
#include "../daccal.h"
#include "../../65_minical/source/calib.h"

int fails = 0;
void ok(bool c, const char* s) { if (!c) { fails++; printf("FAIL %s\n", s); } }

int main()
{
  uint8_t sector[512];
  ok(DacCal::Mv(0) == 0 && DacCal::Mv(DacCal::Full) == 2750, "default");
  Cal::TData d;
  Cal::Default(d);
  const int pts[4][4] = {{0, 36000, 1476, 1000000}, {736, 500000, 2900, 1962000}, {3072, 2010000, 1024, 690000}, {0, 0, 4095, 2800000}};
  for (auto& p : pts)
  {
    d.dac.code[0] = p[0]; d.dac.uv[0] = p[1]; d.dac.code[1] = p[2]; d.dac.uv[1] = p[3];
    ok(Cal::Valid(d.dac), "points");
    Cal::Write(d, sector);
    ok(DacCal::Load(sector), "load");
    for (int code = 0; code <= 4095; code++)
    {
      int level = (code * 65536 + 2047) / 4095;
      ok(DacCal::ToCode(level) == code, "level -> code");
      ok(abs(DacCal::Mv(level) * 1000 - Cal::DacUv(d.dac, code)) <= 510, "voltage as MiniCal");
    }
    for (int mv = 0; mv <= 2700; mv++)
    {
      ok(abs(DacCal::CodeOf(mv) - Cal::DacCode(d.dac, mv * 1000)) <= 1, "code as MiniCal");
      ok(DacCal::ToCode(DacCal::LevelOf(mv)) == DacCal::CodeOf(mv), "level of a voltage");
    }
  }
  // 45 % of the user's device showed 1.01 V, the voltmeter 1.243 V
  d.dac.code[0] = 0; d.dac.uv[0] = 36000; d.dac.code[1] = 1476; d.dac.uv[1] = 1000000;
  Cal::Write(d, sector);
  DacCal::Load(sector);
  ok(DacCal::Mv(29491) == 1240 && DacCal::CodeOf(1000) == 1476, "device");
  sector[370] ^= 1;
  ok(!DacCal::Load(sector) && DacCal::Mv(29491) == 1240, "a wrong sum changes nothing");
  memset(sector, 0xff, sizeof(sector));
  ok(!DacCal::Load(sector), "no file");
  // AutoGain of MiniCal against a channel with a gain error, an offset, 8 bits
  d.dac.code[0] = 143; d.dac.uv[0] = 100000; d.dac.code[1] = 1476; d.dac.uv[1] = 1000000;
  for (int r = 0; r < Cal::AutoRanges; r++)
    for (int k = 2048; k <= 3000; k += 34)
      for (int zero = -4; zero <= 4; zero++)
      {
        int32_t uv = 0, raw = 0;
        bool clip = false;
        for (int i = 0; i < 2 * Cal::AutoSteps; i++)
        {
          int s = i >= Cal::AutoSteps ? 1 : -1;
          int code = Cal::DacCode(d.dac, Cal::AutoUv(r, s > 0, i % Cal::AutoSteps));
          int32_t v = Cal::DacUv(d.dac, code);
          int adc = (int)(zero + Cal::AutoPos(i % Cal::AutoSteps) + v / 1000.0 * 65536 / k / Cal::RangeMv[r] + 0.5);
          clip = clip || adc >= 254;
          uv += s * v;
          raw += s * adc * 2048;
        }
        ok(!clip, "AutoGain in the range of the ADC");
        ok(abs(Cal::AutoK(r, uv, raw) - k) <= k / 100, "AutoGain within 1 %");
      }
  ok(Cal::AutoK(4, 2380000 * 8, 2048) == 0, "no signal");
  printf(fails ? "%d failed\n" : "all ok\n", fails);
  return fails != 0;
}
