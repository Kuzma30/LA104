#include <library.h>
#include "QuadCounter.h"
#include <Oscilloscope/Core/FpgaBus.h>
#include "../../../../common/quadrev.h"

namespace QuadCounter
{
#if defined(DS203)
    static inline volatile uint32_t& Reg(uint32_t a) { return *(volatile uint32_t*)a; }

    enum : uint32_t {
        SYST_LOAD = 0xE000E014, SYST_VAL = 0xE000E018, SCB_ICSR = 0xE000ED04,
        PENDSTSET = 1 << 26,

        // registers (serial)
        RegCtrl = 0x0F,         // bit1..0 A, 3..2 B, 5..4 Z, 6 Z on, 7 Z active low
        RegThr1 = 0x10, RegHys1 = 0x11, RegThr2 = 0x12, RegHys2 = 0x13,
        SelId = 0x19, Id = 0xC0D4,
        SelId269 = 0x1C, Id269 = 0xC0DA,   // windows between two Z (FPGA 2.69)
        // A = C, B = D counted by the pins: four counters, word 0 latches them
        SelPins = 0x20, SelPinsAtZ = 0x28, SelPinsZ = 0x30,
        // decoder in the sampling clock: position, errors, position at Z, Z
        SelSync = 0x38,
        // 2.69: latches the samples since the last Z, the samples between the
        // last two Z and the errors at them (instead of the pins at Z)
        SelWin = 0x28,
        Mask = 0xffffff         // the counters have 24 bits
    };

    static bool s_bActive = false;
    static EStatus s_eStatus = Off;
    static uint8_t s_arrReg[5] = {0xff, 0xff, 0xff, 0xff, 0xff};
    static uint8_t s_nInputs = 0xff;    // A | B << 2 | Z << 4 (Z = 4 off)
    static bool s_bPins = true;
    static int s_nPinSign = 1;          // A = D, B = C counted by the pins: reversed

    static uint32_t s_nLastRaw = 0;     // last raw position (24 bit)
    static int64_t s_nPos = 0;          // extended position
    static int64_t s_nBase = 0;         // position at Reset()
    static uint16_t s_nLastZRaw = 0;
    static uint32_t s_nZ = 0, s_nZBase = 0;
    static uint8_t s_nLastErrRaw = 0;
    static uint32_t s_nErr = 0, s_nErrBase = 0, s_nErrTick = 0;
    // revolutions from the positions at Z: missed Z (short index, slow
    // sampling), standing and rocking at the index, odd Z (common/quadrev.h)
    static Quad::TRevTracker s_rev;
    static uint32_t s_nLastTick = 0;

    static int64_t s_nGatePos = 0;
    static uint64_t s_nGateClocks = 0;
    static uint32_t s_nGateTick = 0;
    static float s_fRate = 0;
    static bool s_bRate = false;

    // FPGA 2.69: the windows between two pulses of Z
    static bool s_b269 = false;
    static int s_nZMode = ZIndex;
    static float s_fFs = 1;             // sample rate of the decoder (MCI)
    static uint16_t s_nGateZ0 = 0;      // Z counter at the start: pulse 1 is the next one
    static uint16_t s_nGateLastZ = 0;   // Z counter at the last read
    // above the OS stack (rammid of app_ds203.lds): the .bss is close to the
    // stack of the app
    __attribute__((section(".bss_mid"))) static TWindow s_arrWin[MaxWindows];
    static int s_nWinFirst = 0, s_nWinCount = 0;
    static uint32_t s_nWinClosed = 0, s_nWinMissed = 0;
    // the open window, from the last read
    static bool s_bWinOpen = false;
    static int32_t s_nOpenSteps = 0;
    static float s_fOpenSeconds = 0;
    static uint32_t s_nOpenErrors = 0;
    static uint32_t s_nLastGateTick = 0;

