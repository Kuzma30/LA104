// The web page of the oscilloscope (system/web, page osc/: the bench
// oscilloscope page v4 of webusb.elf) through the WebUSB module of the OS
// (BIOS::WEB, app 1). The page sends the settings with the commands of
// webusb.elf v3; they are put into the settings of miniosc, so the screen
// of the device shows the signals and the menus as set by the page, and
// the page reads the samples of the acquisitions of miniosc:
//   OSC::ConfigureInput(ch, coupling 0 DC / 1 AC, V/div, offset 0..255)
//   OSC::Timebase(i) (the table of the page: 100 ns .. 1 s; 100 ns as 200 ns)
//   OSC::ConfigureTrigger(time, level 0..255, type 0..7 / 8 none, source,
//     mode 0 auto / 1 normal / 2 none)
//   OSC::Enable(), OSC::Restart() (waits for the next acquisition),
//   (Buf Scr: OSC::Transfer gives only the samples of one screen)
//   OSC::Ready(), OSC::Transfer(begin, n, peak) (3 bytes per sample as the
//   FIFO; peak detection: a stray word, then min / max pairs marked 0 / 1;
//   no samples when the stored ones are not in the layout asked (peak) or
//   none came since the buffer changed: Full / Screen / Peak discard them),
//   OSC::SetPeak(K, P, T) (Buf Peak / Full: 1 on, 2 not possible),
//   OSC::FreqHw (0: not here)
//   GEN::SetMode / SetFrequency / GetFrequency / SetDuty (the DAC of the
//   BIOS), GEN::Am (0: not here), MEM::GetBufferPtr (the wave buffer of the
//   generator of miniosc, 1024 samples), MEM::Write(address, "hex"),
//   GEN::Ptr(0 the settings from Gen.Wave on, 1 the custom wave, 2 its
//   length): the page reads and writes them with MEM::*, GEN::Update()
//   applies them (the generator of the device makes the signal, its screen
//   shows them), GEN::Sum(): changes with any of them (keys of the device)
//   MEM::Mask32(address, mask, value)
// The device changes its settings with its keys; the page reads them back
// (OSC::Get / Set):
//   0..4 CH1 on, coupling, V/div, probe, position; 5..9 the same of CH2;
//   10, 11 CH3, CH4 on; 12 time base, 13 shift; 14..19 trigger sync, type,
//   source, state (run / stop / wait / unsync), level, time;
//   20 buffer (0 Full, 1 Screen, 2 Peak: only read, Peak comes with
//   OSC::SetPeak); read only: 21 valid samples, 22 acquisition
//   number, 23, 24 the zero of CH1, CH2 (pixels), 25 acquisition length;
//   26 (Get and Set) the axes: 0 T-Y, 1 X-Y, 2 Y-X
// OSC::GetAll(): 0..20 in one answer, "v0,v1,...,v20{ret:21}" (the page
//   reads them once a second; one by one that took a pass of the main loop
//   for every value, up to 130 ms while the screen is drawn)
// OSC::Key(key): a key of the device (BIOS::KEY::EKey), OSC::Auto(): F3

#include <library.h>
#include "MainWnd.h"
#include "Settings.h"
#include "Oscilloscope/Core/CoreOscilloscope.h"
#include "Generator/Core/CoreGenerator.h"

extern CMainWnd app;
int g_nWebKey = 0;

namespace OscWeb
{
	enum { Fields = 20 };
	static void Apply();
	static void NewBuffer();

	static int Get(int id)
	{
		CSettings::AnalogChannel& ch = id < 5 ? Settings.CH1 : Settings.CH2;
		switch ( id )
		{
			case 0: case 5: return ch.Enabled;
			case 1: case 6: return ch.Coupling;
			case 2: case 7: return ch.Resolution;
			case 3: case 8: return ch.Probe;
			case 4: case 9: return ch.u16Position;
			case 10: return Settings.CH3.Enabled;
			case 11: return Settings.CH4.Enabled;
			case 12: return Settings.Time.Resolution;
			case 13: return Settings.Time.Shift;
			case 14: return Settings.Trig.Sync;
			case 15: return Settings.Trig.Type;
			case 16: return Settings.Trig.Source;
			case 17: return Settings.Trig.State;
			case 18: return Settings.Trig.nLevel;
			case 19: return Settings.Trig.nTime;
			case 20: return Settings.Time.Buffer;
			case 21: return Sampler::GetValid();
			case 22: return (int)Sampler::GetSequence();
			case 23: case 24:
			{
				CSettings::Calibrator::FastCalc f;
				if ( id == 23 ) Settings.CH1Calib.Prepare( &Settings.CH1, f );
				else Settings.CH2Calib.Prepare( &Settings.CH2, f );
				return -f.Zero;
			}
			case 25: return Sampler::Length();
			case 26: return Settings.Disp.Axes;
		}
		return -1;
	}

