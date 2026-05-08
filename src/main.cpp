#include "cpu.h"
#include "mmu.h"

#include <cstdio>
#include <cstdint>

// Tiny smoke test: feed the CPU a hand-written program and step it.
// No real cartridge loading yet — that come once MBC done.
//
// Program (placed at 0x0100, the GB entry point):
//     LD A, 0x42       ; 3E 42
//     LD B, A          ; 47
//     XOR A            ; AF   (A=0, set Z flag)
//     JR NZ, +2        ; 20 02   (not taken since Z=1)
//     LD C, 0x99       ; 0E 99
//     HALT             ; 76
int main() {
    MMU mmu;
    CPU cpu(mmu);

    const uint8_t program[] = {
        0x3E, 0x42,
        0x47,
        0xAF,
        0x20, 0x02,
        0x0E, 0x99,
        0x76,
    };
    mmu.load(program, sizeof(program), 0x0100);

    // Run until HALT (or hard cap to prevent runaway loops while debugging).
    int total_cycles = 0;
    for (int i = 0; i < 1'000'000; ++i) {
        const int cycles = cpu.step();
        total_cycles += cycles;
        // Stop once HALT was executed (cpu.step returns 4 forever after).
        // Cheap detector: if PC stops moving at the HALT instruction.
        // For a real loop we'll rely on interrupts to wake.
        if (cycles == 4 && cpu.pc() == 0x0109) break;
    }

    std::printf("Done. PC=0x%04X SP=0x%04X F=0x%02X cycles=%d\n",
                cpu.pc(), cpu.sp(), cpu.f(), total_cycles);
    return 0;
}
