// Logic analyzer for the DS203 (LA104 OS): 4 channels (A, B against a
// threshold, C, D digital), run length capture in the FPGA (image
// LAFPGA.BIN, loaded for the time the application runs), up to 72 MS/s,
// 4095 changes, trigger with pretrigger, zoom / scroll, cursors, VCD and BMP.
//
// Keys:
//   Up / Down     menu item
//   Left / Right  change the item (View: scroll, Zoom: zoom, X1 / X2: move)
//   F1            run / stop
//   F2            exit (the oscilloscope FPGA image is loaded back)
//   F3            X1 / X2: next edge; Zoom: X1..X2 on the screen / whole
//                 capture; Dec: decoder setup; List: decoded frames;
//                 otherwise: whole capture
//   F4            save VCD (BMP: screenshot, List / Dec: decoded frames,
//                 X1 / X2: X1..X2 on the screen / whole capture;
//                 VCD item: the whole capture, only X1 .. X2 or open a file;
//                 Gen item: fire, in the mode Play the VCD playback)
//
// Protocol decoders (decode.h), those of the oscilloscope: UART, LIN, I2C,
// SPI, 1-Wire, CAN, WS2812, NEC IR, PS/2, pulses, counter, encoder on any
// lanes; the frames are drawn under the waveform of their lane and listed
// (List). Protocol trigger (Trig: Decoder): a condition on the frames,
// searched after every capture; without a match the analyzer captures again.

#include <library.h>
#include "fpga.h"
#include "la.h"
#include "decode.h"
#include "gen.h"
#include "vcd.h"
#include "../../65_minical/source/calib.h"
#include "../../common/lang.h"
#include "../../common/system.h"
#include "../../common/noflicker.h"

using namespace BIOS;

#ifdef _ARM
extern "C" char _addressGotEnd[];       // end of .got (app_ds203.lds, after .bss); the stack ends above it
#endif

namespace
{
  // ------------------------------------------------------------ colors
  const uint16_t clrBack = RGB565(000000);
  const uint16_t clrBar = RGB565(202060);
  const uint16_t clrText = RGB565(ffffff);
  const uint16_t clrDim = RGB565(808080);
  const uint16_t clrGrid = RGB565(303030);
  const uint16_t clrSel = RGB565(4060ff);
  const uint16_t clrTrig = RGB565(ff4040);
  const uint16_t clrX1 = RGB565(ff8080);
  const uint16_t clrX2 = RGB565(ffa020);
  const uint16_t clrOk = RGB565(40ff40);
  const uint16_t clrWarn = RGB565(ffc040);
  // lanes A, B, C, D (colors of the oscilloscope)
  const uint16_t clrLane[4] = { RGB565(ffff00), RGB565(00ffff), RGB565(ff60ff), RGB565(60ff60) };
  const char* const nameLane[4] = { "A", "B", "C", "D" };
  // state bit of a lane (state: bit 0 C, 1 D, 2 A, 3 B)
  const int bitLane[4] = { 4, 8, 1, 2 };

  // ------------------------------------------------------------ layout
  const int W = 400, H = 240;
  const int TitleH = 15, RulerY = 15, RulerH = 16;   // the ruler: a text, 2 rows of ticks
  // the zoom bar under the ruler: the whole capture, the shown part of it
  const int BarY = RulerY + RulerH, BarH = 6;
  const int LaneTop = BarY + BarH + 1, LaneH = 36, Lanes = 4;
  const int PlotX = 20, PlotW = W - PlotX - 2;        // 378 columns
  const int InfoY = LaneTop + Lanes * LaneH + 1;      // 183
  const int MenuY = InfoY + 15;                       // 198, two rows

  // ------------------------------------------------------------ capture data
  // words, then events in place: 16 KB in the RAM above the OS (DS203 VE)
  __attribute__((section(".bss_hi"))) uint32_t gEv[La::MaxEvents];
  int gEvents = 0;
  uint32_t gEnd = 0, gTrig = 0;         // samples
  float gRate = 1;                      // samples per second of the capture
  uint32_t gDiv = 1;                    // its divider of 72 MHz
  // samples of the capture to ps, exact (a sample is div / 72 us; the float
  // 1e12 / rate was a few ppm off)
  uint64_t SamplesToPs(uint64_t n) { uint64_t q = n * gDiv; return q / 9u * 125000u + q % 9u * 125000u / 9u; }
  bool gHave = false;

  // ------------------------------------------------------------ decoders
  enum { MaxFrames = 1024 };
  alignas(8) Dec::TFrame gFrames[MaxFrames];
  int gFrameN = 0;
  Dec::TStats gStats;
  bool gFrameOvf = false;
  char gDecNote[64] = "";
  bool gDecWarn = false;

  Dec::TCfg dc;
  const char* const DecFile = "LOGICDEC.CFG";
  void DecodeAndShow();
  // generator (Wave Out): defined with the generator setup
  extern Gen::TCfg gc;
  bool gSqOn = false;                   // square wave running
  char gViewFile[13] = "";              // the capture is this VCD file ("" a capture of the device)
  int8_t gVcdMode = 0;                  // VCD item, F4: 0 save the whole capture, 1 only X1 .. X2, 2 open a file
  uint32_t gFireAt = 0;                 // tick of the automatic shot (0: none)

  // protocol trigger: the capture matched (gTrig is the frame), retries
  bool gDecMatch = false;
  uint32_t gRetries = 0;

  // ------------------------------------------------------------ settings
  // sample rates: time bases of BIOS::ADC::ConfigureTimebase (30 samples / div)
  const float arrTime[] = { 200e-9f, 500e-9f, 1e-6f, 2e-6f, 5e-6f, 10e-6f, 20e-6f, 50e-6f,
    100e-6f, 200e-6f, 500e-6f, 1e-3f, 2e-3f, 5e-3f, 10e-3f, 20e-3f, 50e-3f, 100e-3f,
    200e-3f, 500e-3f, 1.0f };
  const uint32_t arrDiv[] = { 1, 2, 3, 5, 12, 24, 48, 120, 240, 480, 1200, 2400, 4800,
    12000, 24000, 48000, 120000, 240000, 480000, 1200000, 2400000 };
  const int Rates = sizeof(arrDiv) / sizeof(arrDiv[0]);
  int nRate = 2;                        // 24 MS/s

  // trigger: none, then rising / falling of A, B, C, D
  // the last: the protocol trigger of the decoder (setup page)
  const char* const nameTrig[] = { "none", "A rise", "A fall", "B rise", "B fall",
    "C rise", "C fall", "D rise", "D fall", "Decoder" };
  const int Trigs = 10;
  enum { TrigDec = 9 };
  int nTrig = 5;
  bool DecTrigOn()
  {
    return nTrig == TrigDec && dc.proto > Dec::POff && Dec::Cond(dc).id != 0;
  }
  const int arrPre[] = { 10, 25, 50, 75, 90 };
  int nPre = 1;
  int32_t thrMv[2] = { 1400, 1400 };    // A, B
  bool bRepeat = false;

  // channels on (FPGA 9.02 register 0x16; state bits: 1 C, 2 D, 4 A, 8 B):
  // the changes of a channel that is off take no words, the 4095 words go
  // to the channels that are on
  const uint8_t arrLanes[] = { 15, 7, 11, 13, 14, 3, 12, 5, 6, 9, 10, 1, 2, 4, 8 };
  const int LaneSets = sizeof(arrLanes);
  int nLanes = 0;                       // index of arrLanes
  // A, B (the ADC against a threshold) at 72 MS/s need FPGA 9.07 (SetFast);
  // with an older image only C, D work there: at that rate the channels on
  // are those of the setting without A, B (C and D when none is left), the
  // setting itself is kept for the lower rates
  const uint8_t MaskCD = 3;             // C | D (bitLane)
  bool Fast() { return arrDiv[nRate] == 1; }
  extern int gLaVersion;                // of the loaded image
  bool OnlyCD();                        // 72 MS/s without the ADC (before 9.07)
  uint8_t LanesOn()
  {
    uint8_t m = arrLanes[nLanes];
    if (OnlyCD())
    {
      m &= MaskCD;
      if (!m) m = MaskCD;
    }
    return m;
  }
  // 9.01, 9.02 channels on (register 0x16), 9.03 encoder counters (0x17)
  enum { LaVersion = 901, LaVersionMask = 902, LaVersionEnc = 906, LaVersionFast = 907, LaVersionMax = 999 };
  int gLaVersion = 0;
  bool OnlyCD() { return Fast() && gLaVersion < LaVersionFast; }
  uint8_t gCapMask = 15;                // channels on in the capture shown

  // view: left edge and zoom in 1/8 samples
  uint32_t viewLeft = 0;                // 1/8 sample
  uint32_t scale = 1;                   // 1/8 samples per column (any, not only 2^n)
  bool gZoomX = false;                  // the view is X1 .. X2 (Zoom F3 again: all)
  uint32_t cur[2] = { 0, 0 };           // cursors, samples

  enum { ItRate, ItTrig, ItPre, ItThrA, ItThrB, ItMode, ItLanes, ItView, ItZoom, ItX1, ItX2, ItDec, ItList, ItEnc, ItGen, ItVcd, ItBmp, Items };
  int nItem = ItView;

  enum { Idle, Waiting, Filling } eRun = Idle;
  char status[96] = "";
  uint16_t statusClr = clrText;

  Cal::TData gCal;
  uint8_t gSector[512];

  // ------------------------------------------------------------ text helpers
  char* PutU(char* p, uint32_t n)
  {
    char t[12]; int i = 0;
    do { t[i++] = '0' + n % 10; n /= 10; } while (n);
    while (i) *p++ = t[--i];
    *p = 0;
    return p;
  }

  // 3 significant digits with SI prefix, sign
  char* PutSI(char* p, float v, const char* unit)
  {
    static const char* const pre[] = { "p", "n", "u", "m", "", "k", "M", "G" };
    if (v < 0) { *p++ = '-'; v = -v; }
    int e = 4;
    if (v != 0)
    {
      while (v >= 999.5f && e < 7) { v /= 1000; e++; }
      while (v < 0.9995f && e > 0) { v *= 1000; e--; }
    }
    int dec = v >= 99.95f ? 0 : v >= 9.995f ? 1 : 2;
    int32_t n = (int32_t)(v * (dec == 0 ? 1 : dec == 1 ? 10 : 100) + 0.5f);
    if (dec == 0) p = PutU(p, n);
    else if (dec == 1) { p = PutU(p, n / 10); *p++ = '.'; p = PutU(p, n % 10); }
    else { p = PutU(p, n / 100); *p++ = '.'; *p++ = '0' + (n / 10) % 10; *p++ = '0' + n % 10; *p = 0; }
    strcpy(p, pre[e]); p += strlen(p);
    strcpy(p, unit); p += strlen(p);
    return p;
  }

  char* PutMv(char* p, int32_t mv)
  {
    if (mv < 0) { *p++ = '-'; mv = -mv; }
    p = PutU(p, mv / 1000); *p++ = '.';
    *p++ = '0' + (mv / 100) % 10; *p++ = '0' + (mv / 10) % 10;
    *p++ = 'V'; *p = 0;
    return p;
  }

  void Bar(int x1, int y1, int x2, int y2, uint16_t c)
  {
    // LCD::Bar asserts (halts) on an empty rectangle
    if (x1 < 0) x1 = 0;
    if (x2 > W) x2 = W;
    if (x2 > x1 && y2 > y1)
      LCD::Bar(x1, y1, x2, y2, c);
  }

  // texts of the interface: the translation (LANG.CFG, LANG/<code>/LOGIC.TXT)
  // of the whole string; composed strings take the translation of their parts
  int Text(int x, int y, uint16_t c, uint16_t b, const char* s) { return LCD::Print(x, y, c, b, Lang::T(s)); }
  // a text with a context (a word with two meanings): the translation of
  // "ctx:en", else en
  const char* TrCtx(const char* ctx, const char* en)
  {
    char key[40];
    int n = strlen(ctx);
    if (n + strlen(en) + 2 > sizeof(key)) return en;
    strcpy(key, ctx); key[n] = ':'; strcpy(key + n + 1, en);
    const char* t = Lang::T(key);
    return t == key ? en : t;
  }
  // a key, with the sleep of the display (SLEEP.CFG, set in the
  // oscilloscope): a key that wakes the display is used only for that
  KEY::EKey Key()
  {
    BIOS::WEB::Poll();                  // the web page (the module of the OS)
    Sleep::Tick();
    KEY::EKey key = KEY::GetKey();
    if (key != KEY::None && Sleep::Wake())
      return KEY::None;
    return key;
  }

  // appends the translation of en, returns the end
  char* Put(char* p, const char* en)
  {
    const char* t = Lang::T(en);
    size_t n = strlen(t);
    memcpy(p, t, n + 1);
    return p + n;
  }

  // ------------------------------------------------------------ time / view
  typedef NoFlicker::Row Row;           // a line of texts, drawn without clearing it before

  float SamplesToSec(int64_t n) { return (float)n / gRate; }
  uint32_t Total8() { return (gEnd ? gEnd : 1) << 3; }
  uint32_t Span8() { return (uint32_t)PlotW * scale; }

  void ClampView()
  {
    uint32_t total = Total8(), span = Span8();
    if (span >= total) viewLeft = 0;
    else if (viewLeft > total - span) viewLeft = total - span;
  }

  // zoom: 1/8 sample per column (8 columns per sample) .. 2^21 / 8 samples
  // per column (the longest capture, 4095 * 16384 samples, fits in 378
  // columns)
  const uint32_t ScaleMax = 1u << 21;

  // n / d rounded up
  uint32_t CeilDiv(uint64_t n, uint32_t d) { return (uint32_t)((n + d - 1) / d); }

  // the whole capture exactly on the screen
  void Fit()
  {
    scale = CeilDiv(Total8(), PlotW);
    if (scale < 1) scale = 1;
    if (scale > ScaleMax) scale = ScaleMax;
    viewLeft = 0;
    gZoomX = false;
    if (gVcdMode == 1) gVcdMode = 0;    // the whole capture on the screen: saved whole
  }

  int SampleToX(uint32_t s)
  {
    int64_t d = ((int64_t)s << 3) - viewLeft;
    // rounded down also for negative d
    return (int)(d >= 0 ? d / scale : -((-d + scale - 1) / scale));
  }

  uint32_t XToSample(int x)
  {
    return (uint32_t)(((uint64_t)viewLeft + (uint64_t)x * scale) >> 3);
  }

  // the samples [a, b) on the whole screen
  void ShowRange(uint32_t a, uint32_t b)
  {
    if (b <= a) b = a + 1;
    scale = CeilDiv((uint64_t)(b - a) << 3, PlotW);
    if (scale < 1) scale = 1;
    if (scale > ScaleMax) scale = ScaleMax;
    // centered when the range is shorter than the screen (8 columns per sample)
    int64_t left = ((int64_t)a << 3) - ((int64_t)PlotW * scale - ((int64_t)(b - a) << 3)) / 2;
    viewLeft = left < 0 ? 0 : (uint32_t)left;
    ClampView();
  }

  // the view centered on sample t (the zoom stays)
  void CenterOn(uint32_t t)
  {
    int64_t left = ((int64_t)t << 3) - (int64_t)Span8() / 2;
    viewLeft = left < 0 ? 0 : (uint32_t)left;
    ClampView();
  }

  // ------------------------------------------------------------ drawing
  void DrawTitle()
  {
    Row r(0, TitleH, clrBar);
    char s[120], *p = s;
    p = Put(p, "Logic ");
    if (gHave && gViewFile[0])
    {
      // a file: its name instead of the settings of a capture
      strcpy(p, gViewFile);
      p += strlen(p);
    }
    else
    {
    p = PutSI(p, 72e6f / arrDiv[nRate], "S/s");
    strcpy(p, "  "); p += 2;
    if (nTrig == TrigDec && dc.proto > Dec::POff)
    {
      strcpy(p, Dec::ProtoName[(int)dc.proto]); p += strlen(p); *p++ = ' ';
      p = Put(p, Dec::Cond(dc).name);
    }
    else
      p = Put(p, nameTrig[nTrig]);
    }
    // the generator is working or fires with every capture
    if (gSqOn || (gc.autoFire && Gen::IsShot(gc.mode)))
    {
      strcpy(p, " +Gen");
      p += 5;
    }
    r.Text(4, clrText, Lang::T(s));
    const char* st = Lang::T(eRun == Waiting ? "WAIT" : eRun == Filling ? "TRIG" : gHave ? "STOP" : "");
    uint16_t c = eRun == Waiting ? clrWarn : eRun == Filling ? clrOk : clrTrig;
    int stateX = st[0] ? W - Lang::Width(st) - 8 : W;
    if (gHave)
    {
      p = s; p = PutU(p, gEvents); p = Put(p, " ch ");
      p = PutSI(p, SamplesToSec(gEnd), "s");
      if (r.X() + 8 + Lang::Width(s) <= stateX - 4)
        r.Text(r.X() + 8, clrDim, s);
    }
    if (st[0])
      r.Box(stateX + 3, 3, clrBack, c, st);
    r.End();
  }

  // ruler label: 3 digits without trailing zeros (20us, 1.5ms, 0)
  void RulerLabel(char* str, float t)
  {
    if (t > -1e-12f && t < 1e-12f) { strcpy(str, "0"); return; }
    PutSI(str, t, "s");
    char* dot = strchr(str, '.');
    if (!dot) return;
    char* e = dot + 1;
    while (*e >= '0' && *e <= '9') e++;           // the unit follows
    char* z = e;
    while (z > dot + 1 && z[-1] == '0') z--;
    if (z == dot + 1) z = dot;
    memmove(z, e, strlen(e) + 1);
  }

  // width in pixels of the ruler label of t
  int LabelW(float t)
  {
    char str[16];
    RulerLabel(str, t);
    return strlen(str) * 8;
  }

  // step 1-2-5: the widest label of the view plus a gap between labels
  float RulerStep()
  {
    float colSec = SamplesToSec(1) * (float)scale / 8.0f;
    float tLeft = SamplesToSec((int64_t)XToSample(0) - gTrig);
    float tRight = SamplesToSec((int64_t)XToSample(PlotW - 1) - gTrig);
    float d = 1e-9f;
    for (int i = 0; i < 40; i++)
    {
      for (int m = 0; m < 3; m++)
      {
        float step = d * (m == 0 ? 1 : m == 1 ? 2 : 5);
        // labels at both ends of the view and next to them (the longest)
        float fl = tLeft / step, fr = tRight / step;
        if (fl < -1e8f || fl > 1e8f || fr < -1e8f || fr > 1e8f) continue;   // step far too small
        int k0 = (int)fl - 1, k1 = (int)fr + 1;
        int w = 0;
        for (int k = k0; k <= k0 + 2; k++) w = max(w, LabelW(k * step));
        for (int k = k1 - 2; k <= k1; k++) w = max(w, LabelW(k * step));
        if (step / colSec >= w + 10)
          return step;
      }
      d *= 10;
    }
    return d;
  }

  typedef NoFlicker::TColumn<Lanes * LaneH> TColumn;

  void DrawRuler()
  {
    int tick[40], ticks = 0;
    NoFlicker::Begin();
    if (gHave)
    {
      float step = RulerStep();
      // times relative to the trigger
      float tLeft = SamplesToSec((int64_t)XToSample(0) - gTrig);
      float tRight = SamplesToSec((int64_t)XToSample(PlotW - 1) - gTrig);
      int k0 = (int)(tLeft / step) - 1, k1 = (int)(tRight / step) + 1;
      int lastEnd = -100;
      for (int k = k0; k <= k1 && ticks < 40; k++)
      {
        float t = k * step;
        int64_t s = (int32_t)(t * gRate + (t < 0 ? -0.5f : 0.5f)) + gTrig;
        if (s < 0) continue;
        int x = SampleToX((uint32_t)s);
        if (x < 0 || x >= PlotW) continue;
        char str[16];
        RulerLabel(str, k == 0 ? 0.0f : t);
        tick[ticks++] = PlotX + x;
        int w = strlen(str) * 8;
        int tx = PlotX + x - w / 2;
        if (tx < 0) tx = 0;
        if (tx + w > W) tx = W - w;
        // never over the previous label (at the edges of the screen)
        if (tx < lastEnd + 4)
          continue;
        NoFlicker::Label(tx, RulerY, clrDim, clrBack, str);
        lastEnd = tx + w;
      }
    }
    TColumn c;
    c.y0 = RulerY; c.h = RulerH;
    for (int x = 0; x < W; x++)
    {
      c.Begin(x, clrBack);
      for (int i = 0; i < ticks; i++)
        if (tick[i] == x) c.Set(RulerY + RulerH - 3, RulerY + RulerH, clrDim);
      c.End();
    }
  }

