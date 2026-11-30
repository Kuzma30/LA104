// Host test of the VCD playback (vcd.h): parser, scan, stream.
//   g++ -std=c++17 -I../source test_vcd.cpp && ./a.out
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>
#include "vcd.h"

int fails = 0;
void Check(bool c, const char* what) { if (!c) { printf("FAIL: %s\n", what); fails++; } }

struct Result
{
  Vcd::TScan s;
  std::vector<uint32_t> e;
};

// the text in odd pieces, as sectors are
void Load(Result& r, const std::string& text, int sel, int sweep, uint32_t cap = 4000)
{
  r.e.assign(cap, 0);
  Vcd::ScanStart(r.s, sel, r.e.data(), cap, sweep);
  for (size_t i = 0; i < text.size(); i += 37)
    Vcd::ScanFeed(r.s, (const uint8_t*)text.data() + i, (int)std::min<size_t>(37, text.size() - i));
  Vcd::ScanEnd(r.s);
}

// the output of the generator for `cycles` (0: 3 cycles shown), in halves of 512 as the DMA refill does
std::vector<int> Play(const Result& r, uint32_t cycles, uint32_t extra = 8)
{
  Vcd::TStream st;
  st.Init(r.e.data(), r.s.n, r.s.total, r.s.lv0, cycles);
  uint32_t len = (cycles ? cycles : 3) * r.s.total + extra;
  std::vector<uint32_t> out(len);
  for (uint32_t i = 0; i < len; i += 512)
    Vcd::Fill(st, out.data() + i, (int)std::min<uint32_t>(512, len - i), 1, 0);
  return std::vector<int>(out.begin(), out.end());
}

