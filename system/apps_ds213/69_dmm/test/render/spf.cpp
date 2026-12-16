// vsprintf of the OS (spf.h, C++ linkage) on the PC
#include <stdarg.h>
extern "C" int vsnprintf(char*, unsigned long, const char*, va_list);
int vsprintf(char* buf, const char* format, va_list args) { return vsnprintf(buf, 128, format, args); }
