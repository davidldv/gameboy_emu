# Game Boy Emulator (C++)

Emulator for the original Nintendo Game Boy (DMG). Built incrementally.

## CPU

The Game Boy uses a **Sharp LR35902** — an 8-bit CPU close to the Intel 8080,
with some Z80-style features (but no IX/IY registers, no shadow registers).
Clock speed: ~4.194304 MHz. Most instructions are described in "machine cycles"
(1 m-cycle = 4 t-cycles / clock ticks).

### Registers

| 8-bit | Pair (16-bit) | Notes                          |
|-------|---------------|--------------------------------|
| A, F  | AF            | A = accumulator, F = flags     |
| B, C  | BC            |                                |
| D, E  | DE            |                                |
| H, L  | HL            | often used as memory pointer   |

Plus: **SP** (stack pointer), **PC** (program counter).

Flags (in register F, upper nibble only — lower 4 bits always zero):
- Z (bit 7): zero
- N (bit 6): subtraction
- H (bit 5): half-carry (carry from bit 3)
- C (bit 4): carry (carry from bit 7)

## Build

```bash
cmake -S . -B build
cmake --build build
```

## Roadmap

1. CPU core + opcode decoder (current step)
2. MMU / memory map (ROM, VRAM, WRAM, OAM, IO, HRAM, IE)
3. PPU (graphics)
4. Timers + interrupts
5. Joypad input
6. APU (audio)
7. MBC cartridge mappers (MBC1, MBC3, MBC5)