    static uint32_t _Gray2Bin(uint32_t g)
    {
        g ^= g >> 16;
        g ^= g >> 8;
        g ^= g >> 4;
        g ^= g >> 2;
        g ^= g >> 1;
        return g;
    }

    static int32_t _Signed24(uint32_t n)
    {
        n &= Mask;
        return (n & 0x800000) ? (int32_t)(n | 0xff000000) : (int32_t)n;
    }

    static uint32_t _Word32(uint8_t nSel)
    {
        uint32_t nLo = FpgaBus::ReadSelected( nSel );
        uint32_t nHi = FpgaBus::ReadSelected( (uint8_t)(nSel + 1) );
        return _Gray2Bin( nLo | (nHi << 16) );
    }

    // sum of the four up/down counters of a latched set (pins)
    static uint32_t _ReadPins(uint8_t nBase)
    {
        uint32_t nSum = 0;
        for ( int i = 0; i < 4; i++ )
            nSum += _Word32( (uint8_t)(nBase + 2*i) );
        return (uint32_t)(nSum * s_nPinSign) & Mask;
    }

    // one latched reading: position now, position at the last Z, Z counter,
    // errors (sampling clock decoder only)
    struct TSet
    {
        uint32_t nPos, nAtZ;
        uint16_t nZ;
        uint8_t nErr;
    };

    // 2.69: one latched set of the decoder in MCI with the window between
    // the last two Z (two latches, the same Z counter in both)
    struct TWin
    {
        uint32_t nPos, nAtZ, nPrev;     // positions (24 bit)
        uint16_t nZ;
        uint8_t nErr, nErrZ, nErrPrev;  // errors now, at the last Z, at the Z before
        uint32_t nSince, nBetween;      // samples since the last Z, between the two
    };

    static bool _ReadWin(TWin& w)
    {
        for ( int nTry = 0; nTry < 4; nTry++ )
        {
            w.nPos = _Word32( SelSync ) & Mask;            // latches the set
            w.nErr = (uint8_t)_Gray2Bin( FpgaBus::ReadSelected( SelSync + 2 ) );
            w.nAtZ = _Word32( SelSync + 3 ) & Mask;
            w.nZ = (uint16_t)_Gray2Bin( FpgaBus::ReadSelected( SelSync + 5 ) );
            w.nPrev = _Word32( SelSync + 6 ) & Mask;
            uint16_t w0 = FpgaBus::ReadSelected( SelWin );  // latches the window
            uint16_t w1 = FpgaBus::ReadSelected( SelWin + 1 );
            uint16_t w2 = FpgaBus::ReadSelected( SelWin + 2 );
            uint16_t w3 = FpgaBus::ReadSelected( SelWin + 3 );
            uint16_t nZ = (uint16_t)_Gray2Bin( FpgaBus::ReadSelected( SelPinsZ ) );
            w.nSince = w0 | ((uint32_t)(w1 & 0xff) << 16);
            w.nErrZ = (uint8_t)_Gray2Bin( w1 >> 8 );
            w.nBetween = w2 | ((uint32_t)(w3 & 0xff) << 16);
            w.nErrPrev = (uint8_t)_Gray2Bin( w3 >> 8 );
            if ( nZ == w.nZ )
                return true;                            // no Z between the two latches
        }
        return false;
    }

    static float _Seconds(uint32_t nSamples)
    {
        if ( nSamples >= 0xffffff )
            return -1.0f;                               // the counter stopped
        return (float)nSamples / s_fFs;
    }

    // pulse n (1, 2, ... since the start) closes a window
    static bool _Closes(uint16_t n)
    {
        if ( s_nZMode == ZGateCont )
            return n >= 2;
        return n >= 2 && (n & 1) == 0;
    }

