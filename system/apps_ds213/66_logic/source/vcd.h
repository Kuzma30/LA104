#pragma once
// VCD playback of the logic analyzer generator (Wave Out): one signal of a
// VCD file (GTKWave, PulseView, LA000.VCD of this application), replayed at a
// chosen time scale (sweep), once or in a cycle. No hardware access (host
// test: test/test_vcd.cpp).
//
//   1. TParser  reads the text of the file byte by byte: header ($timescale,
//               $var) and the changes of the selected variable.
//   2. TScan    the edges of the variable as numbers of samples of the replay
//               (250 ns, scaled by the sweep) and the length of the cycle.
//   3. TStream  expands the edges to the table of levels the DMA of the
//               generator writes to GPIOB_BSRR, half a table at a time.

#include <stdint.h>
#include <string.h>

namespace Vcd
{
  enum { MaxVars = 8, NameLen = 12, IdLen = 8, AllVars = 127 };

  struct TVar { char name[NameLen]; char id[IdLen]; };

  typedef void (*TEdgeFn)(void* ctx, uint64_t t, int level);   // t: ps from the start

  inline bool Eq(const char* a, const char* b)
  {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
  }
  inline void Copy(char* d, const char* s, int max)      // max chars + the end
  {
    while (max-- > 0 && *s) *d++ = *s++;
    *d = 0;
  }

  inline uint64_t ParseU(const char* s)
  {
    uint64_t v = 0;
    while (*s >= '0' && *s <= '9') v = v * 10 + (uint64_t)(*s++ - '0');
    return v;
  }

  // ------------------------------------------------------------ parser
  struct TParser
  {
    enum { TokMax = 40, CmdNone = 0, CmdTs, CmdVar };
    // header
    uint8_t nVars;
    TVar vars[MaxVars];
    uint64_t unitPs;                // $timescale in ps
    // body
    bool inBody, haveT, wide, skipEnd, overflow;
    uint8_t skipTok, cmd, argc, tl;
    int8_t sel;                     // variable to follow (-1: header only, AllVars: all, level = index * 2 + value)
    bool haveTrig;                  // "#time" in a $comment (this application: the trigger)
    uint64_t trigRaw;               // its value in the units of $timescale
    int8_t level, startLevel;       // its level (-1 before the first value)
    uint64_t tStart, tNow, tMax;    // ps
    char ts[2][8];
    char tok[TokMax];

    void Reset(int sel_)
    {
      memset(this, 0, sizeof(*this));
      unitPs = 1;
      sel = (int8_t)sel_;
      level = startLevel = -1;
    }

    void EndCmd()
    {
      if (cmd == CmdTs)
      {
        // "1 ns" or "1ns"
        const char* a = ts[0];
        uint64_t n = ParseU(a);
        const char* u = a;
        while (*u >= '0' && *u <= '9') u++;
        if (!*u) u = ts[1];
        // s ms us ns ps (fs counts as ps)
        int e = u[0] == 's' ? 12 : u[1] != 's' ? -1 : u[0] == 'm' ? 9 : u[0] == 'u' ? 6 : u[0] == 'n' ? 3 : 0;
        if (n == 0 || e < 0) return;
        uint64_t b = 1;
        for (int i = 0; i < e; i++) b *= 10;
        unitPs = n * b;
      }
      else if (cmd == CmdVar)
      {
        if (argc >= 4 && !wide && nVars < MaxVars && vars[nVars].id[0])
          nVars++;
      }
    }

    void Header(const char* s)
    {
      // inside $var an identifier may start with '$': only $end ends the command
      if (s[0] == '$' && (!cmd || Eq(s, "$end")))
      {
        if (Eq(s, "$end")) { EndCmd(); cmd = CmdNone; return; }
        if (Eq(s, "$timescale")) { cmd = CmdTs; argc = 0; ts[0][0] = ts[1][0] = 0; }
        else if (Eq(s, "$var"))
        {
          cmd = CmdVar; argc = 0; wide = false;
          if (nVars < MaxVars) memset(&vars[nVars], 0, sizeof(TVar));
        }
        else
        {
          if (Eq(s, "$enddefinitions")) inBody = true;
          skipEnd = true;           // $comment, $date, $version, $scope ...
        }
        return;
      }
      if (cmd == CmdTs)
      {
        if (argc < 2) Copy(ts[argc], s, 7);
        argc++;
      }
      else if (cmd == CmdVar)
      {
        // type size id name [bit select]
        if (argc == 1) wide = s[0] != '1' || s[1] != 0;
        else if (argc == 2 && nVars < MaxVars) Copy(vars[nVars].id, s, IdLen - 1);
        else if (argc == 3 && nVars < MaxVars) Copy(vars[nVars].name, s, NameLen - 1);
        argc++;
      }
    }

