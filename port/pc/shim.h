#pragma once
#if defined(_MSC_VER)
#include <intrin.h>
#define __builtin_expect(a,b) (a)
#define __builtin_prefetch(...) ((void)0)
#define __builtin_unreachable() __assume(0)
#define __attribute__(x)
static inline int __builtin_clz(unsigned x){unsigned long i;_BitScanReverse(&i,x);return 31-(int)i;}
static inline int __builtin_ctz(unsigned x){unsigned long i;_BitScanForward(&i,x);return (int)i;}
static inline int __builtin_popcount(unsigned x){return (int)__popcnt(x);}
static inline unsigned short __builtin_bswap16(unsigned short x){return _byteswap_ushort(x);}
static inline unsigned __builtin_bswap32(unsigned x){return _byteswap_ulong(x);}
static inline unsigned long long __builtin_bswap64(unsigned long long x){return _byteswap_uint64(x);}
#endif
