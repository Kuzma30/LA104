// LA104 fork (DS203): MINICAL.CFG of the oscilloscope / MiniCal for page v4.
// CAL::Load() reads its first sector (the file is one sector: the zero and
// gain curves of CH1 / CH2, the DAC trailer) and returns the address of the
// copy, 0 when there is no file. The page reads it with MEM::Read32 and
// checks it (65_minical/source/calib.h describes the format).

namespace CAL
{
  __attribute__((aligned(4))) uint8_t arrSector[512];

  uint32_t Load()
  {
    if (BIOS::FAT::Open("MINICAL.CFG", BIOS::FAT::IoRead) != BIOS::FAT::EOk)
      return 0;
    bool ok = BIOS::FAT::Read(arrSector) == BIOS::FAT::EOk;
    BIOS::FAT::Close();
    return ok ? (uint32_t)arrSector : 0;
  }
}
