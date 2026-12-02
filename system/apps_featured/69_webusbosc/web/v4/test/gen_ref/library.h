#pragma once
#include <stdint.h>
#include <string.h>
#include <algorithm>
typedef uint8_t ui8; typedef uint16_t ui16; typedef uint32_t ui32;
#define COUNT(a) (int)(sizeof(a)/sizeof((a)[0]))
#define _ASSERT(x)
using std::min; using std::max;
namespace BIOS { namespace DAC { enum class EMode { Off, Square, Buffer, LogicHigh, LogicLow }; const int SampleMaxValue = 0xfff;
  inline void SetFrequency(int) {} inline void SetDuty(int) {} inline void SetMode(EMode, uint16_t*, int) {} }
  namespace SYS { inline uint32_t GetTick() { return 0; } } }
