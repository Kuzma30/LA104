#pragma once
// Protocol decoders of the logic analyzer, the protocols of the oscilloscope
// (58_gabmini Decode): UART, LIN, I2C, SPI, 1-Wire, CAN, WS2812, NEC IR,
// PS/2, pulse width, edge counter, quadrature encoder, USB, cam switch of a
// press (the angles of the edges of up to 4 sensors, see Cam()), GPS (NMEA
// 0183 sentences and UBX frames on a UART, PPS, see GpsByte()) (the core is
// shared with the oscilloscope: ../../common/usbdecode.h). Input: the event
// list of la.h (state << 28 | first sample), so a capture of up to 67 M
// samples is decoded without a sample buffer. Output: frames (first / end
// sample, value, lane, kind, flags). Also the text of a frame and the
// protocol trigger (a condition on the frames of a capture).
// No hardware access (host tests: test/test_decode.cpp).

#include <stdint.h>
#include <string.h>
#include <stddef.h>
#include "la.h"
#include "../../common/usbdecode.h"
#include "../../common/quadrev.h"

namespace Dec
{
  enum EProto { POff, PUart, PLin, PI2c, PSpi, POneWire, PCan, PWs2812, PNec, PPs2,
    PPulse, PCounter, PEncoder, PUsb, PCam, PGps, Protos };
  enum { MaxRoles = 4 };

  enum EKind { Data, AddrW, AddrR, Start, Restart, Stop, Break, Sync, Pid, Checksum,
    Reset, Presence, CanId, CanDlc, CanCrc, CanAck, Color, Leader, Repeat, NecAddr,
    NecCmd, Pulse, Count, QuadRun, QuadZ, QuadErr, StuffErr,
    UsbItem,                  // USB: aux = Usb::EKind, v its value (bytes are Data)
    CamEdge, CamRev, CamSum, CamAdj, CamNote,     // cam switch, see Cam()
    GpsHead, GpsField, GpsCk, GpsUbx, GpsPps };    // GPS, see GpsByte()
  // flags; Data aux: number of bits | the bits below
  enum { FlErr = 1, FlNack = 2, FlPoint = 4, FlPar = 8, FlFirst = 16 };
  enum { AuxRom = 0x100, AuxFunc = 0x200, AuxBadSlot = 0x400 };
  enum ECountEdge { EdgeRise, EdgeFall, EdgeBoth };

  struct TFrame
  {
    uint32_t t0, t1;          // samples: first, last (t0 == t1: a point)
    uint32_t v;
    uint16_t aux;
    uint8_t kind;
    uint8_t lane : 2, flags : 6;
  };

  // ------------------------------------------------------------ settings
  // lanes: 0 A, 1 B, 2 C, 3 D, -1 none (NP: protocols, the older layouts
  // have fewer)
  template <int NP> struct TCfgT
  {
    uint32_t magic;
    int8_t proto;
    int8_t lane[NP][MaxRoles];
    int8_t inv[NP];
    int8_t uartBaud, uartBits, uartParity, uartStop;   // uartBits 5..9, uartStop 1..2
    int8_t linBaud;
    int8_t spiMode, spiBits, spiLsb;                    // spiBits 4..32
    int8_t canRate;
    int8_t wsOrder;                                     // 0 GRB, 1 RGB
    int8_t cntEdge;
    int8_t quadRes, quadDir;                            // 0 x4, 1 x2, 2 x1
    int8_t fmt;                                         // 0 hex, 1 decimal, 2 ASCII
    // protocol trigger: condition (per protocol, 0 off), value, mask, then
    // (0 off: the next frame of the lane equals thenValue), occurrence
    int8_t tCond[NP];
    int8_t tThen;
    uint8_t tNth;
    uint32_t tValue, tMask, tThenValue;
    int8_t usbSpeed;                                    // Usb::ESpeed: auto, full, low
    // cam switch: per sensor up to 3 intervals with metal in front of the
    // sensor (the lines of the diagram), on / off angle in 0.1 deg
    // (camOn == camOff: unused); reference edge camRef = sensor * 6 +
    // interval * 2 + (0 on, 1 off), its angle corrected by camCal (0.01 deg,
    // calibrated) or by the fit to all edges of the capture (camAuto)
    int16_t camOn[MaxRoles][3], camOff[MaxRoles][3];
    int16_t camCal;
    int8_t camTol;                                      // 0.1 deg
    int8_t camRef, camAuto;
  };
  typedef TCfgT<Protos> TCfg;
  const uint32_t CfgMagic = 0x4c444335;   // "LDC5" (LDC4: without GPS, LDC3: without the cam switch, LDC2: without USB)

  static const uint32_t RateUart[] = { 0, 300, 600, 1200, 2400, 4800, 9600, 14400, 19200,
    28800, 31250, 38400, 57600, 76800, 115200, 230400, 250000, 460800, 500000, 921600,
    1000000, 1500000, 2000000, 3000000, 4000000 };
  enum { RateUartN = sizeof(RateUart) / sizeof(RateUart[0]) };
  static const uint32_t RateLin[] = { 0, 2400, 9600, 10417, 19200 };
  enum { RateLinN = sizeof(RateLin) / sizeof(RateLin[0]) };
  static const uint32_t RateCan[] = { 0, 10000, 20000, 33333, 50000, 83333, 100000, 125000,
    250000, 500000, 800000, 1000000 };
  enum { RateCanN = sizeof(RateCan) / sizeof(RateCan[0]) };

  static const char* const ProtoName[Protos] = { "Dec off", "UART", "LIN", "I2C", "SPI",
    "1-Wire", "CAN", "WS2812", "NEC IR", "PS/2", "Pulse", "Counter", "Encoder", "USB", "Cam switch", "GPS NMEA" };
  // role names (nullptr: not used), short names (lane labels)
  static const char* const RoleName[Protos][MaxRoles] = {
    { nullptr, nullptr, nullptr, nullptr }, { "RX", "TX", nullptr, nullptr },
    { "Bus", nullptr, nullptr, nullptr }, { "SCL", "SDA", nullptr, nullptr },
    { "CLK", "MOSI", "MISO", "CS" }, { "DQ", nullptr, nullptr, nullptr },
    { "RX", nullptr, nullptr, nullptr }, { "DIN", nullptr, nullptr, nullptr },
    { "IR", nullptr, nullptr, nullptr }, { "CLK", "DATA", nullptr, nullptr },
    { "In", nullptr, nullptr, nullptr }, { "In", nullptr, nullptr, nullptr },
    { "A", "B", "Z", nullptr }, { "D+", "D-", nullptr, nullptr }, { "S1", "S2", "S3", "S4" },
    { "RX", "TX", "PPS", nullptr } };
  static const char* const RoleShort[Protos][MaxRoles] = {
    { "", "", "", "" }, { "RX", "TX", "", "" }, { "LN", "", "", "" }, { "CL", "DA", "", "" },
    { "CK", "MO", "MI", "CS" }, { "1W", "", "", "" }, { "CN", "", "", "" }, { "WS", "", "", "" },
    { "IR", "", "", "" }, { "CK", "DA", "", "" }, { "PW", "", "", "" }, { "CT", "", "", "" },
    { "QA", "QB", "QZ", "" }, { "D+", "D-", "", "" }, { "S1", "S2", "S3", "S4" }, { "RX", "TX", "PP", "" } };

  inline bool RoleOptional(int p, int r)
  {
    return (p == PUart) || (p == PSpi && r >= 1) || (p == PEncoder && r == 2) || p == PCam || p == PGps;
  }
  inline bool HasInvert(int p)
  {
    return p == PUart || p == PLin || p == PCan || p == PNec || p == PPulse || p == PEncoder || p == PCam || p == PGps;
  }

  inline void Defaults(TCfg& c)
  {
    memset(&c, 0, sizeof(c));
    c.magic = CfgMagic;
    for (int p = 0; p < Protos; p++)
      for (int r = 0; r < MaxRoles; r++)
        c.lane[p][r] = !RoleName[p][r] ? -1 : r == 0 ? 2 : r == 1 ? 3 : -1;
    c.lane[PSpi][2] = 0;                  // MISO A, CS B
    c.lane[PSpi][3] = 1;
    c.lane[PEncoder][2] = -1;
    c.lane[PGps][1] = -1;                 // GPS: RX C (TX, PPS off)
    c.inv[PNec] = 1;                      // IR receivers: active low
    c.uartBits = 8; c.uartStop = 1;
    c.spiBits = 8;
    c.tNth = 1;
    c.tMask = 0xffffffff;
    // cam switch: A..D, the diagram of a crank press (SQ1, SQ2, SQ13, SQ14)
    for (int r = 0; r < MaxRoles; r++) c.lane[PCam][r] = (int8_t)r;
    static const int16_t on[MaxRoles][3] = { { 2440, 1330, 0 }, { 2440, 0, 0 }, { 400, 0, 0 }, { 2510, 0, 0 } };
    static const int16_t off[MaxRoles][3] = { { 420, 2260, 0 }, { 2260, 0, 0 }, { 2470, 0, 0 }, { 1630, 0, 0 } };
    memcpy(c.camOn, on, sizeof(on));
    memcpy(c.camOff, off, sizeof(off));
    c.camTol = 20;                        // 2.0 deg
    c.camRef = 1 * 6 + 0;                 // S2 on (244 deg)
    c.camAuto = 1;
  }

  // the saved settings (LDC5, or LDC4 without GPS: its fields, the rest
  // default); false: none
  inline bool Load(const void* p, TCfg& c)
  {
    typedef TCfgT<Protos - 1> T4;
    const uint8_t* b = (const uint8_t*)p;
    uint8_t* d = (uint8_t*)&c;
    uint32_t m;
    memcpy(&m, b, 4);
    if (m == CfgMagic) { memcpy(&c, p, sizeof(c)); }
    else if (m == 0x4c444334)
    {
      Defaults(c);
#define LDC4(f, n) memcpy(d + offsetof(TCfg, f), b + offsetof(T4, f), n)
      LDC4(proto, 1);
      LDC4(lane, sizeof(T4::lane));
      LDC4(inv, sizeof(T4::inv));
      LDC4(uartBaud, offsetof(T4, tCond) - offsetof(T4, uartBaud));
      LDC4(tCond, sizeof(T4::tCond));
      LDC4(tThen, 2);                        // tThen, tNth, (padding), tValue..
      LDC4(tValue, sizeof(T4) - offsetof(T4, tValue));
#undef LDC4
    }
    else return false;
    return c.proto >= 0 && c.proto < Protos;
  }

  // ------------------------------------------------------------ cam switch
  // angles in 0.01 deg
  inline int CamWrap(int a) { a %= 36000; return a < 0 ? a + 36000 : a; }
  inline int CamDiff(int a, int b) { int d = CamWrap(a - b); return d >= 18000 ? d - 36000 : d; }
  // nominal edge k = sensor * 6 + interval * 2 + (0 on, 1 off): used?
  inline bool CamUsed(const TCfg& c, int k)
  {
    if (k < 0 || k >= MaxRoles * 6) return false;
    int r = k / 6, iv = (k % 6) / 2, a = c.camOn[r][iv], b = c.camOff[r][iv];
    return a != b && a >= 0 && a < 3600 && b >= 0 && b < 3600;
  }
  inline int CamNominal(const TCfg& c, int k)
  {
    int r = k / 6, iv = (k % 6) / 2;
    return ((k & 1) ? c.camOff[r][iv] : c.camOn[r][iv]) * 10;
  }

  // ------------------------------------------------------------ output
  struct TOut
  {
    TFrame* f;
    int cap;
    int n = 0;
    bool overflow = false;
    TOut(TFrame* frames, int nMax) : f(frames), cap(nMax) {}
    bool Add(uint32_t t0, uint32_t t1, int kind, uint32_t v, int lane, int flags = 0, int aux = 0)
    {
      if (n >= cap) { overflow = true; return false; }
      if (t1 < t0) t1 = t0;
      TFrame& r = f[n++];
      r.t0 = t0; r.t1 = t1; r.v = v; r.aux = (uint16_t)aux; r.kind = (uint8_t)kind;
      r.lane = (uint8_t)lane; r.flags = (uint8_t)flags;
      return true;
    }
  };

