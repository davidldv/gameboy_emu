#include "cpu.h"
#include "mmu.h"

#include <cstdio>
#include <stdexcept>

// =====================================================================
// Sharp LR35902 implementation.
//
// Strategy: switch-based opcode decoder. ~250 base opcodes + 256 0xCB
// opcodes. Most LR35902 docs index instructions by opcode byte; we keep
// the same layout so cross-referencing tables (Pan Docs / RGBDS / opcode
// matrix at gbdev.io/pandocs/) is straightforward.
//
// Cycle counts use t-cycles (4 per m-cycle). Conditional jumps / calls
// have two costs depending on whether branch taken.
// =====================================================================

CPU::CPU(MMU& mmu) : mmu_(mmu) { reset(); }

void CPU::reset() {
    // Post-boot-ROM register values for DMG (Game Boy classic).
    // Boot ROM normally sets these; we skip emulating boot ROM for now.
    a_ = 0x01; f_ = 0xB0;
    b_ = 0x00; c_ = 0x13;
    d_ = 0x00; e_ = 0xD8;
    h_ = 0x01; l_ = 0x4D;
    sp_ = 0xFFFE;
    pc_ = 0x0100;          // cartridge entry point
    ime_ = false;
    halted_ = false;
}

// --------------------------------------------------------------------
// Fetch / stack
// --------------------------------------------------------------------
uint8_t CPU::fetch8() {
    return mmu_.read8(pc_++);
}

uint16_t CPU::fetch16() {
    const uint16_t v = mmu_.read16(pc_);
    pc_ = static_cast<uint16_t>(pc_ + 2);
    return v;
}

void CPU::push16(uint16_t v) {
    // Stack grow downward. Push high byte first so low byte ends up at lower addr.
    sp_ = static_cast<uint16_t>(sp_ - 2);
    mmu_.write16(sp_, v);
}

uint16_t CPU::pop16() {
    const uint16_t v = mmu_.read16(sp_);
    sp_ = static_cast<uint16_t>(sp_ + 2);
    return v;
}

// --------------------------------------------------------------------
// ALU. All set flags as a side effect.
// Half-carry rule (8-bit add):  ((a & 0xF) + (b & 0xF)) > 0xF
// Half-carry rule (8-bit sub):  (a & 0xF)  < (b & 0xF)
// --------------------------------------------------------------------
uint8_t CPU::alu_inc8(uint8_t v) {
    const uint8_t r = static_cast<uint8_t>(v + 1);
    set_flag(FLAG_Z, r == 0);
    set_flag(FLAG_N, false);
    set_flag(FLAG_H, (v & 0x0F) + 1 > 0x0F);
    // C unchanged
    return r;
}

uint8_t CPU::alu_dec8(uint8_t v) {
    const uint8_t r = static_cast<uint8_t>(v - 1);
    set_flag(FLAG_Z, r == 0);
    set_flag(FLAG_N, true);
    set_flag(FLAG_H, (v & 0x0F) == 0);
    return r;
}

void CPU::alu_add(uint8_t v) {
    const uint16_t res = a_ + v;
    set_flag(FLAG_H, ((a_ & 0xF) + (v & 0xF)) > 0xF);
    set_flag(FLAG_C, res > 0xFF);
    set_flag(FLAG_N, false);
    a_ = static_cast<uint8_t>(res);
    set_flag(FLAG_Z, a_ == 0);
}

void CPU::alu_adc(uint8_t v) {
    const uint8_t  c   = flag(FLAG_C) ? 1 : 0;
    const uint16_t res = a_ + v + c;
    set_flag(FLAG_H, ((a_ & 0xF) + (v & 0xF) + c) > 0xF);
    set_flag(FLAG_C, res > 0xFF);
    set_flag(FLAG_N, false);
    a_ = static_cast<uint8_t>(res);
    set_flag(FLAG_Z, a_ == 0);
}

void CPU::alu_sub(uint8_t v) {
    set_flag(FLAG_H, (a_ & 0xF) < (v & 0xF));
    set_flag(FLAG_C, a_ < v);
    set_flag(FLAG_N, true);
    a_ = static_cast<uint8_t>(a_ - v);
    set_flag(FLAG_Z, a_ == 0);
}

void CPU::alu_sbc(uint8_t v) {
    const uint8_t c = flag(FLAG_C) ? 1 : 0;
    const int     r = a_ - v - c;
    set_flag(FLAG_H, ((a_ & 0xF) - (v & 0xF) - c) < 0);
    set_flag(FLAG_C, r < 0);
    set_flag(FLAG_N, true);
    a_ = static_cast<uint8_t>(r);
    set_flag(FLAG_Z, a_ == 0);
}

void CPU::alu_and(uint8_t v) {
    a_ &= v;
    set_flag(FLAG_Z, a_ == 0);
    set_flag(FLAG_N, false);
    set_flag(FLAG_H, true);   // AND always sets H on LR35902
    set_flag(FLAG_C, false);
}