	static int GetAll()
	{
		// packets of at most 64 bytes: 7 values of up to 6 characters
		const int nCount = 21;
		for ( int i = 0; i < nCount; i += 7 )
			BIOS::WEB::Print( i + 7 < nCount ? "%d,%d,%d,%d,%d,%d,%d," : "%d,%d,%d,%d,%d,%d,%d",
				Get(i), Get(i+1), Get(i+2), Get(i+3), Get(i+4), Get(i+5), Get(i+6) );
		return nCount;
	}

	static int Set(int id, int v)
	{
		// the limits of the enumerations
		static const int16_t arrMin[Fields] = { 0, 0, 0, 0, 0,  0, 0, 0, 0, 0,  0, 0, 0, -32000,  0, 0, 0, 0, 0, -32000 };
		static const int16_t arrMax[Fields] = { 1, 2, 7, 3, 255,  1, 2, 7, 3, 255,  1, 1,
			CSettings::TimeBase::_ResolutionMax, 32000, CSettings::Trigger::_SyncMax,
			CSettings::Trigger::_TypeMax, CSettings::Trigger::_SourceMax, 1, 255, 32000 };
		// the buffer: 0 Full, 1 Screen, 2 Peak (Peak comes with OSC::SetPeak);
		// id 20 is past the table of the ranges (Fields), so before its check
		if ( id == 20 )
		{
			if ( v < 0 || v > 2 )
				return -1;
			if ( ( v < 2 || Settings.Time.Buffer != CSettings::TimeBase::_BufPeak ) && Settings.Time.Buffer != v )
			{
				Settings.Time.Buffer = (CSettings::TimeBase::EBuffer)v;
				CCoreOscilloscope::ApplyBuffer();
				NewBuffer();
			}
			return Get(id);
		}
		if ( id == 26 && (unsigned)v <= CSettings::Display::_AxesMax )
		{
			Settings.Disp.Axes = (decltype(Settings.Disp.Axes))v;
			// the background of the graph too (as MenuDisp), the item of the menu
			if ( app.m_wndGraph.IsVisible() )
			{
				app.m_wndGraph.ShowWindow( false );
				app.m_wndGraph.ShowWindow( true );
			}
			if ( app.m_wndMenuDisplay.m_itmAxes.IsVisible() )
				app.m_wndMenuDisplay.m_itmAxes.Invalidate();
			return v;
		}
		if ( id < 0 || id >= Fields || v < arrMin[id] || v > arrMax[id] )
			return -1;
		if ( id == 17 )
		{
			if ( (v == CSettings::Trigger::_Stop) != (Settings.Trig.State == CSettings::Trigger::_Stop) )
				app.ToggleRunStop();
			return Get(id);
		}
		CSettings::AnalogChannel& ch = id < 5 ? Settings.CH1 : Settings.CH2;
		switch ( id )
		{
			case 0: case 5: ch.Enabled = (CSettings::AnalogChannel::eEnabled)v; break;
			case 1: case 6: ch.Coupling = (CSettings::AnalogChannel::eCoupling)v; break;
			case 2: case 7: ch.Resolution = (CSettings::AnalogChannel::eResolution)v; break;
			case 3: case 8: ch.Probe = (CSettings::AnalogChannel::eProbe)v; break;
			case 4: case 9: ch.u16Position = v; break;
			case 10: Settings.CH3.Enabled = v ? Settings.CH3._YES : Settings.CH3._NO; break;
			case 11: Settings.CH4.Enabled = v ? Settings.CH4._YES : Settings.CH4._NO; break;
			case 12: Settings.Time.Resolution = (CSettings::TimeBase::EResolution)v; break;
			case 13: Settings.Time.Shift = v; break;
			case 14: Settings.Trig.Sync = (CSettings::Trigger::ESync)v; break;
			// the enums are one byte (-fshort-enums): an int written at their
			// address would clear Source, State and nLevel after them
			case 15: Settings.Trig.Type = (decltype(Settings.Trig.Type))v; break;
			case 16: Settings.Trig.Source = (decltype(Settings.Trig.Source))v; break;
			case 18: Settings.Trig.nLevel = v; break;
			case 19: Settings.Trig.nTime = v; break;
		}
		// as the keys of the full screen (ApplyFullInput), all redrawn
		CCoreOscilloscope::ConfigureAdc();
		CCoreOscilloscope::ConfigureTrigger();
		app.m_wndGraph.MarkFullInfo();
		app.WindowMessage( CWnd::WmBroadcast, ToWord('d', 'g') );
		app.WindowMessage( CWnd::WmPaint );
		return Get(id);
	}