  // statistics of the last decode
  struct TStats
  {
    uint32_t baud;            // detected or set rate (UART, LIN, CAN), 0 n/a
    uint32_t edges;           // Counter: all counted edges
    bool slow;                // sample rate too low
    bool noLane;              // a required lane is missing
    // Encoder (x4 steps)
    int32_t steps, perRev, inRev;
    uint32_t qEdges, zCount, qErrors;
    bool havePerRev, haveZ;
    float qRate;              // steps / s
    // common/quadrev.h: revolution robust to missed Z; duty of A / B (0.1 %,
    // -1 unknown), phase of B against A (0.1 deg, 900: A leads B), medians
    bool revConfirmed, havePhase, resolved;
    uint32_t missedZ;
    int16_t dutyA, dutyB, phase;
    // Cam: revolutions at a steady speed, median period (samples), largest
    // deviation of a period from it (0.1 %), correction fitted to all edges
    // (0.01 deg, the value to calibrate with), nominal edges out of the
    // tolerance, largest mean deviation (0.01 deg), edges not in the diagram
    uint32_t camRevs, camPeriod, camUneven;
    int32_t camFit, camOut, camMaxDev, camExtra;
    bool camRefBad;           // the reference edge is not once per revolution
    // GPS: sentences (with a checksum), bad ones (checksum, cut), UBX frames,
    // the last time of day (ms, -1 none), fix (RMC status 'A' / 'V', or the
    // GGA quality 0..8, or the GSA fix 1..3 as '1'..'3', 0 unknown),
    // satellites in use, PPS edges, PPS -> next sentence (samples, last)
    uint32_t gpsSent, gpsBad, gpsUbx;
    int32_t gpsTime;
    int8_t gpsFix, gpsQual, gpsSats;
    uint32_t gpsPps, gpsPpsDelay;
  };

  // ------------------------------------------------------------ lines
  struct TLine
  {
    const uint32_t* ev = nullptr;
    int n = 0;
    uint32_t end = 0;
    int mask = 0, inv = 0;
    bool valid = false;
    int lane = -1;

    int Lv(int i) const { return ((La::State(ev[i]) & mask) ? 1 : 0) ^ inv; }
    int L(uint32_t t) const { return Lv(La::Find(ev, n, t)); }
    uint32_t T(int i) const { uint32_t t = La::Time(ev[i]); return t < end ? t : end; }
    // first sample >= from with the level (end: none)
    uint32_t Find(uint32_t from, int level) const
    {
      if (from >= end) return end;
      int i = La::Find(ev, n, from);
      if (Lv(i) == level) return from;
      for (i++; i < n; i++)
        if (Lv(i) == level) return T(i);
      return end;
    }
    // first sample > from with another level (end: none)
    uint32_t NextChange(uint32_t from) const
    {
      if (from >= end) return end;
      int i = La::Find(ev, n, from);
      int l = Lv(i);
      for (i++; i < n; i++)
        if (Lv(i) != l) return T(i);
      return end;
    }
  };

  inline int Popcount(uint32_t v) { int n = 0; while (v) { n += v & 1; v >>= 1; } return n; }

  class CDecoder
  {
  public:
    const uint32_t* ev;
    int n;
    uint32_t end;
    float fs;
    const TCfg& c;
    TOut& o;
    TStats& st;

    CDecoder(const uint32_t* e, int ne, uint32_t nEnd, float rate, const TCfg& cfg, TOut& out, TStats& s)
      : ev(e), n(ne), end(nEnd), fs(rate), c(cfg), o(out), st(s) {}

    TLine Line(int role, bool invert = false) const
    {
      TLine l;
      int lane = c.lane[(int)c.proto][role];
      l.ev = ev; l.n = n; l.end = end;
      l.valid = lane >= 0 && lane < 4;
      static const int bit[4] = { 4, 8, 1, 2 };   // lane -> state bit
      l.mask = l.valid ? bit[lane] : 0;
      l.inv = invert ? 1 : 0;
      l.lane = lane;
      return l;
    }

    // ---------------------------------------------------------- bit rate
    // the shortest runs (> 1 sample), then all runs up to 10 bits as whole
    // numbers of bits; 0: no signal
    float EstimateBit(const TLine& ln)
    {
      uint32_t nLimit = 1;
      for (int iter = 0; iter < 8; iter++)
      {
        uint32_t nMin = 0xffffffff;
        uint32_t p = ln.NextChange(0);
        while (true)
        {
          uint32_t q = ln.NextChange(p);
          if (q >= end) break;
          if (q - p > nLimit && q - p < nMin) nMin = q - p;
          p = q;
        }
        if (nMin == 0xffffffff)
          return 0;
        uint32_t nHigh = nMin + nMin * 3 / 10 + 1;
        uint32_t nRuns = 0;
        uint64_t nSum = 0;
        p = ln.NextChange(0);
        while (true)
        {
          uint32_t q = ln.NextChange(p);
          if (q >= end) break;
          if (q - p >= nMin && q - p <= nHigh) { nRuns++; nSum += q - p; }
          p = q;
        }
        if (nRuns >= 2)
        {
          float fBit = (float)nSum / nRuns;
          for (int pass = 0; pass < 2; pass++)
          {
            uint64_t sumL = 0, sumN = 0;
            p = ln.NextChange(0);
            while (true)
            {
              uint32_t q = ln.NextChange(p);
              if (q >= end) break;
              uint32_t k = (uint32_t)((q - p) / fBit + 0.5f);
              if (k >= 1 && k <= (pass ? 10u : 3u)) { sumL += q - p; sumN += k; }
              p = q;
            }
            if (sumN) fBit = (float)sumL / sumN;
          }
          return fBit;
        }
        nLimit = nMin;
      }
      return 0;
    }

    // samples per bit: the rate, or detected and rounded to the table (5 %)
    float BitLength(const TLine& ln, uint32_t rate, const uint32_t* table, int nTable)
    {
      if (rate) { st.baud = rate; return fs / rate; }
      float fBit = EstimateBit(ln);
      if (fBit <= 0) return 0;
      float fRate = fs / fBit;
      for (int i = 1; i < nTable; i++)
        if (fRate > table[i] * 0.95f && fRate < table[i] * 1.05f)
        {
          st.baud = table[i];
          return fs / table[i];
        }
      st.baud = (uint32_t)(fRate + 0.5f);
      return fBit;
    }

    // ---------------------------------------------------------- UART
    void UartLine(const TLine& ln, int nBits, int nParity, int nStop, float fBit)
    {
      const uint64_t bt = (uint32_t)(fBit * 256.0f + 0.5f);   // samples << 8
      const int nFrame = 1 + nBits + (nParity ? 1 : 0) + nStop;
      uint32_t i = 0;
      while (!o.overflow)
      {
        i = ln.Find(i, 1);
        i = ln.Find(i, 0);
        if (i >= end) break;
        uint32_t s0 = i;
        uint64_t base = (uint64_t)s0 << 8;
        auto at = [&](int k) { return (uint32_t)((base + (uint64_t)(2 * k + 1) * bt / 2) >> 8); };
        if (at(nFrame - 1) >= end) break;
        if (ln.L(at(0))) { i = s0 + 1; continue; }         // a glitch
        uint32_t v = 0;
        for (int k = 0; k < nBits; k++)
          if (ln.L(at(1 + k))) v |= 1u << k;
        int k = 1 + nBits, pb = 0;
        bool bPar = false;
        if (nParity)
        {
          pb = ln.L(at(k++));
          int ones = Popcount(v) + pb;
          bPar = nParity == 1 ? (ones & 1) : !(ones & 1);
        }
        bool bStop = true;
        for (int j = 0; j < nStop; j++)
          if (!ln.L(at(k + j))) bStop = false;
        if (v == 0 && !bStop && !pb)
        {
          uint32_t e = ln.Find(at(k), 1);                 // break: low for the frame
          if (gps) GpsAbort(true);
          else o.Add(s0, e - 1, Break, 0, ln.lane);
          i = e;
          continue;
        }
        uint32_t s1 = (uint32_t)((base + (uint64_t)nFrame * bt) >> 8) - 1;
        if (gps) GpsByte(v, s0, s1, !bStop, ln.lane);
        else o.Add(s0, s1, Data, v, ln.lane, (bStop ? 0 : FlErr) | (bPar ? FlPar : 0), nBits);
        i = at(k + nStop - 1);                            // middle of the last stop bit
      }
    }

    bool Uart(bool lin)
    {
      TLine rx = Line(0, c.inv[(int)c.proto]);
      TLine tx = lin ? TLine() : Line(1, c.inv[(int)c.proto]);
      if (!rx.valid && !tx.valid) { st.noLane = true; return false; }
      uint32_t rate = lin ? RateLin[(int)c.linBaud] : RateUart[(int)c.uartBaud];
      float fBit = rx.valid ? (lin ? BitLength(rx, rate, RateLin, RateLinN) : BitLength(rx, rate, RateUart, RateUartN)) : 0;
      if (fBit == 0 && tx.valid)
        fBit = BitLength(tx, rate, RateUart, RateUartN);
      if (fBit == 0) return false;
      if (fBit < 2.5f) { st.slow = true; return false; }
      if (lin || gps)
      {
        // LIN, GPS: 8N1 (GPS: both lanes, the sentence cut by the end of the
        // capture is dropped)
        if (rx.valid) UartLine(rx, 8, 0, 1, fBit);
        g.st = 0;
        if (tx.valid && gps) UartLine(tx, 8, 0, 1, fBit);
        g.st = 0;
        return true;
      }
      if (rx.valid) UartLine(rx, c.uartBits, c.uartParity, c.uartStop, fBit);
      if (tx.valid) UartLine(tx, c.uartBits, c.uartParity, c.uartStop, fBit);
      return true;
    }

    // ---------------------------------------------------------- LIN
    uint8_t LinChecksum(int from, int to, int seed)
    {
      int sum = seed;
      for (int j = from; j < to; j++)
      {
        if (o.f[j].kind != Data) continue;
        sum += o.f[j].v & 0xff;
        if (sum > 255) sum -= 255;
      }
      return (uint8_t)~sum;
    }

    void LinClose(int nFirst, int nLast, int nPid, bool closed)
    {
      if (nFirst < 0 || nLast < nFirst) return;
      TFrame& a = o.f[nLast];
      uint8_t cs = a.v & 0xff;
      int aux = LinChecksum(nFirst, nLast, 0) == cs ? 1 : (nPid >= 0 && LinChecksum(nFirst, nLast, nPid) == cs) ? 2 : 0;
      if (aux || closed)
      {
        a.kind = Checksum;
        a.aux = (uint16_t)aux;
        if (!aux) a.flags |= FlErr;
      }
    }

    void PostLin(int from)
    {
      int state = 0, nPid = -1, nFirst = -1, nLast = -1;
      for (int j = from; j < o.n; j++)
      {
        TFrame& a = o.f[j];
        if (a.kind == Break)
        {
          if (state == 3) LinClose(nFirst, nLast, nPid, true);
          state = 1; nPid = -1; nFirst = -1; nLast = -1;
          continue;
        }
        if (a.kind != Data) continue;
        switch (state)
        {
          case 1:
            a.kind = Sync;
            if ((a.v & 0xff) != 0x55) a.flags |= FlErr;
            state = 2;
            break;
          case 2:
          {
            a.kind = Pid;
            int id = a.v & 0x3f;
            int p0 = (id ^ (id >> 1) ^ (id >> 2) ^ (id >> 4)) & 1;
            int p1 = !(((id >> 1) ^ (id >> 3) ^ (id >> 4) ^ (id >> 5)) & 1);
            if ((int)(a.v & 0xff) != (id | (p0 << 6) | (p1 << 7))) a.flags |= FlErr;
            nPid = a.v & 0xff;
            state = 3;
            break;
          }
          case 3:
            if (nFirst < 0) nFirst = j;
            nLast = j;
            break;
        }
      }
      if (state == 3) LinClose(nFirst, nLast, nPid, false);
    }

    // ---------------------------------------------------------- GPS
    // NMEA 0183 on the UART (8N1) of the receiver (RX) and to it (TX): a
    // sentence $ttsss,f1,f2,...*hh<CR><LF> gives a head frame ($ and the
    // address), the frames of the known fields (aux: the code below, over
    // the characters of the field) and the checksum frame. UBX (B5 62 class
    // id length payload ck_a ck_b): one frame. Fields by sentence, the code
    // of field k is map[k] ('-' none):
    //   T time hhmmss.sss -> ms of the day   S status A / V
    //   Y / X latitude / longitude with the next field (N S / E W) -> 1e-7 deg
    //   K speed kn, M speed km/h, C course deg, H / P / V HDOP / PDOP / VDOP,
    //   A altitude m (all x100, A x10)   D date -> day | month << 8 | year << 16
    //   Q GGA quality, N satellites in use, F GSA fix 1..3, U GSA satellites
    //   (count), G GSV message | count << 8, I in view, Z satellite PRN |
    //   elevation << 8 | azimuth << 15 | SNR << 24 (127: no SNR)
    struct TGps
    {
      int st = 0;                 // 0 idle, 1 fields, 2 checksum, 3 UBX, 4 0xB5 seen
      int k, fn, head, lane, nck;
      uint8_t x, ck;
      uint32_t t0, ft0, ft1;
      char fb[20];
      const char* map;
      int32_t pv, gp[4];          // latitude / longitude, GSV satellite
      int32_t sTime;              // the stats of the sentence, kept when its checksum is good
      int8_t sFix, sQual, sSats;
      uint32_t pt0, gt0;
      int ng, used;
      uint16_t ulen, un;          // UBX length, bytes so far
      uint8_t ua, ub, ucls, uid;
    } g;
    bool gps = false;

