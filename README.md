# MOS6502

An emulator of the NMOS 6502 and the 65C02 for the ESP32 and other
microcontrollers with room for 64K of memory. Plain C++, no dependencies.

* All 256 opcodes, the 6502's undocumented ones included, with their cycles
* The instructions are [AppleWin](https://github.com/AppleWin/AppleWin)'s,
  adapted by a script, and checked against it
* 64K of memory the host owns, flat or banked page by page, read-only pages
  (ROM), callbacks for I/O
* IRQ, NMI, reset

## Install

PlatformIO, in `platformio.ini`:

```ini
lib_deps =
  mdaskalov/MOS6502@^0.2.0
```

## Use

```cpp
#include <MOS6502.h>

static uint8_t memory[0x10000];
static mos6502::CPU cpu(memory); // or cpu(memory, mos6502::Variant::CMOS65C02)

uint8_t ioRead(void *context, uint16_t address, uint64_t cycles) { return 0; }
void ioWrite(void *context, uint16_t address, uint8_t value, uint64_t cycles) {}

void setup() {
    // load the ROM into memory, then:
    cpu.setReadOnly(0xC0, 0xFF); // pages $C000-$FFFF
    cpu.ioRead = ioRead;
    cpu.ioWrite = ioWrite;
    cpu.reset();                 // PC from $FFFC
}

void loop() {
    cpu.run(1000); // whole instructions, at least 1000 cycles
}
```

[examples/hello](examples/hello/hello.ino) is a complete sketch.

| | |
|---|---|
| `run(cycles)` | runs whole instructions until at least `cycles` have passed; returns the cycles run |
| `step()` | runs one instruction; returns its cycles |
| `reset()`, `irq()`, `nmi()` | call them between `run()`s; `irq()` returns false if I is set |
| `setReadOnly(first, last, readOnly)` | makes pages ROM, or writable again |
| `regs`, `cycles` | the registers and the cycles run so far; `regs.sp` is $0100-$01FF |
| `regs.bJammed` | set by the 6502's JAM opcodes, until `reset()` |

### Memory and I/O

The I/O area is $C000-$CFFF, as in the Apple II, and fixed:

* Reads there go to `ioRead` if it is set. All other reads come from memory.
* A write goes to the page's memory if the page is writable. If it is
  read-only, a write in $C000-$CFFF goes to `ioWrite`, and any other is
  dropped. **All pages start writable, so make the I/O pages read-only to get
  `ioWrite` calls.**
* Opcodes in $C000-$CFFF are fetched through `ioRead`, their operands from
  memory.

To bank memory, point its pages elsewhere: a switch changes pointers, and
nothing is copied.

* `memRead[page]` points to the 256 bytes a page is read from, ROM in flash
  too. Never `nullptr`.
* `memWrite[page]` points to the 256 bytes its writes go to (`nullptr`:
  read-only). They needn't be those it is read from.
* Change them between `run()`s, or in `ioRead` and `ioWrite` as a program
  throws a switch: the next instruction sees it.
* `setReadOnly(first, last, false)` points the writes back to the memory the
  CPU was constructed with.

### Differences from AppleWin

* 16-bit reads are two byte reads (the ESP32 faults on unaligned ones) and
  wrap from $FFFF to $0000.
* The 65C02 is the NCR one: the Rockwell/WDC opcodes (BBR, BBS, RMB, SMB) are
  NOPs.
* Without AppleWin's banked memory path, Z80, interrupt polling, video and
  debugger hooks.

## Tools

`src/mos6502_*.inl` are generated, from AppleWin 1.33.0.0. Change the script, not
the files.

| | |
|---|---|
| `Data/gen_mos6502.py APPLEWIN` | generates them from an AppleWin checkout (Python 3) |
| `Data/mos6502_check.sh [N]` | runs [Klaus Dormann's tests](https://github.com/Klaus2m5/6502_65C02_functional_tests), then N random instructions per opcode (default 1000) against AppleWin's own code, both in flat and paged memory, on macOS or Linux; the paths it needs are described inside |

## License

GPL v2 or later, as AppleWin: see [LICENSE](LICENSE).

    AppleWin : An Apple //e emulator for Windows
    Copyright (C) 1994-1996, Michael O'Brien
    Copyright (C) 1999-2001, Oliver Schmidt
    Copyright (C) 2002-2005, Tom Charlesworth
    Copyright (C) 2006-2011, Tom Charlesworth, Michael Pohoreski