  // ------------------------------------------------------------ decoded frames
  // role of a lane in the decoder ("" none); decoded: frames on it
  const char* Role(int lane, bool* decoded = nullptr)
  {
    if (decoded) *decoded = false;
    if (dc.proto <= Dec::POff || dc.proto >= Dec::Protos)
      return "";
    for (int r = 0; r < Dec::MaxRoles; r++)
      if (Dec::RoleName[(int)dc.proto][r] && dc.lane[(int)dc.proto][r] == lane)
      {
        if (decoded)
        {
          // the roles with frames
          static const uint8_t frameRoles[Dec::Protos] = { 0, 3, 1, 2, 6, 1, 1, 1, 1, 2, 1, 1, 7, 1, 15, 7 };
          *decoded = (frameRoles[(int)dc.proto] >> r) & 1;
        }
        return Dec::RoleShort[(int)dc.proto][r];
      }
    return "";
  }

  void FrameText(int i, char* s, int size, bool full)
  {
    Dec::Format(gFrames, i, gFrameN, dc, gRate, s, size, full);
  }

  uint16_t FrameColor(const Dec::TFrame& f)
  {
    if (f.flags & (Dec::FlErr | Dec::FlPar)) return clrTrig;
    if (f.flags & Dec::FlNack) return clrX1;
    switch (f.kind)
    {
      case Dec::AddrW: case Dec::AddrR: case Dec::Pid: case Dec::CanId: case Dec::NecAddr: case Dec::GpsHead: return clrX2;
      case Dec::Start: case Dec::Restart: case Dec::Reset: case Dec::Break: case Dec::Leader:
      case Dec::Sync: case Dec::QuadZ: case Dec::CamSum: case Dec::CamAdj: case Dec::GpsPps: return clrOk;
      case Dec::CamRev: return clrDim;
      case Dec::Stop: case Dec::Presence: case Dec::Repeat: case Dec::CanDlc: case Dec::CanCrc:
      case Dec::CanAck: case Dec::Checksum: case Dec::GpsCk: return clrWarn;
      case Dec::UsbItem:
        switch (f.aux)
        {
          case Usb::KPid: case Usb::KReset: case Usb::KKeepAlive: return clrOk;
          case Usb::KAddr: case Usb::KFrame: case Usb::KRequest: return clrX2;
          case Usb::KCrc5: case Usb::KCrc16: return clrWarn;
        }
        return clrText;
      case Dec::Color:
      {
        // the LED color itself, at least a bit bright
        uint32_t v = f.v;
        uint32_t r = (v >> 16) & 0xff, g = (v >> 8) & 0xff, b = v & 0xff;
        uint32_t m = r > g ? (r > b ? r : b) : (g > b ? g : b);
        if (m < 0x40) return clrText;
        // lighter, readable on black: halfway to white
        return RGB565RGB((r + 255) / 2, (g + 255) / 2, (b + 255) / 2);
      }
      default: return clrText;
    }
  }

  // frame row of a decoded lane: y0 + 18 .. y0 + 35
  // lanes on the screen: the channels of the capture shown, before a
  // capture the setting; a lane that is off is hidden (a trigger on it
  // still works), the others share its height
  uint8_t ShownMask()
  {
    if (gHave) return gCapMask;
    return gLaVersion >= LaVersionMask ? LanesOn() : 15;
  }

  // top and height of a lane, false when hidden
  bool LaneGeom(int lane, int& y0, int& h)
  {
    uint8_t m = ShownMask();
    if (!(m & bitLane[lane]))
      return false;
    int n = 0, k = 0;
    for (int l = 0; l < Lanes; l++)
      if (m & bitLane[l]) { if (l < lane) k++; n++; }
    const int total = Lanes * LaneH;  // 144
    h = total / n;
    y0 = LaneTop + k * h;
    if (k == n - 1) h = LaneTop + total - y0;   // the rest to the last
    return true;
  }

  // the texts of the frames of a lane: boxes from yT, 17 pixels high (the
  // boxes: TFrameBox, column by column)
  void LabelFrames(int lane, int yT)
  {
    int textEnd = -100;                 // no overlapping labels
    for (int i = 0; i < gFrameN; i++)
    {
      const Dec::TFrame& f = gFrames[i];
      if (f.lane != lane)
        continue;
      int x0 = SampleToX(f.t0), x1 = SampleToX(f.t1 + 1);
      if (x1 < 0) continue;
      if (x0 >= PlotW) break;
      bool point = f.flags & Dec::FlPoint;
      int cx0 = x0 < 0 ? 0 : x0, cx1 = x1 > PlotW ? PlotW : x1;
      if (point ? x0 < 0 : cx1 - cx0 < 3)
        continue;
      char s[24];
      FrameText(i, s, sizeof(s), false);
      int tw = strlen(s) * 8, tx;
      if (point)
      {
        // a point: line and the text at its right when the next frame of
        // the lane leaves room
        int next = PlotW;
        for (int j = i + 1; j < gFrameN; j++)
          if (gFrames[j].lane == lane) { next = SampleToX(gFrames[j].t0); break; }
        tx = x0 + 3;
        if (tx + tw > next - 1 || tx + tw > PlotW) continue;
      }
      else
      {
        // the text; too long: its first word (pulse width without the duty
        // cycle), never a cut value
        int room = (cx1 - cx0 - 2) / 8;
        if (room <= 0) continue;
        if ((int)strlen(s) > room)
        {
          char* sp = f.kind == Dec::Pulse ? strchr(s, ' ') : nullptr;
          if (!sp || sp - s > room) continue;
          *sp = 0;
          tw = strlen(s) * 8;
        }
        tx = (cx0 + cx1 - tw) / 2;
      }
      if (tx > textEnd)
      {
        NoFlicker::Label(PlotX + tx, yT + 1, FrameColor(f), clrBack, s);
        textEnd = tx + tw;
      }
    }
  }

  // the boxes of the frames of a lane for the columns from the left to the
  // right (the frames are sorted by their start; a frame may start a little
  // before the end of the one before it: two at once)
  struct TFrameBox
  {
    struct TBox { int x0, x1; uint16_t c; uint8_t kind; bool edgeL, edgeR; };   // columns x0 .. x1 - 1
    enum { Full = 1, Short = 2 };       // kind: 0 box, a line of the whole height, a short one
    int lane, yT;
    int i = -1;
    TBox a = {}, b = {};                // the frame now, the next one
    void Next()
    {
      a = b;
      Load();
    }
    void Load()
    {
      while (++i < gFrameN)
      {
        const Dec::TFrame& f = gFrames[i];
        if (f.lane != lane) continue;
        int x0 = SampleToX(f.t0), x1 = SampleToX(f.t1 + 1);
        if (x1 < 0) continue;
        if (x0 >= PlotW) break;
        b.edgeL = x0 >= 0; b.edgeR = x1 <= PlotW;
        b.kind = 0;
        if (f.flags & Dec::FlPoint)
        {
          if (x0 < 0) continue;
          x1 = x0 + 2;
          b.kind = Full;
        }
        if (x0 < 0) x0 = 0;
        if (x1 > PlotW) x1 = PlotW;
        if (!b.kind && x1 - x0 < 3) b.kind = Short;
        b.x0 = x0; b.x1 = x1 > x0 ? x1 : x0 + 1;
        b.c = FrameColor(f);
        return;
      }
      b.x0 = b.x1 = PlotW + 1;          // no more
    }
    void Piece(TColumn& col, int x, const TBox& f)
    {
      const int yB = yT + 17;
      if (f.kind == Short) col.Set(yT + 4, yB - 4, f.c);
      else if (f.kind == Full || (f.edgeL && x == f.x0) || (f.edgeR && x == f.x1 - 1)) col.Set(yT, yB, f.c);
      else { col.Set(yT, yT + 1, f.c); col.Set(yB - 1, yB, f.c); }
    }
    void Draw(TColumn& col, int x)
    {
      while (a.x1 <= x) Next();
      if (a.x0 <= x) Piece(col, x, a);
      while (b.x0 <= x)
      {
        Piece(col, x, b);
        if (b.x1 > x + 1) break;
        Load();
      }
    }
  };

  // column x of the lane: state and whether it changes inside the column
  void DrawLane(int lane)
  {
    int y0, h;
    if (!LaneGeom(lane, y0, h))
      return;
    bool decoded;
    const char* role = Role(lane, &decoded);
    // decoded lane: the waveform at the top, the frames right below it;
    // a high lane gets a higher waveform (up to 48 pixels)
    int yHi, yLo;
    if (decoded)
    {
      yHi = y0 + 3;
      yLo = min(y0 + h - 25, yHi + 40);
    }
    else
    {
      int sw = min(h - 14, 48);
      yHi = y0 + (h - sw - 2) / 2;
      yLo = yHi + sw;
    }
    NoFlicker::Begin();
    int ny = role[0] ? (decoded ? y0 + 2 : (yHi + yLo) / 2 - 15) : (yHi + yLo) / 2 - 7;
    NoFlicker::Label(4, ny, clrLane[lane], clrBack, nameLane[lane]);
    if (role[0])
      NoFlicker::Label(2, ny + 17, clrDim, clrBack, Lang::T(role));
    const bool have = gHave && gEvents != 0;
    if (decoded && have)
      LabelFrames(lane, yLo + 5);
    TFrameBox box;
    box.lane = lane; box.yT = yLo + 5;
    // the trigger and X1 / X2: dotted lines over all lanes
    int mark[3] = { -1, -1, -1 };
    if (gHave) { mark[0] = SampleToX(gTrig); mark[1] = SampleToX(cur[0]); mark[2] = SampleToX(cur[1]); }
    static const uint16_t clrMark[3] = { clrTrig, clrX1, clrX2 };
    TColumn col;
    col.y0 = y0; col.h = h;
    int bit = bitLane[lane];
    uint16_t c = clrLane[lane];
    int i = have ? La::Find(gEv, gEvents, XToSample(0)) : 0;
    int prev = -1;                      // the level at the end of the last column (-1: none)
    for (int sx = 0; sx < W; sx++)
    {
      int x = sx - PlotX;
      col.Begin(sx, clrBack);
      col.Set(y0 + h - 1, y0 + h, clrGrid);
      if (x >= 0 && x < PlotW)
      {
        if (have)
        {
          if (decoded) box.Draw(col, x);
          uint32_t s0 = XToSample(x), s1 = XToSample(x + 1);
          if (s1 > s0) s1--;
          if (s0 >= gEnd)
            prev = -1;
          else
          {
            while (i + 1 < gEvents && La::Time(gEv[i + 1]) <= s0) i++;
            int level = (La::State(gEv[i]) & bit) ? 1 : 0;
            // changes of this bit within the column
            bool edge = false;
            for (int j = i + 1; j < gEvents && La::Time(gEv[j]) <= s1; j++)
              if (((La::State(gEv[j]) & bit) ? 1 : 0) != level) { edge = true; break; }
            int y = level ? yHi : yLo;
            // a vertical line at a level change between columns or inside a column
            if (edge || (prev >= 0 && level != prev)) col.Set(yHi, yLo + 2, c);
            else col.Set(y, y + 2, c);
            prev = level;
            if (edge)
            {
              // the level at the end of the column
              uint32_t e = XToSample(x + 1);
              prev = (La::State(gEv[La::Find(gEv, gEvents, e > 0 ? e - 1 : 0)]) & bit) ? 1 : 0;
            }
          }
        }
        for (int m = 0; m < 3; m++)
          if (mark[m] == x)
            for (int y = LaneTop; y < y0 + h; y += 4)
              col.Set(y, y + 2, clrMark[m]);
      }
      col.End();
    }
  }

  void DrawInfo()
  {
    Row r(InfoY, 14, clrBar);
    if (!gHave)
      r.Text(4, clrDim, Lang::T("F1 run   inputs: A, B (threshold), C, D"));
    else
    {
      char s[64], *p = s;
      float t1 = SamplesToSec((int64_t)cur[0] - gTrig), t2 = SamplesToSec((int64_t)cur[1] - gTrig);
      strcpy(p, "X1 "); PutSI(p + 3, t1, "s");
      r.Text(4, clrX1, s);
      strcpy(p, "X2 "); PutSI(p + 3, t2, "s");
      r.Text(r.X() + 8, clrX2, s);
      float dt = t2 - t1;
      strcpy(p, "dX "); p = PutSI(p + 3, dt, "s");
      if (dt != 0) { strcpy(p, " "); p = PutSI(p + 1, 1.0f / (dt < 0 ? -dt : dt), "Hz"); }
      r.Text(r.X() + 8, clrText, s);
    }
    r.End();
  }

  void ItemText(int it, char* s)
  {
    char* p = s;
    switch (it)
    {
      case ItRate: PutSI(p, 72e6f / arrDiv[nRate], "S/s"); break;
      case ItTrig: Put(p, nameTrig[nTrig]); break;
      case ItPre: p = Put(p, "Pre "); p = PutU(p, arrPre[nPre]); strcpy(p, "%"); break;
      case ItThrA: strcpy(p, "A "); PutMv(p + 2, thrMv[0]); break;
      case ItThrB: strcpy(p, "B "); PutMv(p + 2, thrMv[1]); break;
      case ItMode: Put(p, bRepeat ? "Rep" : "Sgl"); break;
      case ItLanes:
      {
        // the letters of the channels on: A B C D
        static const uint8_t bit[4] = { 4, 8, 1, 2 };
        uint8_t m = gLaVersion >= LaVersionMask ? LanesOn() : 15;
        for (int l = 0; l < 4; l++)
          if (m & bit[l]) *p++ = "ABCD"[l];
        *p = 0;
        break;
      }
      case ItView: Put(p, "View"); break;
      case ItZoom: Put(p, "Zoom"); break;
      case ItX1: strcpy(p, "X1"); break;
      case ItX2: strcpy(p, "X2"); break;
      case ItDec: strcpy(p, Dec::ProtoName[(int)dc.proto]); break;
      case ItList: Put(p, "List"); break;
      case ItEnc: Put(p, "Enc"); break;
      case ItGen: strcpy(p, gc.mode == Gen::GSquare && gSqOn ? Lang::T("Sq ON") : TrCtx("gen", Gen::ModeName[(int)gc.mode])); break;
      case ItVcd: Put(p, gVcdMode == 2 ? "Open" : gVcdMode ? "VCD:X" : "VCD"); break;
      case ItBmp: Put(p, "BMP"); break;
    }
  }

  void DrawMenu()
  {
    // row 1: settings, row 2: view items
    for (int row = 0, it = 0; row < 2; row++)
    {
      Row r(MenuY + row * 14, row ? H - MenuY - 14 : 14, clrBack);
      int x = 3;
      for (; it < (row ? (int)Items : (int)ItView); it++)
      {
        char s[48];
        ItemText(it, s);
        const char* t = Lang::T(s);
        if (it == nItem) r.Box(x, 2, clrText, clrSel, t); else r.Text(x, clrDim, t);
        x += Lang::Width(t) + 6;
      }
      if (row)
      {
        // status at the right, its end cut when it would cover the items
        char st[sizeof(status)];
        strcpy(st, status);
        int room = (W - 2 - (x + 2)) / 8;
        if (room < 0) room = 0;
        Lang::Cut(st, room);
        if (st[0])
          r.Text(W - Lang::Width(st) - 2, statusClr, Lang::T(st));
      }
      r.End();
    }
  }

  void Status(uint16_t c, const char* s)
  {
    statusClr = c;
    Lang::Copy(status, s, sizeof(status));
    DrawMenu();
  }

  // as the zoom bar of the oscilloscope: the whole capture over the width of
  // the plot (gray), the part on the screen (black), a row for every lane
  // with its edges in the color of the lane, the trigger and X1 / X2
  void DrawZoomBar()
  {
    const int w = PlotW;
    int a = 0, b = 0, mk[3] = { -1, -1, -1 };
    const bool have = gHave && gEnd;
    if (have)
    {
      uint64_t total = Total8();
      a = (int)((uint64_t)viewLeft * w / total); b = (int)(((uint64_t)viewLeft + Span8()) * w / total);
      if (b < a + 3) b = a + 3;         // a short view stays visible
      if (b > w) { a -= b - w; b = w; }
      const uint32_t t[3] = { gTrig, cur[0], cur[1] };
      for (int m = 0; m < 3; m++)
        mk[m] = (int)((uint64_t)(t[m] < gEnd ? t[m] : gEnd - 1) * w / gEnd);
    }
    static const uint16_t cs[3] = { clrTrig, clrX1, clrX2 };
    NoFlicker::Begin();
    TColumn col;
    col.y0 = BarY; col.h = BarH;
    int i = 1;
    for (int sx = 0; sx < W; sx++)
    {
      int x = sx - PlotX;
      bool in = have && x >= -1 && x <= w;
      col.Begin(sx, in ? RGB565(505050) : clrBack);
      if (in && x >= a && x < b) col.Set(BarY + 1, BarY + BarH - 1, clrBack);
      if (in)
      {
        // the edges of this column
        int ch = 0;
        for (; i < gEvents && (int)((uint64_t)La::Time(gEv[i]) * w / gEnd) <= x; i++)
          ch |= La::State(gEv[i]) ^ La::State(gEv[i - 1]);
        for (int l = 0; l < Lanes; l++)
          if (ch & bitLane[l]) col.Set(BarY + 1 + l, BarY + 2 + l, clrLane[l]);
        for (int m = 0; m < 3; m++)
          if (mk[m] == x) col.Set(BarY, BarY + BarH, cs[m]);
      }
      col.End();
    }
  }

  void DrawPlot()
  {
    DrawRuler();
    DrawZoomBar();
    for (int l = 0; l < Lanes; l++)
      DrawLane(l);
    DrawInfo();
  }

  void DrawAll()
  {
    DrawTitle();
    DrawPlot();
    DrawMenu();
  }

  // ------------------------------------------------------------ analog inputs
  // 1 V/div up to 6 V, 2 V/div up to 13 V, else 5 V/div; 0 V at ADC 24
  int RangeFor(int32_t mv)
  {
    int32_t a = mv < 0 ? -mv : mv;
    return a <= 6000 ? 4 : a <= 13000 ? 5 : 6;
  }

  struct TAnalog { int range, pos, thr, hys; };

  TAnalog Analog(int ch)
  {
    TAnalog a;
    a.range = RangeFor(thrMv[ch]);
    const Cal::TCurve& c = gCal.c[ch][a.range];
    // position with the zero nearest to ADC 24
    a.pos = 0;
    float best = 1e9f;
    for (int p = 0; p < 256; p++)
    {
      float d = Cal::Zero(c, p) - 24.0f;
      if (d < 0) d = -d;
      if (d < best) { best = d; a.pos = p; }
    }
    // raw = zero + V * 65536 / (K * V/div)
    float perVolt = 65536.0f / (c.k * (Cal::RangeMv[a.range] / 1000.0f));
    float raw = Cal::Zero(c, a.pos) + thrMv[ch] / 1000.0f * perVolt;
    a.thr = (int)(raw + 0.5f);
    if (a.thr < 9) a.thr = 9;
    if (a.thr > 246) a.thr = 246;
    // hysteresis about 0.1 V, at least 2 steps
    a.hys = (int)(0.1f * perVolt + 0.5f);
    if (a.hys < 2) a.hys = 2;
    if (a.hys > 8) a.hys = 8;
    return a;
  }

  void LoadCalibration()
  {
    Cal::Default(gCal);
    if (FAT::Open(Cal::FileName, FAT::IoRead) == FAT::EOk)
    {
      if (FAT::Read(gSector) == FAT::EOk)
        Cal::Read(gCal, gSector);
      FAT::Close();
    }
  }

  // ------------------------------------------------------------ FPGA image
  const char* const ImageFile = "LAFPGA.BIN";