    static int32_t GpsFix(const char* p, int n, int dec, bool* ok = nullptr)
    {
      bool neg = n > 0 && *p == '-', dot = false, any = false;
      int32_t v = 0;
      int d = 0;
      for (int i = neg ? 1 : 0; i < n; i++)
      {
        char ch = p[i];
        if (ch == '.') { dot = true; continue; }
        if (ch < '0' || ch > '9') break;
        any = true;
        if (dot && d >= dec) continue;
        v = v * 10 + (ch - '0');
        if (dot) d++;
      }
      for (; d < dec; d++) v *= 10;
      if (ok) *ok = any;
      return neg ? -v : v;
    }

    void GpsAdd(int code, int32_t v, uint32_t t0, uint32_t t1, int fl = 0)
    {
      o.Add(t0, t1, GpsField, (uint32_t)v, g.lane, fl, code);
    }

    // a field ended: k, characters fb[0..fn) at ft0..ft1
    void GpsField_()
    {
      const char* f = g.fb;
      int n = g.fn, k = g.k;
      if (k == 0)
      {
        // the address: talker (2) + sentence (3), or a proprietary one
        uint32_t v = 0;
        for (int i = 2; i < 5 && i < n; i++) v = v << 8 | (uint8_t)f[i];
        g.head = o.n;
        o.Add(g.t0, n ? g.ft1 : g.t0, GpsHead, v, g.lane, 0, n >= 2 ? (uint8_t)f[0] << 8 | (uint8_t)f[1] : 0);
        static const char* const maps[] = { "RMC-TSYhXhKCD", "GGA-TYhXhQNHA", "GLL-YhXhTS", "VTG-C---K-M",
          "GSA--FuuuuuuuuuuuuPHV", "ZDA-Tddd", "GSV-ggIssssssssssssssss" };
        g.map = "";
        if (n == 5 && f[0] != 'P')
          for (const char* m : maps)
            if (m[0] == f[2] && m[1] == f[3] && m[2] == f[4]) g.map = m + 3;
        g.ng = 0; g.used = 0;
        return;
      }
      int len = (int)strlen(g.map);
      if (k >= len) return;
      char code = g.map[k];
      bool ok;
      switch (code)
      {
        case 'T':
          if (n >= 6)
          {
            int32_t ms = (((f[0] - '0') * 10 + f[1] - '0') * 60 + (f[2] - '0') * 10 + f[3] - '0') * 60000 + GpsFix(f + 4, n - 4, 3);
            GpsAdd('T', ms, g.ft0, g.ft1);
            g.sTime = ms;
          }
          break;
        case 'S': case 'Q': case 'N': case 'F': case 'I':
        {
          if (!n) break;
          int32_t v = code == 'S' ? f[0] : GpsFix(f, n, 0);
          bool nofix = (code == 'S' && v != 'A') || (code == 'Q' && !v) || (code == 'F' && v < 2);
          GpsAdd(code, v, g.ft0, g.ft1, nofix ? FlNack : 0);
          if (code == 'S' || code == 'F') g.sFix = code == 'S' ? f[0] : (char)('0' + v);
          if (code == 'Q') g.sQual = (int8_t)v;
          if (code == 'N') g.sSats = (int8_t)v;
          break;
        }
        case 'Y': case 'X':
        {
          int dd = code == 'Y' ? 2 : 3;
          g.pv = 0x7fffffff;
          if (n > dd)
          {
            int32_t deg = GpsFix(f, dd, 0), m5 = GpsFix(f + dd, n - dd, 5);
            g.pv = deg * 10000000 + m5 * 10 / 6;
            g.pt0 = g.ft0;
          }
          break;
        }
        case 'h':
          if (g.pv != 0x7fffffff && n)
            GpsAdd(g.map[k - 1], f[0] == 'S' || f[0] == 'W' ? -g.pv : g.pv, g.pt0, g.ft1);
          g.pv = 0x7fffffff;
          break;
        case 'K': case 'M': case 'C': case 'H': case 'P': case 'V': case 'A':
        {
          int32_t v = GpsFix(f, n, code == 'A' ? 1 : 2, &ok);
          if (ok) GpsAdd(code, v, g.ft0, g.ft1);
          break;
        }
        case 'D':
          if (n >= 6)
            GpsAdd('D', GpsFix(f, 2, 0) | GpsFix(f + 2, 2, 0) << 8 | GpsFix(f + 4, 2, 0) << 16, g.ft0, g.ft1);
          break;
        case 'd':                       // ZDA day, month, year
          if (k == 2) { g.gp[0] = 0; g.gt0 = g.ft0; }
          g.gp[0] |= GpsFix(f, n, 0) << (8 * (k - 2));
          if (k == 4) GpsAdd('D', g.gp[0], g.gt0, g.ft1);
          break;
        case 'u':                       // GSA: the satellites in use
          if (n) { if (!g.used) g.gt0 = g.ft0; g.used++; g.pt0 = g.ft1; }
          if (k == 14 && g.used) { GpsAdd('U', g.used, g.gt0, g.pt0); g.sSats = (int8_t)g.used; }
          break;
        case 'g':
          if (k == 1) { g.gp[0] = GpsFix(f, n, 0); g.gt0 = g.ft0; }
          else GpsAdd('G', GpsFix(f, n, 0) | g.gp[0] << 8, g.gt0, g.ft1);
          break;
        case 's':                       // GSV: PRN, elevation, azimuth, SNR
        {
          if (!g.ng) g.gt0 = g.ft0;
          int i = g.ng++;
          g.gp[i] = n ? GpsFix(f, n, 0) : (i == 3 ? 127 : 0);
          g.pt0 = g.ft1;
          if (g.ng == 4) GpsSat();
          break;
        }
      }
    }

    void GpsSat()
    {
      if (g.ng >= 1 && g.gp[0])
      {
        if (g.ng < 4) g.gp[3] = 127;
        GpsAdd('Z', (g.gp[0] & 0xff) | (g.gp[1] & 0x7f) << 8 | (g.gp[2] & 0x1ff) << 15 | (g.gp[3] & 0x7f) << 24, g.gt0, g.pt0);
      }
      g.ng = 0;
    }

    // a broken sentence (stats) or the end of a line (dropped)
    void GpsAbort(bool bad)
    {
      if (g.st == 1 || g.st == 2)
      {
        if (g.head >= 0 && g.head < o.n) o.f[g.head].flags |= FlErr;
        if (bad) st.gpsBad++;
      }
      g.st = 0;
    }

    void GpsByte(uint32_t v, uint32_t t0, uint32_t t1, bool err, int lane)
    {
      if (err) { GpsAbort(true); return; }
      if (g.st == 3)
      {
        // UBX: class, id, length (2), payload, ck_a, ck_b
        int i = g.un++;
        if (i < g.ulen + 4)
        {
          g.ua += v; g.ub += g.ua;
          if (i == 0) g.ucls = (uint8_t)v;
          else if (i == 1) g.uid = (uint8_t)v;
          else if (i == 2) g.ulen = (uint16_t)v;
          else if (i == 3) { g.ulen |= v << 8; if (g.ulen > 2048) g.st = 0; }
          return;
        }
        if (i == g.ulen + 4) { g.ck = (uint8_t)v; return; }
        bool bad = g.ck != g.ua || v != g.ub;
        o.Add(g.t0, t1, GpsUbx, g.ucls << 8 | g.uid | (uint32_t)g.ulen << 16, lane, bad ? FlErr : 0);
        st.gpsUbx++;
        if (bad) st.gpsBad++;
        g.st = 0;
        return;
      }
      if (v == '$' || v == '!')
      {
        GpsAbort(true);
        g.st = 1; g.k = 0; g.fn = 0; g.x = 0; g.t0 = t0; g.lane = lane; g.head = -1; g.map = "";
        g.sTime = -1; g.sFix = g.sQual = g.sSats = -1;
        return;
      }
      if (g.st == 4)
      {
        g.st = 0;
        if (v == 0x62) { g.st = 3; g.un = 0; g.ulen = 0; g.ua = g.ub = 0; }
        return;
      }
      if (g.st == 0) { if (v == 0xB5) { g.st = 4; g.t0 = t0; g.lane = lane; } return; }
      if (g.st == 2)
      {
        int d = v >= '0' && v <= '9' ? v - '0' : v >= 'A' && v <= 'F' ? v - 'A' + 10 : -1;
        if (d < 0) { GpsAbort(true); return; }
        g.ck = (uint8_t)(g.ck << 4 | d);
        if (++g.nck == 2)
        {
          bool bad = g.ck != g.x;
          o.Add(g.ft0, t1, GpsCk, g.ck, lane, bad ? FlErr : 0, g.x);
          st.gpsSent++;
          if (bad) { st.gpsBad++; if (g.head >= 0) o.f[g.head].flags |= FlErr; }
          else
          {
            if (g.sTime >= 0) st.gpsTime = g.sTime;
            if (g.sFix >= 0) st.gpsFix = g.sFix;
            if (g.sQual >= 0) st.gpsQual = g.sQual;
            if (g.sSats >= 0) st.gpsSats = g.sSats;
          }
          g.st = 0;
        }
        return;
      }
      // fields
      if (v == ',' || v == '*' || v == '\r' || v == '\n')
      {
        GpsField_();
        if (v == ',') { g.x ^= ','; g.k++; g.fn = 0; return; }
        if (g.ng) GpsSat();
        if (v == '*') { g.st = 2; g.nck = 0; g.ck = 0; g.ft0 = t0; return; }
        GpsAbort(true);                 // no checksum
        return;
      }
      if (v < 32 || v > 126) { GpsAbort(true); return; }
      g.x ^= (uint8_t)v;
      if (!g.fn) g.ft0 = t0;
      g.ft1 = t1;
      if (g.fn < (int)sizeof(g.fb) - 1) g.fb[g.fn++] = (char)v;
    }

    void Gps()
    {
      gps = true;
      st.gpsTime = -1;
      int from = o.n;
      Uart(false);
      // PPS: a point at every edge (rising, falling when inverted), v: the
      // samples to the next sentence of RX (0xffffffff: none)
      TLine pps = Line(2);
      if (pps.valid)
      {
        int inv = c.inv[PGps] ? 1 : 0, j = from;
        uint32_t t = 0;
        while (!o.overflow)
        {
          t = pps.Find(t, inv);
          t = pps.Find(t, !inv);
          if (t >= end) break;
          while (j < o.n && (o.f[j].kind != GpsHead || o.f[j].t0 < t || o.f[j].lane != c.lane[PGps][0])) j++;
          uint32_t d = j < o.n ? o.f[j].t0 - t : 0xffffffff;
          o.Add(t, t, GpsPps, d, pps.lane, FlPoint);
          st.gpsPps++;
          if (d != 0xffffffff) st.gpsPpsDelay = d;
        }
        st.noLane = false;
      }
    }

    // ---------------------------------------------------------- I2C
    void I2c()
    {
      TLine scl = Line(0), sda = Line(1);
      if (!scl.valid || !sda.valid || scl.lane == sda.lane) { st.noLane = true; return; }
      bool in = false, addr = false;
      int cnt = 0;
      uint32_t v = 0, t0 = 0, lastFall = 0;
      bool haveFall = false;
      for (int i = 1; i < n && !o.overflow; i++)
      {
        int p = La::State(ev[i - 1]), s = La::State(ev[i]);
        uint32_t t = La::Time(ev[i]);
        bool cp = p & scl.mask, cs = s & scl.mask;
        if (((p ^ s) & sda.mask) && cp && cs)
        {
          if (!(s & sda.mask)) { o.Add(t, t, in ? Restart : Start, 0, sda.lane, FlPoint); in = true; addr = true; }
          else { o.Add(t, t, Stop, 0, sda.lane, FlPoint); in = false; }
          cnt = 0; v = 0;
          continue;
        }
        if (in && !cp && cs)
        {
          int b = (s & sda.mask) ? 1 : 0;
          if (cnt == 0) { t0 = haveFall ? lastFall : t; v = 0; }
          if (cnt < 8) { v = (v << 1) | b; cnt++; }
          else
          {
            uint32_t half = haveFall && t > lastFall ? t - lastFall : 1;
            if (addr)
              o.Add(t0, t + half, (v & 1) ? AddrR : AddrW, v >> 1, sda.lane, b ? FlNack : 0, 8);
            else
              o.Add(t0, t + half, Data, v, sda.lane, b ? FlNack : 0, 8);
            addr = false;
            cnt = 0;
          }
        }
        if (cp && !cs) { lastFall = t; haveFall = true; }
      }
    }

