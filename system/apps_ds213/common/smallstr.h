#pragma once
// Small versions of the string functions: those of the library are tuned
// for speed (about 2 KB of flash). Included once, at the end of the main.cpp
// of an application that is short of flash (as 69_dmm, which has its own).
#include <string.h>
#if defined(__arm__)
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
int memcmp(const void* a, const void* b, size_t n)
{
  const uint8_t* p = (const uint8_t*)a; const uint8_t* q = (const uint8_t*)b;
  for (; n; n--, p++, q++) if (*p != *q) return *p - *q;
  return 0;
}
size_t strlen(const char* s) { const char* p = s; while (*p) p++; return p - s; }
__attribute__((optimize("no-tree-loop-distribute-patterns")))
char* strcpy(char* d, const char* s) { char* p = d; while ((*p++ = *s++)) {} return d; }
char* strcat(char* d, const char* s) { strcpy(d + strlen(d), s); return d; }
__attribute__((optimize("no-tree-loop-distribute-patterns")))
char* strncpy(char* d, const char* s, size_t n)
{
  char* p = d;
  for (; n && *s; n--) *p++ = *s++;
  for (; n; n--) *p++ = 0;
  return d;
}
int strcmp(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return (uint8_t)*a - (uint8_t)*b; }
int strncmp(const char* a, const char* b, size_t n)
{
  for (; n; n--, a++, b++) if (*a != *b || !*a) return (uint8_t)*a - (uint8_t)*b;
  return 0;
}
char* strchr(const char* s, int c) { for (;; s++) { if (*s == (char)c) return (char*)s; if (!*s) return nullptr; } }
}
#endif
