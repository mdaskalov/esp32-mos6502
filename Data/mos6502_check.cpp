// Checks the library on the host (built by mos6502_check.sh).
//
//   mos6502_check klaus FILE.bin 6502|65c02 TRAP
//     Klaus Dormann's functional test: loaded at $0000, started at $0400,
//     run until it traps (a jump or branch to itself), which must be at TRAP
//     (hex).  $3469 is the 6502 test's success.
//     The 65C02 extended opcodes test stops at $0733: its BBR/BBS/RMB/SMB
//     are Rockwell's, and AppleWin's 65C02 (the NCR chip) runs them as NOPs.
//
//   mos6502_check cases CASES.bin
//     Compares with AppleWin, case by case: CASES.bin written by
//     applewin_cases.cpp (AppleWin's own CPU code on random single
//     instructions; its format is described there).
//
//   Both run twice: in flat memory, then with each page elsewhere (memRead,
//   memWrite), in reverse order in another array.
//
//   mos6502_check banks
//     A page read from one bank and written to another; the stack in a bank;
//     a bank switched by an I/O write, for the next instruction.
#include "MOS6502.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace mos6502;

static uint8_t memory[0x10000], paged[0x10000];

// Page `page` in `paged`.
static uint8_t *pagedPage(int page) { return paged + (255 - page) * 256; }

// `cpu` on `paged`, holding what `memory` holds; `memory` filled with JAMs
// ($02), which it must not read.
static void movePages(CPU &cpu)
{
    for (int page = 0; page < 256; page++) {
        memcpy(pagedPage(page), memory + page * 256, 256);
        cpu.memRead[page] = cpu.memWrite[page] = pagedPage(page);
    }
    memset(memory, 0x02, sizeof memory);
}

// What `paged` holds back in `memory`; false if `memory` was written meanwhile.
static bool collectPages()
{
    bool untouched = true;
    for (uint8_t b : memory) untouched = untouched && b == 0x02;
    for (int page = 0; page < 256; page++) memcpy(memory + page * 256, pagedPage(page), 256);
    return untouched;
}

static int klaus(const char *path, bool cmos, uint16_t expected, bool banked)
{
    FILE *f = fopen(path, "rb");
    if (!f || fread(memory, 1, 0x10000, f) != 0x10000) {
        perror(path);
        return 2;
    }
    fclose(f);
    CPU cpu(memory, cmos ? Variant::CMOS65C02 : Variant::NMOS6502);
    cpu.regs.pc = 0x0400;
    if (banked) movePages(cpu);
    uint64_t instructions = 0;
    for (;;) {
        uint16_t pc = cpu.regs.pc;
        cpu.step();
        instructions++;
        if (cpu.regs.pc == pc) break;
        if (instructions > 200000000ull) {
            printf("no trap after %llu instructions\n", (unsigned long long)instructions);
            return 1;
        }
    }
    printf("%s%s: trap at $%04X after %llu instructions, %llu cycles\n", path, banked ? " (paged)" : "", cpu.regs.pc,
           (unsigned long long)instructions, (unsigned long long)cpu.cycles);
    if (cpu.regs.pc == expected) return 0;
    printf("FAILED: expected the trap at $%04X\n", expected);
    return 1;
}

template <typename T> static T get(FILE *f)
{
    T v;
    if (fread(&v, sizeof v, 1, f) != 1) exit(3);
    return v;
}