    // ---------------------------------------------------------- SPI
    void Spi()
    {
      TLine clk = Line(0), mosi = Line(1), miso = Line(2), cs = Line(3);
      if (!clk.valid || (!mosi.valid && !miso.valid)) { st.noLane = true; return; }
      const int bits = c.spiBits;
      const bool cpol = c.spiMode & 2, cpha = c.spiMode & 1, sampleRise = cpol == cpha;
      int cnt = 0;
      uint32_t vo = 0, vi = 0, t0 = 0, lastClk = 0, lastSample = 0, period = 0;
      bool started = false, haveClk = false, first = true;
      bool active = !cs.valid || !(La::State(ev[0]) & cs.mask);
      auto emit = [&](uint32_t t1, int flags) {
        if (mosi.valid) o.Add(t0, t1, Data, vo, mosi.lane, flags, cnt);
        if (miso.valid) o.Add(t0, t1, Data, vi, miso.lane, flags, cnt);
      };
      for (int i = 1; i < n && !o.overflow; i++)
      {
        int p = La::State(ev[i - 1]), s = La::State(ev[i]);
        uint32_t t = La::Time(ev[i]);
        if (cs.valid)
        {
          bool a = !(s & cs.mask);
          if (a != active)
          {
            if (!a && cnt > 0) emit(t, FlErr | (first ? FlFirst : 0));
            cnt = 0; vo = vi = 0; started = false; haveClk = false; first = true; period = 0;
            active = a;
          }
        }
        if (!active || !((p ^ s) & clk.mask))
          continue;
        bool rise = (s & clk.mask) != 0;
        if (rise == sampleRise)
        {
          // without CS: a pause of the clock (> 4 periods) starts a new word
          if (!cs.valid && period && t - lastSample > 4 * period + 2)
          {
            cnt = 0; vo = vi = 0; first = true;
            started = true; t0 = cpha && haveClk ? lastClk : t;
          }
          if (cnt > 0) period = t - lastSample;
          if (!started) { started = true; t0 = t; }
          int bo = (s & mosi.mask) ? 1 : 0, bi = (s & miso.mask) ? 1 : 0;
          if (!c.spiLsb) { vo = (vo << 1) | bo; vi = (vi << 1) | bi; }
          else { vo |= (uint32_t)bo << cnt; vi |= (uint32_t)bi << cnt; }
          lastSample = t;
          if (++cnt == bits)
          {
            emit(t + (haveClk && t > lastClk ? t - lastClk : 1), first ? FlFirst : 0);
            cnt = 0; vo = vi = 0; started = false; first = false;
          }
        }
        else if (!started)
        {
          started = true; t0 = t;          // CPHA 1: the word starts at the shift edge
        }
        lastClk = t; haveClk = true;
      }
    }

    // ---------------------------------------------------------- 1-Wire
    void OneWire()
    {
      TLine dq = Line(0);
      if (!dq.valid) { st.noLane = true; return; }
      if (fs < 250e3f) { st.slow = true; return; }
      const float spu = fs / 1e6f;
      int nBits = -1, nByte = 0, nFunc = -1;
      uint32_t v = 0, t0 = 0;
      uint32_t i = dq.Find(0, 1);
      while (!o.overflow)
      {
        uint32_t f = dq.Find(i, 0), r = dq.Find(f, 1);
        if (r >= end) break;
        float w = (r - f) / spu;
        if (w >= 380)
        {
          uint32_t f2 = dq.Find(r, 0), r2 = dq.Find(f2, 1);
          float d = (f2 - r) / spu, w2 = (r2 - f2) / spu;
          bool pres = r2 < end && d >= 10 && d <= 80 && w2 >= 50 && w2 <= 300;
          o.Add(f, r - 1, Reset, 0, dq.lane, pres ? 0 : FlErr);
          if (pres) { o.Add(f2, r2 - 1, Presence, 0, dq.lane); r = r2; }
          nBits = 0; nByte = 0; nFunc = -1; v = 0;
        }
        else if (w < 120 && nBits >= 0)
        {
          if (nBits == 0) { t0 = f; v = 0; }
          v |= (uint32_t)(w < 15 ? 1 : 0) << nBits;
          if (++nBits == 8)
          {
            uint32_t e = f + (uint32_t)(60 * spu);
            if (e < r) e = r;
            int aux = 8;
            if (nByte == 0) { aux |= AuxRom; nFunc = v == 0xcc ? 1 : v == 0x55 ? 9 : -1; }
            else if (nByte == nFunc) aux |= AuxFunc;
            o.Add(t0, e, Data, v, dq.lane, 0, aux);
            nByte++;
            nBits = 0;
          }
        }
        else if (w >= 120)
        {
          o.Add(f, r - 1, Data, 0, dq.lane, FlErr, AuxBadSlot);
          nBits = -1;
        }
        i = r;
      }
    }

    // ---------------------------------------------------------- CAN
    uint32_t CanFrame(const TLine& ln, uint32_t sof, float fBit)
    {
      enum { MaxBits = 128 };
      uint8_t bits[MaxBits];
      uint32_t pos[MaxBits];
      const uint64_t bt = (uint32_t)(fBit * 256.0f + 0.5f);
      uint64_t bitStart = (uint64_t)sof << 8;
      // one raw bit; a recessive to dominant edge resynchronizes
      auto readRaw = [&](uint32_t& begin) -> int {
        begin = (uint32_t)(bitStart >> 8);
        uint32_t sp = (uint32_t)((bitStart + bt * 7 / 10) >> 8);
        if (sp >= end) return -1;
        int b = ln.L(sp);
        uint64_t next = bitStart + bt;
        if (b)
        {
          uint32_t to = (uint32_t)((next + bt / 2) >> 8);
          uint32_t k = ln.Find(sp + 1, 0);
          if (k < to) next = (uint64_t)k << 8;
        }
        bitStart = next;
        return b;
      };
      int nb = 0, same = 0, last = -1, total = MaxBits, ide = 0, dlcPos = 0, rtrPos = 0, bytes = 0;
      while (nb < total)
      {
        uint32_t p;
        int b = readRaw(p);
        if (b < 0) return end;
        if (same == 5)
        {
          if (b == last)
          {
            o.Add(p, p + (uint32_t)fBit, StuffErr, 0, ln.lane, FlErr);
            return p + 1;
          }
          same = 1; last = b;
          continue;
        }
        if (b == last) same++;
        else { same = 1; last = b; }
        bits[nb] = (uint8_t)b;
        pos[nb] = p;
        nb++;
        if (nb == 14) { ide = bits[13]; rtrPos = ide ? 32 : 12; dlcPos = ide ? 35 : 15; }
        if (nb >= 14 && nb == dlcPos + 4)
        {
          int dlc = (bits[dlcPos] << 3) | (bits[dlcPos + 1] << 2) | (bits[dlcPos + 2] << 1) | bits[dlcPos + 3];
          bytes = bits[rtrPos] ? 0 : (dlc > 8 ? 8 : dlc);
          total = dlcPos + 4 + bytes * 8 + 15;
        }
      }
      auto get = [&](int from, int cnt) { uint32_t v = 0; for (int k = 0; k < cnt; k++) v = (v << 1) | bits[from + k]; return v; };
      uint32_t bl = (uint32_t)fBit;
      auto endOf = [&](int k) { return pos[k] + bl - 1; };
      uint32_t id = get(1, 11);
      if (ide) id = (id << 18) | get(14, 18);
      int rtr = bits[rtrPos];
      o.Add(pos[1], endOf(rtrPos), CanId, id, ln.lane, 0, rtr | (ide << 1));
      o.Add(pos[dlcPos], endOf(dlcPos + 3), CanDlc, get(dlcPos, 4), ln.lane);
      int nData = dlcPos + 4;
      for (int k = 0; k < bytes; k++)
        o.Add(pos[nData + k * 8], endOf(nData + k * 8 + 7), Data, get(nData + k * 8, 8), ln.lane, 0, 8);
      int crcPos = nData + bytes * 8;
      uint16_t crc = 0;
      for (int k = 0; k < crcPos; k++)
      {
        int nx = bits[k] ^ ((crc >> 14) & 1);
        crc = (crc << 1) & 0x7fff;
        if (nx) crc ^= 0x4599;
      }
      uint32_t rxCrc = get(crcPos, 15);
      uint32_t pDel, pAck, pAckDel;
      int bDel = readRaw(pDel), bAck = readRaw(pAck), bAckDel = readRaw(pAckDel);
      bool crcOk = crc == rxCrc && bDel == 1;
      o.Add(pos[crcPos], bDel >= 0 ? pDel + bl - 1 : endOf(crcPos + 14), CanCrc, rxCrc, ln.lane, crcOk ? 0 : FlErr);
      if (bAck < 0) return end;
      o.Add(pAck, pAck + bl - 1, CanAck, bAck == 0, ln.lane, (bAck == 0 && bAckDel == 1) ? 0 : FlErr);
      return bAckDel >= 0 ? pAckDel + bl : end;
    }

    void Can()
    {
      TLine ln = Line(0, c.inv[PCan]);
      if (!ln.valid) { st.noLane = true; return; }
      float fBit = BitLength(ln, RateCan[(int)c.canRate], RateCan, RateCanN);
      if (fBit == 0) return;
      if (fBit < 3.0f) { st.slow = true; return; }
      uint32_t idle = (uint32_t)(7 * fBit), i = 0;
      while (!o.overflow && i < end)
      {
        // at least 7 recessive bits, then the start of frame
        uint32_t t = ln.Find(i, 1), nx = ln.NextChange(t);
        if (nx >= end) break;
        if (nx - t < idle) { i = nx; continue; }
        i = CanFrame(ln, nx, fBit);
      }
    }

    // ---------------------------------------------------------- WS2812
    void Ws2812()
    {
      TLine ln = Line(0);
      if (!ln.valid) { st.noLane = true; return; }
      if (fs < 3e6f) { st.slow = true; return; }
      const float spu = fs / 1e6f;
      const float thr = 0.6f * spu;                 // T0H 0.4 us, T1H 0.8 us
      const uint32_t gap = (uint32_t)(9 * spu);     // reset / end of the frame
      int led = 0, nBits = 0;
      uint32_t v = 0, t0 = 0, i = ln.Find(0, 0);
      while (!o.overflow)
      {
        uint32_t r = ln.Find(i, 1), f = ln.Find(r, 0);
        if (f >= end) break;
        uint32_t r2 = ln.Find(f, 1);
        if (nBits == 0) t0 = r;
        v = (v << 1) | ((f - r) > thr ? 1 : 0);
        nBits++;
        bool bGap = r2 - f > gap;
        if (nBits == 24)
        {
          uint32_t a = (v >> 16) & 0xff, b = (v >> 8) & 0xff, cc = v & 0xff;
          uint32_t rgb = c.wsOrder ? (a << 16) | (b << 8) | cc : (b << 16) | (a << 8) | cc;
          o.Add(t0, bGap ? f + (uint32_t)(0.45f * spu) : r2 - 1, Color, rgb, ln.lane, 0, led++);
          nBits = 0; v = 0;
        }
        if (bGap)
        {
          if (nBits) o.Add(t0, f, Color, 0, ln.lane, FlErr, led);
          nBits = 0; v = 0; led = 0;
        }
        i = r2;
      }
    }

    // ---------------------------------------------------------- USB
    struct TUsbIn
    {
      TLine dp, dm;
      uint32_t Begin() { return 0; }
      uint32_t End() { return dp.end; }
      int State(uint32_t t) { return dp.L(t) | (dm.L(t) << 1); }
      uint32_t Next(uint32_t t)
      {
        int i = La::Find(dp.ev, dp.n, t);
        int s = dp.Lv(i) | (dm.Lv(i) << 1);
        for (i++; i < dp.n; i++)
          if ((dp.Lv(i) | (dm.Lv(i) << 1)) != s) return dp.T(i);
        return dp.end;
      }
    };
    struct TUsbOut
    {
      TOut& o;
      int lane;
      bool Add(const Usb::TItem& it)
      {
        if (it.kind == Usb::KData) return o.Add(it.t0, it.t1, Data, it.v, lane, 0, 8);
        return o.Add(it.t0, it.t1, UsbItem, it.v, lane, it.err ? FlErr : 0, it.kind);
      }
    };
    void UsbDecode()
    {
      TUsbIn in{ Line(0), Line(1) };
      if (!in.dp.valid || !in.dm.valid || in.dp.lane == in.dm.lane) { st.noLane = true; return; }
      TUsbOut out{ o, in.dp.lane };
      Usb::CDecoder<TUsbIn, TUsbOut> d(in, out, fs);
      Usb::TResult r = d.Run(c.usbSpeed);
      if (r.slow) st.slow = true;
      else if (o.n) st.baud = r.rate;
    }

