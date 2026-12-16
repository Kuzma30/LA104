// g++ -O2 -o /tmp/test_dmm test/test_dmm.cpp && /tmp/test_dmm
// The numbers of the multimeter (source/dmm.h) on synthetic captures.
#include <stdio.h>
#include <math.h>
#include "../source/dmm.h"
static const uint32_t kDiv[] = { 1, 2, 3, 5, 12, 24, 48, 120, 240, 480, 1200, 2400, 4800, 12000, 24000, 48000, 120000, 240000, 480000, 1200000, 2400000 };
static const uint32_t* Fra_RateDiv() { return kDiv; }

static int fails = 0;
static void ok(bool c, const char* m) { printf("%s %s\n", c ? "ok  " : "FAIL", m); if (!c) fails++; }
static bool near(double a, double b, double tol) { return fabs(a - b) <= tol; }

static uint8_t x[4096];
static float edge[2048];

static void sine(double dc, double amp, double spc, double ph, int n)
{
  for (int i = 0; i < n; i++)
  {
    double v = dc + amp * sin(2 * M_PI * i / spc + ph) + 0.3 * sin(i * 0.7);  // a little noise
    int q = (int)lround(v);
    x[i] = q < 0 ? 0 : q > 255 ? 255 : q;
  }
}

int main()
{
  char s[40], u[8];
  // a sine of 40 steps around 140 steps, 37.3 samples per period
  sine(140, 40, 37.3, 0.4, 3896);
  Dmm::TRaw r = Dmm::Analyze(x, 3896, false, edge, 2048);
  ok(r.edges > 100 && near(r.spc, 37.3, 0.02), "sine: period");
  ok(near(r.mean, 140, 0.15), "sine: mean of whole periods");
  ok(near(r.dev, 40 / sqrt(2.0), 0.3), "sine: RMS of the AC part");
  ok(r.mn >= 99 && r.mn <= 101 && r.mx >= 179 && r.mx <= 181, "sine: extremes");
  // volts: 20 mV per step, 0 V at step 128
  float b = 0.02f, a = -128 * b;
  Dmm::TMeas m = Dmm::Reading(r, true, a, b, 1e6f, false);
  ok(near(m.v[Dmm::FDc], 0.24, 0.004), "reading: DC");
  ok(near(m.v[Dmm::FAc], 0.5657, 0.007), "reading: AC RMS");
  ok(near(m.v[Dmm::FTrms], sqrt(0.24 * 0.24 + 0.5657 * 0.5657), 0.008), "reading: true RMS");
  ok(near(m.v[Dmm::FVpp], 1.6, 0.05), "reading: Vpp");
  ok(near(m.v[Dmm::FFreq], 1e6 / 37.3, 30), "reading: frequency");
  ok(near(m.v[Dmm::FDuty], 50, 2), "reading: duty of a sine 50 %");
  // a square wave 25 % duty, digital
  for (int i = 0; i < 3896; i++) x[i] = fmod(i, 100.0) < 25 ? 255 : 0;
  r = Dmm::Analyze(x, 3896, true, edge, 2048);
  m = Dmm::Reading(r, false, 0, 1, 72e6f, false);
  ok(near(r.spc, 100, 0.01) && near(m.v[Dmm::FFreq], 720e3, 1), "digital: 720 kHz");
  ok(near(m.v[Dmm::FDuty], 25, 0.2), "digital: duty 25 %");
  ok(!m.ok[Dmm::FDc], "digital: no volts");
  // DC with noise: no edges, the mean of all
  for (int i = 0; i < 3896; i++) x[i] = 200 + (i % 3) - 1;
  r = Dmm::Analyze(x, 3896, false, edge, 2048);
  m = Dmm::Reading(r, true, a, b, 1e6f, false);
  ok(r.edges == 0 && near(m.v[Dmm::FDc], 72 * 0.02, 1e-3) && !m.ok[Dmm::FFreq], "DC: the mean, no frequency");
  m = Dmm::Reading(r, true, a, b, 1e6f, true);
  ok(m.over && !m.ok[Dmm::FDc], "clipped: OL");
  // rates
  ok(Dmm::RateFor(50, Fra_RateDiv(), 21) == 12, "50 Hz: 15 kS/s");
  ok(Dmm::RateFor(8, Fra_RateDiv(), 21) == 13, "8 Hz: 6 kS/s");
  ok(Dmm::RateFor(1e6, Fra_RateDiv(), 21) == 1, "1 MHz: 36 MS/s");
  ok(Dmm::RateFor(10e3, Fra_RateDiv(), 21) == 7, "10 kHz: 600 kS/s");
  // text
  Dmm::Split(3.30214f, Dmm::FDc, s, u); ok(!strcmp(s, "3.302") && !strcmp(u, "V"), "3.302 V");
  Dmm::Split(-0.0123456f, Dmm::FDc, s, u); ok(!strcmp(s, "-12.35") && !strcmp(u, "mV"), "-12.35 mV");
  Dmm::Split(50.0012f, Dmm::FFreq, s, u); ok(!strcmp(s, "50.0012") && !strcmp(u, "Hz"), "50.0012 Hz");
  Dmm::Split(1234567.f, Dmm::FFreq, s, u); ok(!strcmp(s, "1.23457") && !strcmp(u, "MHz"), "1.23457 MHz");
  Dmm::Split(0.02f, Dmm::FPeriod, s, u); ok(!strcmp(s, "20.0000") && !strcmp(u, "ms"), "20.0000 ms");
  Dmm::Split(25.04f, Dmm::FDuty, s, u); ok(!strcmp(s, "25.0") && !strcmp(u, "%"), "25.0 %");
  Dmm::Split(999.96f, Dmm::FDc, s, u); ok(!strcmp(s, "1.000") && !strcmp(u, "kV"), "999.96 V -> 1.000 kV");
  Dmm::PutExp(s, -0.0123456f); ok(!strcmp(s, "-1.234560e-2"), s);
  // the log
  float buf[10];
  Dmm::TLog l = { buf, 10, 0, 0, 1 };
  Dmm::LogClear(l, 2);
  for (int i = 0; i < 13; i++) Dmm::LogAdd(l, (float)i);
  ok(l.count == 8 && l.v[0] == 5 && l.t0 == 10, "log: full, the older half dropped");
  float mn = 0, mx = 0, mean = 0;
  ok(Dmm::LogStat(l, 0, l.count, mn, mx, mean) && mn == 5 && mx == 12 && near(mean, 8.5, 1e-6), "log: statistics");
  Dmm::TStat st; Dmm::StatClear(st);
  for (int i = 0; i < 100000; i++) Dmm::StatAdd(st, 12.3456f + (i % 2 ? 1e-4f : -1e-4f));
  ok(near(Dmm::StatMean(st), 12.3456, 2e-6) && st.n == 100000 && near(st.mx - st.mn, 2e-4, 1e-6), "statistics of 100000 readings");
  { int e, dec; Dmm::AxisPlan(3.2998f, 3.3006f, 0.0004f, e, dec); Dmm::PutFix(s, 3.3002f, e, dec, "");
    ok(e == 3 && dec == 4 && !strcmp(s, "3.3002"), "axis: 3.3002 by 0.4 mV"); }
  { int e, dec; Dmm::AxisPlan(0, 0.02f, 0.01f, e, dec); Dmm::PutFix(s, 0.01f, e, dec, "");
    ok(e == 2 && dec == 0 && !strcmp(s, "10m"), "axis: 10m"); }
  ok(Dmm::FreqDigits(3896, false) == 4 && Dmm::FreqDigits(3800, true) == 5 && Dmm::FreqDigits(380000, true) == 6 && Dmm::FreqDigits(300, false) == 3, "digits of the frequency");
  ok(Dmm::VoltRes(1) == -3 && Dmm::VoltRes(0.05f) == -4 && Dmm::VoltRes(100) == -1 && Dmm::VoltRes(10) == -2, "volt resolution of a range");
  Dmm::PutVolt(s, 5.0234f, -3); ok(!strcmp(s, "5.023V"), s);
  Dmm::PutVolt(s, -0.0001f, -3); ok(!strcmp(s, "0.000V"), s);
  Dmm::PutVolt(s, 0.01234f, -4); ok(!strcmp(s, "12.3mV"), s);
  Dmm::PutVolt(s, 325.06f, -1); ok(!strcmp(s, "325.1V"), s);
  Dmm::PutVolt(s, 1234.6f, 1); ok(!strcmp(s, "1230V"), s);
  printf(fails ? "%d FAILED\n" : "all ok\n", fails);
  return fails ? 1 : 0;
}