  bool LoadImage()
  {
    if (FAT::Open(ImageFile, FAT::IoRead) != FAT::EOk)
      return false;
    uint32_t size = FAT::GetFileSize();
    if (size < 30000 || size > 140000)
    {
      FAT::Close();
      return false;
    }
    Fpga::ConfigBegin();
    uint32_t sent = 0;
    bool ok = true;
    while (sent < size && ok)
    {
      if (FAT::Read(gSector) != FAT::EOk) { ok = false; break; }
      int n = size - sent < 512 ? (int)(size - sent) : 512;
      Fpga::ConfigData(gSector, n);
      sent += n;
    }
    bool done = Fpga::ConfigEnd();
    FAT::Close();
    gLaVersion = Fpga::Status() >> 6;
    return ok && done && gLaVersion >= LaVersion && gLaVersion <= LaVersionMax;
  }

  // the oscilloscope image back from the flash
  void SetMux(uint8_t m);
  void RestoreImage()
  {
    SetMux(0);
    Fpga::ConfigBegin();
    const uint8_t* p = (const uint8_t*)Fpga::FlashBase;
    for (int i = 0; i < Fpga::ImageSize; i += 4096)
      Fpga::ConfigData(p + i, Fpga::ImageSize - i < 4096 ? Fpga::ImageSize - i : 4096);
    Fpga::ConfigEnd();
  }

  // ------------------------------------------------------------ A, B at 72 MS/s
  // The ADC (AD9288-40) takes at most 40 MS/s per converter. FPGA 9.07 runs
  // it at 36 MS/s when the sample rate is 72 MS/s (fpga_ds203/la/AdcFast.v):
  //   A and B: 36 MS/s each, the FPGA puts the mean between two samples
  //   only A or only B: both converters on that input, half a clock apart,
  //   72 MS/s. The switch U16 (Bx0 PC13, Bx1 PE6) gives the amplifier of A
  //   to the converter of B, U5 (Ax0 PE4, Ax1 PB9) that of B to the one of A.
  // Register 0x1B delays C, D by the latency of the ADC, at every rate.
  // 72 MS/s: measured on the device, one signal on A and C (100 kHz): with
  // these values the rising edges of A are 0 .. 1 sample late, the falling
  // ones 0 .. 1 early (the thresholds of A and C differ). The input of B is one
  // sample slower than that of A.
  enum { FastHalf = 1, FastInter = 2, FastMean = 4, FastInB = 8 };   // 0x1A, bit 3: only here
  uint8_t gMux = 0;                     // 0, 1 both converters on A, 2 on B
  uint32_t gMuxOld[2];
  void MuxPin(uint32_t gpio, int pin, bool on)
  {
    *(volatile uint32_t*)(gpio + 0x10) = on ? 1u << pin : 0x10000u << pin;
  }
  bool MuxGet(uint32_t gpio, int pin) { return (*(volatile uint32_t*)(gpio + 0x0C) >> pin) & 1; }
  enum : uint32_t { PortB = 0x40010C00, PortC = 0x40011000, PortE = 0x40011800 };
  void SetMux(uint8_t m)
  {
    if (m == gMux) return;
    // the range of the other channel back, as the BIOS had set it
    if (gMux == 1) { MuxPin(PortC, 13, gMuxOld[0]); MuxPin(PortE, 6, gMuxOld[1]); }
    if (gMux == 2) { MuxPin(PortE, 4, gMuxOld[0]); MuxPin(PortB, 9, gMuxOld[1]); }
    if (m == 1)
    {
      gMuxOld[0] = MuxGet(PortC, 13); gMuxOld[1] = MuxGet(PortE, 6);
      MuxPin(PortC, 13, true); MuxPin(PortE, 6, false);
    }
    if (m == 2)
    {
      gMuxOld[0] = MuxGet(PortE, 4); gMuxOld[1] = MuxGet(PortB, 9);
      MuxPin(PortE, 4, true); MuxPin(PortB, 9, false);
    }
    gMux = m;
  }
  // register 0x1A and the switches; after ConfigureInput (it sets them)
  void SetFast(uint8_t v)
  {
    bool inter = (v & (FastHalf | FastInter)) == (FastHalf | FastInter);
    SetMux(!inter ? 0 : (v & FastInB) ? 2 : 1);
    if (gLaVersion >= LaVersionFast)
      Fpga::SetParam(0x1A, v & 7);
  }
  // used: the channels the capture needs (on, or the source of the trigger)
  uint8_t FastFor(uint8_t used)
  {
    if (!Fast()) return 0;
    uint8_t ab = used & 12;
    return ab == 4 ? FastHalf | FastInter : ab == 8 ? FastHalf | FastInter | FastInB : FastHalf | FastMean;
  }
  int SkewFor(uint8_t fast) { return !(fast & FastHalf) ? 5 : (fast & FastInB) ? 9 : (fast & FastInter) ? 8 : 10; }

  // ------------------------------------------------------------ capture
  int gPreWords = 0;

  void StartCapture()
  {
    TAnalog a = Analog(0), b = Analog(1);
    SetMux(0);
    ADC::Enable(true);
    ADC::ConfigureInput(ADC::EInput::CH1, ADC::ECouple::DC, (ADC::EResolution)a.range, a.pos * 4);
    ADC::ConfigureInput(ADC::EInput::CH2, ADC::ECouple::DC, (ADC::EResolution)b.range, b.pos * 4);
    ADC::ConfigureTimebase(arrTime[nRate]);

    // trigger mode: (source << 3) | 1 rising / 0 falling; 0x20 none
    int mode = 0x20, vthr = 128;
    int src = -1;
    bool rise = true;
    if (nTrig == TrigDec)
    {
      // protocol trigger: the capture starts at the activity of the main
      // lane, 10 % before it; the frames are searched after the capture
      int lane;
      if (DecTrigOn() && Dec::StartEdge(dc, lane, rise))
        src = lane;
    }
    else if (nTrig > 0)
    {
      src = (nTrig - 1) / 2;            // 0 A, 1 B, 2 C, 3 D
      rise = ((nTrig - 1) & 1) == 0;
    }
    if (src >= 0)
    {
      mode = (src << 3) | (rise ? 1 : 0);
      if (src == 0) vthr = a.thr;
      if (src == 1) vthr = b.thr;
    }
    gPreWords = src >= 0 ? 4094 * (nTrig == TrigDec ? 10 : arrPre[nPre]) / 100 : 0;
    // accept the trigger after the pretrigger words or 0.2 s at the latest
    float rate = 72e6f / arrDiv[nRate];
    uint32_t arm = (uint32_t)(rate * 0.2f / 1024.0f) + 1;
    if (arm > 0x7fff) arm = 0x7fff;

    Fpga::SetParam(0x00, mode);         // resets Depth / PerCnt / Delay
    Fpga::SetParam(0x01, vthr);
    Fpga::SetParam(0x06, 4094 & 255);   // Depth 4094: 4095 words are read
    Fpga::SetParam(0x07, 4094 >> 8);
    Fpga::SetParam(0x08, gPreWords & 255);
    Fpga::SetParam(0x09, gPreWords >> 8);
    Fpga::SetParam(0x10, a.thr);
    Fpga::SetParam(0x11, a.hys);
    Fpga::SetParam(0x12, b.thr);
    Fpga::SetParam(0x13, b.hys);
    Fpga::SetParam(0x14, arm & 255);
    Fpga::SetParam(0x15, arm >> 8);
    gCapMask = 15;
    if (gLaVersion >= LaVersionMask)
    {
      Fpga::SetParam(0x16, LanesOn());
      gCapMask = LanesOn();
    }
    if (gLaVersion >= LaVersionFast)
    {
      uint8_t fast = FastFor(LanesOn() | (src == 0 ? 4 : src == 1 ? 8 : 0));
      SetFast(fast);
      Fpga::SetParam(0x1B, SkewFor(fast));
    }
    ADC::Restart(0);
    // the shot of the generator when the trigger is armed: after the
    // pretrigger words or the arm time, whichever comes first (a quiet line)
    gFireAt = 0;
    if (gc.autoFire && Gen::IsShot(gc.mode))
    {
      uint32_t ms = (uint32_t)((float)arm * 1024.0f * 1000.0f / rate) + 3;
      gFireAt = SYS::GetTick() + ms;
      if (!gFireAt) gFireAt = 1;
    }
    eRun = Waiting;
    DrawTitle();
  }

  // pointers while the capture may still run: two equal reads
  uint16_t ReadStable(uint8_t sel)
  {
    uint16_t v = Fpga::ReadSelected(sel), w;
    for (int i = 0; i < 4; i++)
    {
      w = Fpga::ReadSelected(sel);
      if (w == v) break;
      v = w;
    }
    return v;
  }

  // reads the words (full, or up to the write pointer when stopped)
  bool ReadCapture()
  {
    uint16_t r50 = ReadStable(0x50), r51 = ReadStable(0x51);
    int bptr = r50 & 0xfff, wptr = r51 & 0xfff;
    bool wrapped = r50 & 0x8000, full = r51 & 0x8000, ready = r51 & 0x4000;
    if (!ready)
      return false;
    int n = full ? La::MaxWords : ((wptr - (bptr - gPreWords)) & 0xfff);
    // stopped: also the word at the write pointer, the run that lasts now
    // (the FPGA writes it in every sample). Without it the capture ended at
    // the last edge and the last byte of a UART had no stop bit
    if (!full && n < La::MaxWords)
      n++;
    int skip = (!wrapped && bptr < gPreWords) ? gPreWords - bptr : 0;
    if (n <= skip + 1)
      return false;
    ADC::Get();                         // the output register: previous word
    int m = 0;
    for (int i = 0; i < n; i++)
    {
      uint32_t v = ADC::Get();
      if (i >= skip)
        gEv[m++] = (((v >> 16) & 3) << 16) | (v & 0xffff);
    }
    uint32_t trig;
    gEvents = La::Decode(gEv, m, gPreWords + 1 - skip, gEv, gEnd, trig);
    // the triggering edge is one sample before the trigger word
    gTrig = gPreWords > 0 && trig > 0 ? trig - 1 : 0;
    gDiv = arrDiv[nRate];
    gRate = 72e6f / gDiv;
    gHave = true;
    gViewFile[0] = 0;
    // a signal: the display stays on
    if (gEvents > 2)
      Sleep::Activity();
    return true;
  }

  // view: the frame k at a third of the screen, about 60 columns wide
  void ShowFrame(int k)
  {
    uint64_t w8 = ((uint64_t)(gFrames[k].t1 - gFrames[k].t0 + 1)) << 3;
    scale = CeilDiv(w8, 60);
    if (scale < 1) scale = 1;
    gZoomX = false;
    int64_t left = ((int64_t)gFrames[k].t0 << 3) - (int64_t)Span8() / 3;
    viewLeft = left < 0 ? 0 : (uint32_t)left;
    ClampView();
  }

  // the data between X1 and X2 on the whole screen
  void ZoomX1X2()
  {
    if (!gHave) return;
    uint32_t a = cur[0] < cur[1] ? cur[0] : cur[1], b = cur[0] < cur[1] ? cur[1] : cur[0];
    if (a == b)
    {
      DrawAll();
      Status(clrWarn, "X1 = X2");
      return;
    }
    ShowRange(a, b);
    gZoomX = true;
    if (gVcdMode == 0) gVcdMode = 1;    // what is shown is saved (Left / Right on VCD: the whole)
    DrawAll();
    Status(clrOk, "X1-X2  F3: all");
  }

  // false: the protocol trigger did not match, capture again
  bool FinishCapture(bool stopped)
  {
    bool ok = ReadCapture();
    eRun = Idle;
    gDecMatch = false;
    if (ok)
    {
      Fit();
      // cursors: X1 on the first edge of the capture, X2 on the last one
      // (no edge: both on the trigger)
      if (gEvents >= 2)
      {
        cur[0] = La::Time(gEv[1]);
        cur[1] = La::Time(gEv[gEvents - 1]);
      }
      else
        cur[0] = cur[1] = gTrig;
      Status(clrOk, stopped ? "stopped" : "");
      DecodeAndShow();
      if (DecTrigOn())
      {
        int k = Dec::FindTrigger(gFrames, gFrameN, dc, gRate);
        if (k >= 0)
        {
          gDecMatch = true;
          gTrig = gFrames[k].t0;
          cur[0] = gFrames[k].t0;
          cur[1] = gFrames[k].t1 + 1;
          ShowFrame(k);
          char s[64], *p = s;
          p = Put(p, "match");
          if (gRetries) { strcpy(p, " #"); p = PutU(p + 2, gRetries + 1); }
          Status(clrOk, s);
        }
        else if (!stopped)
        {
          gRetries++;
          char s[64], *p = s;
          p = Put(p, "no match #"); p = PutU(p, gRetries + 1);
          Status(clrWarn, s);
          DrawTitle();
          DrawPlot();
          return false;
        }
        else
          Status(clrWarn, "no match");
      }
    } else
      Status(clrWarn, "no trigger");
    DrawTitle();
    DrawPlot();
    return true;
  }

  void PollCapture()
  {
    // status word: bit 5 Start, 4 Empty, 3 Full, 2 Ready, 1..0 data
    uint16_t st = Fpga::Status();
    bool full = st & 0x0008, ready = st & 0x0004;
    if (eRun == Waiting && ready)
    {
      eRun = Filling;
      DrawTitle();
    }
    if (full)
    {
      if (!FinishCapture(false) || bRepeat)
        StartCapture();
    }
  }

  // ------------------------------------------------------------ files
  struct TWriter
  {
    int n = 0;
    uint32_t total = 0;
    bool ok = true;
    void Put(char c)
    {
      gSector[n++] = (uint8_t)c;
      total++;
      if (n == 512) Flush();
    }
    void Str(const char* s) { while (*s) Put(*s++); }
    void Flush()
    {
      if (n && FAT::Write(gSector) != FAT::EOk) ok = false;
      n = 0;
    }
    void U64(uint64_t v)
    {
      char t[21]; int i = 0;
      do { t[i++] = '0' + (int)(v % 10); v /= 10; } while (v);
      while (i) Put(t[--i]);
    }
    void Le16(uint16_t v) { Put(v & 0xff); Put(v >> 8); }
    void Le32(uint32_t v) { Le16(v & 0xffff); Le16(v >> 16); }
  };

  // first free name PREFIXnnn.EXT
  bool OpenNew(char* name, const char* prefix, const char* ext)
  {
    for (int i = 0; i < 1000; i++)
    {
      char* p = name;
      strcpy(p, prefix); p += strlen(p);
      *p++ = '0' + i / 100; *p++ = '0' + (i / 10) % 10; *p++ = '0' + i % 10;
      *p++ = '.'; strcpy(p, ext);
      if (FAT::Open(name, FAT::IoRead) == FAT::EOk)
      {
        FAT::Close();
        continue;
      }
      return FAT::Open(name, FAT::IoWrite) == FAT::EOk;
    }
    return false;
  }

  bool Finish(TWriter& w)
  {
    uint32_t len = w.total;
    if (w.n)
    {
      memset(gSector + w.n, 0, 512 - w.n);
      w.n = 512;
      w.Flush();
    }
    return FAT::Close(len) == FAT::EOk && w.ok;
  }

  // Value Change Dump: time in ps, the trigger is marked by $comment. part:
  // only the fragment X1 .. X2 (cursors), its start is the time 0 of the file
  // (the state of the lanes at X1 is written there, the edges up to X2 and an
  // end mark at X2 follow); else the whole capture
  void SaveVcd(bool part = false)
  {
    if (!gHave) { Status(clrWarn, "no capture"); return; }
    uint32_t t0 = 0, t1 = gEnd;
    if (part)
    {
      t0 = cur[0] < cur[1] ? cur[0] : cur[1];
      t1 = cur[0] < cur[1] ? cur[1] : cur[0];
      if (t1 > gEnd) t1 = gEnd;
      if (t1 <= t0) { Status(clrWarn, "X1 = X2"); return; }
    }
    char name[16];
    if (!OpenNew(name, "LA", "VCD")) { Status(clrTrig, "file error"); return; }
    TWriter w;
    w.Str("$comment LA104 logic analyzer, DS203 $end\n$comment ");
    if (part) w.Str("fragment X1 .. X2, ");
    w.Str("trigger at #");
    // the file starts at t0: the trigger may be before it (a signed number in a comment)
    int64_t trel = (int64_t)gTrig - (int64_t)t0;
    if (trel < 0) { w.Put('-'); trel = -trel; }
    w.U64(SamplesToPs((uint64_t)trel));
    w.Str(" $end\n$timescale 1ps $end\n$scope module la $end\n");
    const char ids[4] = { '!', '"', '#', '$' };
    for (int l = 0; l < 4; l++)
    {
      w.Str("$var wire 1 "); w.Put(ids[l]); w.Put(' '); w.Str(nameLane[l]); w.Str(" $end\n");
    }
    w.Str("$upscope $end\n$enddefinitions $end\n");
    // the first event is the state at t0 (the event that holds sample t0)
    int i0 = La::Find(gEv, gEvents, t0);
    int last = -1;
    uint32_t lastRel = 0;
    for (int i = i0; i < gEvents && w.ok; i++)
    {
      uint32_t t = La::Time(gEv[i]);
      if (i > i0 && t > t1) break;
      uint32_t rel = i == i0 ? 0 : t - t0;
      int s = La::State(gEv[i]);
      w.Put('#'); w.U64(SamplesToPs(rel)); w.Put('\n');
      for (int l = 0; l < 4; l++)
      {
        int b = bitLane[l];
        if (last < 0 || ((s ^ last) & b))
        {
          w.Put((s & b) ? '1' : '0'); w.Put(ids[l]); w.Put('\n');
        }
      }
      last = s;
      lastRel = rel;
    }
    if (lastRel != t1 - t0 || last < 0)
    {
      w.Put('#'); w.U64(SamplesToPs(t1 - t0)); w.Put('\n');
    }
    bool ok = Finish(w);
    char s[40];
    strcpy(s, ok ? name : "save error");
    Status(ok ? clrOk : clrTrig, s);
  }

  // decoded frames: time from the trigger in ns, lane, role, text
  bool SaveCsv()
  {
    char name[16];
    if (!OpenNew(name, "LA", "CSV")) { strcpy(status, "file error"); return false; }
    TWriter w;
    w.Str("time_ns,lane,role,frame\n");
    for (int i = 0; i < gFrameN && w.ok; i++)
    {
      const Dec::TFrame& f = gFrames[i];
      int64_t d = (int64_t)f.t0 - gTrig;
      if (d < 0) { w.Put('-'); d = -d; }
      w.U64(SamplesToPs((uint64_t)d) / 1000);
      w.Put(','); w.Str(nameLane[f.lane]); w.Put(','); w.Str(Role(f.lane)); w.Put(',');
      char s[64];
      FrameText(i, s, sizeof(s), true);
      // a comma or quote in ASCII: quoted
      bool q = strchr(s, ',') || strchr(s, '"');
      if (q) w.Put('"');
      for (char* c = s; *c; c++) { if (*c == '"') w.Put('"'); w.Put(*c); }
      if (q) w.Put('"');
      w.Put('\n');
    }
    bool ok = Finish(w);
    strcpy(status, ok ? name : "save error");
    statusClr = ok ? clrOk : clrTrig;
    return ok;
  }

  void SaveBmp()
  {
    char name[16];
    if (!OpenNew(name, "LA", "BMP")) { Status(clrTrig, "file error"); return; }
    TWriter w;
    const uint32_t nHeader = 14 + 40 + 12, nData = W * H * 2;
    w.Put('B'); w.Put('M'); w.Le32(nHeader + nData); w.Le32(0); w.Le32(nHeader);
    w.Le32(40); w.Le32(W); w.Le32(H); w.Le16(1); w.Le16(16); w.Le32(3); w.Le32(nData);
    w.Le32(2835); w.Le32(2835); w.Le32(0); w.Le32(0);
    w.Le32(0xf800); w.Le32(0x07e0); w.Le32(0x001f);
    for (int y = H - 1; y >= 0 && w.ok; y--)
      for (int x = 0; x < W; x++)
        w.Le16(LCD::GetPixel(x, y));
    bool ok = Finish(w);
    Status(ok ? clrOk : clrTrig, ok ? name : "save error");
  }

