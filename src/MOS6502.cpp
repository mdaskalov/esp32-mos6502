// MOS6502 - see MOS6502.h.  The run loop and the memory macros AppleWin's
// instruction macros (mos6502_macros.inl) expect; GPL v2 or later.

#include "MOS6502.h"

#include <string.h>

namespace mos6502 {

// The names AppleWin's macros use.
typedef uint8_t BYTE;
typedef uint16_t WORD;

enum {
    AF_CARRY = FLAG_C,
    AF_ZERO = FLAG_Z,
    AF_INTERRUPT = FLAG_I,
    AF_DECIMAL = FLAG_D,
    AF_BREAK = FLAG_B,
    AF_RESERVED = FLAG_R,
    AF_OVERFLOW = FLAG_V,
    AF_SIGN = FLAG_N
};

#define _6502_STACK_PAGE 0x01
#define _6502_STACK_BEGIN 0x0100
#define _6502_STACK_END 0x01FF
#define _6502_NMI_VECTOR 0xFFFA
#define _6502_RESET_VECTOR 0xFFFC
#define _6502_INTERRUPT_VECTOR 0xFFFE

static inline uint8_t rd8(const uint8_t *const *memRead, uint16_t address)
{
    return memRead[address >> 8][address & 0xFF];
}

// A little-endian word, wrapping at $FFFF.  Byte reads: Xtensa faults on an
// unaligned 16-bit load.
static inline uint16_t rd16(const uint8_t *const *memRead, uint16_t address)
{
    const uint8_t *page = memRead[address >> 8];
    uint8_t low = address & 0xFF;
    uint8_t high = low != 0xFF ? page[low + 1] : memRead[(uint8_t)((address >> 8) + 1)][0];
    return (uint16_t)(page[low] | high << 8);
}

// Macro names AppleWin uses that the host's headers might also define.
#undef DEC
#undef BIT
#undef ABS

#include "mos6502_macros.inl"

// What AppleWin's CPU.cpp and cpu6502.h define for the fast path.
#define RD8(address) rd8(memRead, (uint16_t)(address))
#define RD16(address) rd16(memRead, (uint16_t)(address))
#define IN_IO(address) (((address) & 0xF000) == 0xC000)
#define CYC(a) uExecutedCycles += (a) + uExtraCycles;

#define READ(address) \
    ((IN_IO(address) && ioRd) ? ioRd(ioCtx, (address), cycles + uExecutedCycles) : RD8(address))

#define WRITE(value)                                                   \
    {                                                                  \
        uint8_t *page = memWrite[addr >> 8];                           \
        if (page)                                                      \
            page[addr & 0xFF] = (BYTE)(value);                         \
        else if (IN_IO(addr) && ioWr)                                  \
            ioWr(ioCtx, addr, (BYTE)(value), cycles + uExecutedCycles); \
    }

#define POP RD8((regs.sp >= _6502_STACK_END) ? (regs.sp = _6502_STACK_BEGIN) : ++regs.sp)
#define PUSH(value)                                             \
    {                                                           \
        if (uint8_t *stack = memWrite[_6502_STACK_PAGE])        \
            stack[regs.sp & 0xFF] = (BYTE)(value);              \
        if (--regs.sp < _6502_STACK_BEGIN)                      \
            regs.sp = _6502_STACK_END;                          \
    }

#define BRK_NMOS _BRK_NMOS
#define BRK_CMOS _BRK_CMOS
#define JSR _JSR
#define ABS _ABS
#define IABSX _IABSX
#define ABSX_CONST _ABSX_CONST
#define ABSX_OPT _ABSX_OPT
#define ABSY_CONST _ABSY_CONST
#define ABSY_OPT _ABSY_OPT
#define IABS_CMOS _IABS_CMOS
#define IABS_NMOS _IABS_NMOS
#define INDX _INDX
#define INDY_CONST _INDY_CONST
#define INDY_OPT _INDY_OPT
#define IZPG _IZPG
#define REL _REL
#define ZPG _ZPG
#define ZPGX _ZPGX
#define ZPGY _ZPGY

CPU::CPU(uint8_t *memory, Variant variant) : variant(variant), mem(memory)
{
    memset(&regs, 0, sizeof regs);
    regs.sp = 0x01FF;
    regs.ps = FLAG_R | FLAG_B | FLAG_I;
    for (int page = 0; page < 256; page++)
        memRead[page] = mem + page * 256;
    setReadOnly(0x00, 0xFF, false);
}

void CPU::setReadOnly(uint8_t firstPage, uint8_t lastPage, bool readOnly)
{
    for (int page = firstPage; page <= lastPage; page++)
        memWrite[page] = readOnly ? nullptr : mem + page * 256;
}

void CPU::reset()
{
    regs.sp = 0x0100 | (uint8_t)(regs.sp - 3);
    regs.ps |= FLAG_I | FLAG_R | FLAG_B;
    if (variant == Variant::CMOS65C02)
        regs.ps &= ~FLAG_D;
    regs.pc = RD16(_6502_RESET_VECTOR);
    regs.bJammed = 0;
    cycles += 7;
}

void CPU::push(uint8_t value)
{
    PUSH(value)
}

void CPU::interrupt(uint16_t vector)
{
    push(regs.pc >> 8);
    push(regs.pc & 0xFF);
    push((regs.ps & ~FLAG_B) | FLAG_R);
    regs.ps |= FLAG_I;
    if (variant == Variant::CMOS65C02)
        regs.ps &= ~FLAG_D;
    regs.pc = RD16(vector);
    cycles += 7;
}

bool CPU::irq()
{
    if (regs.ps & FLAG_I)
        return false;
    interrupt(_6502_INTERRUPT_VECTOR);
    return true;
}

void CPU::nmi()
{
    interrupt(_6502_NMI_VECTOR);
}

uint32_t CPU::run(uint32_t totalCycles)
{
    return variant == Variant::CMOS65C02 ? execute<true>(totalCycles) : execute<false>(totalCycles);
}

// AppleWin's Cpu6502()/Cpu65C02() without the Z80, interrupts, video and
// debugger hooks.  The registers and the flags are locals while it runs, so
// the compiler keeps them in registers.
template <bool CMOS>
uint32_t CPU::execute(uint32_t uTotalCycles)
{
    Registers regs = this->regs;
    const IoRead ioRd = ioRead;
    const IoWrite ioWr = ioWrite;
    void *const ioCtx = ioContext;

    WORD addr;
    bool flagc, flagn, flagv, flagz;
    WORD temp, temp2, val, base;
    uint32_t uExecutedCycles = 0;
    AF_TO_EF

    do {
        uint32_t uExtraCycles = 0;
        BYTE iOpcode = IN_IO(regs.pc) && ioRd ? ioRd(ioCtx, regs.pc, cycles + uExecutedCycles) : RD8(regs.pc);
        regs.pc++;

        if (CMOS) {
            switch (iOpcode) {
#include "mos6502_ops65C02.inl"
            }
        } else {
            switch (iOpcode) {
#include "mos6502_ops6502.inl"
            }
        }
    } while (uExecutedCycles < uTotalCycles);

    EF_TO_AF
    this->regs = regs;
    cycles += uExecutedCycles;
    return uExecutedCycles;
}

template uint32_t CPU::execute<false>(uint32_t);
template uint32_t CPU::execute<true>(uint32_t);

} // namespace mos6502
