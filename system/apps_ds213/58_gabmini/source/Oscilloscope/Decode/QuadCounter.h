#pragma once
#include <stdint.h>

// Quadrature decoder of the oscilloscope FPGA (DS203, FPGA 2.64 from
// system/fpga_ds203/scope). A, B and the index Z can be on any input:
// CH1 / CH2 (analog, compared with a threshold) or CH3 / CH4 (digital).
// It counts all the time, independently of the acquisition, the
// oscilloscope works as usual.
//
// - A and B on CH3 and CH4: counted by the input pins, the timebase does
//   not matter; FPGA 2.69 has no capture of the pins at Z, the position at
//   Z is the pins minus the steps of the decoder in MCI since Z
// - otherwise: counted in the sampling clock, the steps must be slower than
//   the sample rate of the timebase, faster steps are counted as errors
//
// The values are x4 steps (every edge of A and B), forward = A leads B.
// The total position is changed only by Reset(), Z only starts a new
// revolution: position in the revolution = position - position at the last Z.
namespace QuadCounter
{
    enum EStatus { Off, Running, NoDecoder };
    enum { Ch1, Ch2, Ch3, Ch4, ChOff };

    bool Available();               // DS203 only
    bool Start();                   // false when the FPGA has no quadrature decoder
    void Stop();                    // also switches Z off in the FPGA
    bool Active();
    EStatus Status();

    // inputs (Ch1..Ch4, Z also ChOff), Z polarity and the thresholds of the
    // analog channels (raw sample value 0..255). Other inputs than before
    // start the counting again.
    void Configure(int nA, int nB, int nZ, bool bZActiveLow,
                   int nThr1, int nHys1, int nThr2, int nHys2);
    bool ByPins();                  // A and B on CH3 and CH4

    void Reset();                   // total position, Z and error counters to 0
    void Tick();                    // from the main loop, reads the FPGA every 100 ms

    int64_t Position();             // since Reset()
    uint32_t ZCount();              // Z pulses since Reset()
    uint32_t MissedZ();             // Z not seen, found from the distance of two Z
    uint32_t OddZ();                // Z out of step (noise), ignored
    bool RevConfirmed();            // two revolutions of the same length
    uint32_t Errors();              // steps faster than the sampling (since Reset())
    uint32_t LastErrorTick();       // BIOS::SYS::GetTick() of the last new error
    bool InRev(int64_t& nSteps);    // in the revolution (0 .. PerRev - 1), false before the first Z
    bool PerRev(int32_t& nSteps);   // steps of a revolution (signed: the last direction)
    bool Rate(float& fSteps);       // steps per second over 1 s (signed)

    // Z as a gate (FPGA 2.69, as the gated counters of LAFPGA 9.06 in the
    // mode quadrature): a pulse on Z opens a window, the next one closes it
    // (ZGate), or every pulse closes a window and opens the next one
    // (ZGateCont). The FPGA keeps the window between the last two pulses:
    // the steps (signed, the net movement also when the shaft turned back),
    // the errors and the samples. Counted in the sampling clock.
    enum EZMode { ZIndex, ZGate, ZGateCont, ZModeMax = ZGateCont };
    struct TWindow
    {
        int32_t nSteps;             // x4 steps, signed
        float fSeconds;             // < 0: longer than the counter of the FPGA
        uint16_t nErrors;           // steps faster than the sampling
        uint16_t nNumber;           // 1, 2, ... since the start / clear (16 bit)
    };
    enum { MaxWindows = 32 };       // the RAM of miniosc is short
    bool Windows();                 // the FPGA has the windows (2.69)
    void SetZMode(int nMode, float fSampleRate);
    int WindowCount();              // kept, MaxWindows at most
    const TWindow& WindowAt(int i); // 0 = the oldest kept
    uint32_t WindowsClosed();       // since the start / clear
    uint32_t WindowsMissed();       // closed but not read (two pulses between two reads)
    // the open window: steps, seconds and errors so far
    bool WindowOpen(int32_t& nSteps, float& fSeconds, uint32_t& nErrors);
    void ClearWindows();
}
