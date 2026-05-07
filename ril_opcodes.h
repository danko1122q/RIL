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

#ifndef RIL_OPCODES_H
#define RIL_OPCODES_H


typedef enum {
    REG_RAX = 0,  REG_RCX = 1,  REG_RDX = 2,  REG_RBX = 3,
    REG_RSP = 4,  REG_RBP = 5,  REG_RSI = 6,  REG_RDI = 7,
    REG_R8  = 8,  REG_R9  = 9,  REG_R10 = 10, REG_R11 = 11,
    REG_R12 = 12, REG_R13 = 13, REG_R14 = 14, REG_R15 = 15,
    REG_INVALID = 0xFF,
} RilReg;

typedef enum {
    OP_NOP = 0,

    /* Data move */
    OP_MOV_REG_IMM,
    OP_MOV_REG_REG,
    OP_MOV_MEM_REG,
    OP_MOV_REG_MEM,
    OP_MOV_MEM_DISP_REG,
    OP_MOV_REG_MEM_DISP,
    OP_LEA_REG_MEM,
    OP_XCHG_REG_REG,

    /* Zero/sign extend */
    OP_MOVZX,    /* MOVZX dst(64/32), src(8/32) */
    OP_MOVSX,    /* MOVSX dst(64/32), src(8/32) — MOVSXD if src=32 */

    /* Conditional move (64-bit) */
    OP_CMOVE, OP_CMOVNE,
    OP_CMOVL, OP_CMOVGE,
    OP_CMOVLE, OP_CMOVG,

    /* Arithmetic */
    OP_ADD_REG_REG, OP_ADD_REG_IMM,
    OP_ADC_REG_REG, OP_ADC_REG_IMM,
    OP_SUB_REG_REG, OP_SUB_REG_IMM,
    OP_SBB_REG_REG, OP_SBB_REG_IMM,
    OP_IMUL_REG_REG,
    OP_IDIV_REG,
    OP_MUL_REG,
    OP_DIV_REG,
    OP_INC_REG,
    OP_DEC_REG,
    OP_NEG_REG,

    /* Bitwise */
    OP_AND_REG_REG, OP_AND_REG_IMM,
    OP_OR_REG_REG,  OP_OR_REG_IMM,
    OP_XOR_REG_REG, OP_XOR_REG_IMM,
    OP_NOT_REG,
    OP_TEST_REG_REG, OP_TEST_REG_IMM,
    OP_SHL_REG_IMM, OP_SHR_REG_IMM, OP_SAR_REG_IMM,
    OP_ROL_REG_IMM, OP_ROR_REG_IMM,
    OP_RCL_REG_IMM, OP_RCR_REG_IMM,

    /* Bit ops */
    OP_BSF_REG_REG,
    OP_BSR_REG_REG,
    OP_POPCNT_REG_REG,
    OP_LZCNT_REG_REG,    /* LZCNT dst, src — F3 0F BD */
    OP_TZCNT_REG_REG,    /* TZCNT dst, src — F3 0F BC */

    /* Atomic / exchange */
    OP_XADD_REG_REG,     /* XADD r/m, r — 0F C1 */
    OP_CMPXCHG_REG_REG,  /* CMPXCHG r/m, r — 0F B1 */

    /* Byte-swap */
    OP_BSWAP_REG,        /* BSWAP r64 — REX.W 0F C8+r */

    /* Memory fence / pause */
    OP_MFENCE,           /* MFENCE — 0F AE F0 */
    OP_LFENCE,           /* LFENCE — 0F AE E8 */
    OP_SFENCE,           /* SFENCE — 0F AE F8 */
    OP_PAUSE,            /* PAUSE  — F3 90    */

    /* Compare */
    OP_CMP_REG_REG, OP_CMP_REG_IMM,

    /* Jumps */
    OP_JMP,
    OP_JE, OP_JNE,
    OP_JL, OP_JG,
    OP_JLE, OP_JGE,
    OP_JZ, OP_JNZ,
    OP_JB, OP_JAE,
    OP_JBE, OP_JA,
    OP_JS, OP_JNS,

    /* SETCC — writes low byte of register */
    OP_SETE,  OP_SETNE,
    OP_SETL,  OP_SETGE,
    OP_SETLE, OP_SETG,
    OP_SETB,  OP_SETAE,
    OP_SETBE, OP_SETA,
    OP_SETS,  OP_SETNS,

    /* Stack */
    OP_PUSH_REG, OP_POP_REG,

    /* Call/ret */
    OP_CALL, OP_RET, OP_LEAVE,

    /* System */
    OP_SYSCALL, OP_HLT, OP_INT,
    OP_CLC, OP_STC, OP_CMC,
    OP_CLD, OP_STD,
    OP_RDTSC,

    OP_COUNT,
} RilOpcode;

#endif /* RIL_OPCODES_H */