  // ------------------------------------------------------------ decoding
  void RunDecoder()
  {
    gFrameN = 0;
    gDecNote[0] = 0;
    gDecWarn = false;
    gFrameOvf = false;
    memset(&gStats, 0, sizeof(gStats));
    if (!gHave || dc.proto == Dec::POff || gEvents < 2)
      return;
    gFrameN = Dec::Decode(gEv, gEvents, gEnd, gRate, dc, gFrames, MaxFrames, gStats, gFrameOvf);
    char* p = gDecNote;
    *p = 0;
    gDecWarn = true;
    if (gStats.noLane) { Put(p, "lanes: F3 on Dec"); return; }
    if (gStats.slow) { Put(p, "rate too low"); return; }
    if (gFrameOvf) { Put(p, "1024 frames max"); return; }
    gDecWarn = false;
    switch (dc.proto)
    {
      case Dec::PUart: case Dec::PLin: case Dec::PCan:
        if (gStats.baud) { p = PutU(p, gStats.baud); Put(p, dc.proto == Dec::PCan ? " bit/s" : " Bd"); }
        break;
      case Dec::PUsb:
        if (gStats.baud) { p = PutSI(p, (float)gStats.baud, "bit/s"); Put(p, gStats.baud > 2000000 ? " FS" : " LS"); }
        break;
      case Dec::PCounter:
        p = PutU(p, gStats.edges); Put(p, " edges");
        break;
      case Dec::PGps:
      {
        // rate, UTC of the last time field, fix, satellites, bad sentences,
        // PPS -> the next sentence
        if (gStats.baud) { p = PutU(p, gStats.baud); p = Put(p, " Bd"); }
        if (!gStats.gpsSent && !gStats.gpsUbx) { gDecWarn = true; Put(p, " no NMEA"); break; }
        if (gStats.gpsTime >= 0)
        {
          int32_t s = gStats.gpsTime / 1000;
          *p++ = ' ';
          for (int k = 0, d = 3600; k < 3; k++, d /= 60)
          {
            int v = s / d % (k ? 60 : 24);
            *p++ = (char)('0' + v / 10); *p++ = (char)('0' + v % 10);
            if (k < 2) *p++ = ':';
          }
        }
        if (gStats.gpsFix) { p = Put(p, " fix "); *p++ = gStats.gpsFix; }
        if (gStats.gpsSats) { p = Put(p, " sat "); p = PutU(p, gStats.gpsSats); }
        if (gStats.gpsBad) { p = Put(p, " bad "); p = PutU(p, gStats.gpsBad); gDecWarn = true; }
        if (gStats.gpsPps) { p = Put(p, " PPS "); p = PutSI(p, gStats.gpsPpsDelay / gRate, "s"); }
        *p = 0;
        break;
      }
      case Dec::PCam:
      {
        // revolutions, period, strokes per minute, edges out of the tolerance
        if (!gStats.camRevs) { gDecWarn = true; Put(p, "continuous strokes, 2 rev"); break; }
        p = Put(p, "rev "); p = PutU(p, gStats.camRevs); *p++ = ' ';
        p = PutSI(p, gStats.camPeriod / gRate, "s");
        p = Put(p, " out "); p = PutU(p, gStats.camOut);
        if (gStats.camMaxDev)
        {
          p = Put(p, " max "); p = PutU(p, gStats.camMaxDev / 100); *p++ = '.'; p = PutU(p, gStats.camMaxDev % 100 / 10);
        }
        if (gStats.camUneven > 50) p = Put(p, " uneven");
        if (gStats.camRefBad) p = Put(p, " ref?");
        *p = 0;
        gDecWarn = gStats.camOut != 0 || gStats.camRefBad;
        break;
      }
      case Dec::PPulse:
      {
        // mean frequency and duty cycle of the complete periods
        uint64_t sumP = 0, sumW = 0;
        uint32_t nP = 0;
        int last = -1;
        for (int i = 0; i < gFrameN; i++)
        {
          if (gFrames[i].kind != Dec::Pulse) continue;
          if (last >= 0) { sumP += gFrames[i].t0 - gFrames[last].t0; sumW += gFrames[last].v; nP++; }
          last = i;
        }
        if (nP)
        {
          p = PutSI(p, gRate * nP / (float)sumP, "Hz");
          p = Put(p, " duty ");
          uint32_t pm = (uint32_t)(sumW * 1000 / sumP);
          p = PutU(p, pm / 10); *p++ = '.'; p = PutU(p, pm % 10); strcpy(p, "%");
        }
        break;
      }
      case Dec::PEncoder:
      {
        int32_t steps = Dec::QuadScale(gStats.steps < 0 ? -gStats.steps : gStats.steps, dc);
        *p++ = gStats.steps < 0 ? '-' : '+';
        p = PutU(p, steps);
        if (gStats.havePerRev)
        {
          p = Put(p, " rev ");
          int32_t r = Dec::QuadScale(gStats.perRev < 0 ? -gStats.perRev : gStats.perRev, dc);
          p = PutU(p, r);
          // ? one revolution only, * Z missed (found from the distances)
          if (!gStats.revConfirmed) *p++ = '?';
          else if (gStats.missedZ) *p++ = '*';
          *p = 0;
        }
        if (gStats.resolved && gStats.dutyA >= 0 && gStats.dutyB >= 0)
        {
          p = Put(p, " A"); p = PutU(p, (gStats.dutyA + 5) / 10);
          p = Put(p, "% B"); p = PutU(p, (gStats.dutyB + 5) / 10); *p++ = '%'; *p = 0;
        }
        if (gStats.resolved && gStats.havePhase)
        {
          int ph = (gStats.phase * (dc.quadDir ? -1 : 1) + (gStats.phase < 0 ? -5 : 5)) / 10;
          p = Put(p, " ph"); *p++ = ph < 0 ? '-' : '+'; p = PutU(p, ph < 0 ? -ph : ph); *p = 0;
        }
        if (gStats.qRate != 0)
        {
          *p++ = ' ';
          float r = gStats.qRate / (dc.quadRes == 2 ? 4 : dc.quadRes == 1 ? 2 : 1);
          p = PutSI(p, r, "/s");
        }
        if (gStats.qErrors) { p = Put(p, " err "); p = PutU(p, gStats.qErrors); }
        break;
      }
    }
  }

  void DecodeAndShow()
  {
    RunDecoder();
    if (gDecNote[0])
      Status(gDecWarn ? clrWarn : clrOk, gDecNote);
  }

  void LoadDecoder()
  {
    if (FAT::Open(DecFile, FAT::IoRead) != FAT::EOk)
      return;
    if (FAT::Read(gSector) == FAT::EOk)
    {
      Dec::TCfg c;
      if (Dec::Load(gSector, c))
        dc = c;
    }
    FAT::Close();
  }

  extern Dec::TCfg gDecDisk;
  void SaveDecoder()
  {
    gDecDisk = dc;
    memset(gSector, 0, sizeof(gSector));
    memcpy(gSector, &dc, sizeof(dc));
    if (FAT::Open(DecFile, FAT::IoWrite) == FAT::EOk)
    {
      FAT::Write(gSector);
      FAT::Close(sizeof(dc));
    }
  }

  // ------------------------------------------------------------ decoder setup page
  enum { PkProto, PkLane, PkLaneOpt, PkNum, PkList, PkCond, PkHex, PkDec, PkHead, PkVcdFile, PkVcdChan,
    PkCamIv, PkCamTol, PkCamRef, PkCamCal, PkCamTake, PkCamFile, PkCamIo };
  void VcdParamText(int kind, char* s);
  struct TParam
  {
    const char* name;
    int kind;
    int8_t* v;
    uint32_t* v32;
    int lo, hi;
    const char* const* list;           // PkList: names
  };
  // PkCamIv: v32 holds &camOn[r][iv] (camOff 12 further)
  inline int16_t* V16(const TParam& q) { return (int16_t*)(void*)q.v32; }
  int gDigit = 0;                       // PkHex / PkDec: digit edited by Left / Right

  const char* const lstParity[] = { "none", "even", "odd" };
  const char* const lstLevel[] = { "normal", "inverted" };
  const char* const lstPulse[] = { "high pulses", "low pulses" };
  const char* const lstNec[] = { "idle low", "idle high (receiver)" };
  const char* const lstMode[] = { "0 CPOL 0 CPHA 0", "1 CPOL 0 CPHA 1", "2 CPOL 1 CPHA 0", "3 CPOL 1 CPHA 1" };
  const char* const lstOrder[] = { "MSB first", "LSB first" };
  const char* const lstWs[] = { "GRB (WS2812)", "RGB" };
  const char* const lstEdge[] = { "rising", "falling", "both" };
  const char* const lstRes[] = { "x4 (every edge)", "x2", "x1 (A periods)" };
  const char* const lstDir[] = { "A leads B: +", "A leads B: -" };
  const char* const lstZ[] = { "Z active high", "Z active low" };
  const char* const lstFmt[] = { "hex", "decimal", "ASCII" };
  const char* const lstUsb[] = { "auto", "full 12 Mbit/s", "low 1.5 Mbit/s" };
  const char* const lstOnOff[] = { "off", "on" };
  const char* const lstCamAuto[] = { "calibrated", "fit every capture" };
  const char* const lstCamPol[] = { "metal = high", "metal = low" };
  const char* const lstBaudU[] = { "auto", "300", "600", "1200", "2400", "4800", "9600", "14400",
    "19200", "28800", "31250", "38400", "57600", "76800", "115200", "230400", "250000", "460800",
    "500000", "921600", "1M", "1.5M", "2M", "3M", "4M" };
  const char* const lstBaudL[] = { "auto", "2400", "9600", "10417", "19200" };
  const char* const lstBaudC[] = { "auto", "10k", "20k", "33.3k", "50k", "83.3k", "100k", "125k",
    "250k", "500k", "800k", "1M" };

  int Params(TParam* p)
  {
    int n = 0;
    auto add = [&](const char* name, int kind, int8_t* v, int lo, int hi, const char* const* list = nullptr) {
      p[n++] = { name, kind, v, nullptr, lo, hi, list };
    };
    auto add32 = [&](const char* name, int kind, uint32_t* v) { p[n++] = { name, kind, nullptr, v, 0, 0, nullptr }; };
    const int pr = dc.proto;
    add("Protocol", PkProto, &dc.proto, 0, Dec::Protos - 1);
    if (pr == Dec::POff)
      return n;
    static char roleNames[Dec::MaxRoles][32];
    for (int r = 0; r < Dec::MaxRoles; r++)
      if (Dec::RoleName[pr][r])
      {
        char* q = roleNames[r];
        strcpy(q, Dec::RoleName[pr][r]);
        Put(q + strlen(q), " lane");
        add(roleNames[r], Dec::RoleOptional(pr, r) ? PkLaneOpt : PkLane, &dc.lane[pr][r], -1, 3);
      }
    switch (pr)
    {
      case Dec::PUart:
        add("Baud rate", PkList, &dc.uartBaud, 0, Dec::RateUartN - 1, lstBaudU);
        add("Data bits", PkNum, &dc.uartBits, 5, 9);
        add("Parity", PkList, &dc.uartParity, 0, 2, lstParity);
        add("Stop bits", PkNum, &dc.uartStop, 1, 2);
        add("Polarity", PkList, &dc.inv[pr], 0, 1, lstLevel);
        break;
      case Dec::PLin:
        add("Baud rate", PkList, &dc.linBaud, 0, Dec::RateLinN - 1, lstBaudL);
        add("Polarity", PkList, &dc.inv[pr], 0, 1, lstLevel);
        break;
      case Dec::PSpi:
        add("Mode", PkList, &dc.spiMode, 0, 3, lstMode);
        add("Word bits", PkNum, &dc.spiBits, 4, 32);
        add("Bit order", PkList, &dc.spiLsb, 0, 1, lstOrder);
        break;
      case Dec::PCan:
        add("Bit rate", PkList, &dc.canRate, 0, Dec::RateCanN - 1, lstBaudC);
        add("Polarity", PkList, &dc.inv[pr], 0, 1, lstLevel);
        break;
      case Dec::PWs2812: add("Color order", PkList, &dc.wsOrder, 0, 1, lstWs); break;
      case Dec::PNec: add("Polarity", PkList, &dc.inv[pr], 0, 1, lstNec); break;
      case Dec::PPulse: add("Pulses", PkList, &dc.inv[pr], 0, 1, lstPulse); break;
      case Dec::PCounter: add("Edges", PkList, &dc.cntEdge, 0, 2, lstEdge); break;
      case Dec::PEncoder:
        add("Resolution", PkList, &dc.quadRes, 0, 2, lstRes);
        add("Direction", PkList, &dc.quadDir, 0, 1, lstDir);
        add("Index Z", PkList, &dc.inv[pr], 0, 1, lstZ);
        break;
      case Dec::PUsb: add("Speed", PkList, &dc.usbSpeed, 0, 2, lstUsb); break;
      case Dec::PGps:
        add("Baud rate", PkList, &dc.uartBaud, 0, Dec::RateUartN - 1, lstBaudU);
        add("Polarity", PkList, &dc.inv[pr], 0, 1, lstLevel);
        break;
      case Dec::PCam:
      {
        // the diagram: the intervals of metal of each sensor (one empty row
        // to add one), the tolerance, the reference edge and its correction
        add("Sensor input", PkList, &dc.inv[pr], 0, 1, lstCamPol);
        static const char* const ivNames[Dec::MaxRoles][3] = {
          { "S1 metal 1", "S1 metal 2", "S1 metal 3" }, { "S2 metal 1", "S2 metal 2", "S2 metal 3" },
          { "S3 metal 1", "S3 metal 2", "S3 metal 3" }, { "S4 metal 1", "S4 metal 2", "S4 metal 3" } };
        for (int r = 0; r < Dec::MaxRoles; r++)
        {
          if (dc.lane[pr][r] < 0) continue;
          for (int iv = 0; iv < 3; iv++)
          {
            p[n++] = { ivNames[r][iv], PkCamIv, nullptr, (uint32_t*)(void*)&dc.camOn[r][iv], 0, 0, nullptr };
            if (dc.camOn[r][iv] == dc.camOff[r][iv]) break;
          }
        }
        add("Tolerance", PkCamTol, &dc.camTol, 1, 99);
        add("Reference", PkCamRef, &dc.camRef, 0, Dec::MaxRoles * 6 - 1);
        add("Ref. angle", PkList, &dc.camAuto, 0, 1, lstCamAuto);
        add("Calibration", PkCamCal, nullptr, 0, 0);
        add("Measured", PkCamTake, nullptr, 0, 0);
        add("Diagram file", PkCamFile, nullptr, 0, 0);
        add("File", PkCamIo, nullptr, 0, 0);
        return n;
      }
    }
    if (pr != Dec::PPulse && pr != Dec::PCounter && pr != Dec::PEncoder && pr != Dec::PWs2812)
      add("Format", PkList, &dc.fmt, 0, 2, lstFmt);
    // the protocol trigger
    add("-- Trigger (Trig: Decoder)", PkHead, nullptr, 0, 0);
    int nc;
    Dec::Conds(pr, nc);
    add("Condition", PkCond, &dc.tCond[pr], 0, nc - 1);
    const Dec::TCond& cd = Dec::Cond(dc);
    if (cd.id)
    {
      if (cd.val == Dec::VHex)
      {
        add32("Value", PkHex, &dc.tValue);
        add32("Mask", PkHex, &dc.tMask);
      }
      if (cd.val == Dec::VUs) add32("Time us", PkDec, &dc.tValue);
      if (cd.val == Dec::VNum) add32("Number", PkDec, &dc.tValue);
      if (cd.val == Dec::VHex)
      {
        add("Then next =", PkList, &dc.tThen, 0, 1, lstOnOff);
        if (dc.tThen) add32("Next value", PkHex, &dc.tThenValue);
      }
      add("Occurrence", PkNum, (int8_t*)&dc.tNth, 1, 99);
    }
    return n;
  }

  // digits of a value row
  int Digits(const TParam& q) { return 8; }
  // PkCamIv "244.0..042.0": the character of digit d (0: last of off)
  int CamIvChar(int d) { static const uint8_t pos[8] = { 11, 9, 8, 7, 4, 2, 1, 0 }; return pos[d & 7]; }
  char* PutAngle(char* p, int v10, bool lead)
  {
    // 0.1 deg: "244.0" ("042.0" with lead zeros)
    if (lead) { *p++ = (char)('0' + v10 / 1000 % 10); *p++ = (char)('0' + v10 / 100 % 10); }
    else if (v10 >= 100) { if (v10 >= 1000) *p++ = (char)('0' + v10 / 1000 % 10); *p++ = (char)('0' + v10 / 100 % 10); }
    *p++ = (char)('0' + v10 / 10 % 10); *p++ = '.'; *p++ = (char)('0' + v10 % 10); *p = 0;
    return p;
  }
  extern char gCamFile[13];
  extern char gCamMsg[24];
  bool CamMeasured(int16_t* on = nullptr, int16_t* off = nullptr);
  bool CamTake();
  bool CamSave(char* name);
  bool CamLoad(const char* name);
  void CamStepFile(int d);
  void CamParamText(const TParam& q, char* s)
  {
    char* p = s;
    switch (q.kind)
    {
      case PkCamIv:
      {
        const int16_t* a = V16(q);
        p = PutAngle(p, a[0], true); p = Put(p, ".."); PutAngle(p, a[12], true);
        if (a[0] == a[12]) Put(s + strlen(s), " (unused)");
        return;
      }
      case PkCamTol: p = PutAngle(p, *q.v, false); Put(p, " deg"); return;
      case PkCamRef:
      {
        int k = *q.v, r = k / 6;
        if (!Dec::CamUsed(dc, k)) { strcpy(s, "?"); return; }
        p = Put(p, "S"); p = PutU(p, r + 1); p = Put(p, (k & 1) ? " off " : " on ");
        PutAngle(p, Dec::CamNominal(dc, k) / 10, false);
        return;
      }
      case PkCamCal:
      {
        // the stored correction; the fit of the capture (Right takes it)
        auto sg = [&](int v) { *p++ = v < 0 ? '-' : '+'; if (v < 0) v = -v; p = PutU(p, v / 100); *p++ = '.';
          *p++ = (char)('0' + v / 10 % 10); *p++ = (char)('0' + v % 10); *p = 0; };
        sg(dc.camCal);
        if (gHave && dc.proto == Dec::PCam && gStats.camRevs) { p = Put(p, " fit "); sg(gStats.camFit); p = Put(p, " >"); }
        return;
      }
      case PkCamTake:
        strcpy(s, CamMeasured() ? "> as the diagram" : "no capture");
        return;
      case PkCamFile:
        strcpy(s, gCamFile[0] ? gCamFile : "-");
        return;
      case PkCamIo:
        strcpy(s, gCamMsg[0] ? gCamMsg : "< save  > load");
        return;
    }
    *s = 0;
  }

  void ParamText(const TParam& q, char* s)
  {
    if (q.kind == PkHead) { s[0] = 0; return; }
    if (q.kind == PkVcdFile || q.kind == PkVcdChan) { VcdParamText(q.kind, s); return; }
    if (q.kind >= PkCamIv) { CamParamText(q, s); return; }
    if (q.kind == PkHex) { strcpy(s, "0x"); char* p = s + 2; for (int i = 7; i >= 0; i--) *p++ = "0123456789ABCDEF"[(*q.v32 >> (i * 4)) & 15]; *p = 0; return; }
    if (q.kind == PkDec)
    {
      uint32_t v = *q.v32, d = 10000000;
      char* p = s;
      for (int i = 0; i < 8; i++, d /= 10) *p++ = '0' + (v / d) % 10;
      *p = 0;
      return;
    }
    int v = q.kind == PkNum && q.lo == 1 && q.hi == 99 ? *(uint8_t*)q.v : *q.v;
    switch (q.kind)
    {
      case PkProto: strcpy(s, Dec::ProtoName[v]); break;
      case PkLane: case PkLaneOpt:
        strcpy(s, v < 0 ? "-" : v == 0 ? "A (CH1)" : v == 1 ? "B (CH2)" : v == 2 ? "C" : "D");
        break;
      case PkNum: PutU(s, v); break;
      case PkList: strcpy(s, v >= q.lo && v <= q.hi ? q.list[v] : "?"); break;
      case PkCond: { int nc; strcpy(s, Dec::Conds(dc.proto, nc)[v < nc ? v : 0].name); break; }
    }
  }

  // ------------------------------------------------------------ generator setup
  Gen::TCfg gc;
  const char* const GenFile = "LOGICGEN.CFG";
  const char* const lstGenMode[] = { "off", "single pulse", "square wave", "burst", "test of the decoder", "VCD playback" };
  const char* const lstVcdRun[] = { "single", "cyclic" };
  const char* const lstVcdIdle[] = { "short", "as in file" };
  const char* const lstPol[] = { "active high", "active low" };

  void VcdPrepare();

