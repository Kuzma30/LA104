#pragma once
// Digital generator for the web page (BIOS::WEB, logic.elf; first in webla): the Wave Out connector (PB6, 3.3 V push-pull,
// tied to the DAC pin PA4 on the board) as a logic output.
//
// The page sends the signal as runs: 16 bit words, bit 15 the level, bits
// 14..0 the length in ticks (1 .. 32767; a longer level is several runs).
// A tick is div periods of 72 MHz (div >= 18: the DMA writes at most 4 MHz,
// as 66_logic). The runs are expanded into a circular table of GPIOB_BSRR
// words (2 halves of 1024) that DMA2 channel 4 writes to the port, paced by
// TIM7; the interrupt of the channel (half / complete) fills the half that
// was just played (as the VCD playback of 66_logic, there in the main loop:
// here USB commands are served at the same time). The sequence is played
// once, a number of times or endlessly; then the idle level.
//
// The square wave is TIM4 channel 1 on PB6 (prescaler, period, compare from
// the page, as Gen::SquarePlan of 66_logic).
//
// TStream is pure (host test: test/test_wave.cpp).

#include <stdint.h>

namespace Wave
{
  enum { Half = 1024, MaxRuns = 8192, MinDiv = 18 };
  const uint32_t Set = 1u << 6, Reset = 1u << 22;     // GPIOB_BSRR: PB6

  inline int RunLevel(uint16_t r) { return r >> 15; }
  inline uint32_t RunLen(uint16_t r) { return r & 0x7fff; }

  // the runs -> BSRR words, cycle after cycle
  struct TStream
  {
    const uint16_t* runs = nullptr;
    int n = 0;
    uint32_t cycles = 1;        // 0: endless
    uint32_t done = 0;          // cycles played
    int i = 0;                  // run
    uint32_t left = 0;          // ticks left of run i
    int level = 0, idle = 0;
    bool end = false;

    void Init(const uint16_t* r, int count, uint32_t cyc, int idleLevel)
    {
      runs = r; n = count; cycles = cyc; done = 0; i = 0; idle = idleLevel;
      end = n <= 0;
      left = end ? 0 : RunLen(runs[0]);
      level = end ? idle : RunLevel(runs[0]);
    }
    // the next run with a length (false: the end)
    bool Next()
    {
      while (left == 0)
      {
        if (++i >= n)
        {
          done++;
          if (cycles && done >= cycles) { end = true; level = idle; return false; }
          i = 0;
        }
        left = RunLen(runs[i]);
        level = RunLevel(runs[i]);
      }
      return true;
    }
    // m words into t; after the end the idle level
    void Fill(uint32_t* t, int m)
    {
      int k = 0;
      while (k < m)
      {
        if (end || (left == 0 && !Next()))
        {
          uint32_t w = idle ? Set : Reset;
          while (k < m) t[k++] = w;
          return;
        }
        uint32_t w = level ? Set : Reset;
        uint32_t c = left < (uint32_t)(m - k) ? left : (uint32_t)(m - k);
        left -= c;
        while (c--) t[k++] = w;
      }
    }
  };

  // number of ticks of all runs (one cycle)
  inline uint64_t Ticks(const uint16_t* r, int n)
  {
    uint64_t s = 0;
    for (int i = 0; i < n; i++) s += RunLen(r[i]);
    return s;
  }
}