    // ---------------------------------------------------------- NEC IR
    void Nec()
    {
      TLine ln = Line(0, c.inv[PNec]);
      if (!ln.valid) { st.noLane = true; return; }
      if (fs < 5e3f) { st.slow = true; return; }
      const float usPer = 1e6f / fs;
      auto in = [&](uint32_t nn, float lo, float hi) { float us = nn * usPer; return us >= lo && us <= hi; };
      int nBits = -1;
      uint32_t v = 0, seg = 0, i = ln.Find(0, 0);
      while (!o.overflow)
      {
        uint32_t r = ln.Find(i, 1), f = ln.Find(r, 0);
        if (f >= end) break;
        uint32_t r2 = ln.Find(f, 1);
        uint32_t mark = f - r, space = r2 - f;
        if (in(mark, 7000, 11000))
        {
          nBits = -1;
          if (in(space, 3500, 5500)) { o.Add(r, r2 - 1, Leader, 0, ln.lane); nBits = 0; v = 0; }
          else if (in(space, 1700, 2900)) o.Add(r, f + (uint32_t)(562 / usPer), Repeat, 0, ln.lane);
        }
        else if (nBits >= 0 && nBits < 32 && in(mark, 300, 900))
        {
          int bit = in(space, 300, 900) ? 0 : in(space, 1300, 2100) ? 1 : -1;
          if (bit < 0) nBits = -1;
          else
          {
            if ((nBits & 15) == 0) seg = r;
            v |= (uint32_t)bit << nBits;
            nBits++;
            if (nBits == 16)
            {
              uint32_t a = v & 0xff, na = (v >> 8) & 0xff;
              if ((a ^ na) == 0xff) o.Add(seg, r2 - 1, NecAddr, a, ln.lane, 0, 8);
              else o.Add(seg, r2 - 1, NecAddr, v & 0xffff, ln.lane, 0, 16);
            }
            if (nBits == 32)
            {
              uint32_t cmd = (v >> 16) & 0xff, nc = (v >> 24) & 0xff;
              o.Add(seg, r2 - 1, NecCmd, cmd, ln.lane, (cmd ^ nc) == 0xff ? 0 : FlErr, 8);
              nBits = -1;
            }
          }
        }
        else
          nBits = -1;
        i = r2;
      }
    }

    // ---------------------------------------------------------- PS/2
    void Ps2()
    {
      TLine clk = Line(0), dat = Line(1);
      if (!clk.valid || !dat.valid || clk.lane == dat.lane) { st.noLane = true; return; }
      if (fs < 100e3f) { st.slow = true; return; }
      const uint32_t gap = (uint32_t)(fs * 150e-6f);
      int nBits = 0, par = 0;
      uint32_t v = 0, t0 = 0, lastFall = 0, half = 1;
      bool haveFall = false;
      for (int i = 1; i < n && !o.overflow; i++)
      {
        int p = La::State(ev[i - 1]), s = La::State(ev[i]);
        if (!((p & clk.mask) && !(s & clk.mask)))
          continue;
        uint32_t t = La::Time(ev[i]);
        if (nBits > 0 && haveFall && t - lastFall > gap) nBits = 0;
        else if (nBits > 0) half = (t - lastFall) / 2;
        int d = (s & dat.mask) ? 1 : 0;
        if (nBits == 0) { if (d == 0) { t0 = t; v = 0; nBits = 1; } }
        else if (nBits <= 8) { v |= (uint32_t)d << (nBits - 1); nBits++; }
        else if (nBits == 9) { par = d; nBits++; }
        else
        {
          bool ok = d == 1 && ((Popcount(v) + par) & 1) == 1;
          o.Add(t0 > half ? t0 - half : 0, t + half, Data, v, dat.lane, ok ? 0 : FlErr, 8);
          nBits = 0;
        }
        lastFall = t; haveFall = true;
      }
    }

    // ---------------------------------------------------------- pulses
    void PulseW()
    {
      TLine ln = Line(0, c.inv[PPulse]);
      if (!ln.valid) { st.noLane = true; return; }
      uint32_t i = ln.Find(0, 0);
      while (!o.overflow)
      {
        uint32_t r = ln.Find(i, 1), f = ln.Find(r, 0);
        if (f >= end) break;
        o.Add(r, f - 1, Pulse, f - r, ln.lane);
        i = f;
      }
    }

    void Counter()
    {
      TLine ln = Line(0, c.cntEdge == EdgeFall);
      if (!ln.valid) { st.noLane = true; return; }
      bool both = c.cntEdge == EdgeBoth;
      uint32_t cnt = 0, i = ln.NextChange(0);
      while (i < end)
      {
        uint32_t next = ln.NextChange(i);
        if (both || ln.L(i))
        {
          cnt++;
          if (!o.overflow)
          {
            if (both || next >= end) o.Add(i, i, Count, cnt, ln.lane, FlPoint);
            else o.Add(i, next - 1, Count, cnt, ln.lane);
          }
        }
        i = next;
      }
      st.edges = cnt;
      o.overflow = false;           // every edge is counted anyway
    }

    // ---------------------------------------------------------- encoder
    void Encoder()
    {
      TLine la = Line(0), lb = Line(1), lz = Line(2, c.inv[PEncoder]);
      if (!la.valid || !lb.valid || la.lane == lb.lane || (lz.valid && (lz.lane == la.lane || lz.lane == lb.lane)))
      { st.noLane = true; return; }
      static const uint8_t phase[4] = { 0, 3, 1, 2 };   // (A << 1 | B): 00 10 11 01
      const int sign = c.quadDir ? -1 : 1;
      int ab = (la.Lv(0) << 1) | lb.Lv(0), z = lz.valid ? lz.Lv(0) : 0;
      static Quad::TRevTracker rev;
      static Quad::TQuadShape shape;
      rev.Reset();
      shape.Reset();
      int32_t pos = 0, runSteps = 0, lastZ = 0, firstPos = 0;
      int runDir = 0;
      uint32_t runBegin = 0, runEnd = 0, firstStep = 0, lastStep = 0;
      bool inRun = false, haveFirst = false;
      auto flush = [&]() {
        if (inRun && runSteps && o.n < o.cap - 1)
          o.Add(runBegin, runEnd, QuadRun, (uint32_t)runSteps, la.lane);
        inRun = false; runSteps = 0; runDir = 0;
      };
      for (int i = 1; i < n; i++)
      {
        uint32_t t = La::Time(ev[i]);
        int nab = (la.Lv(i) << 1) | lb.Lv(i);
        if (nab != ab)
        {
          if ((nab ^ ab) & 2) shape.Edge(0, t, nab >> 1);
          if ((nab ^ ab) & 1) shape.Edge(1, t, nab & 1);
          int d = (phase[nab] - phase[ab]) & 3;
          ab = nab;
          if (d == 2)
          {
            st.qErrors++;
            flush();
            if (st.qErrors <= 16 && o.n < o.cap - 1) o.Add(t, t, QuadErr, 0, lb.lane, FlErr | FlPoint);
          }
          else
          {
            int dir = (d == 1 ? 1 : -1) * sign;
            pos += dir;
            st.qEdges++;
            if (!haveFirst) { haveFirst = true; firstStep = t; firstPos = pos - dir; }
            lastStep = t;
            if (dir != runDir) { flush(); runDir = dir; runBegin = t; inRun = true; }
            runEnd = t;
            runSteps += dir;
          }
        }
        if (lz.valid)
        {
          int nz = lz.Lv(i);
          if (nz && !z)
          {
            flush();
            st.zCount++;
            rev.Z(pos);
            if (o.n < o.cap - 1)
              o.Add(t, t, QuadZ, (uint32_t)(st.haveZ ? pos - lastZ : pos), lz.lane, FlPoint, st.haveZ ? 1 : 0);
            lastZ = pos;
            st.haveZ = true;
          }
          z = nz;
        }
      }
      flush();
      st.steps = pos;
      int64_t in = 0;
      rev.InRev(pos, in);
      st.inRev = (int32_t)in;
      st.havePerRev = rev.haveRev;
      st.perRev = (int32_t)rev.PerRev();
      st.revConfirmed = rev.confirmed;
      st.missedZ = rev.missed;
      int v;
      st.resolved = shape.Resolved();
      st.dutyA = (int16_t)(shape.Duty(0, v) ? v : -1);
      st.dutyB = (int16_t)(shape.Duty(1, v) ? v : -1);
      st.havePhase = shape.Phase(v);
      st.phase = (int16_t)v;
      if (lastStep > firstStep)
        st.qRate = (float)(pos - firstPos) * fs / (float)(lastStep - firstStep);
      if (st.qErrors > st.qEdges / 8 && st.qErrors > 2) st.slow = true;
      o.overflow = false;
    }

