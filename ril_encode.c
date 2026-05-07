/*
 * Copyright (c) 2026, danko1122q
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include "ril_asm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * x86-64 Encoding helpers
 * -----------------------
 * REX: 0100 W R X B
 *   W=1  64-bit operand   R=reg ext   B=rm ext
 * ModRM: mod(2) reg(3) rm(3)
 *   mod=11 register   mod=00 [rm]   mod=10 [rm+disp32]
 *
 * Width encoding summary:
 *   64-bit: REX.W=1  (REX prefix always present)
 *   32-bit: REX.W=0  (REX only if reg/rm >= 8)
 *    8-bit: REX.W=0  (REX if reg/rm >= 4, to access SIL/DIL/SPL/BPL)
 *           uses byte opcode variant (op8 = op64 - 1)
 */

static inline uint8_t rex_byte(int W, uint8_t reg, uint8_t rm) {
    return (uint8_t)(0x40
        | (W               ? 0x08 : 0)
        | (((reg >> 3) & 1) << 2)
        | ((rm  >> 3) & 1));
}

static inline uint8_t modrm_rr(uint8_t r, uint8_t rm) {
    return (uint8_t)(0xC0 | ((r & 7) << 3) | (rm & 7));
}
static inline uint8_t modrm_mem0(uint8_t r, uint8_t rm) {
    return (uint8_t)(0x00 | ((r & 7) << 3) | (rm & 7));
}
static inline uint8_t modrm_mem10(uint8_t r, uint8_t rm) {
    return (uint8_t)(0x80 | ((r & 7) << 3) | (rm & 7));
}

/* ------------------------------------------------------------------ */
/* Width-aware register-register emit                                   */
/* op64: opcode for 16/32/64-bit (e.g. 0x89 for MOV)                  */
/* op8:  opcode for 8-bit        (e.g. 0x88 for MOV byte)             */
/* ------------------------------------------------------------------ */
static void emit_rr_w(CodeBuf *b, uint8_t op64, uint8_t op8,
                      uint8_t dst, uint8_t src, int width) {
    if (width == 64) {
        uint8_t rx = rex_byte(1, src, dst);
        if (rx != 0x40) codebuf_emit(b, rx);
        codebuf_emit(b, op64);
        codebuf_emit(b, modrm_rr(src, dst));
    } else if (width == 32) {
        uint8_t rx = rex_byte(0, src, dst);
        if (rx != 0x40) codebuf_emit(b, rx);
        codebuf_emit(b, op64);
        codebuf_emit(b, modrm_rr(src, dst));
    } else { /* 8-bit */
        /* Need REX if reg >= 4 to access SIL/DIL/SPL/BPL */
        uint8_t rx = rex_byte(0, src, dst);
        if (rx != 0x40 || src >= 4 || dst >= 4) codebuf_emit(b, rx);
        codebuf_emit(b, op8);
        codebuf_emit(b, modrm_rr(src, dst));
    }
}

/* Width-aware reg + imm */
static void emit_ri_w(CodeBuf *b, uint8_t ext,
                      uint8_t dst, int64_t imm, int width) {
    if (width == 64) {
        uint8_t rx = rex_byte(1, 0, dst);
        if (rx != 0x40) codebuf_emit(b, rx);
        codebuf_emit(b, 0x81);
        codebuf_emit(b, (uint8_t)(0xC0 | (ext << 3) | (dst & 7)));
        codebuf_emit32(b, (uint32_t)(int32_t)imm);
    } else if (width == 32) {
        uint8_t rx = rex_byte(0, 0, dst);
        if (rx != 0x40) codebuf_emit(b, rx);
        codebuf_emit(b, 0x81);
        codebuf_emit(b, (uint8_t)(0xC0 | (ext << 3) | (dst & 7)));
        codebuf_emit32(b, (uint32_t)(int32_t)imm);
    } else { /* 8-bit */
        uint8_t rx = rex_byte(0, 0, dst);
        if (rx != 0x40 || dst >= 4) codebuf_emit(b, rx);
        codebuf_emit(b, 0x80);
        codebuf_emit(b, (uint8_t)(0xC0 | (ext << 3) | (dst & 7)));
        codebuf_emit(b, (uint8_t)(imm & 0xFF));
    }
}