  int GenParams(TParam* p)
  {
    int n = 0;
    auto add = [&](const char* name, int kind, int8_t* v, int lo, int hi, const char* const* list = nullptr) {
      p[n++] = { name, kind, v, nullptr, lo, hi, list };
    };
    auto add32 = [&](const char* name, int kind, uint32_t* v) { p[n++] = { name, kind, nullptr, v, 0, 0, nullptr }; };
    add("Mode", PkList, &gc.mode, 0, Gen::GModes - 1, lstGenMode);
    switch (gc.mode)
    {
      case Gen::GPulse:
        add32("Width us", PkDec, &gc.pulseUs);
        add("Polarity", PkList, &gc.pol, 0, 1, lstPol);
        break;
      case Gen::GSquare:
        add32("Frequency Hz", PkDec, &gc.freqHz);
        add("Duty %", PkNum, &gc.duty, 1, 99);
        break;
      case Gen::GBurst:
        add32("Pulses", PkDec, &gc.count);
        add32("Frequency Hz", PkDec, &gc.freqHz);
        add("Duty %", PkNum, &gc.duty, 1, 99);
        add("Polarity", PkList, &gc.pol, 0, 1, lstPol);
        break;
      case Gen::GTest:
        // the interface: the settings of the decoder (the same values as on
        // its setup page; auto baud / bit rate: 115200 / 19200 / 125 k, GPS 9600)
        if (dc.proto == Dec::PUart)
        {
          static const char* const lstPay[] = { "text Hello DS203!", "4 bytes of Value" };
          add("Data", PkList, &gc.payload, 0, 1, lstPay);
          if (gc.payload) add32("Value", PkHex, &gc.value);
          add("Baud rate", PkList, &dc.uartBaud, 0, Dec::RateUartN - 1, lstBaudU);
          add("Data bits", PkNum, &dc.uartBits, 5, 9);
          add("Parity", PkList, &dc.uartParity, 0, 2, lstParity);
          add("Stop bits", PkNum, &dc.uartStop, 1, 2);
          add("Polarity", PkList, &dc.inv[Dec::PUart], 0, 1, lstLevel);
        }
        if (dc.proto == Dec::PLin || dc.proto == Dec::PCan || dc.proto == Dec::POneWire || dc.proto == Dec::PNec)
          add32("Value", PkHex, &gc.value);
        if (dc.proto == Dec::PLin)
        {
          add("Baud rate", PkList, &dc.linBaud, 0, Dec::RateLinN - 1, lstBaudL);
          add("Polarity", PkList, &dc.inv[Dec::PLin], 0, 1, lstLevel);
        }
        if (dc.proto == Dec::PCan)
        {
          add("Bit rate", PkList, &dc.canRate, 0, Dec::RateCanN - 1, lstBaudC);
          add("Polarity", PkList, &dc.inv[Dec::PCan], 0, 1, lstLevel);
        }
        if (dc.proto == Dec::PNec)
          add("Polarity", PkList, &dc.inv[Dec::PNec], 0, 1, lstNec);
        if (dc.proto == Dec::PGps)
        {
          add("Baud rate", PkList, &dc.uartBaud, 0, Dec::RateUartN - 1, lstBaudU);
          add("Polarity", PkList, &dc.inv[Dec::PGps], 0, 1, lstLevel);
        }
        if (dc.proto == Dec::PWs2812)
        {
          static const char* const lstWsPay[] = { "test colors", "Value 0xRRGGBB" };
          add32("LEDs", PkDec, &gc.count);
          add("Colors", PkList, &gc.payload, 0, 1, lstWsPay);
          if (gc.payload) add32("Value", PkHex, &gc.value);
          add("Color order", PkList, &dc.wsOrder, 0, 1, lstWs);
        }
        if (dc.proto == Dec::PPulse || dc.proto == Dec::PCounter)
        {
          add32("Pulses", PkDec, &gc.count);
          add32("Frequency Hz", PkDec, &gc.freqHz);
          add("Duty %", PkNum, &gc.duty, 1, 99);
        }
        break;
    }
    if (gc.mode == Gen::GVcd)
    {
      VcdPrepare();
      add("File", PkVcdFile, nullptr, 0, 0);
      add("Channel", PkVcdChan, &gc.vcdChan, 0, Vcd::MaxVars - 1);
      add("Sweep", PkList, &gc.vcdSweep, 0, Vcd::Sweeps - 1, Vcd::SweepName);
      add("Pauses", PkList, &gc.vcdIdle, 0, 1, lstVcdIdle);
      add("Run", PkList, &gc.vcdRun, 0, 1, lstVcdRun);
      if (gc.vcdRun) add32("Repeats 0=endless", PkDec, &gc.vcdCount);
    }
    if (Gen::IsShot(gc.mode))
      add("With capture", PkList, &gc.autoFire, 0, 1, lstOnOff);
    return n;
  }

  uint32_t gGenTab[Gen::MaxTab];        // levels, then GPIOB_BSRR words

  bool GenBusy();

  // ------------------------------------------------------------ VCD playback: file, scan
  // the work area: the memory of the decoded frames (16 KB). It is not needed
  // while the setup page of the generator is open or a playback runs; the
  // frames are decoded again afterwards (SetupPage, VcdPlay).
  struct TVcdWork
  {
    Vcd::TScan scan;                  // the header and the edges of the signal
    char file[13];
    int8_t chan, sweep, idle, state;  // the scan is of this file / channel / sweep / pauses: 0 none, 1 ok, 2 error
    const char* err;
  };
  static_assert(sizeof(TVcdWork) < 2048, "the work area of the VCD playback");
  const uint32_t VcdHdr = (sizeof(TVcdWork) + 7) & ~7u;
  TVcdWork& VcdWork() { return *(TVcdWork*)gFrames; }
  uint32_t* VcdEdges() { return (uint32_t*)((uint8_t*)gFrames + VcdHdr); }
  uint32_t VcdCap() { return (uint32_t)(sizeof(gFrames) - VcdHdr) / 4; }
  bool gVcdWorkOk = false;              // gFrames holds the scan of the setup page
  bool gSetupOpen = false;              // the setup page is open (SetupPage)

  // the files *.VCD of the root: their number; the name of entry want (>= 0)
  // is copied to name, *curIdx: the index of the file cur
  int VcdList(int want, char* name, const char* cur, int* curIdx)
  {
    char path[2] = "";
    int n = 0;
    if (curIdx) *curIdx = -1;
    if (FAT::OpenDir(path) != FAT::EOk)
      return 0;
    FAT::TFindFile f;
    while (FAT::FindNext(&f) == FAT::EOk)
    {
      if ((f.nAtrib & FAT::EDirectory) || !Vcd::IsVcdName(f.strName))
        continue;
      if (n == want && name) strcpy(name, f.strName);
      if (cur && curIdx && Vcd::Eq(cur, f.strName)) *curIdx = n;
      n++;
    }
    return n;
  }

  // the next / previous file of the root
  void VcdStepFile(int d)
  {
    int ci = -1;
    int n = VcdList(-1, nullptr, gc.vcdFile, &ci);
    if (!n) { gc.vcdFile[0] = 0; return; }
    int i = ci < 0 ? (d > 0 ? 0 : n - 1) : (ci + d + n) % n;
    VcdList(i, gc.vcdFile, nullptr, nullptr);
    gc.vcdChan = 0;
  }

  // the whole file through a parser; false: the file cannot be read
  bool VcdFeed(const char* name, Vcd::TParser& p, Vcd::TEdgeFn fn, void* ctx)
  {
    if (FAT::Open(name, FAT::IoRead) != FAT::EOk)
      return false;
    uint32_t size = FAT::GetFileSize(), done = 0;
    bool ok = true;
    while (done < size)
    {
      if (FAT::Read(gSector) != FAT::EOk) { ok = false; break; }
      uint32_t n = size - done < 512 ? size - done : 512;
      p.Feed(gSector, (int)n, fn, ctx);
      done += n;
    }
    FAT::Close();
    p.End(fn, ctx);
    return ok;
  }

  bool VcdReadFile(const char* name, Vcd::TScan& sc)
  {
    bool ok = VcdFeed(name, sc.p, Vcd::OnEdge, &sc);
    Vcd::ScanEnd(sc);
    return ok;
  }

  // the file through the scan: the edges of the channel in the work area;
  // nullptr, or why not
  const char* VcdLoad(Vcd::TScan& sc)
  {
    Vcd::ScanStart(sc, gc.vcdChan, VcdEdges(), VcdCap(), gc.vcdSweep);
    if (!VcdReadFile(gc.vcdFile, sc)) return "file error";
    if (!sc.p.nVars) return "no signals in the file";
    if (gc.vcdChan >= sc.p.nVars) { gc.vcdChan = 0; return VcdLoad(sc); }
    if (sc.bad) return "too long: faster sweep";
    if (!gc.vcdIdle) Vcd::Trim(sc);
    return sc.ok ? nullptr : "no edges in the channel";
  }

  // for the setup page (once per file / channel / sweep): the variables of
  // the file and the length of the signal
  void VcdEnsureScan()
  {
    TVcdWork& w = VcdWork();
    if (!gVcdWorkOk) { memset(&w, 0, sizeof(w)); gVcdWorkOk = true; }
    if (w.state && w.chan == gc.vcdChan && w.sweep == gc.vcdSweep && w.idle == gc.vcdIdle && Vcd::Eq(w.file, gc.vcdFile))
      return;
    strcpy(w.file, gc.vcdFile);
    w.chan = gc.vcdChan;
    w.sweep = gc.vcdSweep;
    w.idle = gc.vcdIdle;
    w.state = 2;
    w.err = "no VCD file: Left / Right on File";
    if (!gc.vcdFile[0]) return;
    Bar(0, H - 34, W, H, clrBar);
    Text(4, H - 33, clrWarn, RGBTRANS, "reading the file...");
    w.err = VcdLoad(w.scan);
    w.chan = gc.vcdChan;
    if (!w.err) w.state = 1;
  }

  void VcdPrepare()
  {
    if (gSetupOpen) VcdEnsureScan();
  }

  void VcdParamText(int kind, char* s)
  {
    if (kind == PkVcdFile)
    {
      strcpy(s, gc.vcdFile[0] ? gc.vcdFile : "-");
      return;
    }
    s = PutU(s, gc.vcdChan + 1);
    if (gVcdWorkOk && VcdWork().scan.p.sel == gc.vcdChan && gc.vcdChan < VcdWork().scan.p.nVars)
    {
      *s++ = ' ';
      strcpy(s, VcdWork().scan.p.vars[(int)gc.vcdChan].name);
    }
  }

  // the line under the setup page / the status line
  void VcdInfo(char* s)
  {
    *s = 0;
    if (!gc.vcdFile[0]) { Put(s, "no VCD file: Left / Right on File"); return; }
    if (!(gSetupOpen && gVcdWorkOk))
    {
      strcpy(s, gc.vcdFile);
      return;
    }
    VcdEnsureScan();
    TVcdWork& w = VcdWork();
    if (w.state != 1) { Put(s, w.err ? w.err : "?"); return; }
    char* p = PutU(s, w.scan.n);
    p = Put(p, " edges ");
    p = PutSI(p, (float)w.scan.total * 250e-9f, "s");
    if (w.scan.trunc) Put(p, " cut");
  }

  void SeqInfo(const Gen::TSeq& q, char* s)
  {
    char* p = s;
    if (gc.mode == Gen::GPulse) { p = PutSI(p, q.div / 72e6f, "s"); Put(p, gc.pol ? " low" : " high"); return; }
    if (gc.mode == Gen::GTest) { strcpy(p, Dec::ProtoName[(int)dc.proto]); p += strlen(p); *p++ = ' '; }
    if (q.real > 0)
    {
      bool hz = gc.mode == Gen::GBurst || dc.proto == Dec::PPulse || dc.proto == Dec::PCounter;
      p = PutSI(p, q.real, hz ? "Hz" : "bit/s");
      *p++ = ' ';
    }
    p = PutSI(p, q.n * (float)q.div / 72e6f, "s");
    *p = 0;
    // the sample rate of the analyzer needed to see it: 8 samples per bit
    // (per period of a burst, per width of a pulse)
    float need = 0;
    if (gc.mode == Gen::GPulse) need = 8 * 72e6f / q.div;
    else if (q.real > 0) need = 8 * q.real;
    else if (gc.mode == Gen::GTest && (dc.proto == Dec::POneWire)) need = 1e6f;
    else if (gc.mode == Gen::GTest && (dc.proto == Dec::PNec)) need = 30e3f;
    if (need > 0 && 72e6f / arrDiv[nRate] < need)
    {
      p = Put(p, " rate>=");
      PutSI(p, need, "S/s");
    }
  }

  // what the generator will do (setup page, status)
  void GenInfo(char* s)
  {
    *s = 0;
    char* p = s;
    switch (gc.mode)
    {
      case Gen::GOff: Put(s, "Wave Out not used"); return;
      case Gen::GSquare:
      {
        uint32_t psc, arr;
        float real;
        if (!Gen::SquarePlan(gc.freqHz, psc, arr, real)) { Put(s, "frequency: 1 Hz .. 18 MHz"); return; }
        p = PutSI(p, real, "Hz");
        strcpy(p, " (TIM4)");
        return;
      }
      case Gen::GVcd:
        VcdInfo(s);
        return;
      default:
      {
        // the table is in use while a shot runs
        if (GenBusy()) { Put(s, "shot running"); return; }
        Gen::TSeq q;
        if (!Gen::Build(gc, dc, gGenTab, q)) { Put(s, q.err); return; }
        SeqInfo(q, s);
        return;
      }
    }
  }

  void LoadGen()
  {
    Gen::Defaults(gc);
    if (FAT::Open(GenFile, FAT::IoRead) != FAT::EOk)
      return;
    if (FAT::Read(gSector) == FAT::EOk)
    {
      Gen::TCfg c;
      memcpy(&c, gSector, sizeof(c));
      if (c.magic == Gen::CfgMagic && c.mode >= 0 && c.mode < Gen::GModes)
        gc = c;
    }
    FAT::Close();
  }

  void SaveGen()
  {
    memset(gSector, 0, sizeof(gSector));
    memcpy(gSector, &gc, sizeof(gc));
    if (FAT::Open(GenFile, FAT::IoWrite) == FAT::EOk)
    {
      FAT::Write(gSector);
      FAT::Close(sizeof(gc));
    }
  }

  // ------------------------------------------------------------ generator hardware
#ifdef _ARM
  inline volatile uint32_t& Reg(uint32_t a) { return *(volatile uint32_t*)a; }
#else
  // host builds (renderer, tests): no registers
  inline volatile uint32_t& Reg(uint32_t) { static volatile uint32_t dummy; return dummy; }
#endif
  enum : uint32_t {
    RCC_AHBENR = 0x40021014, RCC_APB1ENR = 0x4002101C,
    DMA2_ISR = 0x40020400, DMA2_IFCR = 0x40020404, GPIOB_ODR = 0x40010C0C,
    DMA2_CCR4 = 0x40020444, DMA2_CNDTR4 = 0x40020448, DMA2_CPAR4 = 0x4002044C, DMA2_CMAR4 = 0x40020450,
    TIM7_CR1 = 0x40001400, TIM7_DIER = 0x4000140C, TIM7_SR = 0x40001410, TIM7_EGR = 0x40001414,
    TIM7_CNT = 0x40001424, TIM7_PSC = 0x40001428, TIM7_ARR = 0x4000142C,
    TIM4_CR1 = 0x40000800, TIM4_EGR = 0x40000814, TIM4_PSC = 0x40000828, TIM4_ARR = 0x4000082C,
    TIM4_CCR1 = 0x40000834, GPIOA_CRL = 0x40010800, DAC_CR = 0x40007400,
    GPIOB_BSRR = 0x40010C10, Pb6Set = 1u << 6, Pb6Reset = 1u << 22 };

  bool GenBusy()
  {
#ifdef _ARM
    return (Reg(DMA2_CCR4) & 1) && Reg(DMA2_CNDTR4) != 0;
#else
    return false;
#endif
  }

  void GenStopDma()
  {
    Reg(DMA2_CCR4) = 0;
    Reg(TIM7_CR1) = 0x84;
  }

  // PB6 a GPIO output at a level (BIOS: DAC off, TIM4 and TIM7 stopped)
  void GenLevel(int level)
  {
    GenStopDma();
    DAC::SetMode(level ? DAC::EMode::LogicHigh : DAC::EMode::LogicLow, nullptr, 0);
  }

  void GenOff()
  {
    gSqOn = false;
    gFireAt = 0;
    GenLevel(0);
  }

  // square wave from TIM4 channel 1 on PB6 (as the generator of the
  // oscilloscope); false: frequency out of range
  bool GenSquare()
  {
    uint32_t psc, arr;
    float real;
    if (!Gen::SquarePlan(gc.freqHz, psc, arr, real))
      return false;
    GenStopDma();
    // PA4 (DAC) released: it is tied to PB6 on the board
    Reg(GPIOA_CRL) = (Reg(GPIOA_CRL) & ~(0xfu << 16)) | (0x4u << 16);
    Reg(DAC_CR) &= ~0x1fffu;
    DAC::SetMode(DAC::EMode::Square, nullptr, 0);
    DAC::SetFrequency((int)(real + 0.5f) > 0 ? (int)(real + 0.5f) : 1);
    DAC::SetDuty(gc.duty);
    Reg(TIM4_ARR) = arr - 1;
    Reg(TIM4_PSC) = psc - 1;
    Reg(TIM4_CCR1) = arr * gc.duty / 100;             // the high part (PWM mode 1)
    Reg(TIM4_EGR) = 1;
    return true;
  }

  // the table gGenTab (n words) to GPIOB_BSRR by DMA2 channel 4, paced by TIM7
  // (div ticks of 72 MHz per word), once or circular (circ = 0x20). PB6 is an
  // output at the idle level (the end of the table) and the first level is
  // set right before the timer starts
  void GenStart(uint32_t n, uint32_t div, uint32_t circ, int idle, int first)
  {
    gSqOn = false;
    GenLevel(idle);
    Reg(RCC_AHBENR) |= 2;               // DMA2
    Reg(RCC_APB1ENR) |= 0x20;           // TIM7
    Reg(DMA2_CPAR4) = GPIOB_BSRR;
    // TIM7 runs on after the last word of a shot: its request is left over and
    // the DMA would write the first word at once, before the first level (a
    // spike of 70 ns and the first pulse one period short). A transfer of one
    // word with the idle level takes it.
    static volatile uint32_t idleWord;
    idleWord = idle ? Pb6Set : Pb6Reset;
    Reg(TIM7_DIER) &= ~0x100u;
    Reg(TIM7_SR) = 0;
    Reg(DMA2_CMAR4) = (uint32_t)(uintptr_t)&idleWord;
    Reg(DMA2_CNDTR4) = 1;
    Reg(DMA2_CCR4) = 0x3A91;
    for (volatile int i = 0; i < 20; i++);
    Reg(DMA2_CCR4) = 0;
    Reg(DMA2_CMAR4) = (uint32_t)(uintptr_t)gGenTab;
    Reg(DMA2_CNDTR4) = n;
    Reg(DMA2_IFCR) = 0xF000;
    // priority very high, 32 bit to 32 bit, memory increment, to the peripheral
    Reg(DMA2_CCR4) = 0x3A90 | circ;
    uint32_t psc = (div - 1) / 65536 + 1, arr = (div + psc / 2) / psc;
    Reg(TIM7_CR1) = 0x84;               // stopped, update request only by overflow
    Reg(TIM7_PSC) = psc - 1;
    Reg(TIM7_ARR) = arr - 1;
    Reg(TIM7_CNT) = 0;
    Reg(TIM7_EGR) = 1;                  // load the prescaler (no DMA request: URS)
    Reg(TIM7_SR) = 0;
    Reg(TIM7_DIER) |= 0x100;            // DMA request on update
    Reg(DMA2_CCR4) |= 1;
    Reg(GPIOB_BSRR) = first ? Pb6Set : Pb6Reset;
    Reg(TIM7_CR1) = 0x85;
  }

  // one shot; s: what was generated or why not
  bool GenFire(char* s)
  {
    Gen::TSeq q;
    if (!Gen::IsShot(gc.mode))
    {
      strcpy(s, "no shot in this mode");
      return false;
    }
    if (!Gen::Build(gc, dc, gGenTab, q))
    {
      strcpy(s, q.err);
      return false;
    }
    for (int i = 0; i < q.n; i++)
      gGenTab[i] = gGenTab[i] ? Pb6Set : Pb6Reset;
    GenStart(q.n, q.div, 0, gGenTab[q.n - 1] == Pb6Set ? 1 : 0, q.first);
    SeqInfo(q, s);
    return true;
  }

