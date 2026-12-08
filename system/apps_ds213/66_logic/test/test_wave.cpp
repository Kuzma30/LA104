// g++ -O2 -o /tmp/test_wave test_wave.cpp && /tmp/test_wave
// The run stream of the generator (wave.h) with the half buffer logic of
// main.cpp (GEN::Start / GEN::Irq): what the DMA plays equals the runs
// repeated cycles times, then the idle level; the stop comes after the data.
#include <stdio.h>
#include <stdlib.h>
#include <vector>
#include "../../common/wave.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// plays like the hardware: returns the levels written until the stop
static std::vector<int> Play(const std::vector<uint16_t>& runs, uint32_t cycles, int idle, int maxHalves = 100000)
{
  static uint32_t tab[2 * Wave::Half];
  Wave::TStream st;
  st.Init(runs.data(), (int)runs.size(), cycles, idle);
  std::vector<int> out;
  int stopAfter = -1;
  st.Fill(tab, Wave::Half);
  if (st.end) stopAfter = 1;
  st.Fill(tab + Wave::Half, Wave::Half);
  if (st.end && stopAfter < 0) stopAfter = 2;
  int h = 0;
  for (int k = 0; k < maxHalves; k++)
  {
    // the DMA plays half h, then its flag
    for (int i = 0; i < Wave::Half; i++) out.push_back(tab[h * Wave::Half + i] == Wave::Set ? 1 : 0);
    if (stopAfter > 0 && --stopAfter == 0) return out;
    st.Fill(tab + h * Wave::Half, Wave::Half);
    if (st.end && stopAfter < 0) stopAfter = 2;
    h ^= 1;
  }
  return out;
}

static std::vector<int> Expand(const std::vector<uint16_t>& runs, uint32_t cycles)
{
  std::vector<int> v;
  for (uint32_t c = 0; c < cycles; c++)
    for (uint16_t r : runs) for (uint32_t i = 0; i < Wave::RunLen(r); i++) v.push_back(Wave::RunLevel(r));
  return v;
}

int main()
{
  srand(7);
  for (int t = 0; t < 300; t++)
  {
    std::vector<uint16_t> runs;
    int n = 1 + rand() % (t < 100 ? 8 : 400);
    int lv = rand() & 1;
    for (int i = 0; i < n; i++)
    {
      uint32_t len = (t % 7 == 0) ? 1 + rand() % 32767 : 1 + rand() % 40;
      if (t % 11 == 0 && i % 3 == 0) len = 0;          // empty runs are skipped
      runs.push_back((uint16_t)((lv << 15) | len));
      lv ^= 1;
    }
    uint32_t cycles = 1 + rand() % 3;
    int idle = rand() & 1;
    std::vector<int> want = Expand(runs, cycles), got = Play(runs, cycles, idle);
    CHECK(got.size() >= want.size(), "case %d: played %zu < %zu", t, got.size(), want.size());
    bool same = true;
    for (size_t i = 0; i < want.size() && i < got.size(); i++) if (want[i] != got[i]) { same = false; break; }
    CHECK(same, "case %d: data differs", t);
    for (size_t i = want.size(); i < got.size(); i++) if (got[i] != idle) { CHECK(false, "case %d: not idle after the data", t); break; }
    // at most 2 halves of idle after the data, at least the half with the end
    CHECK(got.size() - want.size() <= 2 * Wave::Half + Wave::Half, "case %d: %zu idle samples", t, got.size() - want.size());
  }
  // endless: never stops
  {
    std::vector<uint16_t> runs = { (uint16_t)(0x8000 | 3), 5 };
    std::vector<int> got = Play(runs, 0, 0, 50);
    CHECK(got.size() == 50u * Wave::Half, "endless stopped");
    CHECK(got[0] == 1 && got[3] == 0 && got[8] == 1, "endless pattern");
  }
  CHECK(Wave::Ticks(std::vector<uint16_t>{ 0x8005, 7 }.data(), 2) == 12, "ticks");
  printf(fails ? "%d failed\n" : "all ok\n", fails);
  return fails ? 1 : 0;
}