	// ------------------------------------------------ the commands of v3
	static uint32_t s_nSeq = 0;       // the acquisition read last
	static bool s_bDirty = false;     // the screen of the device to draw
	static uint32_t s_lChanged = 0;

	// a setting of the page: the hardware at once, the screen soon
	static void Apply()
	{
		CCoreOscilloscope::ConfigureAdc();
		CCoreOscilloscope::ConfigureTrigger();
		s_nSeq = Sampler::GetSequence();
		s_bDirty = true;
		s_lChanged = BIOS::SYS::GetTick();
	}

	static int Enable()
	{
		Apply();
		return 0;
	}

	static int ConfigureInput(int k, int couple, int range, int offset)
	{
		if ( k < 0 || k > 1 ) return 0;
		CSettings::AnalogChannel& ch = k ? Settings.CH2 : Settings.CH1;
		ch.Coupling = couple ? CSettings::AnalogChannel::_AC : CSettings::AnalogChannel::_DC;
		ch.Resolution = (CSettings::AnalogChannel::eResolution)( range & 7 );
		ch.u16Position = max( 0, min( offset, 255 ) );
		Apply();
		return 0;
	}

	static int Timebase(int i)
	{
		Settings.Time.Resolution = (CSettings::TimeBase::EResolution)max( 0, min( i - 1, (int)CSettings::TimeBase::_ResolutionMax ) );
		CCoreOscilloscope::ApplyBuffer();
		Apply();
		return 0;
	}

	static int ConfigureTrigger(int time, int level, int type, int src, int mode)
	{
		// mode of the page: 0 auto, 1 normal, 2 none (type 8)
		Settings.Trig.Sync = type >= 8 || mode == 2 ? CSettings::Trigger::_None :
			mode == 1 ? CSettings::Trigger::_Norm : CSettings::Trigger::_Auto;
		if ( type < 8 )
			Settings.Trig.Type = (decltype(Settings.Trig.Type))type;
		Settings.Trig.Source = (decltype(Settings.Trig.Source))( src & 3 );
		Settings.Trig.nLevel = max( 0, min( level, 255 ) );
		Settings.Trig.nTime = max( 0, min( time, 4000 ) );
		Apply();
		return 0;
	}

	// another buffer (Full / Screen / Peak): the samples of the old one are
	// not given to the page (OSC::Transfer sends nothing until a new
	// acquisition: a forced transfer of the page would show the old buffer,
	// or read min / max pairs as samples)
	static void NewBuffer()
	{
		Apply();
		Sampler::Discard();
		s_nSeq = Sampler::GetSequence();
	}

	static int Restart() { s_nSeq = Sampler::GetSequence(); return 0; }
	static int Ready() { return Sampler::GetSequence() != s_nSeq; }

	static int SetPeak(int k, int, int)
	{
		// off: Full only when it was Peak (Screen stays)
		CSettings::TimeBase::EBuffer old = Settings.Time.Buffer;
		if ( k > 1 )
			Settings.Time.Buffer = CSettings::TimeBase::_BufPeak;
		else if ( Settings.Time.Buffer == CSettings::TimeBase::_BufPeak )
			Settings.Time.Buffer = CSettings::TimeBase::_BufFull;
		CCoreOscilloscope::ApplyBuffer();
		if ( Settings.Time.Buffer != old )
			NewBuffer();
		else
			Apply();
		return k > 1 && CCoreOscilloscope::PeakFactor() <= 0 ? 2 : 1;
	}
	static int FreqHw() { return 0; }    // the page: "not here"

