// The protocol decoders of the oscilloscope (58_gabmini DecoderCore.cpp,
// common/usbdecode.h, common/quadrev.h) for the web page: build.sh makes
// decoder.wasm (clang, no libc). The page writes the config and the
// samples (3 bytes per sample, as the device sends them) into this memory.
#include "../../../../../apps_ds213/58_gabmini/source/Oscilloscope/Decode/DecoderCore.h"

extern "C" {

// the compiler may call these
void* memset(void* d, int c, unsigned long n) { unsigned char* p = (unsigned char*)d; while (n--) *p++ = (unsigned char)c; return d; }
void* memcpy(void* d, const void* s, unsigned long n) { unsigned char* p = (unsigned char*)d; const unsigned char* q = (const unsigned char*)s; while (n--) *p++ = *q++; return d; }
void* memmove(void* d, const void* s, unsigned long n)
{
    unsigned char* p = (unsigned char*)d; const unsigned char* q = (const unsigned char*)s;
    if (p < q) while (n--) *p++ = *q++; else { p += n; q += n; while (n--) *--p = *--q; }
    return d;
}
int strlen(const char* s) { int n = 0; while (s[n]) n++; return n; }

static Decoder::TConfig s_cfg;
enum { MaxSamples = 32768 };
static uint8_t s_samples[MaxSamples * 3];
static Decoder::TAnnotation s_ann;
static char s_text[160];

__attribute__((export_name("cfg"))) Decoder::TConfig* cfg() { return &s_cfg; }
__attribute__((export_name("cfgSize"))) int cfgSize() { return sizeof(s_cfg); }
__attribute__((export_name("samples"))) uint8_t* samples() { return s_samples; }
__attribute__((export_name("maxSamples"))) int maxSamples() { return MaxSamples; }
__attribute__((export_name("defaults"))) void defaults() { Decoder::SetDefaults(s_cfg); }
__attribute__((export_name("run"))) void run(int n, int first, int count, float fs)
{
    Decoder::Run(s_cfg, s_samples, n, first, count, fs);
}
__attribute__((export_name("count"))) int count() { return Decoder::Count; }
__attribute__((export_name("overflow"))) int overflow() { return Decoder::Overflow; }
__attribute__((export_name("rate"))) uint32_t rate() { return Decoder::DetectedRate; }
__attribute__((export_name("edges"))) uint32_t edges() { return Decoder::CountedEdges; }
// the annotation i: begin, end (u16), value (u32), type, flags (u8), aux (u16)
__attribute__((export_name("get"))) Decoder::TAnnotation* get(int i) { s_ann = Decoder::Get(i); return &s_ann; }
__attribute__((export_name("format"))) const char* format(int i, int longForm, float fs)
{
    s_ann = Decoder::Get(i);
    Decoder::Format(s_ann, s_text, sizeof(s_text), longForm != 0, s_cfg, fs);
    return s_text;
}
__attribute__((export_name("quad"))) Decoder::TQuadStats* quad() { return &Decoder::Quad; }
__attribute__((export_name("quadScale"))) int32_t quadScale(int32_t steps) { return Decoder::QuadScale(steps, s_cfg); }
__attribute__((export_name("roleName"))) const char* roleName(int p, int r) { const char* s = Decoder::RoleName(p, r); return s ? s : ""; }
__attribute__((export_name("roleOptional"))) int roleOptional(int p, int r) { return Decoder::RoleOptional(p, r); }
__attribute__((export_name("protocolText"))) const char* protocolText(int p) { return Decoder::ProtocolText[p]; }
__attribute__((export_name("rateUartText"))) const char* rateUartText(int i) { return Decoder::RateUartText[i]; }
__attribute__((export_name("rateCanText"))) const char* rateCanText(int i) { return Decoder::RateCanText[i]; }
__attribute__((export_name("bitsUartText"))) const char* bitsUartText(int i) { return Decoder::BitsUartText[i]; }
__attribute__((export_name("bitsSpiText"))) const char* bitsSpiText(int i) { return Decoder::BitsSpiText[i]; }
__attribute__((export_name("usbSpeedText"))) const char* usbSpeedText(int i) { return Decoder::UsbSpeedText[i]; }
__attribute__((export_name("pulseStats"))) int pulseStats(float fs, float* out)
{
    return Decoder::PulseStats(fs, out[0], out[1], out[2]);
}
// the encoder results as floats: steps, edges, z, errors, havePerRev, perRev,
// haveInRev, inRev, rate, confirmed, missedZ, oddZ, dutyA, dutyB, phase,
// havePhase, resolved (all after QuadScale where they are steps)
__attribute__((export_name("quadInfo"))) void quadInfo(float* o)
{
    const Decoder::TQuadStats& q = Decoder::Quad;
    o[0] = (float)Decoder::QuadScale(q.steps, s_cfg); o[1] = (float)q.edges; o[2] = (float)q.zCount;
    o[3] = (float)q.errors; o[4] = q.havePerRev; o[5] = (float)Decoder::QuadScale(q.perRev, s_cfg);
    o[6] = q.haveInRev; o[7] = (float)Decoder::QuadScale(q.inRev, s_cfg); o[8] = q.rate;
    o[9] = q.confirmed; o[10] = (float)q.missedZ; o[11] = (float)q.oddZ; o[12] = q.dutyA;
    o[13] = q.dutyB; o[14] = q.phase; o[15] = q.havePhase; o[16] = q.resolved;
}
__attribute__((export_name("scratch"))) float* scratch() { static float f[32]; return f; }
}
