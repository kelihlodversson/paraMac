#pragma once
#include <cstddef>
#include <syn68k_public.h>

#if PARAMAC_PTOS && defined(__m68k__) && !defined(TWENTYFOUR_BIT_ADDRESSING)
#define PARAMAC_NATIVE_68K 1
#else
#define PARAMAC_NATIVE_68K 0
#endif

#if PARAMAC_NATIVE_68K
namespace Executor
{
    extern bool native68KRequested;
    bool initNative68K(bool logTraps);
    void publishNative68KCode(syn68k_addr_t address, size_t size);
    void executeNative68K(syn68k_addr_t pc);
}
#endif