    // ---------------------------------------------------------- cam switch
    // Up to 4 sensors on the crankshaft of a press (1: metal in front of the
    // sensor). The reference edge (once per revolution) cuts the capture into
    // revolutions; a revolution counts when its period is within 15 % of the
    // median (continuous strokes; single strokes stop between). An edge in
    // a revolution has the angle reference + 360 deg * (t - t_ref) / period
    // (the speed taken as constant within the revolution), matched to the
    // nearest nominal edge of its sensor and direction (30 deg at most).
    // The correction of the reference angle: calibrated (camCal) or the
    // median of the mean deviations of all edges (camAuto; always computed:
    // st.camFit). Frames: every edge (CamEdge), every revolution (CamRev),
    // per nominal edge the mean deviation and spread (CamSum), per interval
    // the shift and the change of length of the metal (CamAdj), notes.
    void Cam()
    {
      TLine L[MaxRoles];
      for (int r = 0; r < MaxRoles; r++) L[r] = Line(r, c.inv[PCam]);
      const int ref = c.camRef, refRole = ref / 6, refLv = (ref & 1) ? 0 : 1;
      if (!CamUsed(c, ref) || !L[refRole].valid)
      {
        st.noLane = true;
        o.Add(0, 0, CamNote, 0, 0, FlErr | FlPoint, 1);
        return;
      }
      // the reference edge: the only nominal edge of its sensor and direction
      for (int k = refRole * 6; k < refRole * 6 + 6; k++)
        if (k != ref && (k & 1) == (ref & 1) && CamUsed(c, k)) st.camRefBad = true;
      // the work arrays at the end of the frame buffer (not on the stack:
      // logic.elf has little), the frames stop before them
      enum { MaxRefs = 32, NE = MaxRoles * 6 };   // revolutions in a capture
      struct TWork
      {
        uint32_t refT[MaxRefs], per[MaxRefs], gap[MaxRefs];
        bool valid[MaxRefs];
        int32_t cnt[NE], dmin[NE], dmax[NE], dsum[NE], means[NE];
      };
      const int nWork = (int)((sizeof(TWork) + sizeof(TFrame) - 1) / sizeof(TFrame));
      if (o.cap - o.n < nWork + 16) { o.overflow = true; return; }
      o.cap -= nWork;
      TWork& wk = *(TWork*)(void*)(o.f + o.cap);
      memset(&wk, 0, sizeof(wk));
      uint32_t* refT = wk.refT;
      int nRef = 0;
      {
        int lv = L[refRole].Lv(0);
        for (int i = 1; i < n && nRef < MaxRefs; i++)
        {
          int nl = L[refRole].Lv(i);
          if (nl != lv && nl == refLv) refT[nRef++] = La::Time(ev[i]);
          lv = nl;
        }
      }
      // periods, their median, the revolutions at a steady speed
      uint32_t* per = wk.per;
      int nPer = nRef - 1;
      for (int k = 0; k < nPer; k++) per[k] = refT[k + 1] - refT[k];
      // the median: the period with nPer / 2 periods below it
      uint32_t med = 0;
      for (int a = 0; a < nPer && !med; a++)
      {
        int below = 0, same = 0;
        for (int b = 0; b < nPer; b++) { below += per[b] < per[a]; same += per[b] == per[a]; }
        if (below <= nPer / 2 && nPer / 2 < below + same) med = per[a];
      }
      // the longest time without an edge in each revolution against the
      // largest angle between two nominal edges: a stop (single strokes
      // with the same period every time) makes it much longer
      int nomGap = 0;
      {
        int a[NE], na = 0;
        for (int k = 0; k < NE; k++)
          if (CamUsed(c, k) && L[k / 6].valid) a[na++] = CamNominal(c, k);
        for (int i = 0; i < na; i++)
        {
          int next = 36000;
          for (int j = 0; j < na; j++)
          {
            int d = CamWrap(a[j] - a[i]);
            if (d > 0 && d < next) next = d;
          }
          if (next > nomGap) nomGap = next;
        }
      }
      uint32_t* gap = wk.gap;
      {
        int lv[MaxRoles], k = 0;
        for (int r = 0; r < MaxRoles; r++) lv[r] = L[r].valid ? L[r].Lv(0) : 0;
        uint32_t last = nRef ? refT[0] : 0;
        for (int i = 1; i < n && nPer > 0; i++)
        {
          uint32_t t = La::Time(ev[i]);
          bool edge = false;
          for (int r = 0; r < MaxRoles; r++)
            if (L[r].valid && L[r].Lv(i) != lv[r]) { lv[r] ^= 1; edge = true; }
          if (!edge || t <= refT[0]) continue;
          while (k < nPer && t >= refT[k + 1])
          {
            // the end of revolution k: up to its last sample
            if (refT[k + 1] - last > gap[k]) gap[k] = refT[k + 1] - last;
            k++;
            last = refT[k];
          }
          if (k >= nPer) break;
          if (t - last > gap[k]) gap[k] = t - last;
          last = t;
        }
      }
      bool* valid = wk.valid;
      for (int k = 0; k < nPer; k++)
      {
        uint32_t d = per[k] > med ? per[k] - med : med - per[k];
        valid[k] = med > 0 && (uint64_t)d * 100 <= (uint64_t)med * 15 &&
          (uint64_t)gap[k] * 36000 <= (uint64_t)per[k] * (uint32_t)(nomGap + 3000);
        if (valid[k])
        {
          st.camRevs++;
          uint32_t u = (uint32_t)((uint64_t)d * 1000 / med);
          if (u > st.camUneven) st.camUneven = u;
          o.Add(refT[k], refT[k + 1] - 1, CamRev, per[k], L[refRole].lane, 0, k + 1);
        }
      }
      st.camPeriod = med;
      if (!st.camRevs)
      {
        o.Add(nRef ? refT[0] : 0, nRef ? refT[0] : 0, CamNote, 0, L[refRole].lane, FlErr | FlPoint, 2);
        return;
      }
      const int refAng = CamNominal(c, ref);
      // every edge of the sensors in a counted revolution: (sensor, level,
      // time, angle without the correction)
      auto visit = [&](auto fn) {
        int lv[MaxRoles];
        for (int r = 0; r < MaxRoles; r++) lv[r] = L[r].valid ? L[r].Lv(0) : 0;
        int k = 0;
        for (int i = 1; i < n; i++)
        {
          uint32_t t = La::Time(ev[i]);
          for (int r = 0; r < MaxRoles; r++)
          {
            if (!L[r].valid) continue;
            int nl = L[r].Lv(i);
            if (nl == lv[r]) continue;
            lv[r] = nl;
            while (k + 1 < nRef && refT[k + 1] <= t) k++;
            if (t < refT[0] || k + 1 >= nRef || !valid[k]) continue;
            int a = refAng + (int)((uint64_t)(t - refT[k]) * 36000 / per[k]);
            fn(r, nl, t, CamWrap(a));
          }
        }
      };
      // the nearest nominal edge of the sensor and direction (-1: none)
      auto match = [&](int r, int lvl, int a, int& dev) {
        int best = -1, bd = 3001;
        for (int iv = 0; iv < 3; iv++)
        {
          int k = r * 6 + iv * 2 + (lvl ? 0 : 1);
          if (!CamUsed(c, k)) continue;
          int d = CamDiff(a, CamNominal(c, k));
          if ((d < 0 ? -d : d) < bd) { bd = d < 0 ? -d : d; best = k; dev = d; }
        }
        return best;
      };
      int32_t *cnt = wk.cnt, *dmin = wk.dmin, *dmax = wk.dmax, *dsum = wk.dsum;
      visit([&](int r, int lvl, uint32_t, int a) {
        int d = 0, k = match(r, lvl, a, d);
        if (k < 0) { st.camExtra++; return; }
        if (!cnt[k] || d < dmin[k]) dmin[k] = d;
        if (!cnt[k] || d > dmax[k]) dmax[k] = d;
        cnt[k]++; dsum[k] += d;
      });
      // the fit: minus the median of the mean deviations
      int32_t* means = wk.means;
      int nm = 0;
      for (int k = 0; k < NE; k++)
        if (cnt[k]) means[nm++] = (int)(dsum[k] / cnt[k]);
      for (int a = 1; a < nm; a++)
        for (int b = a; b > 0 && means[b - 1] > means[b]; b--) { int x = means[b]; means[b] = means[b - 1]; means[b - 1] = x; }
      st.camFit = nm ? -(nm & 1 ? means[nm / 2] : (means[nm / 2 - 1] + means[nm / 2]) / 2) : 0;
      const int corr = c.camAuto ? st.camFit : c.camCal, tol = c.camTol * 10;
      visit([&](int r, int lvl, uint32_t t, int a) {
        int d = 0, k = match(r, lvl, a, d);
        int dd = d + corr;
        o.Add(t, t, CamEdge, (uint32_t)CamWrap(a + corr), L[r].lane,
          FlPoint | ((k < 0 || dd > tol || dd < -tol) ? FlErr : 0), k < 0 ? 0xff : k);
      });
      uint32_t te = end ? end - 1 : 0;
      for (int k = 0; k < NE; k++)
      {
        int r = k / 6;
        if (!CamUsed(c, k) || !L[r].valid) continue;
        if (!cnt[k]) { o.Add(te, te, CamSum, 0, L[r].lane, FlErr | FlPoint, k | 0x100); st.camOut++; continue; }
        int m = (int)(dsum[k] / cnt[k]) + corr, sp = dmax[k] - dmin[k];
        bool out = m > tol || m < -tol;
        if (out) st.camOut++;
        int am = m < 0 ? -m : m;
        if (am > st.camMaxDev) st.camMaxDev = am;
        o.Add(te, te, CamSum, (uint32_t)(uint16_t)(int16_t)m | ((uint32_t)(sp > 65535 ? 65535 : sp) << 16), L[r].lane,
          FlPoint | (out ? FlErr : 0), k);
        // the interval: both edges measured
        if ((k & 1) && cnt[k - 1])
        {
          int mOn = (int)(dsum[k - 1] / cnt[k - 1]) + corr, mOff = m;
          int shift = (mOn + mOff) / 2, dw = mOff - mOn;
          bool bad = mOn > tol || mOn < -tol || out;
          o.Add(te, te, CamAdj, (uint32_t)(uint16_t)(int16_t)shift | ((uint32_t)(uint16_t)(int16_t)dw << 16), L[r].lane,
            FlPoint | (bad ? FlErr : 0), k - 1);
        }
      }
      o.overflow = false;
    }

    void Run()
    {
      switch (c.proto)
      {
        case PUart: Uart(false); break;
        case PLin: { int from = o.n; if (Uart(true)) PostLin(from); break; }
        case PI2c: I2c(); break;
        case PSpi: Spi(); break;
        case POneWire: OneWire(); break;
        case PCan: Can(); break;
        case PWs2812: Ws2812(); break;
        case PNec: Nec(); break;
        case PPs2: Ps2(); break;
        case PPulse: PulseW(); break;
        case PCounter: Counter(); break;
        case PEncoder: Encoder(); break;
        case PUsb: UsbDecode(); break;
        case PCam: Cam(); break;
        case PGps: Gps(); break;
      }
    }
  };

  // frames by first sample (several lanes are decoded one after another)
  inline void Sort(TFrame* f, int n)
  {
    for (int gap = n / 2; gap > 0; gap /= 2)
      for (int i = gap; i < n; i++)
      {
        TFrame x = f[i];
        int j = i;
        for (; j >= gap && f[j - gap].t0 > x.t0; j -= gap)
          f[j] = f[j - gap];
        f[j] = x;
      }
  }

  // events -> sorted frames; returns the number of frames
  inline int Decode(const uint32_t* ev, int n, uint32_t end, float rate, const TCfg& c,
                    TFrame* frames, int nMax, TStats& st, bool& overflow)
  {
    memset(&st, 0, sizeof(st));
    TOut o(frames, nMax);
    if (c.proto > POff && c.proto < Protos && n >= 2)
    {
      CDecoder d(ev, n, end, rate, c, o, st);
      d.Run();
    }
    Sort(frames, o.n);
    overflow = o.overflow;
    return o.n;
  }

  // ------------------------------------------------------------ text
  struct TText
  {
    char* p;
    char* e;
    void C(char ch) { if (p < e) *p++ = ch; }
    void S(const char* s) { while (*s) C(*s++); }
    void Hex(uint32_t v, int digits) { for (int i = digits - 1; i >= 0; i--) C("0123456789ABCDEF"[(v >> (i * 4)) & 15]); }
    void Dec(uint32_t v) { char t[11]; int k = 0; do { t[k++] = (char)('0' + v % 10); v /= 10; } while (v); while (k) C(t[--k]); }
    void Char(uint32_t v)
    {
      C('\'');
      if (v == '\n') S("\\n");
      else if (v == '\r') S("\\r");
      else if (v == '\t') S("\\t");
      else if (v >= 32 && v < 127) C((char)v);
      else { S("\\x"); Hex(v, 2); }
      C('\'');
    }
    // 3 significant digits with a unit
    void Time(float t)
    {
      if (t < 0) { C('-'); t = -t; }
      const char* unit;
      float v;
      if (t < 1e-6f) { v = t * 1e9f; unit = "ns"; }
      else if (t < 1e-3f) { v = t * 1e6f; unit = "us"; }
      else if (t < 1.0f) { v = t * 1e3f; unit = "ms"; }
      else { v = t; unit = "s"; }
      Num3(v);
      S(unit);
    }
    void Num3(float v)
    {
      int dec = v < 9.995f ? 2 : v < 99.95f ? 1 : 0;
      int scale = dec == 2 ? 100 : dec == 1 ? 10 : 1;
      uint32_t nn = (uint32_t)(v * scale + 0.5f);
      Dec(nn / scale);
      if (dec) { C('.'); int fr = nn % scale; if (dec == 2 && fr < 10) C('0'); Dec(fr); }
    }
    void Freq(float f)
    {
      const char* unit = "Hz";
      if (f < 1.0f) { f *= 1e3f; unit = "mHz"; }
      else if (f >= 1e6f) { f /= 1e6f; unit = "MHz"; }
      else if (f >= 1e3f) { f /= 1e3f; unit = "kHz"; }
      Num3(f);
      S(unit);
    }
  };

  inline const char* RomCommand(uint32_t v)
  {
    switch (v)
    {
      case 0x33: return "Read ROM"; case 0x55: return "Match ROM"; case 0xF0: return "Search ROM";
      case 0xCC: return "Skip ROM"; case 0xEC: return "Alarm search"; case 0x3C: return "Overdrive skip";
      case 0x69: return "Overdrive match";
    }
    return nullptr;
  }

  inline const char* FunctionCommand(uint32_t v)
  {
    switch (v)
    {
      case 0x44: return "Convert T"; case 0xBE: return "Read scratchpad"; case 0x4E: return "Write scratchpad";
      case 0x48: return "Copy scratchpad"; case 0xB8: return "Recall EEPROM"; case 0xB4: return "Read power supply";
      case 0xF0: return "Read memory"; case 0x0F: return "Write scratchpad"; case 0xAA: return "Read scratchpad";
      case 0x5A: return "Copy scratchpad";
    }
    return nullptr;
  }

  inline int QuadScale(int32_t steps, const TCfg& c) { return steps >> (c.quadRes == 2 ? 2 : c.quadRes == 1 ? 1 : 0); }