    static void _GateStart(uint16_t nZ)
    {
        s_nGateZ0 = s_nGateLastZ = nZ;
        s_nWinFirst = s_nWinCount = 0;
        s_nWinClosed = s_nWinMissed = 0;
        s_bWinOpen = false;
        s_nOpenSteps = 0;
        s_fOpenSeconds = 0;
        s_nOpenErrors = 0;
    }

    static void _GateUpdate()
    {
        TWin w;
        if ( !_ReadWin( w ) )
            return;
        uint16_t nLast = (uint16_t)(s_nGateLastZ - s_nGateZ0);
        uint16_t nNow = (uint16_t)(w.nZ - s_nGateZ0);
        if ( nNow != nLast )
        {
            // pulses since the last read: the window of the last one is in
            // the FPGA, the windows closed by the others are lost
            for ( uint16_t n = (uint16_t)(nLast + 1); n != nNow; n++ )
                if ( _Closes( n ) )
                {
                    s_nWinClosed++;
                    s_nWinMissed++;
                }
            if ( _Closes( nNow ) )
            {
                TWindow& win = s_arrWin[(s_nWinFirst + s_nWinCount) % MaxWindows];
                if ( s_nWinCount < MaxWindows )
                    s_nWinCount++;
                else
                    s_nWinFirst = (s_nWinFirst + 1) % MaxWindows;
                s_nWinClosed++;
                win.nSteps = _Signed24( w.nAtZ - w.nPrev );
                win.fSeconds = _Seconds( w.nBetween );
                win.nErrors = (uint8_t)(w.nErrZ - w.nErrPrev);
                win.nNumber = (uint16_t)s_nWinClosed;
            }
            s_nGateLastZ = w.nZ;
        }
        s_bWinOpen = s_nZMode == ZGateCont ? nNow >= 1 : (nNow & 1) != 0;
        s_nOpenSteps = s_bWinOpen ? _Signed24( w.nPos - w.nAtZ ) : 0;
        s_fOpenSeconds = s_bWinOpen ? _Seconds( w.nSince ) : 0;
        s_nOpenErrors = s_bWinOpen ? (uint8_t)(w.nErr - w.nErrZ) : 0;
    }

    static void _ReadZOnly(TSet& s)
    {
        if ( s_bPins )
        {
            s.nPos = _ReadPins( SelPins );
            FpgaBus::ReadSelected( SelPinsAtZ );           // latches the Z counter
            s.nZ = (uint16_t)_Gray2Bin( FpgaBus::ReadSelected( SelPinsZ ) );
            s.nErr = 0;
        } else
        {
            s.nPos = _Word32( SelSync ) & Mask;            // latches the whole set
            s.nErr = (uint8_t)_Gray2Bin( FpgaBus::ReadSelected( SelSync + 2 ) );
            s.nZ = (uint16_t)_Gray2Bin( FpgaBus::ReadSelected( SelSync + 5 ) );
        }
    }

    static void _ReadAtZ(TSet& s)
    {
        if ( s_bPins && s_b269 )
        {
            // 2.69 does not capture the pins at Z: the position at Z = the
            // pins now - the steps of the decoder in MCI since Z (one latch)
            uint32_t nPins = _ReadPins( SelPins );
            uint32_t nPos = _Word32( SelSync ) & Mask;
            uint32_t nAtZ = _Word32( SelSync + 3 ) & Mask;
            s.nZ = (uint16_t)_Gray2Bin( FpgaBus::ReadSelected( SelSync + 5 ) );
            s.nAtZ = (nPins - (uint32_t)_Signed24( nPos - nAtZ )) & Mask;
            return;
        }
        if ( s_bPins )
        {
            s.nAtZ = _ReadPins( SelPinsAtZ );
            s.nZ = (uint16_t)_Gray2Bin( FpgaBus::ReadSelected( SelPinsZ ) );
        } else
        {
            // latch again, the position at Z and Z of the same moment
            FpgaBus::ReadSelected( SelSync );
            s.nAtZ = _Word32( SelSync + 3 ) & Mask;
            s.nZ = (uint16_t)_Gray2Bin( FpgaBus::ReadSelected( SelSync + 5 ) );
        }
    }