  // ------------------------------------------------------------ VCD playback
  // One signal of a VCD file on Wave Out. The edges are converted to the
  // numbers of the samples of one cycle (vcd.h); the table of the DMA (gGenTab,
  // 1024 levels, circular) is filled half by half from them: DMA2 channel 4
  // writes it to GPIOB_BSRR paced by TIM7 (as a shot of the generator), the
  // flags half transfer / transfer complete of the channel say which half is
  // free again. The whole screen belongs to the playback (no drawing: the
  // halves must be filled in time); any key stops. The frames (their memory
  // holds the edges) are decoded again at the end.
  bool VcdPlay(char* msg)
  {
    const uint32_t HT = 1u << 14, TC = 1u << 13;        // DMA2 channel 4: ISR / IFCR bits
    if (!gc.vcdFile[0]) { Put(msg, "no VCD file: F3"); return false; }
    gFrameN = 0;
    gVcdWorkOk = false;                 // gFrames are the work area now
    TVcdWork& w = VcdWork();
    memset(&w, 0, sizeof(w));
    Text(4, MenuY, clrWarn, RGBTRANS, "reading the file...");

    const char* err = VcdLoad(w.scan);
    if (err)
    {
      LCD::Clear(clrBack);
      RunDecoder();
      DrawAll();
      Put(msg, err);
      return false;
    }
    int lv0 = w.scan.lv0;
    int lvEnd = Vcd::LevelEnd(w.scan);

    LCD::Clear(clrBack);
    Text(8, 20, clrText, RGBTRANS, "VCD playback, any key: stop");
    Text(8, 50, clrDim, RGBTRANS, gc.vcdFile);

    // the table: both halves, then the hardware as a shot of the generator
    uint32_t cycles = gc.vcdRun ? gc.vcdCount : 1;
    Vcd::TStream st;
    st.Init(VcdEdges(), w.scan.n, w.scan.total, lv0, cycles);
    int stopAfter = -1;                 // flags of the DMA left until all data is out
    Vcd::Fill(st, gGenTab, 512, Pb6Set, Pb6Reset);
    if (st.done) stopAfter = 1;
    Vcd::Fill(st, gGenTab + 512, 512, Pb6Set, Pb6Reset);
    if (st.done && stopAfter < 0) stopAfter = 2;

    GenStart(1024, Vcd::Div, 0x20, lv0, lv0);

    uint32_t t0 = SYS::GetTick(), lastTick = t0;
    bool stopped = false, under = false, byKey = false;
    while (!stopped)
    {
      uint32_t isr = Reg(DMA2_ISR);
      if (isr & (HT | TC))
      {
        if ((isr & HT) && (isr & TC)) under = true;     // a half was missed
        for (int h = 0; h < 2 && !stopped; h++)
        {
          uint32_t flag = h ? TC : HT;
          if (!(isr & flag)) continue;
          Reg(DMA2_IFCR) = flag;
          if (stopAfter > 0 && --stopAfter == 0) { stopped = true; break; }
          Vcd::Fill(st, gGenTab + h * 512, 512, Pb6Set, Pb6Reset);
          if (st.done && stopAfter < 0) stopAfter = 2;
        }
        continue;
      }
      uint32_t now = SYS::GetTick();
      if (now == lastTick)
        continue;
      lastTick = now;
      // a key (not in the first 300 ms: the F4 that started it)
      if (now - t0 > 300 && KEY::GetKey() != KEY::None)
        stopped = byKey = true;
    }
    // the level where the signal stopped
    int level = byKey ? (int)((Reg(GPIOB_ODR) >> 6) & 1) : lvEnd;
    uint32_t played = st.cyc;
    GenLevel(level);

    LCD::Clear(clrBack);
    RunDecoder();
    DrawAll();
    char* p = msg;
    if (under) p = Put(p, "underrun: slower sweep");
    else if (byKey) p = Put(p, "stopped");
    else
    {
      p = Put(p, "played ");
      p = PutU(p, played);
      p = Put(p, " x");
    }
    return !under;
  }

  // every setting in its range (a damaged LOGICDEC.CFG / LOGICGEN.CFG or
  // RAM must not lead to a table index out of range); true: repaired
  bool Sanitize()
  {
    bool fixed = false;
    Dec::TCfg d;
    Dec::Defaults(d);
    auto cl = [&](int8_t& v, int lo, int hi, int def) { if (v < lo || v > hi) { v = (int8_t)def; fixed = true; } };
    cl(dc.proto, 0, Dec::Protos - 1, 0);
    for (int pr = 0; pr < Dec::Protos; pr++)
    {
      for (int r = 0; r < Dec::MaxRoles; r++)
        if (Dec::RoleName[pr][r]) cl(dc.lane[pr][r], -1, 3, d.lane[pr][r]);
        else dc.lane[pr][r] = -1;
      cl(dc.inv[pr], 0, 1, d.inv[pr]);
      int nc;
      Dec::Conds(pr, nc);
      cl(dc.tCond[pr], 0, nc - 1, 0);
    }
    cl(dc.uartBaud, 0, Dec::RateUartN - 1, 0); cl(dc.uartBits, 5, 9, 8); cl(dc.uartParity, 0, 2, 0);
    cl(dc.uartStop, 1, 2, 1); cl(dc.linBaud, 0, Dec::RateLinN - 1, 0); cl(dc.spiMode, 0, 3, 0);
    cl(dc.spiBits, 4, 32, 8); cl(dc.spiLsb, 0, 1, 0); cl(dc.canRate, 0, Dec::RateCanN - 1, 0);
    cl(dc.wsOrder, 0, 1, 0); cl(dc.cntEdge, 0, 2, 0); cl(dc.quadRes, 0, 2, 0); cl(dc.quadDir, 0, 1, 0);
    cl(dc.fmt, 0, 2, 0); cl(dc.tThen, 0, 1, 0); cl(dc.usbSpeed, 0, 2, 0);
    for (int r = 0; r < Dec::MaxRoles; r++)
      for (int iv = 0; iv < 3; iv++)
        if (dc.camOn[r][iv] < 0 || dc.camOn[r][iv] > 3599 || dc.camOff[r][iv] < 0 || dc.camOff[r][iv] > 3599)
        { dc.camOn[r][iv] = dc.camOff[r][iv] = 0; fixed = true; }
    cl(dc.camTol, 1, 99, 20); cl(dc.camAuto, 0, 1, 1); cl(dc.camRef, 0, Dec::MaxRoles * 6 - 1, d.camRef);
    if (dc.camCal < -18000 || dc.camCal > 18000) { dc.camCal = 0; fixed = true; }
    if (dc.tNth < 1 || dc.tNth > 99) { dc.tNth = 1; fixed = true; }
    cl(gc.mode, 0, Gen::GModes - 1, 0); cl(gc.pol, 0, 1, 0); cl(gc.autoFire, 0, 1, 0);
    cl(gc.payload, 0, 1, 0); cl(gc.duty, 1, 99, 50);
    cl(gc.vcdRun, 0, 1, 0); cl(gc.vcdIdle, 0, 1, 0); cl(gc.vcdChan, 0, Vcd::MaxVars - 1, 0); cl(gc.vcdSweep, 0, Vcd::Sweeps - 1, 0);
    if (gc.vcdCount > 99999999) { gc.vcdCount = 0; fixed = true; }
    gc.vcdFile[12] = 0;
    if (gc.vcdFile[0] && !Vcd::IsVcdName(gc.vcdFile)) { gc.vcdFile[0] = 0; fixed = true; }
    return fixed;
  }

  // the rows of the setup page (one array for SetupPage and DrawSetup: 670
  // bytes less stack each)
  TParam gPar[26];

  // the setup page shows the decoder (0) or the generator (1)
  int gPage = 0;
  int PageParams(TParam* p) { return gPage ? GenParams(p) : Params(p); }

  const int SetupY = 20, SetupH = 16;
  int SetupRows() { return gPage ? 10 : 11; }

  void DrawSetup(int sel, int top)
  {
    Sanitize();
    { Row r(0, TitleH, clrBar); r.Text(4, clrText, Lang::T(gPage ? "Generator (Wave Out)" : "Decoder setup")); r.End(); }
    Bar(0, TitleH, W, SetupY, clrBack);
    TParam* p = gPar;
    int n = PageParams(p);
    const int rows = SetupRows();
    for (int k = 0; k < rows; k++)
    {
      int i = top + k;
      bool hl = i == sel;
      Row r(SetupY + k * SetupH, SetupH, hl ? clrSel : clrBack);
      if (i < n && p[i].kind == PkHead)
        r.Text(4, clrWarn, Lang::T(p[i].name));
      else if (i < n)
      {
        r.Text(12, hl ? clrText : clrDim, Lang::T(p[i].name));
        char str[48];
        ParamText(p[i], str);
        const char* s = Lang::T(str);
        // the edited digit
        int dig = !hl ? -1 : p[i].kind == PkCamIv ? CamIvChar(gDigit) :
          p[i].kind == PkHex ? 1 + Digits(p[i]) - gDigit : p[i].kind == PkDec ? Digits(p[i]) - 1 - gDigit : -1;
        if (dig < 0)
          r.Text(148, clrText, s);
        else
        {
          char d[2] = { str[dig], 0 };
          str[dig] = 0;
          r.Text(148, clrText, str);
          r.Box(148 + dig * 8, 0, clrBack, clrWarn, d);
          r.Text(r.X(), clrText, str + dig + 1);
        }
      }
      // scroll marks
      if ((k == 0 && top > 0) || (k == rows - 1 && top + rows < n))
        r.Text(W - 12, clrDim, k ? "v" : "^");
      r.End();
    }
    {
      const int y = SetupY + rows * SetupH;
      Row r(y, H - 34 - y, clrBack);
      if (gPage)
      {
        // what will be generated
        char s[120];
        GenInfo(s);
        Lang::Cut(s, 49);
        r.Text(4, clrOk, Lang::T(s));
      }
      r.End();
    }
    { Row r(H - 34, 17, clrBar); r.Text(4, clrDim, Lang::T("Up/Down item  Left/Right change")); r.End(); }
    { Row r(H - 17, 17, clrBar); r.Text(4, clrDim, Lang::T("F1 digit  F2/F3/F4 back (saved)")); r.End(); }
  }

  // ------------------------------------------------------------ cam switch: the diagram in a file
  // CAMnnn.TXT, text: per interval of metal "S1 244.0 42.0" (sensor, on,
  // off deg), "tol 2.0", "ref S2 on 244.0" (comment). The measured diagram
  // of a press (Measured > as the diagram, then save) is the reference of
  // later measurements (load); the page la/ reads and writes the same files.
  char gCamFile[13] = "";
  char gCamMsg[24] = "";
  // the measured angle (0.1 deg) of every nominal edge seen in the capture
  bool CamMeasured(int16_t* on, int16_t* off)
  {
    if (!gHave || dc.proto != Dec::PCam || !gStats.camRevs) return false;
    bool any = false;
    for (int i = 0; i < gFrameN; i++)
    {
      const Dec::TFrame& f = gFrames[i];
      if (f.kind != Dec::CamSum || (f.aux & 0x100)) continue;
      int k = f.aux & 0xff, m = (int16_t)(f.v & 0xffff);
      int a = Dec::CamWrap(Dec::CamNominal(dc, k) + m);
      a = (a + 5) / 10 % 3600;
      if (on) ((k & 1) ? off : on)[(k / 6) * 3 + (k % 6) / 2] = (int16_t)a;
      any = true;
    }
    return any;
  }
  bool CamTake()
  {
    int16_t on[Dec::MaxRoles * 3], off[Dec::MaxRoles * 3];
    memcpy(on, dc.camOn, sizeof(on));
    memcpy(off, dc.camOff, sizeof(off));
    if (!CamMeasured(on, off)) return false;
    memcpy(dc.camOn, on, sizeof(on));
    memcpy(dc.camOff, off, sizeof(off));
    return true;
  }
  char* CamAngle(char* p, int v10)
  {
    p = PutU(p, v10 / 10); *p++ = '.'; *p++ = (char)('0' + v10 % 10); *p = 0;
    return p;
  }
  bool CamSave(char* name)
  {
    if (!OpenNew(name, "CAM", "TXT")) return false;
    TWriter w;
    char t[40];
    w.Str("# DS203 logic analyzer, cam switch: sensor, metal on, off (deg)\n");
    for (int r = 0; r < Dec::MaxRoles; r++)
      for (int iv = 0; iv < 3; iv++)
      {
        if (dc.camOn[r][iv] == dc.camOff[r][iv]) continue;
        char* p = t;
        p = Put(p, "S"); p = PutU(p, r + 1); *p++ = ' ';
        p = CamAngle(p, dc.camOn[r][iv]); *p++ = ' ';
        p = CamAngle(p, dc.camOff[r][iv]); *p++ = '\n'; *p = 0;
        w.Str(t);
      }
    char* p = Put(t, "tol "); p = CamAngle(p, dc.camTol); *p++ = '\n'; *p = 0;
    w.Str(t);
    return Finish(w);
  }
  // a number "244.5" in 0.1 (-1: none); *pp after it
  int CamParse(const char*& q, const char* e)
  {
    while (q < e && (*q == ' ' || *q == '\t' || *q == ',' || *q == ';')) q++;
    if (q >= e || *q < '0' || *q > '9') return -1;
    int v = 0;
    while (q < e && *q >= '0' && *q <= '9') v = v * 10 + (*q++ - '0');
    v *= 10;
    if (q < e && (*q == '.' || *q == ',') && q + 1 < e && q[1] >= '0' && q[1] <= '9')
    {
      v += q[1] - '0';
      q += 2;
      while (q < e && *q >= '0' && *q <= '9') q++;
    }
    return v;
  }
  bool CamLoad(const char* name)
  {
    if (FAT::Open(name, FAT::IoRead) != FAT::EOk) return false;
    uint32_t size = FAT::GetFileSize();
    bool rd = FAT::Read(gSector) == FAT::EOk;
    FAT::Close();
    if (!rd || size == 0) return false;
    if (size > 512) size = 512;
    int16_t on[Dec::MaxRoles][3] = {}, off[Dec::MaxRoles][3] = {};
    int cnt[Dec::MaxRoles] = {}, tol = -1, lines = 0;
    const char* q = (const char*)gSector;
    const char* e = q + size;
    while (q < e)
    {
      const char* le = q;
      while (le < e && *le != '\n') le++;
      if ((*q == 'S' || *q == 's') && q + 1 < le && q[1] >= '1' && q[1] <= '4')
      {
        int r = q[1] - '1';
        q += 2;
        int a = CamParse(q, le), b = CamParse(q, le);
        if (a >= 0 && b >= 0 && a < 3600 && b < 3600 && a != b && cnt[r] < 3)
        {
          on[r][cnt[r]] = (int16_t)a; off[r][cnt[r]] = (int16_t)b; cnt[r]++; lines++;
        }
      }
      else if (q + 3 < le && q[0] == 't' && q[1] == 'o' && q[2] == 'l')
      {
        q += 3;
        tol = CamParse(q, le);
      }
      q = le + 1;
    }
    if (!lines) return false;
    memcpy(dc.camOn, on, sizeof(on));
    memcpy(dc.camOff, off, sizeof(off));
    if (tol >= 1 && tol <= 99) dc.camTol = (int8_t)tol;
    if (!Dec::CamUsed(dc, dc.camRef))
      for (int k = 0; k < Dec::MaxRoles * 6; k++)
        if (Dec::CamUsed(dc, k)) { dc.camRef = (int8_t)k; break; }
    return true;
  }
  // CAM*.TXT of the root: the next / previous one
  void CamStepFile(int d)
  {
    char names[1][13];
    int n = 0, ci = -1;
    char path[2] = "";
    FAT::TFindFile f;
    auto isCam = [](const char* s) {
      int l = strlen(s);
      return l > 7 && (s[0] == 'C' || s[0] == 'c') && (s[1] == 'A' || s[1] == 'a') && (s[2] == 'M' || s[2] == 'm') &&
        (strcmp(s + l - 4, ".TXT") == 0 || strcmp(s + l - 4, ".txt") == 0);
    };
    for (int pass = 0; pass < 2; pass++)
    {
      if (FAT::OpenDir(path) != FAT::EOk) return;
      int i = 0, want = pass ? (ci < 0 ? (d > 0 ? 0 : n - 1) : (ci + d + n) % n) : -1;
      while (FAT::FindNext(&f) == FAT::EOk)
      {
        if ((f.nAtrib & FAT::EDirectory) || !isCam(f.strName)) continue;
        if (!pass && strcmp(f.strName, gCamFile) == 0) ci = i;
        if (pass && i == want) { strcpy(names[0], f.strName); strcpy(gCamFile, names[0]); return; }
        i++;
      }
      n = i;
      if (!n) { gCamFile[0] = 0; return; }
    }
  }

  void SetupPage(int page)
  {
    gPage = page;
    gSetupOpen = true;
    gVcdWorkOk = false;
    Dec::TCfg old = dc;
    Gen::TCfg oldGen = gc;
    int sel = 0, top = 0;
    gDigit = 0;
    LCD::Clear(clrBack);
    DrawSetup(sel, top);
    while (true)
    {
      KEY::EKey key = Key();
      if (key == KEY::None)
        continue;
      if (key == KEY::Escape || key == KEY::F3 || key == KEY::F4)
        break;
      TParam* p = gPar;
      int n = PageParams(p);
      if (key == KEY::Up || key == KEY::Down)
      {
        int d = key == KEY::Up ? -1 : 1;
        do sel = (sel + d + n) % n; while (p[sel].kind == PkHead);
        gDigit = 0;
      }
      if (key == KEY::F1 && (p[sel].kind == PkHex || p[sel].kind == PkDec || p[sel].kind == PkCamIv))
        gDigit = (gDigit + 1) % Digits(p[sel]);
      if (key == KEY::Left || key == KEY::Right)
      {
        int d = key == KEY::Right ? 1 : -1;
        TParam& q = p[sel];
        if (q.kind == PkHex || q.kind == PkDec)
        {
          uint32_t base = q.kind == PkHex ? 16 : 10, step = 1;
          for (int i = 0; i < gDigit; i++) step *= base;
          uint32_t digit = (*q.v32 / step) % base;
          digit = (digit + base + d) % base;
          *q.v32 = *q.v32 - ((*q.v32 / step) % base) * step + digit * step;
          if (q.kind == PkDec && *q.v32 > 99999999) *q.v32 = 99999999;
        }
        else if (q.kind == PkCamIv)
        {
          // digit gDigit: 0..3 the off angle, 4..7 the on angle (0.1 deg)
          int16_t& a = V16(q)[gDigit < 4 ? 12 : 0];
          int step = 1;
          for (int i = 0; i < (gDigit & 3); i++) step *= 10;
          int dig = a / step % 10, v = a - dig * step + ((dig + d + 10) % 10) * step;
          a = (int16_t)(v > 3599 ? 3599 : v < 0 ? 0 : v);
        }
        else if (q.kind == PkCamTol)
        {
          int v = *q.v + d;
          *q.v = (int8_t)(v < 1 ? 1 : v > 99 ? 99 : v);
        }
        else if (q.kind == PkCamRef)
        {
          // the next used nominal edge
          int k = *q.v;
          for (int i = 0; i < Dec::MaxRoles * 6; i++)
          {
            k = (k + d + Dec::MaxRoles * 6) % (Dec::MaxRoles * 6);
            if (Dec::CamUsed(dc, k) && dc.lane[Dec::PCam][k / 6] >= 0) break;
          }
          *q.v = (int8_t)k;
        }
        else if (q.kind == PkCamTake)
        {
          if (d > 0 && CamTake()) { strcpy(gCamMsg, "diagram = measured"); RunDecoder(); }
        }
        else if (q.kind == PkCamFile)
        {
          CamStepFile(d);
          gCamMsg[0] = 0;
        }
        else if (q.kind == PkCamIo)
        {
          if (d < 0)
          {
            char name[16];
            if (CamSave(name)) { strcpy(gCamMsg, "saved "); strcat(gCamMsg, name); strcpy(gCamFile, name); }
            else strcpy(gCamMsg, "save error");
          }
          else if (!gCamFile[0]) strcpy(gCamMsg, "no file: Left/Right");
          else if (CamLoad(gCamFile)) { strcpy(gCamMsg, "loaded"); RunDecoder(); }
          else strcpy(gCamMsg, "not a diagram file");
        }
        else if (q.kind == PkCamCal)
        {
          // Right: the fit of the capture, Left: 0
          if (d > 0 && gHave && dc.proto == Dec::PCam && gStats.camRevs) dc.camCal = (int16_t)gStats.camFit;
          if (d < 0) dc.camCal = 0;
          dc.camAuto = 0;
          RunDecoder();
        }
        else if (q.kind == PkVcdFile)
          VcdStepFile(d);
        else if (q.kind == PkVcdChan)
        {
          int nv = gVcdWorkOk ? VcdWork().scan.p.nVars : 0;
          if (nv > 1) gc.vcdChan = (int8_t)((gc.vcdChan + d + nv) % nv);
        }
        else if (q.kind == PkNum && q.lo == 1 && q.hi == 99)
        {
          int v = *(uint8_t*)q.v + d;
          *(uint8_t*)q.v = (uint8_t)(v < 1 ? 99 : v > 99 ? 1 : v);
        }
        else
        {
          int v = *q.v + d, lo = q.kind == PkLane ? 0 : q.lo;
          if (v < lo) v = q.hi;
          if (v > q.hi) v = lo;
          *q.v = (int8_t)v;
        }
        n = PageParams(p);
        if (sel >= n) sel = n - 1;
      }
      if (sel < top) top = sel;
      if (sel >= top + SetupRows()) top = sel - SetupRows() + 1;
      if (top > 0 && p[top - 1].kind == PkHead && sel == top) top--;   // keep the heading
      DrawSetup(sel, top);
    }
    // the work area of the VCD playback (the frames) is free again
    gSetupOpen = false;
    gVcdWorkOk = false;
    if (memcmp(&old, &dc, sizeof(dc)) != 0)
      SaveDecoder();
    if (memcmp(&oldGen, &gc, sizeof(gc)) != 0)
      SaveGen();
    LCD::Clear(clrBack);
    status[0] = 0;
    DrawAll();
    DecodeAndShow();
    DrawPlot();
  }

