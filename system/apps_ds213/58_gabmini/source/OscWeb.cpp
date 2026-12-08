// The web page of the oscilloscope (system/web, osc page) through the
// WebUSB module of the OS (BIOS::WEB, app 1): a mirror of the device. The
// device keeps its own screen and keys; the page reads and changes its
// settings and reads the samples as the device draws them.
//
// OSC::Get(id) / OSC::Set(id, value):
//   0..4 CH1 on, coupling, V/div, probe, position; 5..9 the same of CH2;
//   10, 11 CH3, CH4 on; 12 time base, 13 shift; 14..19 trigger sync, type,
//   source, state (run / stop / wait / unsync), level, time;
//   read only: 20 first valid sample, 21 valid samples, 22 acquisition
//   number, 23, 24 the zero of CH1, CH2 (pixels), 25 acquisition length
// OSC::Wave(from, n): 3 bytes per sample: CH1, CH2 in pixels of the screen
//   (32 per division, calibrated, as drawn), bit 0 CH3, bit 1 CH4
// OSC::Key(key): a key of the device (BIOS::KEY::EKey), OSC::Auto(): F3

#include <library.h>
#include "MainWnd.h"
#include "Settings.h"
#include "Oscilloscope/Core/CoreOscilloscope.h"

extern CMainWnd app;
int g_nWebKey = 0;

namespace OscWeb
{
	enum { Fields = 20 };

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
			case 20: return Settings.Time.InvalidFirst;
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
		}
		return -1;
	}

	static int Set(int id, int v)
	{
		// the limits of the enumerations
		static const int16_t arrMin[Fields] = { 0, 0, 0, 0, 0,  0, 0, 0, 0, 0,  0, 0, 0, -32000,  0, 0, 0, 0, 0, -32000 };
		static const int16_t arrMax[Fields] = { 1, 2, 7, 3, 255,  1, 2, 7, 3, 255,  1, 1,
			CSettings::TimeBase::_ResolutionMax, 32000, CSettings::Trigger::_SyncMax,
			CSettings::Trigger::_TypeMax, CSettings::Trigger::_SourceMax, 1, 255, 32000 };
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
			case 15: *(int*)&Settings.Trig.Type = v; break;
			case 16: *(int*)&Settings.Trig.Source = v; break;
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

	static CSettings::Calibrator::FastCalc s_cal1, s_cal2;
	static int s_nAt, s_nByte;
	static uint8_t s_arrSample[3];

	static int Wave(int from, int n)
	{
		int nValid = Sampler::GetValid();
		if ( from < 0 ) from = 0;
		if ( from > nValid ) from = nValid;
		if ( n > nValid - from ) n = nValid - from;
		if ( n < 0 ) n = 0;
		Settings.CH1Calib.Prepare( &Settings.CH1, s_cal1 );
		Settings.CH2Calib.Prepare( &Settings.CH2, s_cal2 );
		BIOS::WEB::Print( "{bulk:%d,bps:24}", n * 3 );
		s_nAt = from;
		s_nByte = 0;
		return BIOS::WEB::Bulk( n * 3, [](uint8_t* buf, int bytes)
		{
			for ( int i = 0; i < bytes; i++ )
			{
				if ( s_nByte == 0 )
				{
					ui32 s = Sampler::GetAt( s_nAt++ );
					int a = Settings.CH1Calib.Correct( s_cal1, (ui8)(s & 0xff) );
					int b = Settings.CH2Calib.Correct( s_cal2, (ui8)((s >> 8) & 0xff) );
					s_arrSample[0] = (uint8_t)max(0, min(a, 255));
					s_arrSample[1] = (uint8_t)max(0, min(b, 255));
					s_arrSample[2] = (uint8_t)((s >> 16) & 3);
				}
				buf[i] = s_arrSample[s_nByte];
				if ( ++s_nByte == 3 ) s_nByte = 0;
			}
		}) ? 0 : -1;
	}

	static int Key(int k) { g_nWebKey = k; return 0; }
	static int Auto() { app.AutoSet(); return 0; }

	static const BIOS::WEB::TProc arrProcs[] = {
		{ "OSC::Get", (uintptr_t)Get }, { "OSC::Set", (uintptr_t)Set },
		{ "OSC::Wave", (uintptr_t)Wave }, { "OSC::Key", (uintptr_t)Key },
		{ "OSC::Auto", (uintptr_t)Auto },
	};

	void Start()
	{
		BIOS::WEB::Start( 1, arrProcs, sizeof(arrProcs) / sizeof(arrProcs[0]) );
	}
}
