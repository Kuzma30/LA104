#include "Bios.h"
#include "imports.h"
#include "keyfilter.h"

#ifdef DS203
extern volatile uint32_t gKeyMask;
#endif

namespace BIOS {
  namespace KEY {

#ifdef DS203
    // The keys of the DS203 are read and debounced by the timer interrupt: a
    // press is latched there (GetLastChar) and reported once, also when the
    // key was released before this call. The arrows repeat while they are
    // held, F1..F4 do not (run / stop, exit: one press, one action).
    static KeyRepeat repeat;
#endif

    EKey GetKey() 
    {
#ifdef DS203
      char lastChar = 0;
      if (gKeyMask & KeyUp)
        lastChar = '>';
      if (gKeyMask & KeyDown)
        lastChar = '<';
      if (gKeyMask & KeyRight)
        lastChar = '+';
      if (gKeyMask & KeyLeft)
        lastChar = '-';
      if (gKeyMask & KeyF1)
        lastChar = '1';
      if (gKeyMask & KeyF2)
        lastChar = '2';
      if (gKeyMask & KeyF3)
        lastChar = '3';
      if (gKeyMask & KeyF4)
        lastChar = '4';

      bool arrow = lastChar && (lastChar < '1' || lastChar > '4');
      char c = KeyRepeatGet(&repeat, GetLastChar(), lastChar, arrow, BIOS::SYS::GetTick());
#else
      char c = GetLastChar();
#endif

      if (!c)
        return None;

      switch (c)
      {
        case '+': return Right;
        case '-': return Left;
        case '<': return Up;
        case '>': return Down;
        case '1': return F1;
        case '2': return F2;
        case '3': return F3;
        case '4': return F4;
        default: return None;
      }
    }
  }
}
