#pragma once
#include <bit>
#include <cstdlib>
#include <cstring>
#define __builtin_memcpy std::memcpy
#define __builtin_expect(x, y) (x)
#define __builtin_bswap32 _byteswap_ulong
#define __builtin_popcount(x) std::popcount(static_cast<unsigned>(x))
#define __builtin_ctz(x) std::countr_zero(static_cast<unsigned>(x))
