// Host renderer of the multimeter (screenshots of the manual, a check of the
// layout): the BIOS of the DS203 on the PC. The LCD draws into a frame
// buffer (the glyphs of the OS, os_host/source/bios/lcd.cpp), the ADC gives
// synthetic signals, the disk is a directory, the keys come from a script.
//
//   ./build.sh   (then: ./host <dir of the disk> <script> <out prefix>)
//
// Script: one item per line, "key N" (Up Down Left Right F1 F2 F3 F4) waits
// N readings before the key, "shot NAME" writes NAME.ppm, "sig CH KIND V1 V2
// F D" sets a signal (KIND dc / sine / square; V1 the DC or low level, V2 the
// amplitude or high level, F Hz, D duty).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdarg.h>
#include <unistd.h>
#include <string>
#include <vector>
#include <library.h>
#include "../../../../os_host/source/bios/imports.h"

static uint16_t fb[240][400];
// flicker: pixels written with more than one color between two reads of
// the keys (cleared and drawn again, or drawn over): FLICKER=1 prints them
static uint16_t fw[240][400];
static uint8_t fstate[240][400];     // 0 not written, 1 one color, 2 several
static long gFlickerSum = 0, gFrames = 0;
static void FlickerFrame()
{
  long n = 0;
  for (int y = 0; y < 240; y++)
    for (int x = 0; x < 400; x++) { if (fstate[y][x] == 2) n++; fstate[y][x] = 0; }
  gFlickerSum += n; gFrames++;
}
static int bx1, by1, bx2, by2, bx, by;   // the block of the LCD (hardware y)

extern "C" {
void Set_Block(int x1, int y1, int x2, int y2) { bx1 = x1; by1 = y1; bx2 = x2; by2 = y2; bx = x1; by = y1; }
void Set_Posi(uint_fast16_t x, uint_fast16_t y) { Set_Block(x, y, 400, 240); }
void Set_Pixel(uint_fast16_t c)
{
  int sy = 239 - by;
  if (bx >= 0 && bx < 400 && sy >= 0 && sy < 240)
  {
    if (!fstate[sy][bx]) { fstate[sy][bx] = 1; fw[sy][bx] = (uint16_t)c; }
    else if (fw[sy][bx] != (uint16_t)c) fstate[sy][bx] = 2;
    fb[sy][bx] = (uint16_t)c;
  }
  // the LCD of the DS203 fills a block by columns, upwards (hardware y)
  if (++by >= by2) { by = by1; bx++; }
}
void Set_Area(uint16_t, uint16_t, uint16_t, uint16_t) {}
void ReadStart(void) {}
void ReadFinish(void) {}
uint32_t ReadPixel(void) { return 0; }
}

static void SavePpm(const char* name)
{
  FILE* f = fopen(name, "wb");
  fprintf(f, "P6\n400 240\n255\n");
  for (int y = 0; y < 240; y++)
    for (int x = 0; x < 400; x++)
    {
      uint16_t c = fb[y][x];
      uint8_t rgb[3] = { (uint8_t)((c & 31) << 3), (uint8_t)(((c >> 5) & 63) << 2), (uint8_t)((c >> 11) << 3) };   // BGR565
      fwrite(rgb, 1, 3, f);
    }
  fclose(f);
}

// ------------------------------------------------------------ time, script
static uint32_t gTick = 1000;
struct TStep { std::string cmd, arg; int wait; };
static std::vector<TStep> gScript;
static size_t gPos = 0;
static int gReadings = 0, gWaitFrom = 0;
static std::string gOut;

struct TSig { int kind; double v1, v2, f, d; };
static TSig gSig[4] = { { 0, 3.3, 0, 0, 0 }, { 1, 0, 1, 1000, 0 }, { 2, 0, 1, 10000, 0.3 }, { 2, 0, 1, 50, 0.5 } };

static void RunScript();