    void Time(uint64_t t)
    {
      if (!haveT) { haveT = true; tStart = t; }
      tNow = t;
      if (t > tMax) tMax = t;
    }

    void Body(const char* s, TEdgeFn fn, void* ctx)
    {
      char c = s[0];
      if (c == '#') { Time(ParseU(s + 1) * unitPs); return; }
      if (c == '$') { if (Eq(s, "$comment")) skipEnd = true; return; }
      if (c == 'b' || c == 'B' || c == 'r' || c == 'R') { skipTok = 1; return; }
      if ((c == '0' || c == '1' || c == 'x' || c == 'X' || c == 'z' || c == 'Z' || c == 'u' || c == 'U' ||
           c == 'w' || c == 'W' || c == 'l' || c == 'L' || c == 'h' || c == 'H' || c == '-') && s[1])
      {
        if (sel == AllVars)
        {
          for (int k = 0; k < nVars; k++)
            if (Eq(s + 1, vars[k].id))
            {
              if (!haveT) Time(0);
              if (fn) fn(ctx, tNow - tStart, k * 2 + (c == '1' || c == 'h' || c == 'H'));
            }
          return;
        }
        if (sel < 0 || sel >= nVars || !Eq(s + 1, vars[sel].id)) return;
        if (!haveT) Time(0);
        int v = (c == '1' || c == 'h' || c == 'H') ? 1 : 0;
        if (level < 0) { level = startLevel = (int8_t)v; return; }
        if (v != level)
        {
          level = (int8_t)v;
          if (fn) fn(ctx, tNow - tStart, v);
        }
      }
    }

    void Token(TEdgeFn fn, void* ctx)
    {
      if (skipEnd)
      {
        if (Eq(tok, "$end")) skipEnd = false;
        else if (tok[0] == '#' && tok[1] >= '0' && tok[1] <= '9') { trigRaw = ParseU(tok + 1); haveTrig = true; }
        return;
      }
      if (skipTok) { skipTok--; return; }
      if (!inBody) Header(tok);
      else Body(tok, fn, ctx);
    }

    void Put(char c, TEdgeFn fn, void* ctx)
    {
      if ((unsigned char)c <= ' ')
      {
        if (tl)
        {
          tok[tl] = 0;
          if (!overflow) Token(fn, ctx);
          tl = 0;
          overflow = false;
        }
      }
      else if (tl < TokMax - 1) tok[tl++] = c;
      else overflow = true;
    }

    void Feed(const uint8_t* p, int n, TEdgeFn fn, void* ctx)
    {
      for (int i = 0; i < n; i++) Put((char)p[i], fn, ctx);
    }

    void End(TEdgeFn fn, void* ctx) { Put(' ', fn, ctx); }
  };

  // ------------------------------------------------------------ scan
  // replay time = file time * num / den (sweep); the sample period of the
  // replay is always 18 ticks of 72 MHz = 250 ns (the DMA writes at most 4 MHz),
  // an edge is rounded to the nearest sample
  struct TSweep { uint16_t num, den; };
  const TSweep SweepTab[] = {
    { 1, 1 }, { 2, 1 }, { 5, 1 }, { 10, 1 }, { 20, 1 }, { 50, 1 }, { 100, 1 }, { 200, 1 }, { 500, 1 },
    { 1000, 1 }, { 1, 2 }, { 1, 5 }, { 1, 10 }, { 1, 20 }, { 1, 50 }, { 1, 100 }, { 1, 1000 } };
  enum { Sweeps = sizeof(SweepTab) / sizeof(SweepTab[0]) };
  const char* const SweepName[Sweeps] = {
    "x1 (as in file)", "x2 slower", "x5 slower", "x10 slower", "x20 slower", "x50 slower", "x100 slower",
    "x200 slower", "x500 slower", "x1000 slower", "x2 faster", "x5 faster", "x10 faster", "x20 faster",
    "x50 faster", "x100 faster", "x1000 faster" };
  enum { Div = 18, MaxSamples = 0xFFFFFF00u };

  struct TScan
  {
    TParser p;
    uint32_t* e;                    // the edges: sample numbers, ascending, >= 1
    uint32_t cap, n;                // room, edges
    uint32_t total;                 // samples of one cycle
    uint64_t K, per;                // sample = ps * K / per
    int8_t lv0;                     // the level at the start
    bool ok;                        // the signal is in the file and has edges
    bool trunc, bad;                // more edges than the room, too long
  };

