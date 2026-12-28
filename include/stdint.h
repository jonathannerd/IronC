#ifndef _IRON_STDINT
#define _IRON_STDINT
typedef long intmax_t;
typedef unsigned long uintmax_t;
typedef signed char int8_t;
typedef unsigned char uint8_t;
typedef short int16_t;
typedef unsigned short uint16_t;
typedef int int32_t;
typedef unsigned int uint32_t;
typedef long int64_t;
typedef unsigned long uint64_t;
typedef long intptr_t;
#ifdef __APPLE__
typedef unsigned int uint_fast32_t;
typedef int int_fast32_t;
#else
typedef unsigned long uint_fast32_t;
typedef long int_fast32_t;
#endif
typedef unsigned long uintptr_t;
#define UINT32_MAX 4294967295U
#define UINT64_MAX 18446744073709551615UL
#define SIZE_MAX UINT64_MAX
#endif