    static uint64_t _Clocks()
    {
        uint32_t nPrimask;
        __asm volatile ("mrs %0, primask\n cpsid i" : "=r"(nPrimask) :: "memory");
        uint32_t nTick = BIOS::SYS::GetTick();
        uint32_t nVal = Reg(SYST_VAL);
        if ( Reg(SCB_ICSR) & PENDSTSET )
        {
            nVal = Reg(SYST_VAL);
            nTick++;
        }
        __asm volatile ("msr primask, %0" :: "r"(nPrimask) : "memory");
        uint32_t nLoad = Reg(SYST_LOAD) & 0xffffff;
        return (uint64_t)nTick * (nLoad + 1) + (nLoad - (nVal & 0xffffff));
    }

    static void _StartGate()
    {
        s_nGatePos = s_nPos;
        s_nGateClocks = _Clocks();
        s_nGateTick = BIOS::SYS::GetTick();
        s_bRate = false;
    }

    // starts counting from the current state of the FPGA
    static void _Restart()
    {
        TSet s;
        _ReadZOnly( s );
        s_nLastRaw = s.nPos;
        s_nLastZRaw = s.nZ;
        s_nLastErrRaw = s.nErr;
        s_nPos = s_nBase = 0;
        s_nZ = s_nZBase = 0;
        s_nErr = s_nErrBase = 0;
        s_nErrTick = 0;
        s_rev.Reset();
        _StartGate();
        _GateStart( s.nZ );
    }

    static void _Update()
    {
        TSet s;
        _ReadZOnly( s );
        s_nPos += _Signed24( s.nPos - s_nLastRaw );
        s_nLastRaw = s.nPos;
        uint8_t nNewErr = (uint8_t)(s.nErr - s_nLastErrRaw);
        if ( nNewErr )
        {
            s_nErr += nNewErr;
            s_nLastErrRaw = s.nErr;
            s_nErrTick = BIOS::SYS::GetTick();
        }
        if ( s.nZ == s_nLastZRaw )
            return;
        if ( s_nZMode != ZIndex )
        {
            // Z is the gate: no revolutions (the windows: _GateUpdate)
            s_nZ += (uint16_t)(s.nZ - s_nLastZRaw);
            s_nLastZRaw = s.nZ;
            return;
        }

        // a new Z: the captured position, read twice for a consistent set
        TSet z1, z2;
        int nTry;
        for ( nTry = 0; nTry < 4; nTry++ )
        {
            _ReadAtZ( z1 );
            if ( s_bPins && s_b269 )
                break;          // one latch, the pins move between two reads
            _ReadAtZ( z2 );
            if ( z1.nAtZ == z2.nAtZ && z1.nZ == z2.nZ )
                break;
        }
        if ( nTry == 4 )
            return;
        uint16_t nNew = (uint16_t)(z1.nZ - s_nLastZRaw);
        s_nLastZRaw = z1.nZ;
        s_nZ += nNew;
        // the captured position relative to the current one
        int64_t nZPos = s_nPos - _Signed24( s.nPos - z1.nAtZ );
        if ( nNew )
            s_rev.Z( nZPos, nNew );
    }

    static void _Write(int nIndex, uint8_t nAddr, uint8_t nValue)
    {
        if ( s_arrReg[nIndex] == nValue )
            return;
        s_arrReg[nIndex] = nValue;
        FpgaBus::SetParam( nAddr, nValue );
    }

    static uint8_t _Clamp(int n, int nMin, int nMax)
    {
        return (uint8_t)(n < nMin ? nMin : n > nMax ? nMax : n);
    }

    // ------------------------------------------------------------------

    bool Available()
    {
        return true;
    }

