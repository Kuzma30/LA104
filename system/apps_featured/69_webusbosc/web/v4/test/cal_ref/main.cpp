// MINICAL.CFG reference for test_dsp.js: a sector written by calib.h of
// 65_minical (curves changed from the defaults, a DAC trailer) as hex, then
// Volts / Zero of some cases. Build from test/:
//   g++ -std=c++17 -I../../../../../apps_ds213/65_minical/source cal_ref/main.cpp -o /tmp/calref && /tmp/calref > cal_ref.txt
#include <stdio.h>
#include "calib.h"
int main()
{
  Cal::TData d;
  Cal::Default(d);
  int16_t pos[3] = {40, 128, 216};
  int32_t m1[3] = {60 * 2048 + 500, 140 * 2048 + 100, 221 * 2048 + 1900};
  Cal::SetZero(d.c[0][4], pos, m1, 3);
  Cal::SetGain(d.c[0][4], 2200);
  int32_t m2[1] = {100 * 2048 + 37};
  Cal::SetZero(d.c[1][2], pos + 1, m2, 1);
  Cal::SetGain(d.c[1][2], 1900);
  Cal::SetDacPoint(d.dac, 0, 300, 160000);
  Cal::SetDacPoint(d.dac, 1, 3800, 2650000);
  uint8_t s[512];
  int n = Cal::Write(d, s);
  for (int i = 0; i < 512; i++) printf("%02x", s[i]);
  printf("\n%d\n", n);
  const int cases[][4] = {{0, 4, 40, 100}, {0, 4, 128, 0}, {0, 4, 250, 255}, {1, 2, 128, 77}, {1, 2, 3, 200}, {0, 0, 128, 128}};
  for (auto& c : cases)
    printf("%d %d %d %d %.6f %.6f\n", c[0], c[1], c[2], c[3], Cal::Volts(d.c[c[0]][c[1]], c[2], c[1], c[3]), Cal::Zero(d.c[c[0]][c[1]], c[2]));
  printf("%d %d\n", Cal::DacUv(d.dac, 2048), Cal::DacCode(d.dac, 1000000));
}