  // an edge at t ps from the start: two edges in one sample cancel (a pulse
  // shorter than the sample is lost), an edge in sample 0 changes the start level
  inline void OnEdge(void* ctx, uint64_t t, int)
  {
    TScan& s = *(TScan*)ctx;
    if (t > 0xFFFFFFFFFFFFFFFFull / s.K) { s.bad = true; return; }
    uint64_t v = (t * s.K + s.per / 2) / s.per;
    if (v > MaxSamples) { s.bad = true; return; }
    uint32_t m = (uint32_t)v;
    if (s.n && s.e[s.n - 1] == m) s.n--;
    else if (!s.n && !m) s.lv0 ^= 1;
    else if (s.n < s.cap) s.e[s.n++] = m;
    else s.trunc = true;
  }

  inline void ScanStart(TScan& s, int sel, uint32_t* store, uint32_t cap, int sweep)
  {
    memset(&s, 0, sizeof(s));
    s.p.Reset(sel);
    s.e = store;
    s.cap = cap;
    s.K = (uint64_t)SweepTab[sweep].num * 72;
    s.per = (uint64_t)SweepTab[sweep].den * 1000000ull * Div;
  }

  inline void ScanFeed(TScan& s, const uint8_t* b, int n) { s.p.Feed(b, n, OnEdge, &s); }

  inline void ScanEnd(TScan& s)
  {
    s.p.End(OnEdge, &s);
    uint64_t L = s.p.haveT ? s.p.tMax - s.p.tStart : 0;
    uint64_t v = L > 0xFFFFFFFFFFFFFFFFull / s.K ? 0 : (L * s.K + s.per / 2) / s.per;
    uint32_t last = s.n ? s.e[s.n - 1] : 0;
    if (s.trunc || v < last) v = (uint64_t)last + 1;
    if (v < 1) v = 1;
    if (v > MaxSamples) s.bad = true;
    s.total = (uint32_t)v;
    s.lv0 ^= s.p.startLevel > 0;
    s.ok = !s.bad && s.p.sel >= 0 && s.p.sel < s.p.nVars && s.p.level >= 0 && s.n > 0;
  }

  // short pauses: a capture holds the idle time before the first edge and
  // after the last one (a capture of 2 ms of edges lasts 2 s); it is cut to
  // a tenth of the time between them, at least 40 samples (10 us at x1)
  inline void Trim(TScan& s)
  {
    if (!s.ok) return;
    uint32_t a = s.e[0], b = s.e[s.n - 1], m = (b - a) / 10;
    if (m < 40) m = 40;
    uint32_t lead = a > m ? a - m : 0;
    for (uint32_t i = 0; i < s.n; i++) s.e[i] -= lead;
    s.total -= lead;
    if (s.total > b - lead + m) s.total = b - lead + m;
  }

  // the level after the last edge
  inline int LevelEnd(const TScan& s) { return s.lv0 ^ (int)(s.n & 1); }

  // ------------------------------------------------------------ stream
  struct TStream
  {
    const uint32_t* e;              // edges: sample numbers, ascending
    uint32_t nE, S;                 // edges, samples per cycle
    uint32_t target;                // cycles to play (0: endless)
    int lv0;
    uint32_t p, idx, cyc;
    int lvl;
    bool done;

    void Init(const uint32_t* edges, uint32_t n, uint32_t total, int lv0_, uint32_t cycles)
    {
      e = edges; nE = n; S = total; target = cycles; lv0 = lv0_;
      p = idx = cyc = 0;
      lvl = lv0_;
      done = false;
    }
  };

  // n levels of the stream (hi / lo: the words of the table); after the last
  // cycle the level of the end is repeated
  inline void Fill(TStream& s, uint32_t* out, int n, uint32_t hi, uint32_t lo)
  {
    while (n > 0)
    {
      if (s.done)
      {
        uint32_t v = s.lvl ? hi : lo;
        while (n-- > 0) *out++ = v;
        return;
      }
      while (s.idx < s.nE && s.e[s.idx] <= s.p) { s.lvl ^= 1; s.idx++; }
      uint32_t limit = s.idx < s.nE ? s.e[s.idx] : s.S;
      uint32_t run = limit - s.p;
      if (run > (uint32_t)n) run = (uint32_t)n;
      uint32_t v = s.lvl ? hi : lo;
      for (uint32_t i = 0; i < run; i++) out[i] = v;
      out += run;
      n -= (int)run;
      s.p += run;
      if (s.p >= s.S)
      {
        while (s.idx < s.nE) { s.lvl ^= 1; s.idx++; }
        s.cyc++;
        if (s.target && s.cyc >= s.target) s.done = true;
        else { s.p = 0; s.idx = 0; s.lvl = s.lv0; }
      }
    }
  }

  inline bool IsVcdName(const char* n)
  {
    int k = (int)strlen(n);
    if (k < 5) return false;
    const char* e = n + k - 4;
    return e[0] == '.' && (e[1] | 32) == 'v' && (e[2] | 32) == 'c' && (e[3] | 32) == 'd';
  }
}
