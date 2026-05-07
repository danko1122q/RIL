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

#ifndef RIL_ASM_H
#define RIL_ASM_H

#include "ril_opcodes.h"
#include "ril_lexer.h"
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

/* ------------------------------------------------------------------ */
/*  Operand kinds                                                       */
/* ------------------------------------------------------------------ */
typedef enum {
    OPER_NONE = 0,
    OPER_REG,
    OPER_IMM,
    OPER_MEM_REG,           /* [reg]         */
    OPER_MEM_REG_DISP,      /* [reg+disp32]  */
    OPER_LABEL,
} OperKind;

typedef struct {
    OperKind kind;
    uint8_t  reg;
    uint8_t  width;     /* 8, 32, or 64 (default 64) */
    int64_t  imm;
    char     label[256];
} Operand;

/* ------------------------------------------------------------------ */
/*  Instruction node                                                    */
/* ------------------------------------------------------------------ */
typedef struct {
    RilOpcode op;
    Operand   dst;
    Operand   src;
    int       line;
} Insn;

/* ------------------------------------------------------------------ */
/*  Fixup                                                               */
/* ------------------------------------------------------------------ */
typedef struct {
    size_t  patch_offset;
    size_t  insn_end;
    char    label[256];
    int     size;
} Fixup;

/* ------------------------------------------------------------------ */
/*  Symbol table                                                        */
/* ------------------------------------------------------------------ */
#define SYM_MAX 4096
typedef struct {
    char    name[256];
    int64_t addr;
    int     defined;
} Symbol;

/* ------------------------------------------------------------------ */
/*  EQU constant table                                                  */
/* ------------------------------------------------------------------ */
#define EQU_MAX 256
typedef struct {
    char    name[256];
    int64_t value;
} EqEntry;

/* ------------------------------------------------------------------ */
/*  Code buffer                                                         */
/* ------------------------------------------------------------------ */
#define CODEBUF_INIT 65536
typedef struct {
    uint8_t *data;
    size_t   size;
    size_t   cap;
} CodeBuf;

void codebuf_init(CodeBuf *b);
void codebuf_free(CodeBuf *b);
void codebuf_emit(CodeBuf *b, uint8_t byte);
void codebuf_emit_bytes(CodeBuf *b, const uint8_t *bytes, size_t n);
void codebuf_emit16(CodeBuf *b, uint16_t v);
void codebuf_emit32(CodeBuf *b, uint32_t v);
void codebuf_emit64(CodeBuf *b, uint64_t v);
void codebuf_patch32(CodeBuf *b, size_t off, uint32_t v);
void codebuf_patch8(CodeBuf *b, size_t off, uint8_t v);

/* ------------------------------------------------------------------ */
/*  Assembler context                                                   */
/* ------------------------------------------------------------------ */
typedef struct {
    CodeBuf  code;
    Symbol   syms[SYM_MAX];
    int      sym_count;
    EqEntry  equ[EQU_MAX];
    int      equ_count;
    Fixup   *fixups;
    int      fixup_count;
    int      fixup_cap;
    uint64_t origin;
    char     entry[256];
    int      errors;
    int      verbose;
    FILE    *lst_fp;      /* listing output file, NULL = disabled     */
    uint64_t hdr_size;    /* set by ELF writer for listing VA calc    */
    /* error diagnostics: source lines for caret messages */
    char   **src_lines;
    int      src_nlines;
} AsmCtx;

void  asm_init(AsmCtx *ctx);
void  asm_free(AsmCtx *ctx);
void  asm_define_equ(AsmCtx *ctx, const char *name, int64_t value);
int   asm_assemble(AsmCtx *ctx, const char *src, size_t len);
int   asm_write_elf64(AsmCtx *ctx, const char *path);
int   asm_write_bin(AsmCtx *ctx, const char *path);

#endif /* RIL_ASM_H */