  // ------------------------------------------------------------ list of frames
  const int ListRows = 13, ListY = 18, ListH = 15;

  // time of the frame relative to the trigger, the lane, the text
  void ListLine(int i, char* s, int size)
  {
    const Dec::TFrame& f = gFrames[i];
    char* p = PutSI(s, SamplesToSec((int64_t)f.t0 - gTrig), "s");
    while (p - s < 9) *p++ = ' ';
    *p++ = ' ';
    *p++ = nameLane[f.lane][0];
    *p++ = ' ';
    strcpy(p, Role(f.lane));
    p += strlen(p);
    *p++ = ' ';
    FrameText(i, p, size - (int)(p - s), true);
  }

  void DrawList(int top, int sel)
  {
    char s[96], *p;
    strcpy(s, Dec::ProtoName[(int)dc.proto]);
    p = s + strlen(s);
    strcpy(p, "  "); p = PutU(p + 2, gFrameN); p = Put(p, " frames");
    // the summary of the decoder (Encoder: steps, revolution, duty, phase)
    if (gDecNote[0]) { strcpy(p, "  "); Lang::Copy(p + 2, gDecNote, (int)(sizeof(s) - (p + 2 - s))); }
    Lang::Cut(s, 49);
    { Row r(0, TitleH, clrBar); r.Text(4, clrText, Lang::T(s)); r.End(); }
    Bar(0, TitleH, W, ListY, clrBack);
    for (int k = 0; k < ListRows; k++)
    {
      int i = top + k;
      Row r(ListY + k * ListH, ListH, i == sel ? clrSel : clrBack);
      if (i < gFrameN)
      {
        const Dec::TFrame& f = gFrames[i];
        // marks of the frames under X1 / X2
        bool m1 = f.t0 == cur[0];
        bool m2 = f.t1 + 1 == cur[1] || (f.t0 == cur[1] && (f.flags & Dec::FlPoint));
        ListLine(i, s, sizeof(s));
        s[m1 ? 45 : m2 ? 47 : 49] = 0;  // LCD::Print does not clip
        r.Text(4, i == sel ? clrText : FrameColor(f), Lang::T(s));
        if (m1) r.Box(W - 36, 0, clrBack, clrX1, "X1");
        if (m2) r.Box(W - 18, 0, clrBack, clrX2, "X2");
      }
      r.End();
    }
    Bar(0, ListY + ListRows * ListH, W, H - 16, clrBack);
    { Row r(H - 16, 16, clrBar); r.Text(4, clrDim, Lang::T("F1 X1  F3 X2  F4 CSV  F2 back")); r.End(); }
  }

  // F1: X1 to the start of the selected frame, F3: X2 to its end; back with
  // both set: X1 .. X2 on the whole screen, one: the view at it
  void ListPage()
  {
    if (!gFrameN)
    {
      Status(clrWarn, dc.proto == Dec::POff ? "decoder off" : "no frames");
      return;
    }
    // the first frame at X1
    int sel = 0;
    while (sel + 1 < gFrameN && gFrames[sel].t0 < cur[0]) sel++;
    int top = sel > 2 ? sel - 2 : 0;
    bool set1 = false, set2 = false;
    LCD::Clear(clrBack);
    DrawList(top, sel);
    while (true)
    {
      KEY::EKey key = Key();
      if (key == KEY::None)
        continue;
      if (key == KEY::Escape) break;
      if (key == KEY::F1 || key == KEY::F3)
      {
        const Dec::TFrame& f = gFrames[sel];
        if (key == KEY::F1) { cur[0] = f.t0; set1 = true; }
        else { cur[1] = (f.flags & Dec::FlPoint) ? f.t0 : f.t1 + 1; set2 = true; }
        DrawList(top, sel);
        continue;
      }
      if (key == KEY::F4)
      {
        bool ok = SaveCsv();
        Bar(W - 120, H - 16, W, H, clrBar);
        Text(W - 116, H - 16, ok ? clrOk : clrTrig, RGBTRANS, ok ? status : "save error");
        continue;
      }
      int d = key == KEY::Up ? -1 : key == KEY::Down ? 1 : key == KEY::Left ? -ListRows : key == KEY::Right ? ListRows : 0;
      if (!d) continue;
      sel += d;
      if (sel < 0) sel = 0;
      if (sel >= gFrameN) sel = gFrameN - 1;
      if (sel < top) top = sel;
      if (sel >= top + ListRows) top = sel - ListRows + 1;
      DrawList(top, sel);
    }
    LCD::Clear(clrBack);
    status[0] = 0;
    if (set1 && set2)
    {
      ZoomX1X2();                       // draws
      return;
    }
    if (set1 || set2)
    {
      CenterOn(cur[set1 ? 0 : 1]);
      nItem = set1 ? ItX1 : ItX2;
    }
    DrawAll();
  }

  // ------------------------------------------------------------ VCD view
  // A VCD file (this application, GTKWave, PulseView) as a capture: up to 4
  // scalar variables on the lanes (named A .. D: on that lane, the others on
  // the free lanes in order), the samples at the fastest rate of 72 MHz / div
  // that holds the whole file (28 bits of samples), the trigger from the
  // "#time" of a $comment (this application) or at the start.
  struct TVcdView
  {
    uint64_t per;                     // ps * 72 / per = sample
    int8_t lane[Vcd::MaxVars];
    int state;
    bool cut;
  };

  uint32_t VcdSample(const TVcdView& v, uint64_t ps) { return (uint32_t)((ps * 72 + v.per / 2) / v.per); }

  void VcdViewEdge(void* ctx, uint64_t t, int code)
  {
    TVcdView& v = *(TVcdView*)ctx;
    int l = v.lane[code >> 1];
    if (l < 0) return;
    int st = (code & 1) ? v.state | bitLane[l] : v.state & ~bitLane[l];
    v.state = st;
    uint32_t m = VcdSample(v, t);
    uint32_t& last = gEv[gEvents - 1];
    if (La::Time(last) == m)
    {
      // the same sample: the state of the last event, which goes away when
      // it equals the one before it
      last = La::Event(st, m);
      if (gEvents > 1 && La::State(gEv[gEvents - 2]) == st) gEvents--;
    }
    else if (La::State(last) != st)
    {
      if (gEvents < La::MaxEvents) gEv[gEvents++] = La::Event(st, m);
      else v.cut = true;
    }
  }

  const char* VcdView(const char* name)
  {
    Vcd::TParser p;
    TVcdView v;
    // 1: the header and the length
    p.Reset(-1);
    if (!VcdFeed(name, p, nullptr, nullptr)) return "file error";
    if (!p.nVars) return "no signals in the file";
    uint64_t len = p.haveT ? p.tMax - p.tStart : 0;
    int r = 0;
    while (r + 1 < Rates && len * 72 / (arrDiv[r] * 1000000ull) > La::TimeMask - 1) r++;
    v.per = arrDiv[r] * 1000000ull;
    // lanes: the names A .. D, then the free ones
    uint8_t used = 0;
    for (int k = 0; k < Vcd::MaxVars; k++)
    {
      v.lane[k] = -1;
      const char* n = p.vars[k].name;
      if (k < p.nVars && n[1] == 0 && (n[0] | 32) >= 'a' && (n[0] | 32) <= 'd' && !(used & (1 << ((n[0] | 32) - 'a'))))
      {
        v.lane[k] = (int8_t)((n[0] | 32) - 'a');
        used |= 1 << v.lane[k];
      }
    }
    for (int k = 0; k < p.nVars; k++)
      for (int l = 0; l < 4 && v.lane[k] < 0; l++)
        if (!(used & (1 << l))) { v.lane[k] = (int8_t)l; used |= 1 << l; }
    // 2: the changes
    uint64_t trigPs = p.haveTrig ? p.trigRaw * p.unitPs : 0;
    p.Reset(Vcd::AllVars);
    gHave = false;
    gEvents = 1;
    gEv[0] = La::Event(0, 0);
    v.state = 0;
    v.cut = false;
    if (!VcdFeed(name, p, VcdViewEdge, &v)) return "file error";
    gEnd = VcdSample(v, len);
    uint32_t lastT = La::Time(gEv[gEvents - 1]);
    if (gEnd <= lastT) gEnd = lastT + 1;
    gTrig = trigPs > p.tStart ? VcdSample(v, trigPs - p.tStart) : 0;
    if (gTrig >= gEnd) gTrig = 0;
    gDiv = arrDiv[r];
    gRate = 72e6f / gDiv;
    gHave = true;
    strcpy(gViewFile, name);
    return v.cut ? "cut: 4096 changes" : nullptr;
  }

  // the list of the *.VCD of the root: Up / Down, F4 opens, F2 back
  void VcdOpenPage()
  {
    char name[16];
    int n = VcdList(-1, nullptr, nullptr, nullptr);
    if (!n) { Status(clrWarn, "no VCD files"); return; }
    const int rows = (H - 34) / 14;
    int sel = 0, top = 0;
    bool open = false;
    while (true)
    {
      LCD::Clear(clrBack);
      Bar(0, 0, W, 16, clrBar);
      Text(4, 1, clrText, RGBTRANS, Lang::T("Open VCD: F4 open, F2 back"));
      for (int i = top; i < n && i < top + rows; i++)
      {
        VcdList(i, name, nullptr, nullptr);
        int y = 20 + (i - top) * 14;
        if (i == sel) Bar(0, y, W, y + 14, clrSel);
        Text(8, y, i == sel ? clrText : clrDim, RGBTRANS, name);
      }
      KEY::EKey key;
      while ((key = Key()) == KEY::None) {}
      if (key == KEY::Escape) break;
      if (key == KEY::F4) { open = true; break; }
      if (key == KEY::Up && sel > 0) sel--;
      if (key == KEY::Down && sel + 1 < n) sel++;
      if (sel < top) top = sel;
      if (sel >= top + rows) top = sel - rows + 1;
    }
    LCD::Clear(clrBack);
    status[0] = 0;
    if (open)
    {
      VcdList(sel, name, nullptr, nullptr);
      Bar(0, H - 34, W, H, clrBar);
      Text(4, H - 33, clrWarn, RGBTRANS, "reading the file...");
      const char* err = VcdView(name);
      if (gHave)
      {
        Fit();
        cur[0] = gEvents >= 2 ? La::Time(gEv[1]) : gTrig;
        cur[1] = gEvents >= 2 ? La::Time(gEv[gEvents - 1]) : gTrig;
        DecodeAndShow();
        // long idle time around the edges: the edges on the screen (F3: all)
        uint32_t m = (cur[1] - cur[0]) / 8 + 1;
        if (cur[1] > cur[0] && (uint64_t)(cur[1] - cur[0]) * 10 < gEnd)
        {
          ShowRange(cur[0] > m ? cur[0] - m : 0, cur[1] + m);
          gZoomX = true;
        }
      }
      Status(err ? clrWarn : clrOk, err ? err : name);
    }
    DrawAll();
  }

  // ------------------------------------------------------------ keys
  KEY::EKey lastKey = KEY::None;
  uint32_t lastTick = 0;
  int repeat = 0;

  int Accel() { return repeat < 4 ? 1 : repeat < 12 ? 4 : repeat < 30 ? 16 : 64; }

  void MoveCursor(int c, int d)
  {
    int64_t s = (int64_t)cur[c] + (int64_t)d * Accel() * (scale > 8 ? scale / 8 : 1);
    if (s < 0) s = 0;
    if (s > (int64_t)gEnd) s = gEnd;
    cur[c] = (uint32_t)s;
    // keep it visible
    int x = SampleToX(cur[c]);
    if (x < 0 || x >= PlotW)
    {
      CenterOn(cur[c]);
    }
  }

  void Adjust(int d)
  {
    switch (nItem)
    {
      case ItRate:
      {
        bool wasFast = Fast();
        nRate = max(0, min(Rates - 1, nRate - d));   // right: faster
        if (Fast() && !wasFast)
        {
          if (gLaVersion < LaVersionMask)
            Status(clrWarn, "A, B: max 36MS/s");
          else if (OnlyCD() && (arrLanes[nLanes] & ~MaskCD))
            Status(clrWarn, "72MS/s: only C, D");
          else if ((arrLanes[nLanes] & 12) == 12)
            Status(clrOk, "A, B: 36MS/s + mean");
        }
        if (!gHave) DrawPlot();
        break;
      }
      case ItTrig: nTrig = (nTrig + d + Trigs) % Trigs; break;
      case ItPre: nPre = max(0, min(4, nPre + d)); break;
      case ItThrA: case ItThrB:
      {
        int32_t& t = thrMv[nItem - ItThrA];
        t = max((int32_t)-500, min((int32_t)30000, t + d * 50 * (repeat < 8 ? 1 : 10)));
        break;
      }
      case ItMode: bRepeat = !bRepeat; break;
      case ItLanes:
        if (gLaVersion < LaVersionMask) { Status(clrWarn, "needs LAFPGA.BIN 9.02"); return; }
        // before 9.07 at 72 MS/s only the sets of C, D (and a different one)
        {
          uint8_t before = LanesOn();
          for (int i = 0; i < LaneSets; i++)
          {
            nLanes = (nLanes + d + LaneSets) % LaneSets;
            if (!OnlyCD() || (!(arrLanes[nLanes] & ~MaskCD) && LanesOn() != before))
              break;
          }
        }
        if (!gHave) DrawPlot();
        break;
      case ItView:
      {
        int64_t step = (int64_t)(PlotW / 8) * scale;
        int64_t v = (int64_t)viewLeft + d * step * (repeat < 6 ? 1 : 4);
        viewLeft = v < 0 ? 0 : (uint32_t)v;
        ClampView();
        DrawPlot();
        return;
      }
      case ItZoom:
      {
        // around the middle of the view
        // right: in (half the samples per column), left: out
        uint32_t mid = viewLeft + (Span8() / 2);
        if (d > 0) scale = scale > 1 ? scale / 2 : 1;
        else scale = scale < ScaleMax ? scale * 2 : ScaleMax;
        gZoomX = false;
        int64_t left = (int64_t)mid - Span8() / 2;
        viewLeft = left < 0 ? 0 : (uint32_t)left;
        ClampView();
        DrawPlot();
        return;
      }
      case ItX1: case ItX2:
        if (gHave) { MoveCursor(nItem - ItX1, d); DrawPlot(); }
        return;
      case ItGen:
        gc.mode = (int8_t)((gc.mode + d + Gen::GModes) % Gen::GModes);
        if (gSqOn) GenOff();
        {
          char s[120];
          GenInfo(s);
          Status(clrText, s);
        }
        DrawTitle();
        return;
      case ItVcd:
      {
        static const char* const hint[3] = { "F4: whole capture", "F4: only X1 .. X2", "F4: open a VCD file" };
        gVcdMode = (int8_t)((gVcdMode + d + 3) % 3);
        Status(clrText, hint[(int)gVcdMode]);
        break;
      }
      case ItDec:
        dc.proto = (int8_t)((dc.proto + d + Dec::Protos) % Dec::Protos);
        Status(clrText, "");
        DecodeAndShow();
        DrawPlot();
        DrawMenu();
        return;
      default:
        return;
    }
    DrawTitle();
    DrawMenu();
  }

  void NextEdge()
  {
    int c = nItem - ItX1;
    int i = La::NextEdge(gEv, gEvents, cur[c], 15);
    if (i < 0) { Status(clrDim, "no more edges"); return; }
    cur[c] = La::Time(gEv[i]);
    MoveCursor(c, 0);
    DrawPlot();
  }

  // false: exit
  // ------------------------------------------------------------ gated counters
  // LAFPGA.BIN 9.05 (fpga_ds203/la/GateCnt.v): two pulse counters X, Y and a
  // gate G, counted in the FPGA at the sample rate. A short pulse on G opens
  // a window, the next one closes it (continuous: every pulse closes and
  // opens one); at the close the edges of X and Y in the window, its length
  // and its number are latched. The page writes them as a list, window
  // after window (the dynamics), and saves the list as GATEnnn.CSV.
  // The lanes: any of A, B (thresholds), C, D. Item `Enc` of the menu.
  int8_t gcLane[3] = { 2, 3, 0 };       // X: C, Y: D, G: A
  bool gcFall = false;                  // G: the falling edge is the pulse
  bool gcCont = false;                  // every pulse of G closes and opens
  uint8_t gcEdge[2] = { 0, 0 };         // X, Y: 0 rising, 1 falling, 2 both
  uint8_t gcFlt = 3;                    // glitch filter, samples
  bool gcQuad = false;                  // quadrature: X = A, Y = B; X signed steps, Y errors
  // the values: last window X, Y, samples, windows; running X, Y, samples
  // (bit 31: open)
  struct TGc { uint32_t x, y, t, n, xr, yr, tr; };
  // the list in the memory of the decoded frames (the frames of the
  // screen are decoded again at the exit of the page)
  struct TGcRow { uint32_t n, x, y, t; };
  TGcRow* GcLog() { return (TGcRow*)gFrames; }
  const int GcMax = (int)(sizeof(gFrames) / sizeof(TGcRow));
  int gcRows = 0;

  // 32 bits of a register pair: the high word read before and after (the
  // running values may carry between the two words)
  uint32_t EncRead32(uint8_t sel)
  {
    uint16_t h1 = ReadStable(sel + 1), l = ReadStable(sel), h2 = ReadStable(sel + 1);
    if (h1 != h2) l = ReadStable(sel);
    return ((uint32_t)h2 << 16) | l;
  }
  // all values: N before and after the others (a window closed between)
  void GcRead(TGc& g)
  {
    for (int k = 0; k < 4; k++)
    {
      uint32_t n = EncRead32(0x66);
      g.x = EncRead32(0x60); g.y = EncRead32(0x62); g.t = EncRead32(0x64);
      g.xr = EncRead32(0x68); g.yr = EncRead32(0x6A); g.tr = EncRead32(0x6C);
      g.n = EncRead32(0x66);
      if (g.n == n) break;
    }
  }
  void GcStart()
  {
    TAnalog a = Analog(0), b = Analog(1);
    SetMux(0);
    ADC::Enable(true);
    ADC::ConfigureInput(ADC::EInput::CH1, ADC::ECouple::DC, (ADC::EResolution)a.range, a.pos * 4);
    ADC::ConfigureInput(ADC::EInput::CH2, ADC::ECouple::DC, (ADC::EResolution)b.range, b.pos * 4);
    ADC::ConfigureTimebase(arrTime[nRate]);
    Fpga::SetParam(0x10, a.thr); Fpga::SetParam(0x11, a.hys);
    Fpga::SetParam(0x12, b.thr); Fpga::SetParam(0x13, b.hys);
    Fpga::SetParam(0x17, 0);
    if (gLaVersion >= LaVersionFast)
    {
      uint8_t fast = FastFor(12);       // the lanes are not known here: A and B
      SetFast(fast);
      Fpga::SetParam(0x1B, SkewFor(fast));
    }
    Fpga::SetParam(0x18, gcFlt);
    Fpga::SetParam(0x19, gcEdge[0] | (gcEdge[1] << 2) | (gcCont ? 0x10 : 0) | (gcQuad ? 0x20 : 0));
    Fpga::SetParam(0x17, 0x80 | (gcFall ? 0x40 : 0) | (gcLane[2] << 4) | (gcLane[1] << 2) | gcLane[0]);
  }

