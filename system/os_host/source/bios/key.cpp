#include "Bios.h"
#include "imports.h"

#ifdef DS203
extern uint32_t gKeyMask;
#endif

namespace BIOS {
  namespace KEY {

#ifdef DS203
    // The keys of the DS203 are read by the timer interrupt (gKeyMask). A key
    // is reported at once when it is pressed, then it repeats after 300 ms,
    // 100 ms and faster. (A press within 300 ms of the previous report was
    // reported only after these 300 ms and lost when released earlier:
    // quick taps got lost.)
    class CKeyProcessor
    {
    	char keys{0};
    	bool fresh{false};
    	int32_t last;
    	int delay{300};

    public:
    	CKeyProcessor()
    	{
    		last = BIOS::SYS::GetTick();
    	}
    	// a tapped key reported from the latch: as reported by the processor
    	// (when it is still held at the next call, it is not new)
    	void Reported(char k)
    	{
    		keys = k;
    		fresh = false;
    		last = BIOS::SYS::GetTick();
    		delay = 300;
    	}
    	void operator <<(const char& in)
    	{
    		if (in && in != keys)
    			fresh = true;           // a new key (or another one)
    		keys = in;
    	}
    	void operator >>(char& out)
    	{
    		int32_t now = BIOS::SYS::GetTick();
    		out = 0;
    		if (!keys)
    			return;
    		if (fresh)
    		{
    			fresh = false;
    			out = keys;
    			last = now;
    			delay = 300;            // the first repeat
    			return;
    		}
    		if (now - last > delay)
    		{
    			out = keys;
    			last = now;
    			if ( delay == 300 )
    				delay = 100;
    			else if (delay > 10)
    				delay -= 10;
    		}
    	}
    };
/*
    class CKeyProcessor
    {
    	char keys{0};

    public:
    	// a tapped key reported from the latch: as reported by the processor
    	// (when it is still held at the next call, it is not new)
    	void Reported(char k)
    	{
    		keys = k;
    		fresh = false;
    		last = BIOS::SYS::GetTick();
    		delay = 300;
    	}
    	void operator <<(const char& in)
    	{
    	  keys = in;
    	}
    	void operator >>(char& out)
        {
          out = keys;
        }
    };
*/
    CKeyProcessor processor;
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

      processor << lastChar;

      char c;
      processor >> c;
      // a key pressed and released between two calls: the timer interrupt
      // latched it (GetLastChar), it is reported once. A key reported now
      // clears the latch (no second report after its release).
      char tapped = GetLastChar();
      if (!c && !lastChar && tapped)
      {
        c = tapped;
        processor.Reported(tapped);
      }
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