	static int s_nAt, s_nByte;
	static uint8_t s_arrSample[3];
	static bool s_bPeak;

	static int Transfer(int from, int n, int peak)
	{
		if ( from < 0 ) from = 0;
		if ( n < 0 ) n = 0;
		if ( n > Sampler::Samples ) n = Sampler::Samples;
		s_nSeq = Sampler::GetSequence();
		s_bPeak = Sampler::Peak();
		// nothing: no acquisition since the buffer changed, or the samples
		// are stored in the other layout than the page asks (peak pairs)
		if ( Sampler::GetValidRaw() <= 0 || s_bPeak != ( peak != 0 ) )
			n = 0;
		// only the valid samples (Buf Scr, the persistence: one screen)
		if ( !s_bPeak && from + n > Sampler::GetValidRaw() )
			n = max( 0, Sampler::GetValidRaw() - from );
		BIOS::WEB::Print( "{bulk:%d,bps:24}", n * 3 );
		s_nAt = s_bPeak ? 0 : from;
		s_nByte = 0;
		return BIOS::WEB::Bulk( n * 3, [](uint8_t* buf, int bytes)
		{
			const uint8_t* p = Sampler::GetBuffer();
			for ( int i = 0; i < bytes; i++ )
			{
				if ( s_nByte == 0 )
				{
					int j = s_nAt++;
					if ( s_bPeak )
					{
						// word 0: a stray word (a maximum), then the pairs of
						// sample 1.. as the FIFO gives them
						int k = ( j + 1 ) >> 1;
						bool bMax = !( j & 1 );
						if ( k >= Sampler::PeakSamples ) k = Sampler::PeakSamples - 1;
						const uint8_t* q = p + ( k + ( bMax ? Sampler::PeakSamples : 0 ) ) * Sampler::BytesPerSample;
						s_arrSample[0] = q[0]; s_arrSample[1] = q[1]; s_arrSample[2] = bMax;
					} else
					{
						if ( j >= Sampler::Samples ) j = Sampler::Samples - 1;
						const uint8_t* q = p + j * Sampler::BytesPerSample;
						s_arrSample[0] = q[0]; s_arrSample[1] = q[1]; s_arrSample[2] = q[2] & 3;
					}
				}
				buf[i] = s_arrSample[s_nByte];
				if ( ++s_nByte == 3 ) s_nByte = 0;
			}
		}) ? 0 : -1;
	}

	static uint32_t GetBufferPtr() { return (uint32_t)CCoreGenerator::GetRamDac(); }
	static int Hex(char c) { return c <= '9' ? c - '0' : ( c | 0x20 ) - 'a' + 10; }
	static int MemWrite(uint32_t a, const char* s)
	{
		uint8_t* p = (uint8_t*)a;
		while ( s[0] && s[1] ) { *p++ = ( Hex(s[0]) << 4 ) | Hex(s[1]); s += 2; }
		return 0;
	}
	static uint32_t Mask32(uint32_t a, uint32_t m, uint32_t v)
	{
		volatile uint32_t* p = (volatile uint32_t*)a;
		*p = ( *p & ~m ) | v;
		return *p;
	}
	static int GenAm() { return 0; }

	// the settings of the generator as the page knows them (web/osc gen.js
	// GenDev.F): the offsets from Gen.Wave
	#pragma GCC diagnostic push
	#pragma GCC diagnostic ignored "-Winvalid-offsetof"
	typedef CSettings::Generator TGen;
	#define GEN_AT( f, n ) static_assert( offsetof( TGen, f ) - offsetof( TGen, Wave ) == n, #f )
	GEN_AT( nScale, 16 ); GEN_AT( nOffset, 20 ); GEN_AT( nDuty, 24 ); GEN_AT( nFrequency, 32 );
	GEN_AT( nModMode, 36 ); GEN_AT( fModRate, 40 ); GEN_AT( fModDepth, 44 ); GEN_AT( fSweepFrom, 48 );
	GEN_AT( fSweepTo, 52 ); GEN_AT( fSweepTime, 56 ); GEN_AT( nSweepLog, 60 ); GEN_AT( nDds, 61 );
	#pragma GCC diagnostic pop

