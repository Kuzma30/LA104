// g++ test_keys.cpp && ./a.out: the debouncing and the repeat of the keys
// (source/bios/keyfilter.h) with the pins of simulated contacts.
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>
#include "../source/bios/keyfilter.h"

int fails = 0;
void Ok(bool c, const char* t, int v) { if (!c) { fails++; printf("FAIL %s (%d)\n", t, v); } }

// pins: 1 an arrow (KeyUp, bit 8 of EKeyMask), 2 F1 (bit 0); poll: the program asks every poll ms
std::vector<int> Run(int ms, int poll, std::function<uint32_t(int)> pins, char* firstKey = nullptr)
{
  KeyFilter f{};
  KeyRepeat r{};
  std::vector<int> out;
  char latch = 0;
  for (int t = 0; t < ms; t++)
  {
    uint32_t raw = pins(t);
    uint32_t p = KeyFilterTick(&f, (raw & 1 ? 1 << 8 : 0) | (raw & 2 ? 1 : 0));
    if (p & 1 << 8) latch = 'a';
    if (p & 1) latch = '1';
    if (t % poll) continue;
    char held = f.mask & 1 ? '1' : f.mask & 1 << 8 ? 'a' : 0;
    char c = KeyRepeatGet(&r, latch, held, held == 'a', t);
    latch = 0;
    if (c && firstKey && out.empty()) *firstKey = c;
    if (c) out.push_back(t);
  }
  return out;
}

int main()
{
  // every key of the device
  for (int bit : {0, 1, 2, 3, 8, 9, 10, 11})
  {
    KeyFilter f{};
    uint32_t p = 0;
    for (int t = 0; t < KeyPressMs; t++) p |= KeyFilterTick(&f, 1u << bit);
    Ok(p == 1u << bit && f.mask == p, "key bit", bit);
  }

  // one tap with bounces at both ends, for programs fast and slow
  for (int poll : {1, 7, 50, 200, 400})
    for (int seed = 0; seed < 500; seed++)
    {
      srand(seed);
      std::vector<bool> pin(1500);
      int len = 60 + rand() % 200, b1 = rand() % 9, b2 = rand() % 25;
      for (int t = 100; t < 100 + len; t++) pin[t] = t >= 100 + b1 || rand() % 2;
      for (int t = 100 + len; t < 100 + len + b2; t++) pin[t] = rand() % 2;
      auto k = Run(1500, poll, [&](int t) { return pin[t] ? 1 : 0; });
      Ok(k.size() == 1, "a tap with bounces is one press", (int)k.size());
      if (poll == 1 && k.size()) Ok(k[0] - 100 < 30, "reported soon", k[0] - 100);
    }
  // a worn key: open for up to 30 ms while it is held
  Ok(Run(400, 5, [](int t) { return t >= 20 && t < 380 && t % 100 > 30; }).size() == 1, "gaps while held", 0);
  // a spike of a few ms is not a key
  Ok(Run(300, 5, [](int t) { return t % 50 < 6; }).empty(), "spikes", 0);
  // quick taps are not lost: 60 ms down, 60 ms up
  { auto k = Run(1300, 5, [](int t) { return t >= 100 && t < 1300 && (t - 100) % 120 < 60; }); Ok(k.size() == 10, "ten quick taps", (int)k.size()); }
  // held: nothing before 500 ms, then slower at first
  {
    auto k = Run(6100, 1, [](int t) { return t >= 100; });
    Ok(k[1] - k[0] == 500 && k[2] - k[1] == 150 && k[3] - k[2] == 140, "the first repeats", k[1] - k[0]);
    int first1s = 0; for (int t : k) first1s += t < 1110;
    Ok(first1s >= 4 && first1s <= 6, "presses in the first second", first1s);
    Ok(k[k.size() - 1] - k[k.size() - 2] == 20, "fast after 3 s", k[k.size() - 1] - k[k.size() - 2]);
  }
  // F1 held: one press
  { char c = 0; auto k = Run(5000, 1, [](int t) { return t >= 100 ? 2 : 0; }, &c); Ok(k.size() == 1 && c == '1', "F1 does not repeat", (int)k.size()); }
  // F1 released while an arrow stays down: the arrow is not a new press
  Ok(Run(400, 1, [](int t) { return (t >= 50 ? 1 : 0) | (t >= 100 && t < 200 ? 2 : 0); }).size() == 2, "two keys", 0);
  printf(fails ? "%d failed\n" : "all ok\n", fails);
  return fails != 0;
}
