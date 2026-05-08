#pragma once

#include <cstdint>

class MMU;

// Sharp LR35902 (Game Boy CPU).
//
// 8 general-purpose 8-bit registers (A,F,B,C,D,E,H,L) that pair into
// 4 16-bit registers (AF,BC,DE,HL). Plus SP and PC.
//
// Flags live in upper nibble of F. Lower nibble of F is always 0.
class CPU {
public:
    // Flag bit positions inside register F.
    static constexpr uint8_t FLAG_Z = 1 << 7; // Zero
    static constexpr uint8_t FLAG_N = 1 << 6; // Subtract
    static constexpr uint8_t FLAG_H = 1 << 5; // Half-carry
    static constexpr uint8_t FLAG_C = 1 << 4; // Carry

    explicit CPU(MMU& mmu);

    // Reset to power-on state of DMG (post-boot-ROM values).
    void reset();

    // Execute one instruction. Return number of t-cycles consumed
    // (1 m-cycle = 4 t-cycles). PPU/timers will advance by this amount.
    int step();

    // ---- Register access (paired views) -------------------------------
    // Implemented as inline so calls disappear after optimization.
    uint16_t af() const { return uint16_t(a_) << 8 | f_; }
    uint16_t bc() const { return uint16_t(b_) << 8 | c_; }
    uint16_t de() const { return uint16_t(d_) << 8 | e_; }
    uint16_t hl() const { return uint16_t(h_) << 8 | l_; }

    void set_af(uint16_t v) { a_ = v >> 8; f_ = v & 0xF0; } // F low nibble = 0
    void set_bc(uint16_t v) { b_ = v >> 8; c_ = v & 0xFF; }
    void set_de(uint16_t v) { d_ = v >> 8; e_ = v & 0xFF; }
    void set_hl(uint16_t v) { h_ = v >> 8; l_ = v & 0xFF; }

    // Public-ish accessors (handy for tests / debugger).
    uint16_t pc() const { return pc_; }
    uint16_t sp() const { return sp_; }
    uint8_t  f()  const { return f_; }

private:
    // ---- Flag helpers -------------------------------------------------
    bool flag(uint8_t mask) const { return (f_ & mask) != 0; }
    void set_flag(uint8_t mask, bool on) {
        f_ = on ? (f_ | mask) : (f_ & ~mask);
        f_ &= 0xF0; // keep low nibble zero
    }

    // ---- Fetch helpers (advance PC, return byte/word) -----------------
    uint8_t  fetch8();
    uint16_t fetch16();

    // ---- Stack helpers ------------------------------------------------
    void push16(uint16_t v);
    uint16_t pop16();

    // ---- Instruction dispatch ----------------------------------------
    // Decode + execute one opcode. Return t-cycles.
    int execute(uint8_t opcode);
    // 0xCB-prefixed opcodes (bit ops, rotates, shifts).
    int execute_cb();

    // ---- ALU primitives (set flags as side effect) -------------------
    uint8_t  alu_inc8(uint8_t v);
    uint8_t  alu_dec8(uint8_t v);
    void     alu_add(uint8_t v);          // A = A + v
    void     alu_adc(uint8_t v);          // A = A + v + carry
    void     alu_sub(uint8_t v);          // A = A - v
    void     alu_sbc(uint8_t v);          // A = A - v - carry
    void     alu_and(uint8_t v);          // A = A & v
    void     alu_or (uint8_t v);          // A = A | v
    void     alu_xor(uint8_t v);          // A = A ^ v
    void     alu_cp (uint8_t v);          // compare (sub but discard result)

    // ---- State --------------------------------------------------------
    uint8_t a_{}, f_{};
    uint8_t b_{}, c_{};
    uint8_t d_{}, e_{};
    uint8_t h_{}, l_{};
    uint16_t sp_{};
    uint16_t pc_{};

    bool ime_{false};   // Interrupt Master Enable
    bool halted_{false};

    MMU& mmu_;
};
