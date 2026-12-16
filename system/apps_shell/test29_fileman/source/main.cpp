#include <library.h>
#include "Manager.h"

void _HandleAssertion(const char* file, int line, const char* cond)
{
  BIOS::DBG::Print("Assertion failed in %s [%d]: %s\n", file, line, cond);
  while(1);
}

CWndUserManager manager;
#ifndef __APPLE__
__attribute__((__section__(".entry")))
#endif
#ifndef EMSCRIPTEN
int _main(void)
{    
  manager.Create(nullptr, CWnd::WsVisible);
  manager.SetFocus();
  manager.OnMessage(nullptr, ToWord('L', 'E'), 0);
  manager.WindowMessage( CWnd::WmPaint );

//  BIOS::OS::SetArgument((char*)"");    
  BIOS::KEY::EKey key;
  while ((key = BIOS::KEY::GetKey()) != BIOS::KEY::Escape)
  {
    if (key != BIOS::KEY::None)
      manager.WindowMessage(CWnd::WmKey, key);

    manager.WindowMessage(CWnd::WmTick);

//    if (BIOS::OS::GetArgument()[0])
    if (BIOS::OS::HasArgument()) // was internally set
    {
      BIOS::OS::SetArgument(BIOS::OS::GetArgument()); // hack, keep flag set
      break;
    }
  }
//  BIOS::DBG::Print("executing='%s'\n", BIOS::OS::GetArgument());
//  BIOS::SYS::DelayMs(2000);
//  manager.Destroy(); // CRASH!
//  BIOS::DBG::Print("exiting\n");
  return 0;
}
#else
void mainInit()
{
  BIOS::FAT::Init();
  manager.Create(nullptr, CWnd::WsVisible);
  manager.SetFocus();
  manager.OnMessage(nullptr, ToWord('L', 'E'), 0);
  manager.WindowMessage( CWnd::WmPaint );
}

bool mainLoop()
{
//  BIOS::OS::SetArgument((char*)"");    
  BIOS::KEY::EKey key;
  key = BIOS::KEY::GetKey();
  if (key == BIOS::KEY::Escape)
    return false;

  if (key != BIOS::KEY::None)
    manager.WindowMessage(CWnd::WmKey, key);

  manager.WindowMessage(CWnd::WmTick);

//    if (BIOS::OS::GetArgument()[0])
  if (BIOS::OS::HasArgument()) // was internally set
  {
    BIOS::OS::SetArgument(BIOS::OS::GetArgument()); // hack, keep flag set
    return false;
  }
  return true;
}

void mainFinish()
{
}
#endif
#if defined(__arm__)
// Small versions of the string functions: the library ones are tuned for
// speed (1.6 KB), the shell has 12 KB of flash (0x08019000..0x0801BFFF)
extern "C" {
__attribute__((optimize("no-tree-loop-distribute-patterns")))
void* memset(void* d, int c, size_t n) { uint8_t* p = (uint8_t*)d; while (n--) *p++ = (uint8_t)c; return d; }
__attribute__((optimize("no-tree-loop-distribute-patterns")))
void* memcpy(void* d, const void* s, size_t n) { uint8_t* p = (uint8_t*)d; const uint8_t* q = (const uint8_t*)s; while (n--) *p++ = *q++; return d; }
__attribute__((optimize("no-tree-loop-distribute-patterns")))
void* memmove(void* d, const void* s, size_t n)
{
  uint8_t* p = (uint8_t*)d; const uint8_t* q = (const uint8_t*)s;
  if (p < q) while (n--) *p++ = *q++;
  else { p += n; q += n; while (n--) *--p = *--q; }
  return d;
}
__attribute__((optimize("no-tree-loop-distribute-patterns")))
char* strcpy(char* d, const char* s) { char* p = d; while ((*p++ = *s++)) {} return d; }
int strcmp(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return (uint8_t)*a - (uint8_t)*b; }
int strncmp(const char* a, const char* b, size_t n)
{
  for (; n; n--, a++, b++) if (*a != *b || !*a) return (uint8_t)*a - (uint8_t)*b;
  return 0;
}
char* strchr(const char* s, int c) { for (;; s++) { if (*s == (char)c) return (char*)s; if (!*s) return nullptr; } }
}
#endif
