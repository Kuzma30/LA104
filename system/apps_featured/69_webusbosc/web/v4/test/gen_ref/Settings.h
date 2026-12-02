#pragma once
#include <library.h>
typedef int NATIVEENUM;
struct CSettings { struct Generator { enum { _Dc = 0, _SinHq, _SinLq, _Tri, _Saw, _Square, _Cardiac, _Noise, _TriHw, _Volatile };
  int Wave; int nPsc, nArr, nCcr, nScale, nOffset, nDuty, nSamples; float nFrequency; NATIVEENUM nModMode; float fModRate, fModDepth, fSweepFrom, fSweepTo, fSweepTime;
  NATIVEENUM nSweepLog, nDds; float fAmplitude; } Gen;
  struct { int Shift, InvalidFirst; } Time; };
extern CSettings Settings;
namespace Sampler { inline int GetValid() { return 0; } inline uint32_t GetAt(int) { return 0; } }