/* Width-aware unary (INC/DEC/NEG/NOT/MUL/DIV/IDIV) */
static void emit_unary_w(CodeBuf *b, uint8_t op64, uint8_t op8,
                         uint8_t ext, uint8_t reg, int width) {
    if (width == 64) {
        uint8_t rx = rex_byte(1, 0, reg);
        if (rx != 0x40) codebuf_emit(b, rx);
        codebuf_emit(b, op64);
    } else if (width == 32) {
        uint8_t rx = rex_byte(0, 0, reg);
        if (rx != 0x40) codebuf_emit(b, rx);
        codebuf_emit(b, op64);
    } else { /* 8-bit */
        uint8_t rx = rex_byte(0, 0, reg);
        if (rx != 0x40 || reg >= 4) codebuf_emit(b, rx);
        codebuf_emit(b, op8);
    }
    codebuf_emit(b, (uint8_t)(0xC0 | (ext << 3) | (reg & 7)));
}

/* 64-bit only 2-byte opcode reg-reg  — reg field = DESTINATION (OP r64, r/m64) */
static void emit_rr2(CodeBuf *b, uint8_t op1, uint8_t op2,
                     uint8_t dst, uint8_t src) {
    uint8_t rx = rex_byte(1, dst, src);   /* R=dst, B=src */
    if (rx != 0x40) codebuf_emit(b, rx);
    codebuf_emit(b, op1);
    codebuf_emit(b, op2);
    codebuf_emit(b, modrm_rr(dst, src));  /* reg=dst, rm=src */
}

/* 2-byte opcode, no REX.W  — reg field = DESTINATION (e.g. MOVZX r32, r/m8) */
static void emit_rr2_nw(CodeBuf *b, uint8_t op1, uint8_t op2,
                        uint8_t dst, uint8_t src) {
    uint8_t rx = rex_byte(0, dst, src);   /* R=dst, B=src */
    if (rx != 0x40 || src >= 4) codebuf_emit(b, rx);
    codebuf_emit(b, op1);
    codebuf_emit(b, op2);
    codebuf_emit(b, modrm_rr(dst, src));  /* reg=dst, rm=src */
}

/* Memory with displacement: REX.W + op + ModRM(mod=10) + [SIB] + disp32 */
static void emit_mem_disp(CodeBuf *b, uint8_t opcode,
                          uint8_t reg_field, uint8_t base, int32_t disp) {
    uint8_t rx = rex_byte(1, reg_field, base);
    if (rx != 0x40) codebuf_emit(b, rx);
    codebuf_emit(b, opcode);
    codebuf_emit(b, modrm_mem10(reg_field, base));
    if ((base & 7) == 4) codebuf_emit(b, 0x24);   /* SIB for RSP/R12 */
    codebuf_emit32(b, (uint32_t)disp);
}

/* Memory no displacement: REX.W + op + ModRM(mod=00) + [SIB/disp] */
static void emit_mem0(CodeBuf *b, uint8_t opcode,
                      uint8_t reg_field, uint8_t base) {
    uint8_t rx = rex_byte(1, reg_field, base);
    if (rx != 0x40) codebuf_emit(b, rx);
    codebuf_emit(b, opcode);
    if ((base & 7) == 4) {
        codebuf_emit(b, modrm_mem0(reg_field, 4));
        codebuf_emit(b, 0x24);
    } else if ((base & 7) == 5) {
        /* RBP/R13: mod=00 would be [RIP+disp32]; use mod=01 disp8=0 */
        codebuf_emit(b, (uint8_t)(0x40 | ((reg_field & 7) << 3) | (base & 7)));
        codebuf_emit(b, 0x00);
    } else {
        codebuf_emit(b, modrm_mem0(reg_field, base));
    }
}

/* SETCC: 0F <op2> + ModRM byte register, no REX.W */
static void emit_setcc(CodeBuf *b, uint8_t op2, uint8_t reg) {
    if      (reg >= 8) codebuf_emit(b, 0x41);  /* REX.B */
    else if (reg >= 4) codebuf_emit(b, 0x40);  /* REX (enables byte regs 4-7) */
    codebuf_emit(b, 0x0F);
    codebuf_emit(b, op2);
    codebuf_emit(b, (uint8_t)(0xC0 | (reg & 7)));
}