  // text of frame i (the list: long; under the waveform: short)
  inline int Format(const TFrame* fr, int i, int nFrames, const TCfg& c, float fs,
                    char* buf, int size, bool lng)
  {
    const TFrame& a = fr[i];
    TText w{ buf, buf + size - 1 };
    bool err = a.flags & FlErr, nak = a.flags & FlNack;
    int proto = c.proto;
    switch (a.kind)
    {
      case Data:
      {
        int bits = a.aux & 0xff;
        if (bits == 0 || bits > 32) bits = 8;
        int digits = (bits + 3) / 4;
        if (digits < 2) digits = 2;
        if (proto == POneWire && (a.aux & AuxBadSlot)) { w.S(lng ? "bad slot" : "?"); break; }
        if (lng)
        {
          w.S("0x"); w.Hex(a.v, digits); w.C(' '); w.Dec(a.v);
          if (bits <= 8) { w.C(' '); w.Char(a.v); }
          if (proto == PI2c) w.S(nak ? " NACK" : " ACK");
          if (a.flags & FlPar) w.S(" parity err");
          if (err && (proto == PUart || proto == PLin)) w.S(" frame err");
          if (err && proto == PPs2) w.S(" parity/stop err");
          if (err && proto == PSpi) w.S(" cut by CS");
          if (proto == PSpi && (a.flags & FlFirst)) w.S(" (first)");
          if (proto == POneWire)
          {
            const char* nm = (a.aux & AuxRom) ? RomCommand(a.v) : (a.aux & AuxFunc) ? FunctionCommand(a.v) : nullptr;
            if (nm) { w.C(' '); w.S(nm); }
          }
          break;
        }
        if (c.fmt == 1) w.Dec(a.v);
        else if (c.fmt == 2 && bits <= 8) w.Char(a.v);
        else w.Hex(a.v, digits);
        if (nak) w.C('~');
        if (err || (a.flags & FlPar)) w.C('!');
        break;
      }
      case AddrW: case AddrR:
        if (lng) { w.S("addr 0x"); w.Hex(a.v, 2); w.S(a.kind == AddrR ? " read" : " write"); w.S(nak ? " NACK" : " ACK"); }
        else { w.C(a.kind == AddrR ? 'R' : 'W'); w.Hex(a.v, 2); if (nak) w.C('~'); }
        break;
      case Start: w.S(lng ? "start" : "S"); break;
      case Restart: w.S(lng ? "repeated start" : "Sr"); break;
      case Stop: w.S(lng ? "stop" : "P"); break;
      case Break: w.S(lng ? "break" : "BRK"); break;
      case Sync:
        if (lng) { w.S("sync 0x"); w.Hex(a.v, 2); if (err) w.S(" bad"); }
        else w.S(err ? "SYN!" : "SYN");
        break;
      case Pid:
        if (lng) { w.S("PID 0x"); w.Hex(a.v, 2); w.S(" id 0x"); }
        else w.S("I:");
        w.Hex(a.v & 0x3f, 2);
        if (err) w.S(lng ? " parity err" : "!");
        break;
      case Checksum:
        if (lng) { w.S("checksum 0x"); w.Hex(a.v, 2); w.S(a.aux == 1 ? " ok classic" : a.aux == 2 ? " ok enhanced" : " bad"); }
        else w.S(err ? "CS!" : "CS");
        break;
      case Reset: w.S(lng ? (err ? "reset, no presence" : "reset") : "RST"); break;
      case Presence: w.S(lng ? "presence" : "PRS"); break;
      case CanId:
        w.S(lng ? "ID 0x" : "I:");
        w.Hex(a.v, (a.aux & 2) ? 8 : 3);
        if (lng) w.S((a.aux & 2) ? " ext" : " std");
        if (a.aux & 1) w.S(lng ? " RTR" : "R");
        break;
      case CanDlc: w.S(lng ? "DLC " : "L:"); w.Dec(a.v); break;
      case CanCrc:
        if (lng) { w.S("CRC 0x"); w.Hex(a.v, 4); w.S(err ? " bad" : " ok"); }
        else w.S(err ? "CRC!" : "CRC");
        break;
      case CanAck: w.S(a.v ? "ACK" : "NACK"); break;
      case Color:
        if (err) { w.S(lng ? "incomplete LED data" : "?"); break; }
        if (lng)
        {
          w.S("LED "); w.Dec(a.aux); w.S(" #"); w.Hex(a.v, 6);
          w.S(" R"); w.Dec((a.v >> 16) & 0xff); w.S(" G"); w.Dec((a.v >> 8) & 0xff); w.S(" B"); w.Dec(a.v & 0xff);
        }
        else { w.C('#'); w.Hex(a.v, 6); }
        break;
      case Leader: w.S(lng ? "leader" : "LEAD"); break;
      case Repeat: w.S(lng ? "repeat" : "REP"); break;
      case NecAddr:
        w.S(lng ? "address 0x" : "A:");
        w.Hex(a.v, a.aux == 16 ? 4 : 2);
        if (lng && a.aux == 16) w.S(" (extended)");
        break;
      case NecCmd:
        w.S(lng ? "command 0x" : "C:");
        w.Hex(a.v, 2);
        if (err) w.S(lng ? " inverse mismatch" : "!");
        break;
      case Pulse:
      {
        // period: to the next pulse of the lane
        uint32_t period = 0;
        for (int j = i + 1; j < nFrames; j++)
          if (fr[j].kind == Pulse && fr[j].lane == a.lane) { period = fr[j].t0 - a.t0; break; }
        if (lng) w.S(c.inv[PPulse] ? "low " : "high ");
        w.Time(a.v / fs);
        if (period)
        {
          uint32_t pm = (uint32_t)(((uint64_t)a.v * 1000 + period / 2) / period);
          if (lng) { w.S(" T "); w.Time(period / fs); w.C(' '); w.Freq(fs / period); }
          w.C(' '); w.Dec(pm / 10); w.C('.'); w.Dec(pm % 10); w.C('%');
        }
        break;
      }
      case Count:
        if (lng)
        {
          w.S(c.cntEdge == EdgeBoth ? "edge #" : c.cntEdge == EdgeFall ? "low pulse #" : "high pulse #");
          w.Dec(a.v);
          if (!(a.flags & FlPoint)) { w.C(' '); w.Time((a.t1 - a.t0 + 1) / fs); }
        }
        else w.Dec(a.v);
        break;
      case QuadRun:
      {
        int32_t s = (int32_t)a.v, m = s < 0 ? -s : s;
        if (lng)
        {
          w.S(s < 0 ? "backward " : "forward ");
          w.Dec((uint32_t)QuadScale(m, c));
          w.S(c.quadRes == 0 ? " steps " : " pulses ");
          w.Time((a.t1 - a.t0 + 1) / fs);
        }
        else { w.C(s < 0 ? '-' : '+'); w.Dec((uint32_t)QuadScale(m, c)); }
        break;
      }
      case QuadZ:
        if (lng)
        {
          int32_t s = (int32_t)a.v;
          w.S(a.aux ? "Z, revolution " : "Z, since start ");
          if (s < 0) w.C('-');
          w.Dec((uint32_t)QuadScale(s < 0 ? -s : s, c));
        }
        else w.S("Z");
        break;
      case QuadErr: w.S(lng ? "A and B changed together" : "AB!"); break;
      case StuffErr: w.S(lng ? "stuff error" : "STF!"); break;
      case UsbItem:
        Usb::Text(w, a.aux, a.v, err, lng, a.t1 - a.t0 + 1, [fs](TText& ww, uint32_t n) { ww.Time(n / fs); });
        break;
      case CamEdge: case CamSum: case CamAdj:
      {
        // angles in 0.01 deg: "244.30", deviations "+0.30"
        auto ang = [&](int v, bool sign, int dec) {
          if (sign) w.C(v < 0 ? '-' : '+');
          if (v < 0) v = -v;
          if (dec == 1) v = (v + 5) / 10;
          int sc = dec == 1 ? 10 : 100;
          w.Dec((uint32_t)(v / sc)); w.C('.');
          if (dec == 2 && v % sc < 10) w.C('0');
          w.Dec((uint32_t)(v % sc));
        };
        int k = a.aux & 0xff, r = k / 6;
        auto edge = [&]() { w.C('S'); w.Dec((uint32_t)(r + 1)); w.S(k & 1 ? " off " : " on "); };
        if (a.kind == CamEdge)
        {
          if (!lng) { ang((int)a.v, false, 1); if (err) w.C('!'); break; }
          if (k == 0xff) { w.S("edge "); ang((int)a.v, false, 2); w.S(" deg, not in the diagram"); break; }
          edge(); ang((int)a.v, false, 2); w.S(" deg (");
          int nom = CamNominal(c, k);
          ang(nom, false, 1); w.S(", "); ang(CamDiff((int)a.v, nom), true, 2); w.C(')');
          if (err) w.S(" out of tolerance");
          break;
        }
        if (a.kind == CamSum)
        {
          if (a.aux & 0x100)
          {
            if (lng) { edge(); ang(CamNominal(c, k), false, 1); w.S(": not seen"); }
            else w.S("S?");
            break;
          }
          int m = (int16_t)(a.v & 0xffff);
          if (!lng) { w.C('S'); w.Dec((uint32_t)(r + 1)); w.C(k & 1 ? 'v' : '^'); ang(m, true, 1); break; }
          edge(); ang(CamNominal(c, k), false, 1); w.S(": "); ang(m, true, 2);
          w.S(" deg, spread "); ang((int)(a.v >> 16), false, 2); w.S(err ? " ADJUST" : " ok");
          break;
        }
        int sh = (int16_t)(a.v & 0xffff), dw = (int16_t)(a.v >> 16), iv = (k % 6) / 2;
        if (!lng) { w.C('S'); w.Dec((uint32_t)(r + 1)); w.C(' '); ang(sh, true, 1); break; }
        w.C('S'); w.Dec((uint32_t)(r + 1)); w.S(" metal ");
        ang(c.camOn[r][iv] * 10, false, 1); w.S(".."); ang(c.camOff[r][iv] * 10, false, 1);
        w.S(": shift "); ang(sh, true, 2); w.S(", length "); ang(dw, true, 2); w.S(" deg");
        if (err) w.S(" ADJUST");
        break;
      }
      case CamRev:
        if (lng)
        {
          w.S("revolution "); w.Dec(a.aux); w.C(' '); w.Time(a.v / fs);
          w.C(' '); w.Num3(60.0f * fs / (float)(a.v ? a.v : 1)); w.S(" /min");
        }
        else { w.S("T "); w.Time(a.v / fs); }
        break;
      case CamNote:
        if (a.aux == 1) w.S(lng ? "cam: the reference edge is not in the diagram or its lane is off" : "REF?");
        else w.S(lng ? "cam: no revolution at a steady speed (continuous strokes, 2 revolutions at least)" : "STEADY?");
        break;
      case GpsHead:
        // the address: "$GPRMC" (short "RMC")
        if (lng) { w.C('$'); if (a.aux) { w.C((char)(a.aux >> 8)); w.C((char)a.aux); } }
        for (int k = 16; k >= 0; k -= 8) if ((a.v >> k) & 0xff) w.C((char)(a.v >> k));
        if (err) w.S(lng ? " broken" : "!");
        break;
      case GpsField:
      {
        int32_t v = (int32_t)a.v;
        auto fix = [&](int32_t x, int dec) {
          if (x < 0) { w.C('-'); x = -x; }
          int sc = 1; for (int k = 0; k < dec; k++) sc *= 10;
          w.Dec((uint32_t)(x / sc));
          if (dec) { w.C('.'); for (int k = sc / 10, r = x % sc; k; k /= 10) w.C((char)('0' + r / k % 10)); }
        };
        auto two = [&](uint32_t x) { w.C((char)('0' + x / 10 % 10)); w.C((char)('0' + x % 10)); };
        char code = (char)a.aux;
        // numeric fields: code, decimals, label, unit
        static const char tab[] = "H2HDOP \0\0P2PDOP \0\0V2VDOP \0\0K2\0 kn\0M2\0 km/h\0C2\0 deg\0A1alt \0 m\0"
          "N0sats \0\0U0used \0\0I0in view \0\0Q0quality \0\0F0fix \0\0";
        for (const char* t = tab; *t; )
        {
          const char* lab = t + 2;
          const char* unit = lab + strlen(lab) + 1;
          if (*t == code)
          {
            if (lng) { w.S(lab); }
            fix(v, t[1] - '0');
            if (lng) w.S(unit);
            break;
          }
          t = unit + strlen(unit) + 1;
        }
        switch (code)
        {
          case 'T':
            two(v / 3600000); w.C(':'); two(v / 60000 % 60); w.C(':'); two(v / 1000 % 60);
            if (lng) { w.C('.'); two(v % 1000 / 10); w.C((char)('0' + v % 10)); w.S(" UTC"); }
            break;
          case 'D': two(v & 0xff); w.C('.'); two(v >> 8 & 0xff); w.C('.'); w.Dec((uint32_t)v >> 16); break;
          case 'Y': case 'X':
            fix((v < 0 ? -v : v) / (lng ? 1 : 100), lng ? 7 : 5);
            w.C(code == 'Y' ? (v < 0 ? 'S' : 'N') : (v < 0 ? 'W' : 'E'));
            break;
          case 'S': if (lng) w.S("status "); w.C((char)v); break;
          case 'G': w.S(lng ? "message " : "#"); w.Dec(v & 0xff); w.C('/'); w.Dec((uint32_t)v >> 8); break;
          case 'Z':
            // PRN, elevation, azimuth, SNR (127: none)
            w.Dec(v & 0xff);
            if (lng) { w.S(" el "); w.Dec(v >> 8 & 0x7f); w.S(" az "); w.Dec(v >> 15 & 0x1ff); w.S(" SNR "); }
            else w.C(':');
            if ((v >> 24 & 0x7f) == 127) w.C('-'); else w.Dec(v >> 24 & 0x7f);
            if (lng) w.S(" dB");
            break;
        }
        if (nak) w.S(lng ? " no fix" : "!");
        break;
      }
      case GpsCk:
        w.C('*'); w.Hex(a.v, 2);
        if (lng) { if (err) { w.S(" bad, computed "); w.Hex(a.aux, 2); } else w.S(" ok"); }
        else if (err) w.C('!');
        break;
      case GpsUbx:
        w.S("UBX "); w.Hex(a.v >> 8 & 0xff, 2); w.C('-'); w.Hex(a.v & 0xff, 2);
        if (lng) { w.S(" length "); w.Dec(a.v >> 16); }
        if (err) w.S(lng ? " checksum bad" : "!");
        break;
      case GpsPps:
        w.S("PPS");
        if (!lng) break;
        for (int j = i + 1; j < nFrames; j++)
          if (fr[j].kind == GpsPps) { w.S(" period "); w.Time((fr[j].t0 - a.t0) / fs); break; }
        if (a.v != 0xffffffff) { w.S(", sentence after "); w.Time(a.v / fs); }
        break;
    }
    *w.p = 0;
    return (int)(w.p - buf);
  }

