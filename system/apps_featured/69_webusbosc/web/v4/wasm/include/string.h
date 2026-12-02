// the few functions of string.h the decoders use (decoder_wasm.cpp)
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
typedef unsigned long size_t;
void* memset(void* d, int c, size_t n);
void* memcpy(void* d, const void* s, size_t n);
void* memmove(void* d, const void* s, size_t n);
int strlen(const char* s);
#ifdef __cplusplus
}
#endif