static int cases(const char *path, bool banked)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        perror(path);
        return 2;
    }
    bool cmos = get<uint8_t>(f);
    std::vector<uint8_t> start(0x10000);
    if (fread(start.data(), 1, 0x10000, f) != 0x10000) return 3;

    long n = 0, failed = 0;
    int c;
    while ((c = fgetc(f)) != EOF) {
        ungetc(c, f);
        uint16_t pc = get<uint16_t>(f);
        uint8_t a = get<uint8_t>(f), x = get<uint8_t>(f), y = get<uint8_t>(f), p = get<uint8_t>(f), sp = get<uint8_t>(f);
        uint8_t code[3];
        for (auto &b : code) b = get<uint8_t>(f);
        uint16_t opc = get<uint16_t>(f);
        uint8_t oa = get<uint8_t>(f), ox = get<uint8_t>(f), oy = get<uint8_t>(f), op = get<uint8_t>(f), osp = get<uint8_t>(f);
        uint32_t ocycles = get<uint32_t>(f);
        uint8_t ojam = get<uint8_t>(f);
        uint16_t count = get<uint16_t>(f);
        std::vector<std::pair<uint16_t, uint8_t>> changed(count);
        for (auto &ch : changed) {
            ch.first = get<uint16_t>(f);
            ch.second = get<uint8_t>(f);
        }

        memcpy(memory, start.data(), 0x10000);
        memcpy(memory + pc, code, 3);
        CPU cpu(memory, cmos ? Variant::CMOS65C02 : Variant::NMOS6502);
        // The harness's IO reads come from memory and its writes go there
        // (every page writable): as here with no ioRead/ioWrite.
        cpu.regs = {a, x, y, p, pc, (uint16_t)(0x100 | sp), 0};
        if (banked) movePages(cpu);
        uint32_t cyc = cpu.run(1);
        bool stray = banked && !collectPages();

        std::vector<uint8_t> expected(start);
        memcpy(expected.data() + pc, code, 3);
        for (auto &ch : changed) expected[ch.first] = ch.second;
        bool ok = !stray && cpu.regs.pc == opc && cpu.regs.a == oa && cpu.regs.x == ox && cpu.regs.y == oy &&
                  cpu.regs.ps == op && (uint8_t)cpu.regs.sp == osp && cyc == ocycles && cpu.regs.bJammed == ojam &&
                  memcmp(expected.data(), memory, 0x10000) == 0;
        if (!ok && ++failed <= 20)
            printf("op $%02X at $%04X: got pc=%04X a=%02X x=%02X y=%02X p=%02X sp=%02X cyc=%u jam=%d, "
                   "AppleWin pc=%04X a=%02X x=%02X y=%02X p=%02X sp=%02X cyc=%u jam=%d%s\n",
                   code[0], pc, cpu.regs.pc, cpu.regs.a, cpu.regs.x, cpu.regs.y, cpu.regs.ps, (uint8_t)cpu.regs.sp,
                   cyc, cpu.regs.bJammed, opc, oa, ox, oy, op, osp, ocycles, ojam,
                   memcmp(expected.data(), memory, 0x10000) ? " (memory differs)" : "");
        n++;
    }
    printf("%s%s: %s, %ld cases, %ld differ from AppleWin\n", path, banked ? " (paged)" : "", cmos ? "65C02" : "6502", n,
           failed);
    return failed ? 1 : 0;
}

static uint8_t bank[0x10000];

static int banks()
{
    static const uint8_t program[] = {
        0xEE, 0x10, 0x20, // 0300 INC $2010   read in one bank, written in the other
        0xAD, 0x10, 0x20, // 0303 LDA $2010
        0x48,             // 0306 PHA
        0x20, 0x20, 0x03, // 0307 JSR $0320
        0x8D, 0x00, 0xC0, // 030A STA $C000   switches page $03 to the bank
        0xEA,             // 030D NOP         (the bank's: LDX #$5A)
    };
    memset(memory, 0, sizeof memory);
    memset(bank, 0, sizeof bank);
    memcpy(memory + 0x0300, program, sizeof program);
    memory[0x0320] = 0x60; // RTS
    bank[0x030D] = 0xA2, bank[0x030E] = 0x5A;
    memory[0x2010] = 0x41;

    CPU cpu(memory);
    cpu.setReadOnly(0xC0, 0xCF);
    cpu.memWrite[0x20] = bank + 0x2000;
    cpu.memRead[0x01] = cpu.memWrite[0x01] = bank + 0x0100;
    cpu.ioContext = &cpu;
    cpu.ioWrite = [](void *c, uint16_t, uint8_t, uint64_t) { static_cast<CPU *>(c)->memRead[0x03] = bank + 0x0300; };
    cpu.regs.pc = 0x0300;
    for (int i = 0; i < 7; i++) cpu.step();

    bool ok = memory[0x2010] == 0x41 && bank[0x2010] == 0x42 && cpu.regs.a == 0x41 && // INC, LDA
              bank[0x01FF] == 0x41 && bank[0x01FE] == 0x03 && bank[0x01FD] == 0x09 && // PHA, JSR
              memory[0x01FF] == 0 && cpu.regs.sp == 0x01FE &&                         // RTS
              cpu.regs.x == 0x5A && cpu.regs.pc == 0x030F;                            // the switch
    printf("banks: %s\n", ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc >= 5 && !strcmp(argv[1], "klaus"))
        for (bool banked : {false, true}) {
            int r = klaus(argv[2], !strcmp(argv[3], "65c02"), (uint16_t)strtoul(argv[4], nullptr, 16), banked);
            if (r || banked) return r;
        }
    if (argc >= 3 && !strcmp(argv[1], "cases"))
        for (bool banked : {false, true}) {
            int r = cases(argv[2], banked);
            if (r || banked) return r;
        }
    if (argc >= 2 && !strcmp(argv[1], "banks")) return banks();
    fprintf(stderr, "usage: %s klaus FILE.bin 6502|65c02 TRAP | cases CASES.bin | banks\n", argv[0]);
    return 2;
}
