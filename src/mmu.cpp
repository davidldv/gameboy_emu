#include "mmu.h"

#include <algorithm>
#include <cstring>

MMU::MMU() = default;

uint8_t MMU::read8(uint16_t addr) const {
    // TODO: dispatch by region (ROM banks, VRAM, IO regs, etc.).
    return memory_[addr];
}

uint16_t MMU::read16(uint16_t addr) const {
    // GB CPU is little-endian: low byte at addr, high byte at addr+1.
    const uint8_t lo = read8(addr);
    const uint8_t hi = read8(static_cast<uint16_t>(addr + 1));
    return static_cast<uint16_t>(hi << 8) | lo;
}

void MMU::write8(uint16_t addr, uint8_t value) {
    // TODO: writes to 0x0000-0x7FFF should go to MBC (bank switching),
    // not RAM. Stub allow it for now to simplify early CPU testing.
    memory_[addr] = value;
}

void MMU::write16(uint16_t addr, uint16_t value) {
    write8(addr,                                 static_cast<uint8_t>(value & 0xFF));
    write8(static_cast<uint16_t>(addr + 1),      static_cast<uint8_t>(value >> 8));
}

void MMU::load(const uint8_t* data, size_t size, uint16_t at) {
    const size_t n = std::min<size_t>(size, memory_.size() - at);
    std::memcpy(memory_.data() + at, data, n);
}