/* Shifts/rotates: REX.W + C1 /ext + imm8 */
static void emit_shift(CodeBuf *b, uint8_t ext, uint8_t reg,
                       uint8_t count, int width) {
    if (width == 64) {
        uint8_t rx = rex_byte(1, 0, reg);
        if (rx != 0x40) codebuf_emit(b, rx);
        codebuf_emit(b, 0xC1);
    } else if (width == 32) {
        uint8_t rx = rex_byte(0, 0, reg);
        if (rx != 0x40) codebuf_emit(b, rx);
        codebuf_emit(b, 0xC1);
    } else { /* 8-bit uses D0/D2 for 1/cl, C0 for imm8 */
        uint8_t rx = rex_byte(0, 0, reg);
        if (rx != 0x40 || reg >= 4) codebuf_emit(b, rx);
        codebuf_emit(b, 0xC0);
    }
    codebuf_emit(b, (uint8_t)(0xC0 | (ext << 3) | (reg & 7)));
    codebuf_emit(b, (uint8_t)(count & 0x3F));
}

/* add fixup record */
static void add_fixup(AsmCtx *ctx, size_t patch_off, size_t insn_end,
                      const char *label, int size) {
    if (ctx->fixup_count >= ctx->fixup_cap) {
        ctx->fixup_cap = ctx->fixup_cap ? ctx->fixup_cap * 2 : 64;
        ctx->fixups = realloc(ctx->fixups,
                              sizeof(Fixup) * (size_t)ctx->fixup_cap);
    }
    Fixup *fx       = &ctx->fixups[ctx->fixup_count++];
    fx->patch_offset = patch_off;
    fx->insn_end     = insn_end;
    fx->size         = size;
    snprintf(fx->label, sizeof(fx->label), "%s", label);
}

