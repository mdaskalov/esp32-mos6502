// MOS6502 - the NMOS 6502 and the 65C02 for microcontrollers, as AppleWin
// runs them: all 256 opcodes (the 6502's undocumented ones included) and
// their cycles.
//
// The instructions are AppleWin's (source/CPU), generated into the .inl files
// by Data/gen_mos6502.py.  GPL v2 or later, as AppleWin (LICENSE).
//
// Memory is 256 pages of 256 bytes the host owns, reached through a pointer
// each to read (`memRead`) and to write (`memWrite`): a flat 64K array as
// constructed; the host points pages elsewhere to bank memory.
//  * opcodes and data in $C000-$CFFF are read by `ioRead`, everything else
//    (instructions' operands there too) from `memRead[page]`;
//  * a write goes to `memWrite[page]` if it is set, else, in $C000-$CFFF, to
//    `ioWrite`, else nowhere (ROM).
#pragma once

#include <stdint.h>

namespace mos6502 {

enum class Variant : uint8_t {
    NMOS6502, // Apple ][, ][+, unenhanced //e
    CMOS65C02 // enhanced //e
};

// Status flags (P).
enum : uint8_t {
    FLAG_C = 0x01,
    FLAG_Z = 0x02,
    FLAG_I = 0x04,
    FLAG_D = 0x08,
    FLAG_B = 0x10,
    FLAG_R = 0x20, // unused, always 1
    FLAG_V = 0x40,
    FLAG_N = 0x80
};

struct Registers {
    uint8_t a, x, y, ps;
    uint16_t pc;
    uint16_t sp;     // $0100-$01FF (AppleWin keeps the page in it)
    uint8_t bJammed; // a JAM/HLT opcode halted the CPU, until reset()
};

class CPU {
public:
    // `cycles`: the CPU's cycle count at the access (approximately: the
    // instruction's first cycle).
    typedef uint8_t (*IoRead)(void *context, uint16_t address, uint64_t cycles);
    typedef void (*IoWrite)(void *context, uint16_t address, uint8_t value, uint64_t cycles);

    // `memory`: 64K, owned by the host.  Every page starts there, writable.
    CPU(uint8_t *memory, Variant variant = Variant::NMOS6502);

    Variant variant;
    Registers regs;
    uint8_t *const mem; // as constructed
    // Each page's 256 bytes, to read (never nullptr) and to write (nullptr:
    // read-only).  To be changed between run()s or by ioRead / ioWrite.
    const uint8_t *memRead[256];
    uint8_t *memWrite[256];
    IoRead ioRead = nullptr;   // nullptr: reads come from memRead
    IoWrite ioWrite = nullptr; // nullptr: dropped
    void *ioContext = nullptr;

    // Cycles run since construction.
    uint64_t cycles = 0;

    // Make pages [first, last] read-only (ROM) or writable again (in `mem`).
    void setReadOnly(uint8_t firstPage, uint8_t lastPage, bool readOnly = true);

    // RESET: SP down by 3, I set (the 65C02 clears D), PC from $FFFC.
    void reset();
    // IRQ (if I is clear) and NMI: push PC and P, set I, vector $FFFE/$FFFA.
    bool irq();
    void nmi();

    // Runs whole instructions until at least `cycles` cycles have passed;
    // returns the number run.
    uint32_t run(uint32_t cycles);

    // Runs one instruction; returns its cycles.
    uint32_t step() { return run(1); }

private:
    template <bool CMOS> uint32_t execute(uint32_t totalCycles);
    void interrupt(uint16_t vector);
    void push(uint8_t value);
};

} // namespace mos6502