  // the settings: two columns of 5
  const int GcRows = 10;                // X, Y, G, G edge, mode | count, X edges, Y edges, rate, filter
  void GcDrawSettings(int sel)
  {
    static const char* const label[GcRows] = { "X", "Y", "Gate", "Gate edge", "Mode", "Count", "X edges", "Y edges", "Sample rate", "Filter" };
    static const char* const edges[3] = { "rising", "falling", "both" };
    for (int r = 0; r < GcRows; r++)
    {
      int x = r < 5 ? 0 : 196;
      Row row(18 + (r % 5) * 15, 15, clrBack, x, r < 5 ? 196 : W);
      char s[32];
      if (r < 3) { s[0] = "ABCD"[(int)gcLane[r]]; s[1] = 0; }
      else if (r == 3) strcpy(s, Lang::T(gcFall ? "falling" : "rising"));
      else if (r == 4) strcpy(s, Lang::T(gcCont ? "continuous" : "start / stop"));
      else if (r == 5) strcpy(s, Lang::T(gcQuad ? "quadrature" : "edges"));
      else if (r < 8) strcpy(s, gcQuad ? "-" : Lang::T(edges[gcEdge[r - 6]]));
      else if (r == 8) PutSI(s, 72e6f / arrDiv[nRate], "S/s");
      else { char* p = PutU(s, gcFlt); strcpy(p, " = "); PutSI(p + 3, (gcFlt + 1) * arrDiv[nRate] / 72e6f, "s"); }
      row.Text(x + 4, clrDim, Lang::T(label[r]));
      const char* t = Lang::T(s);
      if (r == sel) row.Box(x + 96, 3, clrText, clrSel, t);
      else row.Text(x + 96, r < 3 ? clrLane[(int)gcLane[r]] : clrText, t);
      row.End();
    }
  }

  // a signed value (the steps of the quadrature)
  char* PutI(char* p, int32_t v)
  {
    if (v < 0) { *p++ = '-'; v = -v; }
    return PutU(p, (uint32_t)v);
  }
  // a row of the list: number, X, Y, the time of the window
  void GcRowText(char* s, const TGcRow& r)
  {
    char* p = s;
    *p++ = '#'; p = PutU(p, r.n);
    while (p - s < 7) *p++ = ' ';
    p = gcQuad ? PutI(p, (int32_t)r.x) : PutU(p, r.x);
    while (p - s < 18) *p++ = ' ';
    p = PutU(p, r.y);
    while (p - s < 29) *p++ = ' ';
    PutSI(p, r.t * (float)arrDiv[nRate] / 72e6f, "s");
  }
  const int GcListY = 112, GcLines = 6;
  void GcDrawList()
  {
    Row head(GcListY - 16, 16, clrBack);
    head.Text(4, clrDim, Lang::T(gcQuad ? "window  steps x4    errors     time" : "window      X          Y          time"));
    head.End();
    int first = gcRows > GcLines ? gcRows - GcLines : 0;
    for (int k = 0; k < GcLines; k++)
    {
      Row r(GcListY + k * 15, 15, clrBack);
      if (first + k < gcRows)
      {
        char s[48];
        GcRowText(s, GcLog()[first + k]);
        r.Text(4, clrText, s);
      }
      r.End();
    }
  }
  // the window now (running) and the totals of the list
  void GcDrawNow(const TGc& g, uint32_t missed)
  {
    char s[64], *p;
    int y = GcListY + GcLines * 15 + 1;
    Row r(y, H - 16 - y, clrBack);
    bool open = g.tr >> 31;
    p = s;
    strcpy(p, Lang::T(open ? "open:" : "closed:")); p += strlen(p);
    strcpy(p, "  X "); p = gcQuad ? PutI(p + 4, (int32_t)g.xr) : PutU(p + 4, g.xr);
    strcpy(p, "  Y "); p = PutU(p + 4, g.yr);
    strcpy(p, "  "); PutSI(p + 2, (g.tr & 0x7fffffff) * (float)arrDiv[nRate] / 72e6f, "s");
    r.Text(4, open ? clrOk : clrDim, s);
    p = s;
    strcpy(p, Lang::T("windows")); p += strlen(p); *p++ = ' ';
    p = PutU(p, g.n);
    if (missed) { strcpy(p, Lang::T(", not in the list ")); p += strlen(p); p = PutU(p, missed); }
    if (gcRows >= GcMax) { strcpy(p, Lang::T(", list full")); }
    int x = r.X() > 192 ? r.X() + 8 : 200;
    Lang::Cut(s, (W - x) / 8);
    r.Text(x, missed || gcRows >= GcMax ? clrWarn : clrDim, s);
    r.End();
  }

  // GATEnnn.CSV; the name (or the error) on the right of the bottom line
  bool GcSave()
  {
    char name[16];
    bool ok = OpenNew(name, "GATE", "CSV");
    if (ok)
    {
      TWriter w;
      w.Str(gcQuad ? "window,steps_x4,errors,samples,time_us\n" : "window,x,y,samples,time_us\n");
      for (int i = 0; i < gcRows && w.ok; i++)
      {
        const TGcRow& r = GcLog()[i];
        w.U64(r.n); w.Put(',');
        if (gcQuad && (int32_t)r.x < 0) { w.Put('-'); w.U64((uint32_t)-(int32_t)r.x); } else w.U64(r.x);
        w.Put(','); w.U64(r.y); w.Put(','); w.U64(r.t); w.Put(',');
        w.U64((uint64_t)r.t * arrDiv[nRate] / 72); w.Put('\n');
      }
      ok = Finish(w);
    }
    const char* s = ok ? name : Lang::T("save error");
    Bar(W - 110, H - 16, W, H, clrBar);
    Text(W - 4 - Lang::Width(s), H - 16, ok ? clrOk : clrTrig, RGBTRANS, s);
    return ok;
  }

  void EncoderPage()
  {
    if (gLaVersion < LaVersionEnc)
    {
      Status(clrWarn, "needs LAFPGA.BIN 9.06");
      return;
    }
    if (eRun != Idle) { eRun = Idle; }
    // the list takes the memory of the decoded frames
    gVcdWorkOk = false;
    gFrameN = 0;
    gcRows = 0;
    int sel = 0;
    LCD::Clear(clrBack);
    Bar(0, 0, W, 16, clrBar);
    Text(4, 0, clrText, RGBTRANS, "Counters X, Y in a window of the gate (FPGA)");
    Bar(0, H - 16, W, H, clrBar);
    Text(4, H - 16, clrDim, RGBTRANS, "F1 clear  F2 back  F3 CSV  arrows: settings");
    GcDrawSettings(sel);
    GcStart();
    GcDrawList();
    uint32_t lastN = 0, missed = 0, lastDraw = 0;
    TGc g;
    while (true)
    {
      KEY::EKey key = Key();
      if (key == KEY::Escape) break;
      bool restart = false;
      if (key == KEY::F1) restart = true;
      else if (key == KEY::F3) GcSave();      // the name in the status of the top line
      else if (key == KEY::Up) { sel = (sel + GcRows - 1) % GcRows; GcDrawSettings(sel); }
      else if (key == KEY::Down) { sel = (sel + 1) % GcRows; GcDrawSettings(sel); }
      else if (key == KEY::Left || key == KEY::Right)
      {
        int d = key == KEY::Right ? 1 : -1;
        if (sel < 3) gcLane[sel] = (int8_t)((gcLane[sel] + d + 4) % 4);
        else if (sel == 3) gcFall = !gcFall;
        else if (sel == 4) gcCont = !gcCont;
        else if (sel == 5) gcQuad = !gcQuad;
        else if (sel < 8) gcEdge[sel - 6] = (uint8_t)((gcEdge[sel - 6] + d + 3) % 3);
        else if (sel == 8) nRate = max(gLaVersion >= LaVersionFast ? 0 : 1, min(Rates - 1, nRate - d));   // right: faster; 72 MS/s (A, B): 9.07
        else
        {
          static const uint8_t steps[] = { 0, 1, 2, 3, 5, 7, 10, 15, 20, 30, 50, 70, 100, 150, 200, 255 };
          int i = 0;
          while (i < 15 && steps[i] < gcFlt) i++;
          i = max(0, min(15, i + d));
          gcFlt = steps[i];
        }
        GcDrawSettings(sel);
        restart = true;
      }
      if (restart)
      {
        GcStart();
        lastN = 0; missed = 0; gcRows = 0;
        GcDrawList();
      }
      // the list: often (a window may be short), the screen 5 times a second
      GcRead(g);
      if (g.n != lastN)
      {
        // windows closed between two readings: only the last one is known
        if (g.n > lastN + 1) missed += g.n - lastN - 1;
        if (g.n > lastN && gcRows < GcMax)
        {
          TGcRow& r = GcLog()[gcRows++];
          r.n = g.n; r.x = g.x; r.y = g.y; r.t = g.t;
          GcDrawList();
        }
        lastN = g.n;
        Sleep::Activity();
      }
      uint32_t now = SYS::GetTick();
      if (now - lastDraw < 200 && !restart) continue;
      lastDraw = now;
      GcDrawNow(g, missed);
    }
    Fpga::SetParam(0x17, 0);
    gcRows = 0;
    LCD::Clear(clrBack);
    if (gHave) RunDecoder();
    DrawAll();
  }

  bool OnKey(KEY::EKey key)
  {
    uint32_t now = SYS::GetTick();
    repeat = key == lastKey && now - lastTick < 300 ? repeat + 1 : 0;
    lastKey = key;
    lastTick = now;
    switch (key)
    {
      case KEY::Up: nItem = (nItem + Items - 1) % Items; DrawMenu(); break;
      case KEY::Down: nItem = (nItem + 1) % Items; DrawMenu(); break;
      case KEY::Left: Adjust(-1); break;
      case KEY::Right: Adjust(1); break;
      case KEY::F1:
        if (eRun == Idle)
        {
          Status(clrText, "");
          gRetries = 0;
          if (nTrig == TrigDec && !DecTrigOn())
            Status(clrWarn, "trigger: F3 on Dec");
          StartCapture();
        } else
        {
          bool rep = bRepeat;
          bRepeat = false;
          FinishCapture(true);
          bRepeat = rep;
        }
        break;
      case KEY::F3:
        if (nItem == ItDec) { SetupPage(0); break; }
        if (nItem == ItEnc) { EncoderPage(); break; }
        if (nItem == ItGen)
        {
          SetupPage(1);
          if (gSqOn && (gc.mode != Gen::GSquare || !GenSquare())) GenOff();
          DrawMenu();
          break;
        }
        if (!gHave) break;
        if (nItem == ItList) ListPage();
        else if (nItem == ItX1 || nItem == ItX2) NextEdge();
        else if (nItem == ItZoom)
        {
          // X1 .. X2 on the screen, again: the whole capture
          if (gZoomX) { Fit(); DrawPlot(); Status(clrText, ""); }
          else ZoomX1X2();
        }
        else { Fit(); DrawPlot(); }
        break;
      case KEY::F4:
        if (nItem == ItX1 || nItem == ItX2)
        {
          // X1 .. X2 on the screen, again: the whole capture
          if (gZoomX) { Fit(); DrawPlot(); Status(clrText, ""); }
          else ZoomX1X2();
        }
        else if (nItem == ItVcd) { if (gVcdMode == 2) VcdOpenPage(); else SaveVcd(gVcdMode == 1); }
        else if (nItem == ItBmp) SaveBmp();
        else if (nItem == ItEnc) EncoderPage();
        else if (nItem == ItList || nItem == ItDec) { if (gHave) ListPage(); }
        else if (nItem == ItGen)
        {
          char s[120];
          if (gc.mode == Gen::GSquare)
          {
            if (gSqOn) { GenOff(); strcpy(s, "square off"); }
            else if (GenSquare()) { gSqOn = true; GenInfo(s); }
            else strcpy(s, "frequency out of range");
          }
          else if (gc.mode == Gen::GOff) strcpy(s, "generator off: F3");
          else if (gc.mode == Gen::GVcd)
          {
            bool ok = VcdPlay(s);
            Status(ok ? clrOk : clrWarn, s);
            DrawTitle();
            break;
          }
          else GenFire(s);
          Status(clrOk, s);
          DrawTitle();
        }
        else SaveVcd(gVcdMode == 1);
        break;
      case KEY::Escape:
        return false;
      default:
        break;
    }
    return true;
  }

  // ------------------------------------------------------------ the settings of the analyzer
  // LOGIC.CFG: sample rate, trigger, pretrigger, thresholds, channels on,
  // repeat, the gated counters (LOGICDEC.CFG: the decoder, LOGICGEN.CFG:
  // the generator). Loaded at the start, saved at the exit when changed
  // (the keys and the web page change them).
  const char* const MainFile = "LOGIC.CFG";
  const uint32_t MainMagic = 0x4c4d4331;    // "LMC1"
  struct TMainCfg
  {
    uint32_t magic;
    int32_t thr[2];
    int8_t rate, trig, pre, lanes, repeat;
    int8_t gcLane[3], gcFall, gcCont, gcEdge[2];
    uint8_t gcFlt;                      // 0..255 samples (int8_t lost 150, 200, 255)
    int8_t gcQuad;
  };
  void GetMain(TMainCfg& c)
  {
    memset(&c, 0, sizeof(c));
    c.magic = MainMagic;
    c.thr[0] = thrMv[0]; c.thr[1] = thrMv[1];
    c.rate = (int8_t)nRate; c.trig = (int8_t)nTrig; c.pre = (int8_t)nPre; c.lanes = (int8_t)nLanes; c.repeat = bRepeat;
    for (int i = 0; i < 3; i++) c.gcLane[i] = gcLane[i];
    c.gcFall = gcFall; c.gcCont = gcCont; c.gcEdge[0] = (int8_t)gcEdge[0]; c.gcEdge[1] = (int8_t)gcEdge[1];
    c.gcFlt = gcFlt; c.gcQuad = gcQuad;
  }
  // every value in its range
  void SetMain(const TMainCfg& c)
  {
    auto in = [](int v, int lo, int hi, int def) { return v < lo || v > hi ? def : v; };
    thrMv[0] = in(c.thr[0], -500, 30000, 1400); thrMv[1] = in(c.thr[1], -500, 30000, 1400);
    nRate = in(c.rate, 0, Rates - 1, 2); nTrig = in(c.trig, 0, Trigs - 1, 5); nPre = in(c.pre, 0, 4, 1);
    nLanes = in(c.lanes, 0, LaneSets - 1, 0); bRepeat = c.repeat != 0;
    for (int i = 0; i < 3; i++) gcLane[i] = (int8_t)in(c.gcLane[i], 0, 3, i == 2 ? 0 : i + 2);
    gcFall = c.gcFall != 0; gcCont = c.gcCont != 0;
    gcEdge[0] = (uint8_t)in(c.gcEdge[0], 0, 2, 0); gcEdge[1] = (uint8_t)in(c.gcEdge[1], 0, 2, 0);
    gcFlt = (uint8_t)in(c.gcFlt, 0, 255, 3); gcQuad = c.gcQuad != 0;
  }
  TMainCfg gMainDisk;                   // as in LOGIC.CFG
  Dec::TCfg gDecDisk;                   // as in LOGICDEC.CFG (the setup page saves it too)
  void LoadMain()
  {
    GetMain(gMainDisk);
    if (FAT::Open(MainFile, FAT::IoRead) == FAT::EOk)
    {
      if (FAT::Read(gSector) == FAT::EOk)
      {
        TMainCfg c;
        memcpy(&c, gSector, sizeof(c));
        if (c.magic == MainMagic)
          SetMain(c);
      }
      FAT::Close();
    }
    GetMain(gMainDisk);
    gDecDisk = dc;
  }
  // at the exit: what changed since the start (or the setup page saved it)
  void SaveChanged()
  {
    TMainCfg c;
    GetMain(c);
    if (memcmp(&c, &gMainDisk, sizeof(c)) != 0)
    {
      memset(gSector, 0, sizeof(gSector));
      memcpy(gSector, &c, sizeof(c));
      if (FAT::Open(MainFile, FAT::IoWrite) == FAT::EOk)
      {
        FAT::Write(gSector);
        FAT::Close(sizeof(c));
      }
    }
    if (memcmp(&dc, &gDecDisk, sizeof(dc)) != 0)
      SaveDecoder();
  }

#include "web.h"
}

#ifdef _ARM
__attribute__((__section__(".entry")))
#endif
int _main(void)
{
  // the translation (scratch: the frames, empty at the start)
  Lang::Init("LOGIC", (uint8_t*)gFrames, sizeof(gFrames));
  System::Load();          // brightness, volume, sleep (SYSTEM.CFG)
  memset(gFrames, 0, sizeof(gFrames));
  LCD::Clear(clrBack);
  Text(8, 100, clrText, RGBTRANS, "Loading LAFPGA.BIN into the FPGA...");
  if (!LoadImage())
  {
    // whatever happened, the oscilloscope image back
    RestoreImage();
    LCD::Clear(clrBack);
    Text(8, 90, clrTrig, RGBTRANS, "LAFPGA.BIN missing or not the logic");
    Text(8, 106, clrTrig, RGBTRANS, "analyzer image (version 9.01 .. 9.06).");
    Text(8, 130, clrDim, RGBTRANS, "Copy it to the disk. Any key: exit");
    while (KEY::GetKey() == KEY::None);
    return 0;
  }
  LoadCalibration();
  Dec::Defaults(dc);
  LoadDecoder();
  LoadGen();
  bool repaired = Sanitize();
  LoadMain();
  LCD::Clear(clrBack);
  DrawAll();
  Web::Begin();
  if (repaired)
    Status(clrWarn, "settings repaired");
  else if (Lang::Status()[0])
    Status(clrWarn, Lang::Status());

  // stack guard: 128 bytes above .got; changed bytes mean the stack came
  // down to the variables of the application. Above the end of .got (it
  // comes after .bss: from the end of .bss the guard covered the last
  // entries of .got once the web functions made it longer than 0x80 bytes,
  // a call through them jumped to 0xA5A5A5A4)
  uint8_t* guard = nullptr;
  bool guardHit = false;
#ifdef _ARM
  {
    uint8_t here;
    uint8_t* g = (uint8_t*)((((uintptr_t)_addressGotEnd) + 0x40 + 3) & ~(uintptr_t)3);
    if (&here - g > 1024)
    {
      memset(g, 0xA5, 128);
      guard = g;
    }
  }
#endif

  while (true)
  {
    KEY::EKey key = Key();
    if (key != KEY::None)
      Web::Release();
    if (key != KEY::None && !OnKey(key))
      break;
    Web::Loop();
    if (Web::gRedraw)
    {
      // the page changed the settings: the screen shows them
      Web::gRedraw = false;
      DrawAll();
    }
    if (eRun != Idle)
      PollCapture();
    if (guard && !guardHit)
      for (int i = 0; i < 128; i++)
        if (guard[i] != 0xA5)
        {
          guardHit = true;
          Status(clrTrig, "stack overflow!");
          break;
        }
    if (gFireAt && (int32_t)(SYS::GetTick() - gFireAt) >= 0)
    {
      gFireAt = 0;
      char s[120];
      GenFire(s);
    }
  }
  Web::End();
  GenOff();
  SaveChanged();
  RestoreImage();
  return 0;
}

void _HandleAssertion(const char* file, int line, const char* cond)
{
  BIOS::DBG::Print("Assertion failed in ");
  BIOS::DBG::Print(file);
  BIOS::DBG::Print(" [%d]: %s\n", line, cond);
  while (1);
}

#include "../../common/smallstr.h"
