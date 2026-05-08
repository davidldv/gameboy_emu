#pragma once

#include <array>
#include <cstdint>

// MMU = Memory Management Unit.
// CPU never touch RAM/ROM direct. Always go through MMU.
// MMU map 16-bit address (0x0000-0xFFFF) to right region:
//   0x0000-0x3FFF  ROM bank 0
//   0x4000-0x7FFF  ROM bank N (switchable)
//   0x8000-0x9FFF  VRAM
//   0xA000-0xBFFF  External RAM (cartridge)
//   0xC000-0xDFFF  WRAM
//   0xE000-0xFDFF  Echo of WRAM (mirror)
//   0xFE00-0xFE9F  OAM (sprite table)
//   0xFEA0-0xFEFF  Unused
//   0xFF00-0xFF7F  IO registers
//   0xFF80-0xFFFE  HRAM (high RAM, fast)
//   0xFFFF         IE (interrupt enable)
//
// Stub for now: flat 64 KiB array. Real impl will dispatch by region.
class MMU {
public:
    MMU();

    uint8_t  read8 (uint16_t addr) const;
    uint16_t read16(uint16_t addr) const;   // little-endian: low byte first
    void     write8 (uint16_t addr, uint8_t  value);
    void     write16(uint16_t addr, uint16_t value);

    // Load raw bytes into memory (e.g. cartridge ROM or test program).
    void load(const uint8_t* data, size_t size, uint16_t at = 0x0000);

private:
    std::array<uint8_t, 0x10000> memory_{}; // 64 KiB flat
};