/* ------------------------------------------------------------------ */
/* Encode one instruction                                               */
/* ------------------------------------------------------------------ */
int encode_insn(AsmCtx *ctx, Insn *ins) {
    CodeBuf *b    = &ctx->code;
    uint8_t  D    = ins->dst.reg;
    uint8_t  S    = ins->src.reg;
    int      dw   = ins->dst.width ? ins->dst.width : 64;
    int      sw   = ins->src.width ? ins->src.width : 64;
    int64_t  imm  = ins->src.imm;
    int32_t  i32  = (int32_t)imm;

    switch (ins->op) {

    case OP_NOP:
        codebuf_emit(b, 0x90);
        break;

    /* ---- MOV ---- */
    case OP_MOV_REG_IMM:
        if (dw == 64) {
            codebuf_emit(b, rex_byte(1, 0, D));
            codebuf_emit(b, (uint8_t)(0xB8 | (D & 7)));
            codebuf_emit64(b, (uint64_t)ins->src.imm);
        } else if (dw == 32) {
            uint8_t rx = rex_byte(0, 0, D);
            if (rx != 0x40) codebuf_emit(b, rx);
            codebuf_emit(b, (uint8_t)(0xB8 | (D & 7)));
            codebuf_emit32(b, (uint32_t)(int32_t)ins->src.imm);
        } else { /* 8-bit */
            uint8_t rx = rex_byte(0, 0, D);
            if (rx != 0x40 || D >= 4) codebuf_emit(b, rx);
            codebuf_emit(b, (uint8_t)(0xB0 | (D & 7)));
            codebuf_emit(b, (uint8_t)(ins->src.imm & 0xFF));
        }
        break;

    case OP_MOV_REG_REG:
        emit_rr_w(b, 0x89, 0x88, D, S, dw);
        break;

    case OP_MOV_MEM_REG:     emit_mem0(b, (sw == 8 ? 0x88 : 0x89), S, D); break;
    case OP_MOV_REG_MEM:     emit_mem0(b, (dw == 8 ? 0x8A : 0x8B), D, S); break;
    case OP_MOV_MEM_DISP_REG:emit_mem_disp(b, (sw==8?0x88:0x89), S, D, (int32_t)ins->dst.imm); break;
    case OP_MOV_REG_MEM_DISP:emit_mem_disp(b, (dw==8?0x8A:0x8B), D, S, (int32_t)ins->src.imm); break;

    case OP_LEA_REG_MEM:
        if (ins->src.kind == OPER_MEM_REG_DISP)
            emit_mem_disp(b, 0x8D, D, S, (int32_t)ins->src.imm);
        else
            emit_mem0(b, 0x8D, D, S);
        break;

    case OP_XCHG_REG_REG:  emit_rr_w(b, 0x87, 0x86, D, S, dw); break;

    /* ---- MOVZX / MOVSX ---- */
    case OP_MOVZX:
        if (sw == 8 && dw == 64) emit_rr2(b, 0x0F, 0xB6, D, S);
        else if (sw == 8 && dw == 32) emit_rr2_nw(b, 0x0F, 0xB6, D, S);
        else if (sw == 32 && dw == 64) {
            /* MOV r32,r32 zero-extends to r64 — 89 /r no REX.W */
            uint8_t rx = rex_byte(0, S, D);
            if (rx != 0x40) codebuf_emit(b, rx);
            codebuf_emit(b, 0x8B);
            codebuf_emit(b, modrm_rr(D, S));
        }
        break;

    case OP_MOVSX:
        if (sw == 8 && dw == 64)  emit_rr2(b, 0x0F, 0xBE, D, S);
        else if (sw == 8 && dw == 32) emit_rr2_nw(b, 0x0F, 0xBE, D, S);
        else if (sw == 32 && dw == 64) {
            /* MOVSXD r64, r/m32: REX.W 63 /r — reg=dst, rm=src */
            uint8_t rx = rex_byte(1, D, S);
            if (rx != 0x40) codebuf_emit(b, rx);
            codebuf_emit(b, 0x63);
            codebuf_emit(b, modrm_rr(D, S));
        }
        break;

    /* ---- CMOVCC (64-bit only) ---- */
    case OP_CMOVE:  emit_rr2(b, 0x0F, 0x44, D, S); break;
    case OP_CMOVNE: emit_rr2(b, 0x0F, 0x45, D, S); break;
    case OP_CMOVL:  emit_rr2(b, 0x0F, 0x4C, D, S); break;
    case OP_CMOVGE: emit_rr2(b, 0x0F, 0x4D, D, S); break;
    case OP_CMOVLE: emit_rr2(b, 0x0F, 0x4E, D, S); break;
    case OP_CMOVG:  emit_rr2(b, 0x0F, 0x4F, D, S); break;

    /* ---- Arithmetic ---- */
    case OP_ADD_REG_REG: emit_rr_w(b, 0x01, 0x00, D, S, dw); break;
    case OP_ADD_REG_IMM: emit_ri_w(b, 0, D, imm, dw); break;
    case OP_ADC_REG_REG: emit_rr_w(b, 0x11, 0x10, D, S, dw); break;
    case OP_ADC_REG_IMM: emit_ri_w(b, 2, D, imm, dw); break;
    case OP_SUB_REG_REG: emit_rr_w(b, 0x29, 0x28, D, S, dw); break;
    case OP_SUB_REG_IMM: emit_ri_w(b, 5, D, imm, dw); break;
    case OP_SBB_REG_REG: emit_rr_w(b, 0x19, 0x18, D, S, dw); break;
    case OP_SBB_REG_IMM: emit_ri_w(b, 3, D, imm, dw); break;

    case OP_IMUL_REG_REG: emit_rr2(b, 0x0F, 0xAF, D, S); break;
    case OP_IDIV_REG:     emit_unary_w(b, 0xF7, 0xF6, 7, D, dw); break;
    case OP_MUL_REG:      emit_unary_w(b, 0xF7, 0xF6, 4, D, dw); break;
    case OP_DIV_REG:      emit_unary_w(b, 0xF7, 0xF6, 6, D, dw); break;
    case OP_INC_REG:      emit_unary_w(b, 0xFF, 0xFE, 0, D, dw); break;
    case OP_DEC_REG:      emit_unary_w(b, 0xFF, 0xFE, 1, D, dw); break;
    case OP_NEG_REG:      emit_unary_w(b, 0xF7, 0xF6, 3, D, dw); break;

    /* ---- Bitwise ---- */
    case OP_AND_REG_REG:  emit_rr_w(b, 0x21, 0x20, D, S, dw); break;
    case OP_AND_REG_IMM:  emit_ri_w(b, 4, D, imm, dw); break;
    case OP_OR_REG_REG:   emit_rr_w(b, 0x09, 0x08, D, S, dw); break;
    case OP_OR_REG_IMM:   emit_ri_w(b, 1, D, imm, dw); break;
    case OP_XOR_REG_REG:  emit_rr_w(b, 0x31, 0x30, D, S, dw); break;
    case OP_XOR_REG_IMM:  emit_ri_w(b, 6, D, imm, dw); break;
    case OP_NOT_REG:      emit_unary_w(b, 0xF7, 0xF6, 2, D, dw); break;
    case OP_TEST_REG_REG: emit_rr_w(b, 0x85, 0x84, D, S, dw); break;
    case OP_TEST_REG_IMM:
        if (dw == 8) emit_ri_w(b, 0, D, imm, 8);
        else { /* TEST uses F7 /0 for 32/64 */
            uint8_t rx = rex_byte(dw==64?1:0, 0, D);
            if (rx != 0x40) codebuf_emit(b, rx);
            codebuf_emit(b, 0xF7);
            codebuf_emit(b, (uint8_t)(0xC0 | (D & 7)));
            codebuf_emit32(b, (uint32_t)i32);
        }
        break;

    /* ---- Shifts ---- */
    case OP_SHL_REG_IMM: emit_shift(b, 4, D, (uint8_t)ins->src.imm, dw); break;
    case OP_SHR_REG_IMM: emit_shift(b, 5, D, (uint8_t)ins->src.imm, dw); break;
    case OP_SAR_REG_IMM: emit_shift(b, 7, D, (uint8_t)ins->src.imm, dw); break;

    /* ---- Rotates ---- */
    case OP_ROL_REG_IMM: emit_shift(b, 0, D, (uint8_t)ins->src.imm, dw); break;
    case OP_ROR_REG_IMM: emit_shift(b, 1, D, (uint8_t)ins->src.imm, dw); break;
    case OP_RCL_REG_IMM: emit_shift(b, 2, D, (uint8_t)ins->src.imm, dw); break;
    case OP_RCR_REG_IMM: emit_shift(b, 3, D, (uint8_t)ins->src.imm, dw); break;

    /* ---- Bit ops (always 64-bit) ---- */
    case OP_BSF_REG_REG:    emit_rr2(b, 0x0F, 0xBC, D, S); break;
    case OP_BSR_REG_REG:    emit_rr2(b, 0x0F, 0xBD, D, S); break;
    case OP_POPCNT_REG_REG:
        codebuf_emit(b, 0xF3);   /* mandatory F3 prefix */
        emit_rr2(b, 0x0F, 0xB8, D, S);
        break;
    case OP_LZCNT_REG_REG:
        codebuf_emit(b, 0xF3);   /* mandatory F3 prefix */
        emit_rr2(b, 0x0F, 0xBD, D, S);
        break;
    case OP_TZCNT_REG_REG:
        codebuf_emit(b, 0xF3);   /* mandatory F3 prefix */
        emit_rr2(b, 0x0F, 0xBC, D, S);
        break;

    /* XADD: 0F C1 /r  — dst=r/m, src=reg (src gets old dst, dst += src) */
    case OP_XADD_REG_REG: {
        /* XADD r/m, r  — 0F C1 ModRM  (89-style: reg=src, rm=dst) */
        uint8_t rx = rex_byte(dw==64?1:0, S, D);
        if (rx != 0x40) codebuf_emit(b, rx);
        codebuf_emit(b, 0x0F);
        codebuf_emit(b, dw==8 ? 0xC0 : 0xC1);
        codebuf_emit(b, modrm_rr(S, D));  /* reg=src, rm=dst */
        break; }
    /* CMPXCHG: 0F B1 /r — compares rax with dst; if equal, dst=src; else rax=dst */
    case OP_CMPXCHG_REG_REG: {
        uint8_t rx = rex_byte(dw==64?1:0, S, D);
        if (rx != 0x40) codebuf_emit(b, rx);
        codebuf_emit(b, 0x0F);
        codebuf_emit(b, dw==8 ? 0xB0 : 0xB1);
        codebuf_emit(b, modrm_rr(S, D));  /* reg=src, rm=dst */
        break; }

    /* BSWAP: REX.W 0F C8+r */
    case OP_BSWAP_REG:
        codebuf_emit(b, rex_byte(1, 0, D));
        codebuf_emit(b, 0x0F);
        codebuf_emit(b, (uint8_t)(0xC8 | (D & 7)));
        break;

    /* Fences and PAUSE */
    case OP_MFENCE: codebuf_emit(b, 0x0F); codebuf_emit(b, 0xAE); codebuf_emit(b, 0xF0); break;
    case OP_LFENCE: codebuf_emit(b, 0x0F); codebuf_emit(b, 0xAE); codebuf_emit(b, 0xE8); break;
    case OP_SFENCE: codebuf_emit(b, 0x0F); codebuf_emit(b, 0xAE); codebuf_emit(b, 0xF8); break;
    case OP_PAUSE:  codebuf_emit(b, 0xF3); codebuf_emit(b, 0x90); break;

    /* ---- Compare ---- */
    case OP_CMP_REG_REG: emit_rr_w(b, 0x39, 0x38, D, S, dw); break;
    case OP_CMP_REG_IMM: emit_ri_w(b, 7, D, imm, dw); break;

    /* ---- Jumps ---- */
#define EMIT_JMP2(op2)  do { \
    codebuf_emit(b, 0x0F); codebuf_emit(b, (op2)); \
    size_t patch = b->size; codebuf_emit32(b, 0); \
    add_fixup(ctx, patch, b->size, ins->dst.label, 4); } while(0)

#define EMIT_JMP1(op1)  do { \
    codebuf_emit(b, (op1)); \
    size_t patch = b->size; codebuf_emit32(b, 0); \
    add_fixup(ctx, patch, b->size, ins->dst.label, 4); } while(0)

    case OP_JMP:  EMIT_JMP1(0xE9); break;
    case OP_JE:   case OP_JZ:  EMIT_JMP2(0x84); break;
    case OP_JNE:  case OP_JNZ: EMIT_JMP2(0x85); break;
    case OP_JL:   EMIT_JMP2(0x8C); break;
    case OP_JG:   EMIT_JMP2(0x8F); break;
    case OP_JLE:  EMIT_JMP2(0x8E); break;
    case OP_JGE:  EMIT_JMP2(0x8D); break;
    case OP_JB:   EMIT_JMP2(0x82); break;
    case OP_JAE:  EMIT_JMP2(0x83); break;
    case OP_JBE:  EMIT_JMP2(0x86); break;
    case OP_JA:   EMIT_JMP2(0x87); break;
    case OP_JS:   EMIT_JMP2(0x88); break;
    case OP_JNS:  EMIT_JMP2(0x89); break;
