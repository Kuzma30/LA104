#include <library.h>
#include "MainWnd.h"
#include "../../common/daccal.h"

CMainWnd app;

// the voltage of the Wave Out: MINICAL.CFG (MiniCal, page DAC)
static __attribute__((noinline)) void _LoadDacCal()
{
    uint8_t sector[512];
    if ( BIOS::FAT::Open( "MINICAL.CFG", BIOS::FAT::IoRead ) != BIOS::FAT::EOk )
        return;
    if ( BIOS::FAT::Read( sector ) == BIOS::FAT::EOk )
        DacCal::Load( sector );
    BIOS::FAT::Close();
}

#ifdef _ARM
__attribute__((__section__(".entry")))
#endif
int _main(void)
{    
    _LoadDacCal();
    app.Create();
    app.WindowMessage( CWnd::WmPaint );

    BIOS::KEY::EKey key;
    while (app.IsRunning())
    {
	key = BIOS::KEY::GetKey();
	
if (key==BIOS::KEY::F4)
{
	CWnd::m_pTop->Invalidate();

}	
        if (key != BIOS::KEY::None)
            app.WindowMessage(CWnd::WmKey, key);
		
        app.WindowMessage(CWnd::WmTick);
        // slow modulations and sweep
        CCoreGenerator::Tick();
    }
    
    app.Destroy();
    return 0;
}

void _HandleAssertion(const char* file, int line, const char* cond)
{
    BIOS::DBG::Print("Assertion failed in %s [%d]: %s\n", file, line, cond);
//    while (1);
}

