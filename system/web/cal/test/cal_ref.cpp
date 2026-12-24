// The arithmetic of 65_minical/source/calib.h as JSON for test_cal.js:
//   g++ -std=c++17 cal_ref.cpp -o /tmp/cal_ref && /tmp/cal_ref > cal_ref.json
#include <stdio.h>
#include <stdlib.h>
#include "../../../apps_ds213/65_minical/source/calib.h"

static void Curve(const Cal::TCurve& c)
{
  printf("[%d,%d,%d,%d,%d,%d,%d]", c.qin[0], c.qin[1], c.qin[2], (int)c.qout[0], (int)c.qout[1], (int)c.qout[2], (int)c.k);
}
static uint32_t seed = 12345;
static int Rnd(int a, int b) { seed = seed * 1103515245u + 12345u; return a + (int)((seed >> 8) % (uint32_t)(b - a + 1)); }

int main()
{
  printf("{\"ops\":[\n");
  Cal::TData d;
  Cal::Default(d);
  const int N = 200;
  for (int i = 0; i < N; i++)
  {
    // points of a zero, a gain, the values at a position
    Cal::TCurve& c = d.c[i & 1][(i >> 1) & 7];
    int n = Rnd(1, 3);
    int16_t pos[3];
    int32_t mean[3];
    int p = Rnd(20, 90);
    for (int k = 0; k < n; k++, p += Rnd(16, 70)) { pos[k] = p; mean[k] = p * 2048 + Rnd(-20000, 20000); }
    printf("{\"pts\":[");
    for (int k = 0; k < n; k++) printf("%s[%d,%d]", k ? "," : "", pos[k], (int)mean[k]);
    Cal::SetZero(c, pos, mean, n);
    printf("],\"z\":"); Curve(c);
    int k = Rnd(900, 4200);
    Cal::SetGain(c, k);
    printf(",\"k\":%d,\"g\":", k); Curve(c);
    int at = Rnd(0, 255);
    printf(",\"at\":%d,\"q\":%d}%s\n", at, (int)Cal::Q(c, at), i < N - 1 ? "," : "");
  }
  printf("],\"dac\":[\n");
  for (int i = 0; i < 60; i++)
  {
    Cal::TDac t;
    t.code[0] = Rnd(0, 1500); t.code[1] = Rnd(1000, 4095);
    t.uv[0] = t.code[0] * 675 + Rnd(-60000, 60000); t.uv[1] = t.code[1] * 675 + Rnd(-60000, 60000);
    bool ok = Cal::Valid(t);
    if (ok) d.dac = t;
    int code = Rnd(0, 4095), uv = Rnd(-100000, 2900000);
    printf("[%d,%d,%d,%d,%d,%d,%d,%d,%d]%s\n", t.code[0], t.code[1], (int)t.uv[0], (int)t.uv[1], ok, code, ok ? (int)Cal::DacUv(t, code) : 0, uv, ok ? Cal::DacCode(t, uv) : 0, i < 59 ? "," : "");
  }
  printf("],\"auto\":[\n");
  for (int i = 0; i < 48; i++)
  {
    int r = i % 6, uv = (Cal::AutoUv(r, true, 0) - Cal::AutoUv(r, false, 0)) * 8, raw = (int)(uv / 1000.0 * 65536 * 2048 / Cal::RangeMv[r] / Rnd(1000, 4300));
    printf("[%d,%d,%d,%d,%d,%d]%s\n", r, uv, raw, (int)Cal::AutoK(r, uv, raw), (int)Cal::AutoUv(r, true, i % 8), Cal::AutoPos(i % 8), i < 47 ? "," : "");
  }
  uint8_t s[512];
  int len = Cal::Write(d, s);
  printf("],\"file\":\"");
  for (int i = 0; i < len; i++) printf("%02x", s[i]);
  printf("\"}\n");
}