namespace BIOS
{
  namespace SYS
  {
    uint32_t GetTick() { return gTick += 1; }
    void DelayMs(int ms) { gTick += ms; }
    void Beep(int) {}
  }
  namespace DBG { void Print(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); } }

  namespace KEY
  {
    EKey GetKey()
    {
      gTick += 5;
      gReadings++;
      FlickerFrame();
      if (gPos >= gScript.size())
      {
        if (getenv("FLICKER")) printf("flicker: %.0f pixels per reading (%ld readings)\n", (double)gFlickerSum / gFrames, gFrames);
        exit(0);
      }
      TStep& s = gScript[gPos];
      if (s.cmd == "shot") { SavePpm((gOut + s.arg + ".ppm").c_str()); gPos++; return None; }
      if (s.cmd == "sig") { RunScript(); return None; }
      if (gReadings - gWaitFrom < s.wait) return None;
      gPos++;
      gWaitFrom = gReadings;
      static const char* names[] = { "Down", "Up", "Left", "Right", "F1", "F2", "F3", "F4", "none" };
      static const EKey keys[] = { Down, Up, Left, Right, F1, F2, F3, F4, None };
      for (int i = 0; i < 9; i++) if (s.arg == names[i]) return keys[i];
      return None;
    }
  }

  namespace ADC
  {
    static int range[2] = { 4, 4 }, pos[2] = { 128, 128 };
    static bool ac[2];
    static double rate = 72e6;
    static int idx = 0;
    static double noise = 0.6;
    static const int RangeMv[8] = { 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
    void ConfigureInput(EInput in, ECouple c, EResolution r, int offset)
    {
      int ch = in == EInput::CH2;
      range[ch] = (int)r; pos[ch] = offset / 4; ac[ch] = c == ECouple::AC;
    }
    void ConfigureTimebase(float t)
    {
      static const float tb[] = { 200e-9f, 500e-9f, 1e-6f, 2e-6f, 5e-6f, 10e-6f, 20e-6f, 50e-6f, 100e-6f, 200e-6f, 500e-6f,
        1e-3f, 2e-3f, 5e-3f, 10e-3f, 20e-3f, 50e-3f, 100e-3f, 200e-3f, 500e-3f, 1.0f };
      static const uint32_t div[] = { 1, 2, 3, 5, 12, 24, 48, 120, 240, 480, 1200, 2400, 4800, 12000, 24000, 48000, 120000,
        240000, 480000, 1200000, 2400000 };
      for (int i = 0; i < 21; i++) if (fabsf(tb[i] - t) < t * 1e-3f) rate = 72e6 / div[i];
    }
    void ConfigureTrigger(int, int, ETriggerType, EInput) {}
    void Restart(int) { idx = 0; gTick += (uint32_t)(4096 / rate * 1000); }
    EState GetState() { return EState::Full; }
    bool Enable(bool) { return true; }
    static double Value(int ch, double t)
    {
      const TSig& s = gSig[ch];
      double ph = s.f * t - floor(s.f * t);
      if (s.kind == 0) return s.v1;
      if (s.kind == 1) return s.v1 + s.v2 * sin(2 * M_PI * ph);
      return ph < s.d ? s.v2 : s.v1;
    }
    // the default calibration of MINICAL (0 V at the position -24 is step 0,
    // at 249 step 256; the gain 1): steps = (V / (V/div) * 65536 - Q) / 2048
    static int Raw(int ch, double v)
    {
      int q0 = -24, q2 = 249;
      double q = -(double)(pos[ch] - q0) * (256 << 11) / (q2 - q0);
      if (ac[ch]) v -= gSig[ch].kind == 1 ? gSig[ch].v1 : gSig[ch].kind == 2 ? gSig[ch].v1 + (gSig[ch].v2 - gSig[ch].v1) * gSig[ch].d : v;
      double r = (v / (RangeMv[range[ch]] / 1000.0) * 65536 - q) / 2048 + noise * ((rand() % 1000) / 500.0 - 1);
      int i = (int)lround(r);
      return i < 0 ? 0 : i > 255 ? 255 : i;
    }
    TSample::SampleType Get()
    {
      double t = idx++ / rate + gTick * 1e-3;
      uint32_t a = Raw(0, Value(0, t)), b = Raw(1, Value(1, t));
      uint32_t c = Value(2, t) > 0.5, d = Value(3, t) > 0.5;
      return a | (b << 8) | (c << 16) | (d << 17);
    }
  }

  namespace WEB
  {
    bool Start(int, const TProc*, int) { return true; }
    bool Poll() { return false; }
    void Stop() {}
    int Print(const char*, ...) { return 0; }
    bool Bulk(int, void (*)(uint8_t*, int)) { return true; }
  }

  // ------------------------------------------------------------ disk
  namespace FAT
  {
    static std::string gDir;
    static FILE* gFile;
    static std::string gName;
    static bool gWrite;
    static std::string Path(const char* n) { std::string s = gDir + "/" + n; return s; }
    EResult Open(const char* name, uint8_t mode)
    {
      gWrite = mode == IoWrite;
      gFile = fopen(Path(name).c_str(), gWrite ? "wb" : "rb");
      return gFile ? EOk : ENoFile;
    }
    EResult Read(uint8_t* p) { memset(p, 0, 512); fread(p, 1, 512, gFile); return EOk; }
    EResult Write(uint8_t* p) { fwrite(p, 1, 512, gFile); return EOk; }
    EResult Close(int size)
    {
      if (gFile) { if (gWrite) { fflush(gFile); if (ftruncate(fileno(gFile), size)) {} } fclose(gFile); gFile = nullptr; }
      return EOk;
    }
    EResult Close() { return Close(0); }
    uint32_t GetFileSize() { long p = ftell(gFile); fseek(gFile, 0, SEEK_END); long n = ftell(gFile); fseek(gFile, p, SEEK_SET); return n; }
    EResult OpenDir(char*) { return ENoPath; }
    EResult FindNext(TFindFile*) { return ENoFile; }
  }
}

static void RunScript()
{
  TStep& s = gScript[gPos++];
  int ch; char kind[16]; double v1, v2, f, d;
  if (sscanf(s.arg.c_str(), "%d %15s %lf %lf %lf %lf", &ch, kind, &v1, &v2, &f, &d) == 6)
    gSig[ch] = { !strcmp(kind, "dc") ? 0 : !strcmp(kind, "sine") ? 1 : 2, v1, v2, f, d };
}

int _main(void);

int main(int argc, char** argv)
{
  if (argc < 4) { printf("host <disk> <script> <out prefix>\n"); return 1; }
  BIOS::FAT::gDir = argv[1];
  gOut = argv[3];
  FILE* f = fopen(argv[2], "r");
  char line[200];
  while (fgets(line, sizeof(line), f))
  {
    char cmd[16] = "", rest[160] = "";
    if (sscanf(line, "%15s %159[^\n]", cmd, rest) < 1 || cmd[0] == '#') continue;
    TStep s;
    s.cmd = cmd;
    s.wait = 0;
    if (!strcmp(cmd, "key")) { char k[16]; int n = 0; sscanf(rest, "%15s %d", k, &n); s.arg = k; s.wait = n; }
    else s.arg = rest;
    gScript.push_back(s);
  }
  fclose(f);
  _main();
  return 0;
}