    bool Start()
    {
        if ( s_bActive )
            return true;
        if ( FpgaBus::ReadSelected( SelId ) != Id )
        {
            s_eStatus = NoDecoder;
            return false;
        }
        for ( int i = 0; i < 5; i++ )
            s_arrReg[i] = 0xff;     // written again by Configure
        s_nInputs = 0xff;
        s_bPins = true;
        s_nPinSign = 1;
        s_b269 = FpgaBus::ReadSelected( SelId269 ) == Id269;
        s_bActive = true;
        s_eStatus = Running;
        s_nLastTick = BIOS::SYS::GetTick();
        _Restart();
        return true;
    }

    void Stop()
    {
        if ( s_bActive )
            _Write( 0, RegCtrl, 0x0e );     // A = C, B = D, Z off (power up state)
        s_bActive = false;
        s_bRate = false;
        if ( s_eStatus == Running )
            s_eStatus = Off;
    }

    bool Active()
    {
        return s_bActive;
    }

    EStatus Status()
    {
        return s_eStatus;
    }

    bool ByPins()
    {
        return s_bPins;
    }

    void Configure(int nA, int nB, int nZ, bool bZActiveLow,
                   int nThr1, int nHys1, int nThr2, int nHys2)
    {
        if ( !s_bActive )
            return;
        bool bZ = nZ >= Ch1 && nZ <= Ch4;
        uint8_t nInputs = (uint8_t)((nA & 3) | ((nB & 3) << 2) | ((bZ ? nZ : 4) << 4));
        // thresholds first: a new input must not see an old threshold
        _Write( 1, RegThr1, _Clamp( nThr1, 0, 255 ) );
        _Write( 2, RegHys1, _Clamp( nHys1, 1, 64 ) );
        _Write( 3, RegThr2, _Clamp( nThr2, 0, 255 ) );
        _Write( 4, RegHys2, _Clamp( nHys2, 1, 64 ) );
        uint8_t nCtrl = (uint8_t)((nA & 3) | ((nB & 3) << 2) | ((bZ ? nZ & 3 : 0) << 4) |
            (bZ ? 0x40 : 0) | (bZActiveLow ? 0x80 : 0));
        _Write( 0, RegCtrl, nCtrl );
        if ( nInputs != s_nInputs )
        {
            s_nInputs = nInputs;
            s_bPins = (nA == Ch3 && nB == Ch4) || (nA == Ch4 && nB == Ch3);
            s_nPinSign = nA == Ch4 ? -1 : 1;
            _Restart();
        }
    }

    void Reset()
    {
        if ( !s_bActive )
            return;
        _Update();
        s_nBase = s_nPos;
        s_nZBase = s_nZ;
        s_nErrBase = s_nErr;
        s_nErrTick = 0;
        s_rev.missed = s_rev.odd = 0;   // the revolution stays known
        _StartGate();
        ClearWindows();
    }

    int64_t Position()
    {
        return s_bActive ? s_nPos - s_nBase : 0;
    }

    uint32_t ZCount()
    {
        return s_bActive ? s_nZ - s_nZBase : 0;
    }

    uint32_t MissedZ()
    {
        return s_bActive ? s_rev.missed : 0;
    }

    uint32_t OddZ()
    {
        return s_bActive ? s_rev.odd : 0;
    }

    bool RevConfirmed()
    {
        return s_bActive && s_rev.confirmed;
    }

    uint32_t Errors()
    {
        return s_bActive ? s_nErr - s_nErrBase : 0;
    }

    uint32_t LastErrorTick()
    {
        return s_nErrTick;
    }

    bool InRev(int64_t& nSteps)
    {
        nSteps = 0;
        return s_bActive && s_rev.InRev( s_nPos, nSteps );
    }

    bool PerRev(int32_t& nSteps)
    {
        nSteps = (int32_t)s_rev.PerRev();
        return s_bActive && s_rev.haveRev;
    }

