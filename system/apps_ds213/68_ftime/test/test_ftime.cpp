// host test of ftime.h: g++ -O1 test_ftime.cpp && ./a.out
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include "../source/ftime.h"

static int fails = 0;
static void Check(bool ok, const char* what, double a, double b)
{
  if (!ok) { printf("FAIL %s: %g vs %g\n", what, a, b); fails++; }
}

int main()
{
  const int N = 3896;
  static uint8_t x[N];
  static float e[2048], out[4096];
  int pp;
  // sine 37.3 samples per period, amplitude 100, noise +-3
  srand(1);
  for (int i = 0; i < N; i++)
    x[i] = (uint8_t)(128 + 100 * sin(2 * M_PI * i / 37.3 + 0.3) + (rand() % 7 - 3));
  int n = Ft::Edges(x, N, false, e, 2048, pp);
  float f = Ft::Mean(e, n);
  Check(n >= 103 && n <= 105, "sine edges", n, 104);
  Check(fabs(f * 37.3 - 1) < 2e-4, "sine mean", f * 37.3, 1);
  // windows of 200 samples
  int k = Ft::Windows(e, n, 0, N, 200, out, 4096);
  Check(k == N / 200, "windows", k, N / 200);
  for (int i = 0; i < k; i++) Check(fabs(out[i] * 37.3 - 1) < 0.01, "window f", out[i] * 37.3, 1);
  // windows shorter than the period: the period around the middle
  k = Ft::Windows(e, n, 0, N, 5, out, 4096);
  int bad = 0;
  for (int i = 8; i < k - 8; i++) if (fabs(out[i] * 37.3 - 1) > 0.02) bad++;
  Check(bad == 0, "short windows", bad, 0);
  // chirp: the period from 20 to 80 samples linearly in frequency
  double ph = 0;
  for (int i = 0; i < N; i++)
  {
    double fi = 1.0 / 20 + (1.0 / 80 - 1.0 / 20) * i / N;
    ph += 2 * M_PI * fi;
    x[i] = (uint8_t)(128 + 90 * sin(ph));
  }
  n = Ft::Edges(x, N, false, e, 2048, pp);
  k = Ft::Windows(e, n, 0, N, 400, out, 4096);
  for (int i = 0; i < k; i++)
  {
    double c = (i + 0.5) * 400;
    double fi = 1.0 / 20 + (1.0 / 80 - 1.0 / 20) * c / N;
    Check(fabs(out[i] / fi - 1) < 0.03, "chirp", out[i] / fi, 1);
  }
  // digital: 10 high, 15 low
  for (int i = 0; i < N; i++) x[i] = (i % 25) < 10 ? 255 : 0;
  n = Ft::Edges(x, N, true, e, 2048, pp);
  f = Ft::Mean(e, n);
  Check(fabs(f * 25 - 1) < 1e-5, "digital", f * 25, 1);
  // flat: no edges
  for (int i = 0; i < N; i++) x[i] = 100 + (i & 1);
  n = Ft::Edges(x, N, false, e, 2048, pp);
  Check(n == 0, "flat", n, 0);
  // scale
  float b, s;
  s = Ft::Scale(9990, 10010, 8, b);
  Check(b <= 9990 && b + 8 * s >= 10010 && s <= 5, "scale 1", b, s);
  s = Ft::Scale(0.5f, 3.7f, 8, b);
  Check(b <= 0.5f && b + 8 * s >= 3.7f && s <= 0.5f, "scale 2", b, s);
  s = Ft::Scale(1e6f, 1e6f, 8, b);
  Check(b <= 1e6f && b + 8 * s >= 1e6f, "scale flat", b, s);
  s = Ft::Scale(12.0f, 480000.0f, 8, b);
  Check(b <= 12 && b + 8 * s >= 480000 && s <= 100000, "scale wide", b, s);
  printf(fails ? "%d failures\n" : "ok\n", fails);
  return fails != 0;
}
