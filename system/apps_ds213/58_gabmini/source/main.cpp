#include <library.h>
#include "MainWnd.h"
#include "SettingsStore.h"
#include "Oscilloscope/Meas/MeasCore.h"
#include "Framework/UiText.h"
#include "../../common/system.h"

// a signal in the last acquisition: CH1 / CH2 (on) vary by more than half
// a division, or CH3 / CH4 (on) change
static bool SignalPresent()
{
    int nEnd = Sampler::GetValidRaw();
    bool b1 = Settings.CH1.Enabled == CSettings::AnalogChannel::_YES;
    bool b2 = Settings.CH2.Enabled == CSettings::AnalogChannel::_YES;
    bool b3 = Settings.CH3.Enabled == CSettings::DigitalChannel::_YES;
    bool b4 = Settings.CH4.Enabled == CSettings::DigitalChannel::_YES;
    const uint8_t* p = Sampler::GetBuffer();
    int min1 = 255, max1 = 0, min2 = 255, max2 = 0;
    uint8_t d0 = 0xff;
    for ( int i = Settings.Time.InvalidFirst; i < nEnd; i += 2 )
    {
        const uint8_t* s = p + i * Sampler::BytesPerSample;
        if ( s[0] < min1 ) min1 = s[0];
        if ( s[0] > max1 ) max1 = s[0];
        if ( s[1] < min2 ) min2 = s[1];
        if ( s[1] > max2 ) max2 = s[1];
        uint8_t d = s[2] & ( (b3 ? 1 : 0) | (b4 ? 2 : 0) );
        if ( d0 != 0xff && d != d0 )
            return true;
        d0 = d;
    }
    return ( b1 && max1 - min1 > 12 ) || ( b2 && max2 - min2 > 12 );
}

CMainWnd app;

#ifdef DS203
// the web page (OscWeb.cpp, the WebUSB module of the OS)
namespace OscWeb { void Start(); void Poll(); void Tick(); }
extern int g_nWebKey;
#endif

#ifdef _ARM
__attribute__((__section__(".entry")))
#endif
int _main(void)
{    
    StackGuard::Fill();
    // the translation (LANG.CFG, LANG/<code>/OSC.TXT); scratch: the sample
    // memory, not used yet
    {
        int n;
        uint8_t* scratch = Sampler::Scratch(n);
        Lang::Init("OSC", scratch, n);
        memset(scratch, 0, n);
    }
    SettingsStore::Load();
    System::Load( Sampler::GetBuffer() );   // scratch: not on the stack
    app.Create();
    // zero calibration of the channels (Tools: Zero cal)
    Tools::LoadCalibration();
    app.WindowMessage( CWnd::WmPaint );
#ifdef DS203
    OscWeb::Start();
#endif

    BIOS::KEY::EKey key;
    while (app.IsRunning())
    {
#ifdef DS203
        OscWeb::Poll();
#endif
	    key = BIOS::KEY::GetKey();
#ifdef DS203
        // a key from the page
        if (key == BIOS::KEY::None && g_nWebKey)
        {
            key = (BIOS::KEY::EKey)g_nWebKey;
            g_nWebKey = 0;
        }
#endif
        // the display sleeps (no key, no signal): a key only wakes it
        if (key != BIOS::KEY::None)
        {
            if (Sleep::Wake())
                key = BIOS::KEY::None;
        }
        {
            // every new acquisition, and every 2 s (roll mode)
            static uint32_t s_nSeq = 0, s_lCheck = 0;
            if (Sampler::GetSequence() != s_nSeq || BIOS::SYS::GetTick() - s_lCheck > 2000)
            {
                s_nSeq = Sampler::GetSequence();
                s_lCheck = BIOS::SYS::GetTick();
                if (SignalPresent())
                    Sleep::Activity();
            }
            Sleep::Tick();
        }
        // F2: a short press leaves / opens the full screen (on the Input
        // menu, also with FFT and X-Y), held for a second it exits the
        // application from any window. Whether the key is still held is read
        // from the key mask of the OS (updated by its timer interrupt), so a
        // slow loop (FFT, slow time bases) does not lose the long press and
        // two short presses are two presses. While held, the repeats of the
        // key are swallowed.
        {
            static const volatile uint32_t* s_pKeyMask =
                (const volatile uint32_t*)BIOS::SYS::GetAttribute(BIOS::SYS::EAttribute::KeyMask);
            static bool s_bF2Held = false;
            static uint32_t s_lF2Start = 0;
            const uint32_t MaskF2 = 1 << 1;     // KeyF2 of the OS (bios/imports.h)
            uint32_t lNow = BIOS::SYS::GetTick();
            bool bDown = s_pKeyMask ? ( *s_pKeyMask & MaskF2 ) != 0 : key == BIOS::KEY::F2;
            if (s_bF2Held)
            {
                if (key == BIOS::KEY::F2)
                    key = BIOS::KEY::None;      // a repeat
                if (!bDown)
                    s_bF2Held = false;
                else if (lNow - s_lF2Start >= 1000)
                    app.mRunning = false;
            }
            else if (key == BIOS::KEY::F2)
            {
                s_bF2Held = s_pKeyMask != nullptr;
                s_lF2Start = lNow;
                if (app.OnShortF2())
                    key = BIOS::KEY::None;
                // on the tool bar F2 went to the title and closed the
                // application: only the long press closes it now
                else if (CWnd::m_pFocus == &app.mWndToolBar)
                    key = BIOS::KEY::None;
            }
        }
        // F1 (first button) runs / stops the acquisition, its former role
        // (Enter, BIOS::KEY::Enter is F1) moved to F4
        if (key == BIOS::KEY::F1)
        {
            app.ToggleRunStop();
            key = BIOS::KEY::None;
        }
        else if (app.m_bFull)
        {
            // full screen: F3 automatic setup, F4 the channel, - + the time
            // per division, < > the volts per division of the channel
            if (key != BIOS::KEY::None)
                app.OnFullKey(key);
            key = BIOS::KEY::None;
        }
        else if (key == BIOS::KEY::F4)
            key = BIOS::KEY::Enter;
        // F3: automatic setup while the oscilloscope is shown (the trigger
        // item keeps F3 for its source)
        else if (key == BIOS::KEY::F3 && app.m_wndGraph.IsVisible() &&
            !app.m_wndMenuInput.m_itmTrig.HasFocus())
        {
            app.AutoSet();
            key = BIOS::KEY::None;
        }
        if (key != BIOS::KEY::None)
            app.WindowMessage(CWnd::WmKey, key);
		
        app.WindowMessage(CWnd::WmTick);
        // slow generator modulations and sweep
        CCoreGenerator::Tick();
        // PID regulator keeps running in all tabs
        CorePid::Tick();
        // pulse counter (hardware counter on Wave Out)
        DecodeUi::Tick();
        // gate of the FPGA edge counters (measurement FreqHW)
        MeasCore::Tick();
        SettingsStore::Tick();
#ifdef DS203
        OscWeb::Tick();
#endif
    }
#ifdef DS203
    BIOS::WEB::Stop();
#endif
    DecodeUi::Shutdown();
    SettingsStore::Save();
    
    app.Destroy();
    return 0;
}

void _HandleAssertion(const char* file, int line, const char* cond)
{
    BIOS::DBG::Print("Assertion failed in %s [%d]: %s\n", file, line, cond);
//    while (1);
}