#undef EMIT_JMP1
#undef EMIT_JMP2

    /* ---- SETCC ---- */
    case OP_SETE:  emit_setcc(b, 0x94, D); break;
    case OP_SETNE: emit_setcc(b, 0x95, D); break;
    case OP_SETL:  emit_setcc(b, 0x9C, D); break;
    case OP_SETGE: emit_setcc(b, 0x9D, D); break;
    case OP_SETLE: emit_setcc(b, 0x9E, D); break;
    case OP_SETG:  emit_setcc(b, 0x9F, D); break;
    case OP_SETB:  emit_setcc(b, 0x92, D); break;
    case OP_SETAE: emit_setcc(b, 0x93, D); break;
    case OP_SETBE: emit_setcc(b, 0x96, D); break;
    case OP_SETA:  emit_setcc(b, 0x97, D); break;
    case OP_SETS:  emit_setcc(b, 0x98, D); break;
    case OP_SETNS: emit_setcc(b, 0x99, D); break;

    /* ---- Stack ---- */
    case OP_PUSH_REG:
        if (D >= 8) codebuf_emit(b, rex_byte(0, 0, D));
        codebuf_emit(b, (uint8_t)(0x50 | (D & 7)));
        break;
    case OP_POP_REG:
        if (D >= 8) codebuf_emit(b, rex_byte(0, 0, D));
        codebuf_emit(b, (uint8_t)(0x58 | (D & 7)));
        break;

    /* ---- Call/ret ---- */
    case OP_CALL: {
        codebuf_emit(b, 0xE8);
        size_t patch = b->size;
        codebuf_emit32(b, 0);
        add_fixup(ctx, patch, b->size, ins->dst.label, 4);
        break;
    }
    case OP_RET:   codebuf_emit(b, 0xC3); break;
    case OP_LEAVE: codebuf_emit(b, 0xC9); break;

    /* ---- System ---- */
    case OP_SYSCALL:
        codebuf_emit(b, 0x0F); codebuf_emit(b, 0x05);
        break;
    case OP_HLT:  codebuf_emit(b, 0xF4); break;
    case OP_RDTSC:
        codebuf_emit(b, 0x0F); codebuf_emit(b, 0x31);
        break;

    case OP_INT: {
        uint8_t vec = (uint8_t)(ins->dst.imm & 0xFF);
        if (vec == 3) codebuf_emit(b, 0xCC);
        else { codebuf_emit(b, 0xCD); codebuf_emit(b, vec); }
        break;
    }

    /* ---- Flag ops ---- */
    case OP_CLC: codebuf_emit(b, 0xF8); break;
    case OP_STC: codebuf_emit(b, 0xF9); break;
    case OP_CMC: codebuf_emit(b, 0xF5); break;
    case OP_CLD: codebuf_emit(b, 0xFC); break;
    case OP_STD: codebuf_emit(b, 0xFD); break;

    default:
        fprintf(stderr, "[enc] unknown opcode %d at line %d\n", ins->op, ins->line);
        return -1;
    }
    return 0;
}
