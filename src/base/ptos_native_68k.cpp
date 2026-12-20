#include <base/ptos_native_68k.h>
#include <base/dispatcher.h>
#include <mman/mman_private.h>

#include <mint/osbind.h>
#include <mman.h>
#include <psetunimpl.h>
#include <trap.h>

#include <cstddef>
#include <cstdio>
#include <cstdlib>

namespace Executor
{
namespace
{
struct NativeFrame
{
    uint32_t registers[16];
    syn68k_addr_t pc;
    uint16_t ccr;
};

static_assert(offsetof(NativeFrame, pc) == 64);
static_assert(offsetof(NativeFrame, ccr) == 68);

extern "C" void paramac_enter_68k(NativeFrame* frame);
extern "C" void paramac_return_from_68k();
extern "C" const char paramac_callback_end[];
bool reportFirstTrap;

uint16_t packCCR()
{
    return (cpu_state.ccx != 0 ? 16 : 0) | (cpu_state.ccn != 0 ? 8 : 0)
         | (cpu_state.ccnz == 0 ? 4 : 0) | (cpu_state.ccv != 0 ? 2 : 0)
         | (cpu_state.ccc != 0 ? 1 : 0);
}

void unpackCCR(uint16_t ccr)
{
    cpu_state.ccx = ccr & 16;
    cpu_state.ccn = ccr & 8;
    cpu_state.ccnz = !(ccr & 4);
    cpu_state.ccv = ccr & 2;
    cpu_state.ccc = ccr & 1;
}

[[noreturn]] void nativeFailure(const char* operation, long result)
{
    fprintf(stderr, "ParaMac: native 68k %s failed (%ld)\n", operation, result);
    exit(EXIT_FAILURE);
}
}

bool native68KRequested = false;

bool initNative68K(bool logTraps)
{
    if(ROMlib_offset)
    {
        fprintf(stderr, "ParaMac: native 68k requires an identity mapping at address zero\n");
        return false;
    }

    for(unsigned trap = PTOS_LINE_A_FIRST; trap <= PTOS_LINE_A_LAST; ++trap)
    {
        const auto result = reinterpret_cast<long>(Psetunimpl(trap, paramac_return_from_68k));
        if(result < 0)
            nativeFailure("A-line registration", result);
    }
    reportFirstTrap = logTraps;
    return true;
}

void publishNative68KCode(syn68k_addr_t address, size_t size)
{
    if(!size || !native68KRequested)
        return;
    if(address >= ROMlib_memtop || size > ROMlib_memtop - address)
        nativeFailure("code range", address);
    constexpr syn68k_addr_t pageSize = 4096;
    for(auto page = address & ~(pageSize - 1); page < address + size; page += pageSize)
    {
        const auto result = trap_1_wlll(GEMDOS_MPROT, page, pageSize, PROT_M68K_TEXTDATA);
        if(result < 0)
            nativeFailure("code page protection", result);
    }
}

void executeNative68K(syn68k_addr_t pc)
{
    PUSHADDR(MAGIC_EXIT_EMULATOR_ADDRESS);
    while(pc != MAGIC_EXIT_EMULATOR_ADDRESS)
    {
        if(INTERRUPT_PENDING())
            pc = interrupt_process_any_pending(pc);
        if(pc == MAGIC_RTE_ADDRESS)
        {
            const auto sr = POPUW();
            pc = POPADDR();
            if(POPUW() & 0xf000)
                nativeFailure("virtual exception frame", pc);
            SWITCH_A7(cpu_state.sr, sr);
            cpu_state.sr = sr & ~31;
            unpackCCR(sr);
            interrupt_note_if_present();
            continue;
        }
        if(pc & 1)
            nativeFailure("unaligned guest program counter", pc);
        if(auto callback = callback_function(pc))
        {
            pc = callback(pc, callback_argument(pc));
            continue;
        }
        if(pc >= ROMlib_memtop)
        {
            // Some Toolbox glue is stored in the host image as 68k data.
            // Use the interpreter with the return marker already on the stack.
            interpret_code(hash_lookup_code_and_create_if_needed(pc));
            return;
        }

        NativeFrame frame;
        for(unsigned i = 0; i < 16; ++i)
            frame.registers[i] = cpu_state.regs[i].ul.n;
        frame.pc = pc;
        frame.ccr = packCCR();
        paramac_enter_68k(&frame);
        if(reportFirstTrap)
        {
            reportFirstTrap = false;
            fprintf(stderr, "ParaMac: native 68k A-line reached pTOS\n");
        }
        for(unsigned i = 0; i < 16; ++i)
            cpu_state.regs[i].ul.n = frame.registers[i];
        unpackCCR(frame.ccr);

        pc = frame.pc;
        const auto callbackEnd = reinterpret_cast<uintptr_t>(paramac_callback_end);
        if(pc == MAGIC_EXIT_EMULATOR_ADDRESS || pc == MAGIC_RTE_ADDRESS || callback_function(pc))
            continue;
        if(pc >= MAGIC_ADDRESS_BASE && pc < callbackEnd)
            nativeFailure("invalid callback", pc);

        // Feed the existing Toolbox dispatcher the same format-0 frame as
        // syn68k. pTOS has already restored the original guest stack in frame.
        PUSHUW(0x28);
        PUSHADDR(pc);
        PUSHUW(cpu_state.sr | frame.ccr);
        pc = alinehandler(pc, nullptr);
    }
}
}