    bool Rate(float& fSteps)
    {
        fSteps = s_fRate;
        return s_bActive && s_bRate;
    }

    bool Windows()
    {
        return s_bActive && s_b269;
    }

    void SetZMode(int nMode, float fSampleRate)
    {
        if ( fSampleRate > 0 )
            s_fFs = fSampleRate;
        if ( nMode == s_nZMode )
            return;
        s_nZMode = nMode;
        if ( s_bActive )
        {
            ClearWindows();
            s_rev.Reset();
        }
    }

    int WindowCount()
    {
        return s_nWinCount;
    }

    const TWindow& WindowAt(int i)
    {
        return s_arrWin[(s_nWinFirst + i) % MaxWindows];
    }

    uint32_t WindowsClosed()
    {
        return s_nWinClosed;
    }

    uint32_t WindowsMissed()
    {
        return s_nWinMissed;
    }

    bool WindowOpen(int32_t& nSteps, float& fSeconds, uint32_t& nErrors)
    {
        nSteps = s_nOpenSteps;
        fSeconds = s_fOpenSeconds;
        nErrors = s_nOpenErrors;
        return s_bActive && s_b269 && s_nZMode != ZIndex && s_bWinOpen;
    }

    void ClearWindows()
    {
        // pulse 1 is the next one (it opens a window)
        uint16_t nZ = 0;
        if ( s_bActive && s_b269 )
        {
            TWin w;
            if ( _ReadWin( w ) )
                nZ = w.nZ;
        }
        _GateStart( nZ );
    }

    void Tick()
    {
        if ( !s_bActive )
            return;
        uint32_t nNow = BIOS::SYS::GetTick();
        if ( s_nZMode != ZIndex && s_b269 && nNow - s_nLastGateTick >= 20 )
        {
            // the windows: read often, a window is lost when two pulses
            // come between two reads
            s_nLastGateTick = nNow;
            _GateUpdate();
        }
        if ( nNow - s_nLastTick < 100 )
            return;
        s_nLastTick = nNow;
        _Update();
        if ( nNow - s_nGateTick < 1000 )
            return;
        uint64_t nClocks = _Clocks();
        uint64_t dClocks = nClocks - s_nGateClocks;
        uint32_t nLoad = Reg(SYST_LOAD) & 0xffffff;
        if ( dClocks > 0 )
        {
            float fSeconds = (float)dClocks / ((float)(nLoad + 1) * 1000.0f);
            s_fRate = (float)(s_nPos - s_nGatePos) / fSeconds;
            s_bRate = true;
        }
        s_nGatePos = s_nPos;
        s_nGateClocks = nClocks;
        s_nGateTick = nNow;
    }
#else
    bool Available() { return false; }
    bool Start() { return false; }
    void Stop() {}
    bool Active() { return false; }
    EStatus Status() { return Off; }
    void Configure(int, int, int, bool, int, int, int, int) {}
    bool ByPins() { return false; }
    void Reset() {}
    void Tick() {}
    int64_t Position() { return 0; }
    uint32_t ZCount() { return 0; }
    uint32_t MissedZ() { return 0; }
    uint32_t OddZ() { return 0; }
    bool RevConfirmed() { return false; }
    uint32_t Errors() { return 0; }
    uint32_t LastErrorTick() { return 0; }
    bool InRev(int64_t& n) { n = 0; return false; }
    bool PerRev(int32_t& n) { n = 0; return false; }
    bool Rate(float& f) { f = 0; return false; }
    bool Windows() { return false; }
    void SetZMode(int, float) {}
    int WindowCount() { return 0; }
    const TWindow& WindowAt(int) { static TWindow w; return w; }
    uint32_t WindowsClosed() { return 0; }
    uint32_t WindowsMissed() { return 0; }
    bool WindowOpen(int32_t& n, float& f, uint32_t& e) { n = 0; f = 0; e = 0; return false; }
    void ClearWindows() {}
#endif
}