int main()
{
  // ---- a file of this application: 1 ps, 1 MS/s (1 us per sample), 4 lanes
  std::string a =
    "$comment LA104 logic analyzer, DS203 $end\n$comment trigger at #5000000 $end\n$timescale 1ps $end\n"
    "$scope module la $end\n$var wire 1 ! A $end\n$var wire 1 \" B $end\n$var wire 1 # C $end\n$var wire 1 $ D $end\n"
    "$upscope $end\n$enddefinitions $end\n"
    "#0\n0!\n0\"\n1#\n0$\n"
    "#3000000\n0#\n"
    "#5000000\n1#\n1$\n"
    "#9000000\n0#\n"
    "#12000000\n";
  {
    Vcd::TScan s;
    Vcd::ScanStart(s, -1, nullptr, 0, 0);
    Vcd::ScanFeed(s, (const uint8_t*)a.data(), (int)a.size());
    Vcd::ScanEnd(s);
    Check(s.p.nVars == 4, "4 variables");
    Check(!strcmp(s.p.vars[2].name, "C") && !strcmp(s.p.vars[2].id, "#"), "variable C, id #");
    Check(!strcmp(s.p.vars[1].id, "\"") && !strcmp(s.p.vars[3].id, "$"), "ids \" and $");
    Check(s.p.unitPs == 1, "timescale 1 ps");
  }
  {
    Result r; Load(r, a, 2, 0);                   // C at x1: 250 ns samples
    Check(r.s.ok && r.s.n == 3, "C: 3 edges");
    Check(r.s.e[0] == 12 && r.s.e[1] == 20 && r.s.e[2] == 36, "edges at 12 20 36");
    Check(r.s.total == 48 && r.s.lv0 == 1 && Vcd::LevelEnd(r.s) == 0, "48 samples, 1 -> 0");
    std::vector<int> o = Play(r, 1);
    bool same = true;
    for (int i = 0; i < 48; i++)
    {
      int exp = i < 12 ? 1 : i < 20 ? 0 : i < 36 ? 1 : 0;
      same &= o[i] == exp;
    }
    Check(same, "waveform of C");
    Check(o[48] == 0 && o[55] == 0, "end level held");
    std::vector<int> c = Play(r, 3);
    same = true;
    for (int i = 0; i < 144; i++) same &= c[i] == o[i % 48];
    Check(same, "3 cycles");
    std::vector<int> e = Play(r, 0);
    same = true;
    for (int i = 0; i < 152; i++) same &= e[i] == o[i % 48];
    Check(same, "endless cycles");
  }
  {
    Result r; Load(r, a, 3, 0);                   // D: one edge at 5 us
    Check(r.s.ok && r.s.n == 1 && r.s.e[0] == 20 && r.s.lv0 == 0 && Vcd::LevelEnd(r.s) == 1, "D");
  }
  {
    Result r; Load(r, a, 2, 3);                   // x10 slower
    Check(r.s.e[0] == 120 && r.s.total == 480, "x10 slower: 10 us per sample of the file");
  }
  {
    Result r; Load(r, a, 2, 10);                  // x2 faster
    Check(r.s.e[0] == 6 && r.s.e[1] == 10 && r.s.total == 24, "x2 faster");
  }
  {
    Result r; Load(r, a, 2, 15);                  // x100 faster: 3, 5, 9 us -> 30, 50, 90 ns in sample 0
    Check(r.s.ok == false && r.s.n == 0, "all edges in the first sample: no edges left");
    Check(r.s.lv0 == 0, "the start level flipped by 3 edges in sample 0 (1 -> 0)");
  }
  // ---- PulseView style: ns, $dumpvars, vectors, comments, CRLF
  std::string b =
    "$date today $end\r\n$version PulseView $end\r\n$timescale 1 ns $end\r\n$scope module top $end\r\n"
    "$var wire 1 ! D0 $end\r\n$var wire 8 \" bus [7:0] $end\r\n$var wire 1 # D1 $end\r\n$upscope $end\r\n"
    "$enddefinitions $end\r\n$dumpvars\r\n0!\r\nb00000000 \"\r\n0#\r\n$end\r\n"
    "#1000\r\n1!\r\nb00000001 \"\r\n#3500\r\n0!\r\n1#\r\n$comment a comment with $dumpvars inside $end\r\n"
    "#6000\r\nx!\r\n#8000\r\n1!\r\n#10000\r\n";
  {
    Result r; Load(r, b, 0, 0);
    Check(r.s.p.nVars == 2 && r.s.p.unitPs == 1000, "the 8 bit bus is no channel; 1 ns");
    Check(r.s.ok && r.s.n == 3, "D0: 3 edges (x counts as 0)");
    Check(r.s.e[0] == 4 && r.s.e[1] == 14 && r.s.e[2] == 32 && r.s.total == 40, "edges 4 14 32 of 40");
    Result q; Load(q, b, 1, 0);
    Check(q.s.ok && q.s.n == 1 && q.s.e[0] == 14, "D1");
  }
  { Result r; Load(r, a, 5, 0); Check(!r.s.ok, "channel 5 does not exist"); }
  // ---- a constant signal: no edges
  {
    std::string c = "$timescale 1us $end\n$var wire 1 ! A $end\n$enddefinitions $end\n#0\n0!\n#10\n";
    Result r; Load(r, c, 0, 0);
    Check(!r.s.ok, "no edges: not playable");
  }
  // ---- two edges in one sample cancel
  {
    std::string g =
      "$timescale 1ns $end\n$var wire 1 ! A $end\n$enddefinitions $end\n"
      "#0\n0!\n#1000\n1!\n#1010\n0!\n#5000\n1!\n#6000\n";
    Result r; Load(r, g, 0, 0);
    Check(r.s.ok && r.s.n == 1 && r.s.e[0] == 20 && r.s.total == 24, "the 10 ns pulse is lost");
  }
  // ---- more edges than the room
  {
    std::string t = "$timescale 1us $end\n$var wire 1 ! A $end\n$enddefinitions $end\n#0\n0!\n";
    for (int i = 1; i <= 100; i++) t += "#" + std::to_string(i * 10) + "\n" + (i & 1 ? "1" : "0") + "!\n";
    t += "#1100\n";
    Result r; Load(r, t, 0, 0, 40);
    Check(r.s.trunc && r.s.n == 40 && r.s.ok, "truncated to 40 edges");
    Check(r.s.total == r.s.e[39] + 1, "the cycle ends after the last stored edge");
  }
  // ---- too long: 2000 s at 250 ns
  {
    std::string h = "$timescale 1ps $end\n$var wire 1 ! A $end\n$enddefinitions $end\n#0\n0!\n#1\n1!\n#2000000000000000\n";
    Result r; Load(r, h, 0, 0);
    Check(!r.s.ok && r.s.bad, "2000 s: too long");
    Result q; Load(q, h, 0, 16);                  // x1000 faster
    Check(q.s.bad == false, "x1000 faster: 2 s");
  }
  // ---- a value before any timestamp, no #0
  {
    std::string h = "$timescale 1us $end\n$var wire 1 ! A $end\n$enddefinitions $end\n1!\n#100\n0!\n#200\n";
    Result r; Load(r, h, 0, 0);
    Check(r.s.ok && r.s.n == 1 && r.s.lv0 == 1 && r.s.e[0] == 400 && r.s.total == 800, "values before the first #");
  }
  // ---- a long signal over many halves of the table, 2 cycles
  {
    std::string t = "$timescale 1us $end\n$var wire 1 ! A $end\n$enddefinitions $end\n#0\n0!\n#100\n1!\n#3000\n0!\n#5000\n";
    Result r; Load(r, t, 0, 0);
    Check(r.s.ok && r.s.total == 20000 && r.s.n == 2, "5000 us = 20000 samples");
    std::vector<int> o = Play(r, 2);
    bool same = true;
    for (int i = 0; i < 40000; i++)
    {
      int p = i % 20000;
      same &= o[i] == (p >= 400 && p < 12000);
    }
    Check(same, "2 cycles over many halves");
  }
  // ---- random signals against a direct model (parity of the edges per sample)
  {
    srand(1);
    int bad = 0;
    for (int it = 0; it < 300; it++)
    {
      int ne = 1 + rand() % 60;
      uint64_t t = 0;
      std::string t1 = "$timescale 1ns $end\n$var wire 1 ! A $end\n$enddefinitions $end\n#0\n";
      int lv = rand() & 1, start = lv;
      t1 += std::string(lv ? "1" : "0") + "!\n";
      std::vector<uint64_t> ts;
      for (int i = 0; i < ne; i++)
      {
        t += 1 + rand() % (rand() % 3 == 0 ? 3000 : 200);     // ns: glitches shorter than 250 ns included
        lv ^= 1;
        t1 += "#" + std::to_string(t) + "\n" + (lv ? "1" : "0") + "!\n";
        ts.push_back(t);
      }
      uint64_t end = t + rand() % 500;
      t1 += "#" + std::to_string(end) + "\n";
      Result r; Load(r, t1, 0, 0);
      uint32_t total = (uint32_t)((end * 1000ull * 72 + 9000000ull) / 18000000ull);   // round(ps / 250 ns)
      std::vector<int> par(total + 2, 0);
      int lv0 = start;
      for (uint64_t x : ts)
      {
        uint32_t m = (uint32_t)((x * 1000ull * 72 + 9000000ull) / 18000000ull);
        if (m == 0) lv0 ^= 1; else par[m] ^= 1;
      }
      if (r.s.n == 0) { if (r.s.ok) bad++; continue; }
      uint32_t last = r.s.e[r.s.n - 1];
      uint32_t tot = std::max<uint32_t>(total, last);
      if (r.s.total != std::max<uint32_t>(tot, 1)) { bad++; continue; }
      std::vector<int> o = Play(r, 2, 0);
      for (int cyc = 0; cyc < 2 && !bad; cyc++)
      {
        int l = lv0;
        for (uint32_t i = 0; i < r.s.total; i++)
        {
          if (i && i < par.size() && par[i]) l ^= 1;
          if (o[cyc * r.s.total + i] != l) { bad++; break; }
        }
      }
    }
    Check(bad == 0, "random signals match the model");
  }
  // ---- short pauses (Trim): 0.2 s idle, edges over 2 ms, 2 s idle (a capture of the device)
  {
    std::string t =
      "$timescale 1ps $end\n$var wire 1 ! A $end\n$enddefinitions $end\n#0\n1!\n"
      "#202718288400\n0!\n#203198292240\n1!\n#203267292792\n0!\n#204782304912\n1!\n#2278057557648\n";
    Result r; Load(r, t, 0, 0);
    Check(r.s.ok && r.s.n == 4, "trim: 4 edges");
    Check(r.s.total > 9000000, "trim: 2.28 s as in the file");
    uint32_t span = r.s.e[3] - r.s.e[0];
    std::vector<uint32_t> gaps;
    for (int i = 1; i < 4; i++) gaps.push_back(r.s.e[i] - r.s.e[i - 1]);
    Vcd::Trim(r.s);
    Check(r.s.e[0] == span / 10, "trim: a tenth of the span before the first edge");
    Check(r.s.total == r.s.e[3] + span / 10, "trim: a tenth after the last edge");
    bool same = true;
    for (int i = 1; i < 4; i++) same &= r.s.e[i] - r.s.e[i - 1] == gaps[i - 1];
    Check(same, "trim: the edges keep their distances");
    std::vector<int> o = Play(r, 1, 0);
    Check(o[0] == 1 && o[r.s.e[0]] == 0 && o[r.s.total - 1] == 1, "trim: levels");
    // short leading pause is kept, at least 40 samples after the last edge
    std::string u = "$timescale 1ns $end\n$var wire 1 ! A $end\n$enddefinitions $end\n#0\n0!\n#1000\n1!\n#2000\n0!\n#900000\n";
    Result q; Load(q, u, 0, 0);
    uint32_t e0 = q.s.e[0];
    Vcd::Trim(q.s);
    Check(q.s.e[0] == e0 && q.s.total == q.s.e[1] + 40, "trim: short signal, 40 samples after");
  }
  printf(fails ? "%d FAILED\n" : "all vcd tests passed\n", fails);
  return fails != 0;
}
