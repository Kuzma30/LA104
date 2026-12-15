// The protocol decoders of the logic analyzer (66_logic decode.h: UART, LIN,
// I2C, SPI, 1-Wire, CAN, WS2812, NEC IR, PS/2, pulse, counter, encoder, USB,
// cam switch)
// for the web page: build.sh makes la_decoder.wasm (clang, no libc). The page
// writes the configuration (TCfg, field offsets from layout()) and the events
// (la.h: state << 28 | first sample; state bit 0 C, 1 D, 2 A, 3 B) into this
// memory, decode() makes the frames.
#include "../../../apps_ds213/66_logic/source/decode.h"

#define EXPORT(name) __attribute__((export_name(#name)))
#define OFF(f) ((int)__builtin_offsetof(Dec::TCfg, f))

extern "C" {

void* memset(void* d, int c, unsigned long n) { unsigned char* p = (unsigned char*)d; while (n--) *p++ = (unsigned char)c; return d; }
void* memcpy(void* d, const void* s, unsigned long n) { unsigned char* p = (unsigned char*)d; const unsigned char* q = (const unsigned char*)s; while (n--) *p++ = *q++; return d; }
void* memmove(void* d, const void* s, unsigned long n)
{
    unsigned char* p = (unsigned char*)d; const unsigned char* q = (const unsigned char*)s;
    if (p < q) while (n--) *p++ = *q++; else { p += n; q += n; while (n--) *--p = *--q; }
    return d;
}
int strlen(const char* s) { int n = 0; while (s[n]) n++; return n; }

enum { MaxEvents = 1 << 18, MaxFrames = 1 << 15 };
static Dec::TCfg s_cfg;
static uint32_t s_ev[MaxEvents];
static Dec::TFrame s_fr[MaxFrames];
static Dec::TStats s_st;
static int s_n = 0;
static bool s_ovf = false;
static char s_text[200];

EXPORT(cfg) Dec::TCfg* cfg() { return &s_cfg; }
EXPORT(cfgSize) int cfgSize() { return sizeof(s_cfg); }
EXPORT(defaults) void defaults() { Dec::Defaults(s_cfg); }
EXPORT(events) uint32_t* events() { return s_ev; }
EXPORT(maxEvents) int maxEvents() { return MaxEvents; }
EXPORT(maxFrames) int maxFrames() { return MaxFrames; }
EXPORT(frames) Dec::TFrame* frames() { return s_fr; }
EXPORT(frameSize) int frameSize() { return sizeof(Dec::TFrame); }
EXPORT(stats) Dec::TStats* stats() { return &s_st; }

// the offsets of the fields of TCfg and TStats (the page writes them by name)
EXPORT(layout) void layout(int* o)
{
    o[0] = OFF(proto); o[1] = OFF(lane); o[2] = OFF(inv); o[3] = OFF(uartBaud); o[4] = OFF(uartBits);
    o[5] = OFF(uartParity); o[6] = OFF(uartStop); o[7] = OFF(linBaud); o[8] = OFF(spiMode); o[9] = OFF(spiBits);
    o[10] = OFF(spiLsb); o[11] = OFF(canRate); o[12] = OFF(wsOrder); o[13] = OFF(cntEdge); o[14] = OFF(quadRes);
    o[15] = OFF(quadDir); o[16] = OFF(fmt); o[17] = OFF(tCond); o[18] = OFF(tThen); o[19] = OFF(tNth);
    o[20] = OFF(tValue); o[21] = OFF(tMask); o[22] = OFF(tThenValue); o[23] = OFF(usbSpeed);
    o[24] = Dec::Protos; o[25] = Dec::MaxRoles;
    o[26] = (int)__builtin_offsetof(Dec::TStats, baud); o[27] = (int)__builtin_offsetof(Dec::TStats, edges);
    o[28] = (int)__builtin_offsetof(Dec::TStats, slow); o[29] = (int)__builtin_offsetof(Dec::TStats, noLane);
    o[30] = (int)__builtin_offsetof(Dec::TStats, steps); o[31] = (int)__builtin_offsetof(Dec::TStats, perRev);
    o[32] = (int)__builtin_offsetof(Dec::TStats, qRate); o[33] = (int)__builtin_offsetof(Dec::TStats, zCount);
    o[34] = (int)__builtin_offsetof(Dec::TStats, qErrors);
    // the cam switch
    o[35] = OFF(camOn); o[36] = OFF(camOff); o[37] = OFF(camCal); o[38] = OFF(camTol); o[39] = OFF(camRef);
    o[40] = OFF(camAuto);
    o[41] = (int)__builtin_offsetof(Dec::TStats, camRevs); o[42] = (int)__builtin_offsetof(Dec::TStats, camPeriod);
    o[43] = (int)__builtin_offsetof(Dec::TStats, camUneven); o[44] = (int)__builtin_offsetof(Dec::TStats, camFit);
    o[45] = (int)__builtin_offsetof(Dec::TStats, camOut); o[46] = (int)__builtin_offsetof(Dec::TStats, camMaxDev);
    o[47] = (int)__builtin_offsetof(Dec::TStats, camExtra); o[48] = (int)__builtin_offsetof(Dec::TStats, camRefBad);
    // GPS
    o[49] = (int)__builtin_offsetof(Dec::TStats, gpsSent); o[50] = (int)__builtin_offsetof(Dec::TStats, gpsBad);
    o[51] = (int)__builtin_offsetof(Dec::TStats, gpsUbx); o[52] = (int)__builtin_offsetof(Dec::TStats, gpsTime);
    o[53] = (int)__builtin_offsetof(Dec::TStats, gpsFix); o[54] = (int)__builtin_offsetof(Dec::TStats, gpsQual);
    o[55] = (int)__builtin_offsetof(Dec::TStats, gpsSats); o[56] = (int)__builtin_offsetof(Dec::TStats, gpsPps);
    o[57] = (int)__builtin_offsetof(Dec::TStats, gpsPpsDelay);
}

EXPORT(decode) int decode(int n, uint32_t end, float rate)
{
    if (n > MaxEvents) n = MaxEvents;
    s_n = Dec::Decode(s_ev, n, end, rate, s_cfg, s_fr, MaxFrames, s_st, s_ovf);
    return s_n;
}
EXPORT(overflow) int overflow() { return s_ovf; }
EXPORT(format) const char* format(int i, int longForm, float fs)
{
    s_text[0] = 0;
    if (i >= 0 && i < s_n)
    {
        int k = Dec::Format(s_fr, i, s_n, s_cfg, fs, s_text, sizeof(s_text), longForm != 0);
        s_text[k < (int)sizeof(s_text) ? k : (int)sizeof(s_text) - 1] = 0;
    }
    return s_text;
}
EXPORT(findTrigger) int findTrigger(float fs) { return Dec::FindTrigger(s_fr, s_n, s_cfg, fs); }
EXPORT(condCount) int condCount(int p) { int n; Dec::Conds(p, n); return n; }
EXPORT(condName) const char* condName(int p, int k) { int n; const Dec::TCond* c = Dec::Conds(p, n); return k >= 0 && k < n ? c[k].name : ""; }
EXPORT(condVal) int condVal(int p, int k) { int n; const Dec::TCond* c = Dec::Conds(p, n); return k >= 0 && k < n ? c[k].val : 0; }
EXPORT(protoName) const char* protoName(int p) { return p >= 0 && p < Dec::Protos ? Dec::ProtoName[p] : ""; }
EXPORT(roleName) const char* roleName(int p, int r) { const char* s = Dec::RoleName[p][r]; return s ? s : ""; }
EXPORT(roleShort) const char* roleShort(int p, int r) { return Dec::RoleShort[p][r]; }
EXPORT(roleOptional) int roleOptional(int p, int r) { return Dec::RoleOptional(p, r); }
EXPORT(hasInvert) int hasInvert(int p) { return Dec::HasInvert(p); }
EXPORT(rateUart) uint32_t rateUart(int i) { return i >= 0 && i < Dec::RateUartN ? Dec::RateUart[i] : 0; }
EXPORT(rateLin) uint32_t rateLin(int i) { return i >= 0 && i < Dec::RateLinN ? Dec::RateLin[i] : 0; }
EXPORT(rateCan) uint32_t rateCan(int i) { return i >= 0 && i < Dec::RateCanN ? Dec::RateCan[i] : 0; }
EXPORT(scratch) int* scratch() { static int s[64]; return s; }
}
