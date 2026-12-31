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
#include "MOS6502.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace mos6502;

static uint8_t memory[0x10000];

static int klaus(const char *path, bool cmos, uint16_t expected)
{
    FILE *f = fopen(path, "rb");
    if (!f || fread(memory, 1, 0x10000, f) != 0x10000) {
        perror(path);
        return 2;
    }
    fclose(f);
    CPU cpu(memory, cmos ? Variant::CMOS65C02 : Variant::NMOS6502);
    cpu.regs.pc = 0x0400;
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
    printf("%s: trap at $%04X after %llu instructions, %llu cycles\n", path, cpu.regs.pc,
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

static int cases(const char *path)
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
        uint32_t cyc = cpu.run(1);

        std::vector<uint8_t> expected(start);
        memcpy(expected.data() + pc, code, 3);
        for (auto &ch : changed) expected[ch.first] = ch.second;
        bool ok = cpu.regs.pc == opc && cpu.regs.a == oa && cpu.regs.x == ox && cpu.regs.y == oy &&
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
    printf("%s: %s, %ld cases, %ld differ from AppleWin\n", path, cmos ? "65C02" : "6502", n, failed);
    return failed ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argc >= 5 && !strcmp(argv[1], "klaus"))
        return klaus(argv[2], !strcmp(argv[3], "65c02"), (uint16_t)strtoul(argv[4], nullptr, 16));
    if (argc >= 3 && !strcmp(argv[1], "cases")) return cases(argv[2]);
    fprintf(stderr, "usage: %s klaus FILE.bin 6502|65c02 TRAP | cases CASES.bin\n", argv[0]);
    return 2;
}
