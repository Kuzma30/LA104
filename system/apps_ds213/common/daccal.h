#pragma once
// The DAC calibration of MiniCal (65_minical, page DAC) for the generators:
// the voltage of the Wave Out as a line, from the trailer "GDAC" of
// MINICAL.CFG (65_minical calib.h Write). Levels are those of the settings
// (Gen.nOffset): 0..0x10000 = DAC code 0..0xfff.
// Without a calibration: 0 .. 2.75 V, typical (the DAC has a 2.8 V supply).
#include <stdint.h>
#include <string.h>

namespace DacCal
{
  enum { Code = 0xfff, Full = 0x10000 };
  // microvolts at the codes 0 and 0xfff
  inline int32_t uvZero = 0, uvFull = 2750000;

  // from the first sector of MINICAL.CFG; false: not changed
  inline bool Load(const uint8_t* p)
  {
    // the header, then 2 channels x 8 ranges x 22 bytes, then the trailer
    // (magic, 2 codes, 2 voltages, sum)
    const uint8_t* q = p + 12 + 2 * 8 * 22;
    uint32_t head[2], magic, sum, s = 5381;
    int16_t code[2];
    int32_t uv[2];
    memcpy(head, p, 8);
    memcpy(&magic, q, 4);
    memcpy(code, q + 4, 4);
    memcpy(uv, q + 8, 8);
    memcpy(&sum, q + 16, 4);
    for (int i = 4; i < 16; i++)
      s = s * 33 + q[i];
    int dc = code[1] - code[0];
    if (head[0] != 0x41434d47 || head[1] != 3 || magic != 0x43414447 || s != sum || !dc)
      return false;
    int64_t dv = (int64_t)uv[1] - uv[0];
    int32_t zero = uv[0] - (int32_t)(dv * code[0] / dc);
    int32_t full = uv[0] + (int32_t)(dv * (Code - code[0]) / dc);
    if (full - zero < 600000 || full - zero > 9000000)    // MiniCal: 0.15 .. 2.2 mV per code
      return false;
    uvZero = zero;
    uvFull = full;
    return true;
  }

  // level -> DAC code, as CCoreGenerator does it
  inline int ToCode(int level) { return (level * Code + 0x8000) >> 16; }
  inline int32_t Mv(int level)
  {
    int32_t uv = uvZero + (int32_t)((int64_t)(uvFull - uvZero) * ToCode(level) / Code);
    return (uv + (uv < 0 ? -500 : 500)) / 1000;
  }
  // the DAC code of a voltage, and the level that gives this code
  inline int CodeOf(int32_t mv)
  {
    int span = uvFull - uvZero;
    int64_t c = ((int64_t)mv * 1000 - uvZero) * Code + span / 2;
    if (c < 0) return 0;
    c /= span;
    return c > Code ? (int)Code : (int)c;
  }
  inline int LevelOf(int32_t mv) { return (CodeOf(mv) * Full + Code / 2) / Code; }
}
