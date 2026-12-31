// Runs a small 6502 program that prints a text through an output port at
// $C000, here the serial port.
#include <Arduino.h>
#include <MOS6502.h>

static uint8_t memory[0x10000];
static mos6502::CPU cpu(memory);

static const uint8_t program[] = {
    0xA2, 0x00,       // 0300       LDX #$00
    0xBD, 0x10, 0x03, // 0302 loop  LDA $0310,X
    0xF0, 0x06,       // 0305       BEQ done
    0x8D, 0x00, 0xC0, // 0307       STA $C000
    0xE8,             // 030A       INX
    0xD0, 0xF5,       // 030B       BNE loop
    0x4C, 0x0D, 0x03, // 030D done  JMP done
};
static const char text[] = "Hello from the 6502!\r\n"; // 0310

static void ioWrite(void *, uint16_t address, uint8_t value, uint64_t)
{
    if (address == 0xC000)
        Serial.write(value);
}

void setup()
{
    Serial.begin(115200);
    delay(1000);

    memcpy(memory + 0x0300, program, sizeof program);
    memcpy(memory + 0x0310, text, sizeof text);
    memory[0xFFFC] = 0x00; // the reset vector: $0300
    memory[0xFFFD] = 0x03;

    cpu.setReadOnly(0xC0, 0xCF); // so that writes there reach ioWrite
    cpu.ioWrite = ioWrite;
    cpu.reset();
    cpu.run(1000);
}

void loop()
{
}