  // ------------------------------------------------------------ trigger
  // value kinds of a condition
  enum { VNone, VHex, VUs, VNum };
  struct TCond { const char* name; uint8_t id; uint8_t val; };
  enum ECond { CAny, CData, CRx, CTx, CBreak, CError, CPid, CAddrW, CAddrR, CAddr, CNack,
    CStart, CMosi, CMiso, CCmd, CReset, CRom, CFunc, CCanId, CColor, CLed, CNecAddr, CNecCmd,
    CRepeat, CWidthGt, CWidthLt, CPeriodGt, CEdgeN, CZ, CQuadErr,
    CUsbPid, CUsbAddr, CUsbReq, CGpsSent, CGpsNoFix, CGpsPps };

  // the conditions of a protocol, [0] is "off"
  inline const TCond* Conds(int proto, int& n)
  {
    static const TCond off[] = { { "off", 0, VNone } };
    static const TCond uart[] = { { "off", 0, VNone }, { "data", CData, VHex }, { "RX data", CRx, VHex },
      { "TX data", CTx, VHex }, { "break", CBreak, VNone }, { "error", CError, VNone } };
    static const TCond lin[] = { { "off", 0, VNone }, { "PID (id)", CPid, VHex }, { "data", CData, VHex },
      { "break", CBreak, VNone }, { "error", CError, VNone } };
    static const TCond i2c[] = { { "off", 0, VNone }, { "write addr", CAddrW, VHex }, { "read addr", CAddrR, VHex },
      { "addr R/W", CAddr, VHex }, { "data", CData, VHex }, { "NACK", CNack, VNone }, { "start", CStart, VNone } };
    static const TCond spi[] = { { "off", 0, VNone }, { "MOSI word", CMosi, VHex }, { "MISO word", CMiso, VHex },
      { "command", CCmd, VHex }, { "cut by CS", CError, VNone } };
    static const TCond ow[] = { { "off", 0, VNone }, { "reset", CReset, VNone }, { "ROM command", CRom, VHex },
      { "function cmd", CFunc, VHex }, { "data", CData, VHex }, { "error", CError, VNone } };
    static const TCond can[] = { { "off", 0, VNone }, { "ID", CCanId, VHex }, { "data", CData, VHex },
      { "error", CError, VNone } };
    static const TCond ws[] = { { "off", 0, VNone }, { "color", CColor, VHex }, { "LED number", CLed, VNum },
      { "error", CError, VNone } };
    static const TCond nec[] = { { "off", 0, VNone }, { "address", CNecAddr, VHex }, { "command", CNecCmd, VHex },
      { "repeat", CRepeat, VNone }, { "error", CError, VNone } };
    static const TCond ps2[] = { { "off", 0, VNone }, { "data", CData, VHex }, { "error", CError, VNone } };
    static const TCond pulse[] = { { "off", 0, VNone }, { "width >", CWidthGt, VUs }, { "width <", CWidthLt, VUs },
      { "period >", CPeriodGt, VUs } };
    static const TCond cnt[] = { { "off", 0, VNone }, { "edge number", CEdgeN, VNum } };
    static const TCond enc[] = { { "off", 0, VNone }, { "index Z", CZ, VNone }, { "A/B error", CQuadErr, VNone } };
    static const TCond usb[] = { { "off", 0, VNone }, { "PID", CUsbPid, VHex }, { "token address", CUsbAddr, VHex },
      { "setup request", CUsbReq, VHex }, { "data", CData, VHex }, { "reset", CReset, VNone }, { "error", CError, VNone } };
    static const TCond gps[] = { { "off", 0, VNone }, { "sentence", CGpsSent, VHex }, { "no fix", CGpsNoFix, VNone },
      { "PPS", CGpsPps, VNone }, { "error", CError, VNone } };
    switch (proto)
    {
      case PUart: n = 6; return uart;
      case PLin: n = 5; return lin;
      case PI2c: n = 7; return i2c;
      case PSpi: n = 5; return spi;
      case POneWire: n = 6; return ow;
      case PCan: n = 4; return can;
      case PWs2812: n = 4; return ws;
      case PNec: n = 5; return nec;
      case PPs2: n = 3; return ps2;
      case PPulse: n = 4; return pulse;
      case PCounter: n = 2; return cnt;
      case PEncoder: n = 3; return enc;
      case PUsb: n = 7; return usb;
      case PGps: n = 5; return gps;
    }
    n = 1;
    return off;
  }

  inline const TCond& Cond(const TCfg& c)
  {
    int n;
    const TCond* t = Conds(c.proto, n);
    int k = c.proto >= 0 && c.proto < Protos ? c.tCond[(int)c.proto] : 0;
    return t[k >= 0 && k < n ? k : 0];
  }

  inline bool MatchFrame(const TFrame* fr, int i, int nFrames, const TCfg& c, float fs)
  {
    const TFrame& f = fr[i];
    const TCond& cd = Cond(c);
    bool hex = ((f.v ^ c.tValue) & c.tMask) == 0;
    const int8_t* ln = c.lane[(int)c.proto];
    switch (cd.id)
    {
      case CData: return f.kind == Data && !(f.aux & AuxBadSlot) && hex;
      case CRx: return f.kind == Data && f.lane == ln[0] && hex;
      case CTx: return f.kind == Data && f.lane == ln[1] && hex;
      case CBreak: return f.kind == Break;
      case CError: return (f.flags & (FlErr | FlPar)) != 0;
      case CPid: return f.kind == Pid && (((f.v & 0x3f) ^ c.tValue) & c.tMask) == 0;
      case CAddrW: return f.kind == AddrW && hex;
      case CAddrR: return f.kind == AddrR && hex;
      case CAddr: return (f.kind == AddrW || f.kind == AddrR) && hex;
      case CNack: return (f.flags & FlNack) != 0;
      case CStart: return f.kind == Start || f.kind == Restart;
      case CMosi: return f.kind == Data && f.lane == ln[1] && hex;
      case CMiso: return f.kind == Data && f.lane == ln[2] && hex;
      case CCmd: return f.kind == Data && (f.flags & FlFirst) && (ln[1] < 0 || f.lane == ln[1]) && hex;
      case CReset: return f.kind == Reset || (f.kind == UsbItem && f.aux == Usb::KReset);
      case CRom: return f.kind == Data && (f.aux & AuxRom) && hex;
      case CFunc: return f.kind == Data && (f.aux & AuxFunc) && hex;
      case CCanId: return f.kind == CanId && hex;
      case CColor: return f.kind == Color && !(f.flags & FlErr) && hex;
      case CLed: return f.kind == Color && f.aux == c.tValue;
      case CNecAddr: return f.kind == NecAddr && hex;
      case CNecCmd: return f.kind == NecCmd && hex;
      case CRepeat: return f.kind == Repeat;
      case CWidthGt: return f.kind == Pulse && f.v / fs * 1e6f > c.tValue;
      case CWidthLt: return f.kind == Pulse && f.v / fs * 1e6f < c.tValue;
      case CPeriodGt:
        if (f.kind != Pulse) return false;
        for (int j = i + 1; j < nFrames; j++)
          if (fr[j].kind == Pulse && fr[j].lane == f.lane)
            return (fr[j].t0 - f.t0) / fs * 1e6f > c.tValue;
        return false;
      case CEdgeN: return f.kind == Count && f.v == c.tValue;
      case CZ: return f.kind == QuadZ;
      case CQuadErr: return f.kind == QuadErr;
      // the PID (4 bits), address | endpoint << 7 of IN / OUT / SETUP / PING,
      // bRequest of a setup packet
      case CUsbPid: return f.kind == UsbItem && f.aux == Usb::KPid && !(f.flags & FlErr) && hex;
      case CUsbAddr: return f.kind == UsbItem && f.aux == Usb::KAddr && hex;
      case CUsbReq: return f.kind == UsbItem && f.aux == Usb::KRequest && (((f.v & 0xff) ^ c.tValue) & c.tMask) == 0;
      // the sentence: its 3 letters as hex ("RMC": 524D43), no fix: RMC / GLL
      // status V, GGA quality 0, GSA fix 1
      case CGpsSent: return f.kind == GpsHead && hex;
      case CGpsNoFix: return f.kind == GpsField && (f.flags & FlNack);
      case CGpsPps: return f.kind == GpsPps;
    }
    return false;
  }

  // the frame of the trigger: the tNth frame that matches the condition
  // (and is followed on its lane by a frame with the value tThenValue when
  // tThen is on); -1: none
  inline int FindTrigger(const TFrame* fr, int nFrames, const TCfg& c, float fs)
  {
    const TCond& cd = Cond(c);
    if (cd.id == 0)
      return -1;
    const bool then = c.tThen && cd.val == VHex;
    int hits = 0, nth = c.tNth ? c.tNth : 1;
    for (int i = 0; i < nFrames; i++)
    {
      if (!MatchFrame(fr, i, nFrames, c, fs))
        continue;
      if (then)
      {
        // the next frame of the lane that has a value (no start / stop)
        int j = i + 1;
        while (j < nFrames && (fr[j].lane != fr[i].lane || (fr[j].flags & FlPoint))) j++;
        if (j >= nFrames || fr[j].v != c.tThenValue)
          continue;
      }
      if (++hits == nth)
        return i;
    }
    return -1;
  }

  // edge for the hardware trigger while waiting for the protocol trigger:
  // the start of activity on the main lane; false: no lane
  inline bool StartEdge(const TCfg& c, int& lane, bool& rise)
  {
    const int8_t* ln = c.lane[(int)c.proto];
    int inv = c.inv[(int)c.proto];
    switch (c.proto)
    {
      case PUart: lane = ln[0] >= 0 ? ln[0] : ln[1]; rise = inv; break;
      case PLin: case POneWire: lane = ln[0]; rise = inv && c.proto == PLin; break;
      case PCan: lane = ln[0]; rise = inv; break;
      case PI2c: lane = ln[1]; rise = false; break;
      case PSpi:
        if (ln[3] >= 0) { lane = ln[3]; rise = false; }
        else { lane = ln[0]; rise = !(c.spiMode & 2); }
        break;
      case PWs2812: lane = ln[0]; rise = true; break;
      case PNec: lane = ln[0]; rise = !inv; break;
      case PPs2: lane = ln[0]; rise = false; break;
      case PPulse: lane = ln[0]; rise = !inv; break;
      case PCounter: lane = ln[0]; rise = c.cntEdge != EdgeFall; break;
      case PEncoder: lane = ln[0]; rise = true; break;
      // SYNC: J -> K, D+ falls at full speed, rises at low speed
      case PUsb: lane = ln[0]; rise = c.usbSpeed == Usb::SpeedLow; break;
      case PCam: lane = ln[c.camRef / 6 & 3]; rise = !(c.camRef & 1) != !!inv; break;
      case PGps:
        lane = ln[0] >= 0 ? ln[0] : ln[1]; rise = inv;
        if (lane < 0) { lane = ln[2]; rise = !inv; }
        break;
      default: return false;
    }
    return lane >= 0 && lane < 4;
  }
}