void CPU::alu_or(uint8_t v) {
    a_ |= v;
    set_flag(FLAG_Z, a_ == 0);
    set_flag(FLAG_N, false);
    set_flag(FLAG_H, false);
    set_flag(FLAG_C, false);
}

void CPU::alu_xor(uint8_t v) {
    a_ ^= v;
    set_flag(FLAG_Z, a_ == 0);
    set_flag(FLAG_N, false);
    set_flag(FLAG_H, false);
    set_flag(FLAG_C, false);
}

void CPU::alu_cp(uint8_t v) {
    // Like SUB but throw away the result; only flags change.
    set_flag(FLAG_Z, a_ == v);
    set_flag(FLAG_N, true);
    set_flag(FLAG_H, (a_ & 0xF) < (v & 0xF));
    set_flag(FLAG_C, a_ < v);
}

// --------------------------------------------------------------------
// step(): fetch one opcode, dispatch, return t-cycles consumed.
// --------------------------------------------------------------------
int CPU::step() {
    if (halted_) {
        // HALT pauses CPU until interrupt. Interrupts not implemented yet,
        // so return idle cycles. TODO: wake on pending interrupt.
        return 4;
    }
    const uint8_t opcode = fetch8();
    return execute(opcode);
}

// --------------------------------------------------------------------
// Main opcode decoder.
// Only a representative subset is implemented; rest throws so we can
// see exactly which opcode a ROM hit and add it incrementally.
// Full LR35902 opcode matrix has 245 valid base opcodes + 256 CB-prefixed.
// --------------------------------------------------------------------
int CPU::execute(uint8_t opcode) {
    switch (opcode) {
        // -------- 0x00..0x0F --------------------------------------------
        case 0x00: // NOP
            return 4;

        case 0x01: // LD BC, d16
            set_bc(fetch16());
            return 12;

        case 0x02: // LD (BC), A
            mmu_.write8(bc(), a_);
            return 8;

        case 0x03: // INC BC  (16-bit inc does NOT touch flags)
            set_bc(static_cast<uint16_t>(bc() + 1));
            return 8;

        case 0x04: b_ = alu_inc8(b_); return 4;       // INC B
        case 0x05: b_ = alu_dec8(b_); return 4;       // DEC B
        case 0x06: b_ = fetch8();    return 8;        // LD B, d8

        case 0x0B: // DEC BC
            set_bc(static_cast<uint16_t>(bc() - 1));
            return 8;

        case 0x0C: c_ = alu_inc8(c_); return 4;       // INC C
        case 0x0D: c_ = alu_dec8(c_); return 4;       // DEC C
        case 0x0E: c_ = fetch8();    return 8;        // LD C, d8

        // -------- 0x10..0x1F --------------------------------------------
        case 0x11: set_de(fetch16()); return 12;      // LD DE, d16
        case 0x13: set_de(static_cast<uint16_t>(de() + 1)); return 8; // INC DE
        case 0x14: d_ = alu_inc8(d_); return 4;
        case 0x15: d_ = alu_dec8(d_); return 4;
        case 0x16: d_ = fetch8();    return 8;
        case 0x1A: a_ = mmu_.read8(de()); return 8;   // LD A, (DE)
        case 0x1C: e_ = alu_inc8(e_); return 4;
        case 0x1D: e_ = alu_dec8(e_); return 4;
        case 0x1E: e_ = fetch8();    return 8;

        // -------- 0x20..0x2F --------------------------------------------
        case 0x20: { // JR NZ, r8  (relative jump if Z flag clear)
            const int8_t off = static_cast<int8_t>(fetch8());
            if (!flag(FLAG_Z)) { pc_ = static_cast<uint16_t>(pc_ + off); return 12; }
            return 8;
        }
        case 0x21: set_hl(fetch16()); return 12;      // LD HL, d16
        case 0x22: // LD (HL+), A  -- store A then increment HL
            mmu_.write8(hl(), a_);
            set_hl(static_cast<uint16_t>(hl() + 1));
            return 8;
        case 0x23: set_hl(static_cast<uint16_t>(hl() + 1)); return 8; // INC HL
        case 0x24: h_ = alu_inc8(h_); return 4;
        case 0x25: h_ = alu_dec8(h_); return 4;
        case 0x26: h_ = fetch8();    return 8;
        case 0x28: { // JR Z, r8
            const int8_t off = static_cast<int8_t>(fetch8());
            if (flag(FLAG_Z)) { pc_ = static_cast<uint16_t>(pc_ + off); return 12; }
            return 8;
        }
        case 0x2A: // LD A, (HL+)
            a_ = mmu_.read8(hl());
            set_hl(static_cast<uint16_t>(hl() + 1));
            return 8;

        // -------- 0x30..0x3F --------------------------------------------
        case 0x31: sp_ = fetch16(); return 12;        // LD SP, d16
        case 0x32: // LD (HL-), A
            mmu_.write8(hl(), a_);
            set_hl(static_cast<uint16_t>(hl() - 1));
            return 8;
        case 0x3C: a_ = alu_inc8(a_); return 4;       // INC A
        case 0x3D: a_ = alu_dec8(a_); return 4;       // DEC A
        case 0x3E: a_ = fetch8();    return 8;        // LD A, d8

        // -------- 0x40..0x7F : LD r, r' / LD r,(HL) / LD (HL),r --------
        // Pattern: 01 xxx yyy = LD r[xxx], r[yyy]   (xxx/yyy: B C D E H L (HL) A)
        // 0x76 is HALT, not LD.
        case 0x76: halted_ = true; return 4;          // HALT

        // Subset (most common). Add more as needed; pattern is mechanical.
        case 0x47: b_ = a_; return 4;                 // LD B, A
        case 0x4F: c_ = a_; return 4;                 // LD C, A
        case 0x57: d_ = a_; return 4;                 // LD D, A
        case 0x5F: e_ = a_; return 4;                 // LD E, A
        case 0x67: h_ = a_; return 4;                 // LD H, A
        case 0x6F: l_ = a_; return 4;                 // LD L, A
        case 0x77: mmu_.write8(hl(), a_); return 8;   // LD (HL), A
        case 0x78: a_ = b_; return 4;                 // LD A, B
        case 0x79: a_ = c_; return 4;                 // LD A, C
        case 0x7A: a_ = d_; return 4;
        case 0x7B: a_ = e_; return 4;
        case 0x7C: a_ = h_; return 4;
        case 0x7D: a_ = l_; return 4;
        case 0x7E: a_ = mmu_.read8(hl()); return 8;   // LD A, (HL)
        case 0x7F: /* LD A, A */ return 4;

        // -------- 0x80..0xBF : ALU A, r --------------------------------
        case 0x80: alu_add(b_); return 4;
        case 0x81: alu_add(c_); return 4;
        case 0x87: alu_add(a_); return 4;
        case 0x90: alu_sub(b_); return 4;
        case 0xA7: alu_and(a_); return 4;
        case 0xAF: alu_xor(a_); return 4;             // common: A=0
        case 0xB7: alu_or (a_); return 4;
        case 0xBF: alu_cp (a_); return 4;

        // -------- 0xC0..0xFF : control flow / immediate ALU ------------
        case 0xC1: set_bc(pop16()); return 12;        // POP BC
        case 0xC3: pc_ = fetch16(); return 16;        // JP a16
        case 0xC5: push16(bc()); return 16;           // PUSH BC
        case 0xC6: alu_add(fetch8()); return 8;       // ADD A, d8
        case 0xC9: pc_ = pop16(); return 16;          // RET
        case 0xCB: return execute_cb();               // CB-prefixed instruction
        case 0xCD: {                                  // CALL a16
            const uint16_t target = fetch16();
            push16(pc_);
            pc_ = target;
            return 24;
        }
        case 0xD1: set_de(pop16()); return 12;
        case 0xD5: push16(de()); return 16;
        case 0xE0: { // LDH (a8), A   -- write A to 0xFF00 + a8
            const uint8_t off = fetch8();
            mmu_.write8(static_cast<uint16_t>(0xFF00 + off), a_);
            return 12;
        }
        case 0xE1: set_hl(pop16()); return 12;
        case 0xE5: push16(hl()); return 16;
        case 0xEA: mmu_.write8(fetch16(), a_); return 16;  // LD (a16), A
        case 0xEE: alu_xor(fetch8()); return 8;            // XOR d8
        case 0xF0: { // LDH A, (a8)
            const uint8_t off = fetch8();
            a_ = mmu_.read8(static_cast<uint16_t>(0xFF00 + off));
            return 12;
        }
        case 0xF1: set_af(pop16()); return 12;
        case 0xF3: ime_ = false; return 4;                  // DI
        case 0xF5: push16(af()); return 16;
        case 0xFA: a_ = mmu_.read8(fetch16()); return 16;   // LD A, (a16)
        case 0xFB: ime_ = true; return 4;                   // EI (real CPU delay 1 instr; ignore for now)
        case 0xFE: alu_cp(fetch8()); return 8;              // CP d8

        default: {
            // Throw on unimplemented opcode so we know what to add next.
            char buf[64];
            std::snprintf(buf, sizeof(buf),
                          "Unimplemented opcode 0x%02X at PC=0x%04X",
                          opcode, static_cast<uint16_t>(pc_ - 1));
            throw std::runtime_error(buf);
        }
    }
}

// --------------------------------------------------------------------
// 0xCB-prefixed opcodes: bit ops (BIT/RES/SET), rotates, shifts, swap.
// 256 entries, very regular structure. Stub for now.
// --------------------------------------------------------------------
int CPU::execute_cb() {
    const uint8_t op = fetch8();
    char buf[64];
    std::snprintf(buf, sizeof(buf),
                  "Unimplemented CB opcode 0x%02X at PC=0x%04X",
                  op, static_cast<uint16_t>(pc_ - 1));
    throw std::runtime_error(buf);
}