	static uint8_t* GenPtr(int id)
	{
		return id == 0 ? (uint8_t*)&Settings.Gen.Wave :
			id == 1 ? CCoreGenerator::GetVolatile() : (uint8_t*)&CCoreGenerator::GetVolatileLen();
	}
	static int GenSum()
	{
		uint32_t s = 0;
		for ( int i = 0; i < 62 + 256 + 4; i++ )
			s = s * 33 + ( i < 62 ? GenPtr( 0 )[i] : i < 62 + 256 ? GenPtr( 1 )[i - 62] : GenPtr( 2 )[i - 62 - 256] );
		return s & 0x7fffffff;
	}
	static int GenUpdate()
	{
		CCoreGenerator::Update();
		CWnd& menu = app.m_wndMenuGenerator;
		if ( menu.IsVisible() )
		{
			// the items take the settings
			menu.OnMessage( NULL, ToWord('L', 'D'), 0 );
			menu.OnMessage( NULL, ToWord('L', 'E'), 0 );
		}
		s_bDirty = true;
		s_lChanged = BIOS::SYS::GetTick();
		return GenSum();
	}

	static int Key(int k) { g_nWebKey = k; return 0; }
	static int Auto() { app.AutoSet(); return 0; }

	static const BIOS::WEB::TProc arrProcs[] = {
		{ "OSC::Get", (uintptr_t)Get }, { "OSC::Set", (uintptr_t)Set },
		{ "OSC::GetAll", (uintptr_t)GetAll },
		{ "OSC::Key", (uintptr_t)Key }, { "OSC::Auto", (uintptr_t)Auto },
		{ "OSC::Enable", (uintptr_t)Enable }, { "OSC::ConfigureInput", (uintptr_t)ConfigureInput },
		{ "OSC::Timebase", (uintptr_t)Timebase }, { "OSC::ConfigureTrigger", (uintptr_t)ConfigureTrigger },
		{ "OSC::Restart", (uintptr_t)Restart }, { "OSC::Ready", (uintptr_t)Ready },
		{ "OSC::Transfer", (uintptr_t)Transfer }, { "OSC::SetPeak", (uintptr_t)SetPeak },
		{ "OSC::FreqHw", (uintptr_t)FreqHw },
		{ "GEN::SetMode", (uintptr_t)BIOS::DAC::SetMode }, { "GEN::SetFrequency", (uintptr_t)BIOS::DAC::SetFrequency },
		{ "GEN::GetFrequency", (uintptr_t)BIOS::DAC::GetFrequency }, { "GEN::SetDuty", (uintptr_t)BIOS::DAC::SetDuty },
		{ "GEN::Ptr", (uintptr_t)GenPtr }, { "GEN::Sum", (uintptr_t)GenSum }, { "GEN::Update", (uintptr_t)GenUpdate },
		{ "GEN::Am", (uintptr_t)GenAm }, { "MEM::GetBufferPtr", (uintptr_t)GetBufferPtr },
		{ "MEM::Write", (uintptr_t)MemWrite }, { "MEM::Mask32", (uintptr_t)Mask32 },
	};

	// the main loop: the screen of the device after the settings of the
	// page (a knob of the page sends many: at most 5 times a second)
	void Tick()
	{
		if ( s_bDirty && BIOS::SYS::GetTick() - s_lChanged > 150 )
		{
			s_bDirty = false;
			app.m_wndGraph.MarkFullInfo();
			app.WindowMessage( CWnd::WmBroadcast, ToWord('d', 'g') );
			app.WindowMessage( CWnd::WmPaint );
		}
	}

	// the commands of the page: it sends the next one about 1 ms after the
	// answer, so they are taken together (Ready, Transfer, Restart; the
	// settings), not one in every pass of the main loop: a pass that draws
	// the screen takes 130 ms. Without a command nothing is waited for
	void Poll()
	{
		if ( !BIOS::WEB::Poll() )
			return;
		const uint32_t t0 = BIOS::SYS::GetTick();
		uint32_t t = t0;
		while ( BIOS::SYS::GetTick() - t < 5 && BIOS::SYS::GetTick() - t0 < 60 )
			if ( BIOS::WEB::Poll() )
				t = BIOS::SYS::GetTick();
	}

	void Start()
	{
		BIOS::WEB::Start( 1, arrProcs, sizeof(arrProcs) / sizeof(arrProcs[0]) );
	}
}
