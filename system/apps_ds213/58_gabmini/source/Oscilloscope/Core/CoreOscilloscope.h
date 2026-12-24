#pragma once
#include <Framework.h>

class CCoreOscilloscope
{
public:
	static void ConfigureAdc();
	static void ConfigureTrigger();
	// Auto, the trigger does not come: one acquisition without a condition
	// (Sampler::Free until the next restart), then ConfigureTrigger again
	static void ForceTrigger();
	// the FPGA has no trigger condition: ForceTrigger, not yet undone
	static bool Forced();
	static void UpdateConstants();

	// samples of one acquisition: the whole buffer, or one screen (Buffer
	// Screen, or persistence that keeps its history after the samples)
	static int BufferLength();
	// sampler length and FPGA depth by BufferLength, window position
	static void ApplyBuffer(int nExtra = 0);    // nExtra: more samples for Sampler::FreeSkip
	// after every BIOS::ADC::ConfigureTrigger (it clears the register)
	static void ApplyAdc();
	// Scan at 50 ms/div and slower: samples are shown as they come (roll)
	static bool Rolling();
	// peak detection (Buffer Peak, FPGA 2.68, 5 us/div and slower, not
	// rolling): fast samples per sample of the time base, 0 = off
	static int PeakFactor();
	// incremented by ConfigureAdc / ConfigureTrigger
	static uint32_t ConfigGeneration();
};
