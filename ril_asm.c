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

#define _POSIX_C_SOURCE 200809L
#include "ril_asm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <elf.h>
#include <fcntl.h>
#include <unistd.h>

int encode_insn(AsmCtx *ctx, Insn *ins);

/* ------------------------------------------------------------------ */
/* AsmCtx lifecycle                                                     */
/* ------------------------------------------------------------------ */
void asm_init(AsmCtx *ctx) {
    memset(ctx, 0, sizeof(*ctx));
    codebuf_init(&ctx->code);
    ctx->origin = 0x400000;
    snprintf(ctx->entry, sizeof(ctx->entry), "_start");
}

void asm_free(AsmCtx *ctx) {
    codebuf_free(&ctx->code);
    free(ctx->fixups);
    ctx->fixups = NULL;
    if (ctx->src_lines) {
        for (int i = 0; i < ctx->src_nlines; i++)
            free(ctx->src_lines[i]);
        free(ctx->src_lines);
        ctx->src_lines = NULL;
    }
}

/* ------------------------------------------------------------------ */
/* Error helper — prints filename:line: message + source excerpt       */
/* ------------------------------------------------------------------ */
static void ril_err(AsmCtx *ctx, int line, const char *fmt, ...) {
    va_list ap;
    fprintf(stderr, "error: line %d: ", line);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    if (ctx->src_lines && line >= 1 && line <= ctx->src_nlines) {
        const char *src = ctx->src_lines[line - 1];
        fprintf(stderr, "    %s\n", src);
    }
    ctx->errors++;
}

/* Public API: pre-define a constant (used by -D flag) */
void asm_define_equ(AsmCtx *ctx, const char *name, int64_t value) {
    if (ctx->equ_count >= EQU_MAX) {
        fprintf(stderr, "[asm] EQU table full\n");
        return;
    }
    snprintf(ctx->equ[ctx->equ_count].name, 256, "%s", name);
    ctx->equ[ctx->equ_count].value = value;
    ctx->equ_count++;
}

/* ------------------------------------------------------------------ */
/* Symbol table                                                         */
/* ------------------------------------------------------------------ */
static Symbol *sym_find(AsmCtx *ctx, const char *name) {
    for (int i = 0; i < ctx->sym_count; i++)
        if (strcmp(ctx->syms[i].name, name) == 0)
            return &ctx->syms[i];
    return NULL;
}

static Symbol *sym_define(AsmCtx *ctx, const char *name, int64_t addr) {
    Symbol *s = sym_find(ctx, name);
    if (!s) {
        if (ctx->sym_count >= SYM_MAX) {
            fprintf(stderr, "[asm] symbol table full\n");
            return NULL;
        }
        s = &ctx->syms[ctx->sym_count++];
        snprintf(s->name, sizeof(s->name), "%s", name);
    }
    if (s->defined) {
        fprintf(stderr, "[asm] duplicate label '%s'\n", name);
        ctx->errors++;
        return s;
    }
    s->addr    = addr;
    s->defined = 1;
    if (ctx->verbose)
        printf("  label %-20s → +0x%lx\n", name, (unsigned long)addr);
    return s;
}

/* ------------------------------------------------------------------ */
/* EQU table                                                            */
/* ------------------------------------------------------------------ */
static int64_t equ_lookup(AsmCtx *ctx, const char *name, int *found) {
    for (int i = 0; i < ctx->equ_count; i++)
        if (strcasecmp(ctx->equ[i].name, name) == 0) {
            *found = 1;
            return ctx->equ[i].value;
        }
    *found = 0;
    return 0;
}

static void equ_define(AsmCtx *ctx, const char *name, int64_t value) {
    if (ctx->equ_count >= EQU_MAX) {
        fprintf(stderr, "[asm] EQU table full\n");
        ctx->errors++;
        return;
    }
    snprintf(ctx->equ[ctx->equ_count].name, 256, "%s", name);
    ctx->equ[ctx->equ_count].value = value;
    ctx->equ_count++;
    if (ctx->verbose)
        printf("  .equ %-20s = %ld\n", name, (long)value);
}

/* ------------------------------------------------------------------ */
/* Mnemonic table                                                       */
/* ------------------------------------------------------------------ */
static const struct { const char *mn; RilOpcode op; } MN_TABLE[] = {
    /* Data move */
    {"MOV",    OP_MOV_REG_REG},
    {"LEA",    OP_LEA_REG_MEM},
    {"XCHG",   OP_XCHG_REG_REG},
    {"MOVZX",  OP_MOVZX},
    {"MOVSX",  OP_MOVSX},
    /* Conditional move */
    {"CMOVE",  OP_CMOVE},  {"CMOVZ",  OP_CMOVE},
    {"CMOVNE", OP_CMOVNE}, {"CMOVNZ", OP_CMOVNE},
    {"CMOVL",  OP_CMOVL},  {"CMOVNGE",OP_CMOVL},
    {"CMOVGE", OP_CMOVGE}, {"CMOVNL", OP_CMOVGE},
    {"CMOVLE", OP_CMOVLE}, {"CMOVNG", OP_CMOVLE},
    {"CMOVG",  OP_CMOVG},  {"CMOVNLE",OP_CMOVG},
    /* Arithmetic */
    {"ADD",    OP_ADD_REG_REG},
    {"ADC",    OP_ADC_REG_REG},
    {"SUB",    OP_SUB_REG_REG},
    {"SBB",    OP_SBB_REG_REG},
    {"IMUL",   OP_IMUL_REG_REG},
    {"IDIV",   OP_IDIV_REG},
    {"MUL",    OP_MUL_REG},
    {"DIV",    OP_DIV_REG},
    {"INC",    OP_INC_REG},
    {"DEC",    OP_DEC_REG},
    {"NEG",    OP_NEG_REG},
    /* Bitwise */
    {"AND",    OP_AND_REG_REG},
    {"OR",     OP_OR_REG_REG},
    {"XOR",    OP_XOR_REG_REG},
    {"NOT",    OP_NOT_REG},
    {"TEST",   OP_TEST_REG_REG},
    {"SHL",    OP_SHL_REG_IMM},
    {"SHR",    OP_SHR_REG_IMM},
    {"SAR",    OP_SAR_REG_IMM},
    {"ROL",    OP_ROL_REG_IMM},
    {"ROR",    OP_ROR_REG_IMM},
    {"RCL",    OP_RCL_REG_IMM},
    {"RCR",    OP_RCR_REG_IMM},
    /* Bit ops */
    {"BSF",    OP_BSF_REG_REG},
    {"BSR",    OP_BSR_REG_REG},
    {"POPCNT", OP_POPCNT_REG_REG},
    {"LZCNT",  OP_LZCNT_REG_REG},
    {"TZCNT",  OP_TZCNT_REG_REG},
    /* Atomic */
    {"XADD",   OP_XADD_REG_REG},
    {"CMPXCHG",OP_CMPXCHG_REG_REG},
    /* Byte-swap */
    {"BSWAP",  OP_BSWAP_REG},
    /* Fences */
    {"MFENCE", OP_MFENCE},
    {"LFENCE", OP_LFENCE},
    {"SFENCE", OP_SFENCE},
    {"PAUSE",  OP_PAUSE},
    /* Compare */
    {"CMP",    OP_CMP_REG_REG},
    /* Jumps */
    {"JMP",    OP_JMP},
    {"JE",     OP_JE},   {"JZ",  OP_JZ},
    {"JNE",    OP_JNE},  {"JNZ", OP_JNZ},
    {"JL",     OP_JL},   {"JNGE",OP_JL},
    {"JG",     OP_JG},   {"JNLE",OP_JG},
    {"JLE",    OP_JLE},  {"JNG", OP_JLE},
    {"JGE",    OP_JGE},  {"JNL", OP_JGE},
    {"JB",     OP_JB},   {"JNAE",OP_JB},  {"JC",  OP_JB},
    {"JAE",    OP_JAE},  {"JNB", OP_JAE}, {"JNC", OP_JAE},
    {"JBE",    OP_JBE},  {"JNA", OP_JBE},
    {"JA",     OP_JA},   {"JNBE",OP_JA},
    {"JS",     OP_JS},
    {"JNS",    OP_JNS},
    /* SETCC */
    {"SETE",   OP_SETE},  {"SETZ",  OP_SETE},
    {"SETNE",  OP_SETNE}, {"SETNZ", OP_SETNE},
    {"SETL",   OP_SETL},  {"SETNGE",OP_SETL},
    {"SETGE",  OP_SETGE}, {"SETNL", OP_SETGE},
    {"SETLE",  OP_SETLE}, {"SETNG", OP_SETLE},
    {"SETG",   OP_SETG},  {"SETNLE",OP_SETG},
    {"SETB",   OP_SETB},  {"SETNAE",OP_SETB},  {"SETC", OP_SETB},
    {"SETAE",  OP_SETAE}, {"SETNB", OP_SETAE}, {"SETNC",OP_SETAE},
    {"SETBE",  OP_SETBE}, {"SETNA", OP_SETBE},
    {"SETA",   OP_SETA},  {"SETNBE",OP_SETA},
    {"SETS",   OP_SETS},
    {"SETNS",  OP_SETNS},
    /* Stack */
    {"PUSH",   OP_PUSH_REG},
    {"POP",    OP_POP_REG},
    /* Call/ret */
    {"CALL",   OP_CALL},
    {"RET",    OP_RET},
    {"LEAVE",  OP_LEAVE},
    /* System/misc */
    {"SYSCALL",OP_SYSCALL},
    {"NOP",    OP_NOP},
    {"HLT",    OP_HLT},
    {"INT",    OP_INT},
    {"CLC",    OP_CLC},
    {"STC",    OP_STC},
    {"CMC",    OP_CMC},
    {"CLD",    OP_CLD},
    {"STD",    OP_STD},
    {"RDTSC",  OP_RDTSC},
    {NULL,     OP_NOP}
};

static RilOpcode mnemonic_lookup(const char *s) {
    for (int i = 0; MN_TABLE[i].mn; i++)
        if (strcasecmp(s, MN_TABLE[i].mn) == 0)
            return MN_TABLE[i].op;
    return (RilOpcode)-1;
}

/* ------------------------------------------------------------------ */
/* Operand class predicates                                             */
/* ------------------------------------------------------------------ */
static int is_zero_op(RilOpcode op) {
    return op == OP_NOP || op == OP_RET || op == OP_SYSCALL || op == OP_HLT
        || op == OP_LEAVE || op == OP_CLC || op == OP_STC || op == OP_CMC
        || op == OP_CLD || op == OP_STD || op == OP_RDTSC
        || op == OP_MFENCE || op == OP_LFENCE || op == OP_SFENCE || op == OP_PAUSE;
}

/* One-operand instructions that take a REGISTER */
static int is_one_reg_op(RilOpcode op) {
    return op == OP_IDIV_REG || op == OP_MUL_REG  || op == OP_DIV_REG
        || op == OP_INC_REG  || op == OP_DEC_REG  || op == OP_NEG_REG
        || op == OP_NOT_REG  || op == OP_PUSH_REG || op == OP_POP_REG
        || op == OP_BSWAP_REG
        /* SETCC: writes low byte of destination register */
        || op == OP_SETE  || op == OP_SETNE
        || op == OP_SETL  || op == OP_SETGE
        || op == OP_SETLE || op == OP_SETG
        || op == OP_SETB  || op == OP_SETAE
        || op == OP_SETBE || op == OP_SETA
        || op == OP_SETS  || op == OP_SETNS;
}

/* One-operand instructions that take an IMMEDIATE (INT n) */
static int is_one_imm_op(RilOpcode op) {
    return op == OP_INT;
}

static int is_jump_op(RilOpcode op) {
    return op == OP_JMP  || op == OP_JE   || op == OP_JNE
        || op == OP_JL   || op == OP_JG   || op == OP_JLE
        || op == OP_JGE  || op == OP_JZ   || op == OP_JNZ
        || op == OP_JB   || op == OP_JAE  || op == OP_JBE
        || op == OP_JA   || op == OP_JS   || op == OP_JNS
        || op == OP_CALL;
}

/* ------------------------------------------------------------------ */
/* Parse operand: reg | imm | equ-name | [reg] | [reg±disp] | label   */
/* ------------------------------------------------------------------ */
static int parse_operand(AsmCtx *ctx, Lexer *l, Operand *op) {
    Token t = lexer_peek(l);

    if (t.kind == TOK_REG) {
        lexer_next(l);
        op->kind  = OPER_REG;
        op->reg   = t.reg;
        op->width = t.reg_width;
        return 1;
    }

    if (t.kind == TOK_INT) {
        lexer_next(l);
        op->kind  = OPER_IMM;
        op->imm   = t.ival;
        op->width = 64;
        return 1;
    }

    if (t.kind == TOK_LBRACKET) {
        lexer_next(l);
        Token r = lexer_next(l);
        if (r.kind != TOK_REG) {
            fprintf(stderr, "[parse] expected register inside [], line %d\n", r.line);
            return 0;
        }
        Token next = lexer_peek(l);
        if (next.kind == TOK_PLUS || next.kind == TOK_MINUS) {
            int sign = (next.kind == TOK_MINUS) ? -1 : 1;
            lexer_next(l);
            Token imm = lexer_next(l);
            if (imm.kind != TOK_INT) {
                fprintf(stderr, "[parse] expected integer displacement, line %d\n", imm.line);
                return 0;
            }
            Token rb = lexer_next(l);
            if (rb.kind != TOK_RBRACKET) {
                fprintf(stderr, "[parse] expected ']', line %d\n", rb.line);
                return 0;
            }
            op->kind  = OPER_MEM_REG_DISP;
            op->reg   = r.reg;
            op->width = 64;
            op->imm   = sign * imm.ival;
            return 1;
        }
        Token rb = lexer_next(l);
        if (rb.kind != TOK_RBRACKET) {
            fprintf(stderr, "[parse] expected ']', line %d\n", rb.line);
            return 0;
        }
        op->kind  = OPER_MEM_REG;
        op->reg   = r.reg;
        op->width = 64;
        return 1;
    }

    if (t.kind == TOK_IDENT) {
        /* Check EQU constants first */
        int found;
        int64_t val = equ_lookup(ctx, t.text, &found);
        if (found) {
            lexer_next(l);
            op->kind  = OPER_IMM;
            op->imm   = val;
            op->width = 64;
            return 1;
        }
        /* Otherwise it's a label reference */
        lexer_next(l);
        op->kind  = OPER_LABEL;
        op->width = 64;
        memcpy(op->label, t.text, sizeof(op->label));
        return 1;
    }

    return 0;
}

static void skip_newlines(Lexer *l) {
    while (lexer_peek(l).kind == TOK_NEWLINE)
        lexer_next(l);
}

static void consume_line(Lexer *l) {
    while (lexer_peek(l).kind != TOK_NEWLINE &&
           lexer_peek(l).kind != TOK_EOF)
        lexer_next(l);
}

/* ------------------------------------------------------------------ */
/* Resolve two-operand opcode from operand kinds                        */
/* ------------------------------------------------------------------ */
static RilOpcode resolve_op(AsmCtx *ctx, RilOpcode base, Operand *dst, Operand *src,
                            int line) {
    switch (base) {
    case OP_MOV_REG_REG:
        if      (dst->kind == OPER_REG          && src->kind == OPER_IMM)          return OP_MOV_REG_IMM;
        else if (dst->kind == OPER_REG          && src->kind == OPER_REG)          return OP_MOV_REG_REG;
        else if (dst->kind == OPER_MEM_REG      && src->kind == OPER_REG)          return OP_MOV_MEM_REG;
        else if (dst->kind == OPER_REG          && src->kind == OPER_MEM_REG)      return OP_MOV_REG_MEM;
        else if (dst->kind == OPER_MEM_REG_DISP && src->kind == OPER_REG)          return OP_MOV_MEM_DISP_REG;
        else if (dst->kind == OPER_REG          && src->kind == OPER_MEM_REG_DISP) return OP_MOV_REG_MEM_DISP;
        ril_err(ctx, line, "invalid MOV operands"); return OP_NOP;

    case OP_LEA_REG_MEM:
        if (dst->kind == OPER_REG && (src->kind == OPER_MEM_REG_DISP || src->kind == OPER_MEM_REG))
            return OP_LEA_REG_MEM;
        ril_err(ctx, line, "LEA requires: reg, [reg+disp]"); return OP_NOP;

    case OP_XCHG_REG_REG:
        if (dst->kind == OPER_REG && src->kind == OPER_REG) return OP_XCHG_REG_REG;
        ril_err(ctx, line, "XCHG requires two registers"); return OP_NOP;

    case OP_MOVZX:
    case OP_MOVSX:
        if (dst->kind == OPER_REG && src->kind == OPER_REG) {
            if (src->width < dst->width) return base;
            ril_err(ctx, line, "%s: source must be narrower than dest",
                    base == OP_MOVZX ? "MOVZX" : "MOVSX");
        } else {
            ril_err(ctx, line, "%s requires two registers",
                    base == OP_MOVZX ? "MOVZX" : "MOVSX");
        }
        return OP_NOP;

    case OP_ADD_REG_REG:  return src->kind == OPER_IMM ? OP_ADD_REG_IMM : OP_ADD_REG_REG;
    case OP_ADC_REG_REG:  return src->kind == OPER_IMM ? OP_ADC_REG_IMM : OP_ADC_REG_REG;
    case OP_SUB_REG_REG:  return src->kind == OPER_IMM ? OP_SUB_REG_IMM : OP_SUB_REG_REG;
    case OP_SBB_REG_REG:  return src->kind == OPER_IMM ? OP_SBB_REG_IMM : OP_SBB_REG_REG;
    case OP_AND_REG_REG:  return src->kind == OPER_IMM ? OP_AND_REG_IMM : OP_AND_REG_REG;
    case OP_OR_REG_REG:   return src->kind == OPER_IMM ? OP_OR_REG_IMM  : OP_OR_REG_REG;
    case OP_XOR_REG_REG:  return src->kind == OPER_IMM ? OP_XOR_REG_IMM : OP_XOR_REG_REG;
    case OP_CMP_REG_REG:  return src->kind == OPER_IMM ? OP_CMP_REG_IMM : OP_CMP_REG_REG;
    case OP_TEST_REG_REG: return src->kind == OPER_IMM ? OP_TEST_REG_IMM: OP_TEST_REG_REG;

    /* CMOVCC and bit ops: always reg,reg */
    case OP_CMOVE: case OP_CMOVNE:
    case OP_CMOVL: case OP_CMOVGE:
    case OP_CMOVLE:case OP_CMOVG:
    case OP_BSF_REG_REG: case OP_BSR_REG_REG: case OP_POPCNT_REG_REG:
    case OP_LZCNT_REG_REG: case OP_TZCNT_REG_REG:
    case OP_XADD_REG_REG: case OP_CMPXCHG_REG_REG:
    case OP_IMUL_REG_REG:
        if (dst->kind == OPER_REG && src->kind == OPER_REG) return base;
        ril_err(ctx, line, "instruction requires two registers"); return OP_NOP;

    default: return base;
    }
}

/* ------------------------------------------------------------------ */
/* Listing helper                                                       */
/* ------------------------------------------------------------------ */
static void lst_emit(AsmCtx *ctx, size_t pre_off, int line,
                     char **lines, int nlines) {
    if (!ctx->lst_fp) return;
    /* VA = origin + hdr_size + code_offset  (hdr_size set by ELF writer,
       but 0 before writing; show code-relative offset in that case)    */
    uint64_t va = ctx->origin + ctx->hdr_size + (uint64_t)pre_off;
    size_t   nb = ctx->code.size - pre_off;

    fprintf(ctx->lst_fp, "%08lx  ", (unsigned long)va);
    for (size_t i = 0; i < 10; i++) {
        if (i < nb) fprintf(ctx->lst_fp, "%02x ", ctx->code.data[pre_off + i]);
        else        fprintf(ctx->lst_fp, "   ");
    }
    if (line >= 1 && line <= nlines && lines && lines[line-1])
        fprintf(ctx->lst_fp, "  %s\n", lines[line-1]);
    else
        fprintf(ctx->lst_fp, "\n");
    /* continuation lines for instructions > 10 bytes */
    for (size_t off = 10; off < nb; off += 10) {
        fprintf(ctx->lst_fp, "            ");
        for (size_t i = off; i < off+10 && i < nb; i++)
            fprintf(ctx->lst_fp, "%02x ", ctx->code.data[pre_off + i]);
        fprintf(ctx->lst_fp, "\n");
    }
}

/* ------------------------------------------------------------------ */
/* Main assembler pass                                                  */
/* ------------------------------------------------------------------ */
int asm_assemble(AsmCtx *ctx, const char *src, size_t len) {
    Lexer l;
    lexer_init(&l, src, len);

    /* Split source into lines for error messages and listing */
    char **lines  = NULL;
    int    nlines = 0;
    {
        /* count lines */
        for (size_t i = 0; i < len; i++) if (src[i] == '\n') nlines++;
        nlines++;
        lines = calloc((size_t)nlines, sizeof(char *));
        char *copy = malloc(len + 1);
        memcpy(copy, src, len);
        copy[len] = '\0';
        char *p = copy;
        int li  = 0;
        while (li < nlines) {
            char *q = strchr(p, '\n');
            if (q) *q = '\0';
            lines[li++] = strdup(p);
            if (!q) break;
            p = q + 1;
        }
        free(copy);
        /* share with ctx so ril_err can access them */
        ctx->src_lines  = lines;
        ctx->src_nlines = nlines;
        if (ctx->lst_fp)
            fprintf(ctx->lst_fp, "; RIL listing — address  hex bytes  source\n\n");
    }

    while (1) {
        skip_newlines(&l);
        Token t = lexer_peek(&l);
        if (t.kind == TOK_EOF) break;

        /* Label definition */
        if (t.kind == TOK_LABEL_DEF) {
            lexer_next(&l);
            sym_define(ctx, t.text, (int64_t)ctx->code.size);
            if (ctx->lst_fp)
                fprintf(ctx->lst_fp, "%s:\n", t.text);
            continue;
        }

        /* Directive */
        if (t.kind == TOK_DIRECTIVE) {
            lexer_next(&l);
            const char *dir = t.text;
            int dir_line    = t.line;
            size_t pre_off  = ctx->code.size;

            if (strcasecmp(dir, ".org") == 0) {
                Token v = lexer_next(&l);
                if (v.kind != TOK_INT) ril_err(ctx, v.line, ".org expects integer");
                else ctx->origin = (uint64_t)v.ival;
            }
            else if (strcasecmp(dir, ".entry") == 0) {
                Token v = lexer_next(&l);
                if (v.kind != TOK_IDENT) ril_err(ctx, v.line, ".entry expects label");
                else memcpy(ctx->entry, v.text, sizeof(ctx->entry));
            }
            else if (strcasecmp(dir, ".equ") == 0) {
                Token nm = lexer_next(&l);
                if (nm.kind != TOK_IDENT) { ril_err(ctx, nm.line, ".equ expects name"); goto next_line; }
                Token cm = lexer_next(&l);
                if (cm.kind != TOK_COMMA) { ril_err(ctx, cm.line, ".equ expects comma"); goto next_line; }
                Token vl = lexer_next(&l);
                if (vl.kind != TOK_INT)   { ril_err(ctx, vl.line, ".equ expects integer"); goto next_line; }
                equ_define(ctx, nm.text, vl.ival);
            }
            else if (strcasecmp(dir, ".align") == 0) {
                Token v = lexer_next(&l);
                if (v.kind != TOK_INT || v.ival < 1) ril_err(ctx, v.line, ".align expects positive integer");
                else {
                    size_t align = (size_t)v.ival;
                    while (ctx->code.size % align)
                        codebuf_emit(&ctx->code, 0x90); /* NOP pad */
                }
            }
            else if (strcasecmp(dir, ".db") == 0) {
                Token v;
                while ((v = lexer_peek(&l)).kind == TOK_INT) {
                    lexer_next(&l);
                    codebuf_emit(&ctx->code, (uint8_t)(v.ival & 0xFF));
                    if (lexer_peek(&l).kind == TOK_COMMA) lexer_next(&l);
                }
                if (lexer_peek(&l).kind == TOK_STRING) {
                    v = lexer_next(&l);
                    codebuf_emit_bytes(&ctx->code, (uint8_t *)v.text, (size_t)v.ival);
                }
            }
            else if (strcasecmp(dir, ".dw") == 0) {
                Token v = lexer_next(&l);
                if (v.kind == TOK_INT) codebuf_emit16(&ctx->code, (uint16_t)v.ival);
            }
            else if (strcasecmp(dir, ".dd") == 0) {
                Token v = lexer_next(&l);
                if (v.kind == TOK_INT) codebuf_emit32(&ctx->code, (uint32_t)v.ival);
            }
            else if (strcasecmp(dir, ".dq") == 0) {
                Token v = lexer_next(&l);
                if (v.kind == TOK_INT) codebuf_emit64(&ctx->code, (uint64_t)v.ival);
            }
            else if (strcasecmp(dir, ".ascii") == 0) {
                Token v = lexer_next(&l);
                if (v.kind == TOK_STRING)
                    codebuf_emit_bytes(&ctx->code, (uint8_t *)v.text, (size_t)v.ival);
            }
            else if (strcasecmp(dir, ".asciiz") == 0) {
                Token v = lexer_next(&l);
                if (v.kind == TOK_STRING) {
                    codebuf_emit_bytes(&ctx->code, (uint8_t *)v.text, (size_t)v.ival);
                    codebuf_emit(&ctx->code, 0);
                }
            }
            else {
                ril_err(ctx, dir_line, "unknown directive '%s'", dir);
            }
            lst_emit(ctx, pre_off, dir_line, lines, nlines);
            goto next_line;
        }

        /* Instruction mnemonic */
        if (t.kind == TOK_IDENT) {
            lexer_next(&l);
            int ln       = t.line;
            size_t pre_off = ctx->code.size;
            RilOpcode base = mnemonic_lookup(t.text);
            if ((int)base == -1) {
                ril_err(ctx, ln, "unknown mnemonic '%s'", t.text);
                consume_line(&l);
                continue;
            }

            Insn ins; memset(&ins, 0, sizeof(ins));
            ins.line       = ln;
            ins.dst.width  = 64;
            ins.src.width  = 64;

            if (is_zero_op(base)) {
                ins.op = base;
                encode_insn(ctx, &ins);
                lst_emit(ctx, pre_off, ln, lines, nlines);
                continue;
            }

            if (is_one_imm_op(base)) {
                /* INT n — operand is an immediate */
                Token iv = lexer_next(&l);
                if (iv.kind != TOK_INT) { ril_err(ctx, iv.line, "INT expects integer"); continue; }
                ins.op      = base;
                ins.dst.kind = OPER_IMM;
                ins.dst.imm  = iv.ival;
                encode_insn(ctx, &ins);
                lst_emit(ctx, pre_off, ln, lines, nlines);
                continue;
            }

            if (is_one_reg_op(base)) {
                if (!parse_operand(ctx, &l, &ins.dst)) { ctx->errors++; continue; }
                ins.op = base;
                encode_insn(ctx, &ins);
                lst_emit(ctx, pre_off, ln, lines, nlines);
                continue;
            }

            if (is_jump_op(base)) {
                if (!parse_operand(ctx, &l, &ins.dst)) { ctx->errors++; continue; }
                ins.op = base;
                encode_insn(ctx, &ins);
                lst_emit(ctx, pre_off, ln, lines, nlines);
                continue;
            }

            /* Two-operand */
            Operand dst, src;
            memset(&dst, 0, sizeof(dst)); dst.width = 64;
            memset(&src, 0, sizeof(src)); src.width = 64;

            if (!parse_operand(ctx, &l, &dst)) { ctx->errors++; continue; }
            Token comma = lexer_next(&l);
            if (comma.kind != TOK_COMMA) {
                ril_err(ctx, comma.line, "expected ','");
                continue;
            }
            if (!parse_operand(ctx, &l, &src)) { ctx->errors++; continue; }

            ins.op  = resolve_op(ctx, base, &dst, &src, ln);
            ins.dst = dst;
            ins.src = src;

            if (ctx->verbose) {
                printf("  +%04lx  %-12s dst.kind=%d w=%d reg=%d imm=%ld  src.kind=%d w=%d reg=%d imm=%ld\n",
                    (unsigned long)ctx->code.size, t.text,
                    ins.dst.kind, ins.dst.width, ins.dst.reg, (long)ins.dst.imm,
                    ins.src.kind, ins.src.width, ins.src.reg, (long)ins.src.imm);
            }

            encode_insn(ctx, &ins);
            lst_emit(ctx, pre_off, ln, lines, nlines);
            continue;
        }

        ril_err(ctx, t.line, "unexpected token '%s'", t.text);
        lexer_next(&l);
        continue;

next_line:
        (void)0;
    }

    /* Resolve fixups */
    for (int i = 0; i < ctx->fixup_count; i++) {
        Fixup  *fx = &ctx->fixups[i];
        Symbol *s  = sym_find(ctx, fx->label);
        if (!s || !s->defined) {
            fprintf(stderr, "[asm] undefined label '%s'\n", fx->label);
            ctx->errors++;
            continue;
        }
        int64_t rel = s->addr - (int64_t)fx->insn_end;
        if (fx->size == 4) {
            codebuf_patch32(&ctx->code, fx->patch_offset, (uint32_t)(int32_t)rel);
        } else {
            if (rel < -128 || rel > 127) {
                fprintf(stderr, "[asm] rel8 overflow for '%s'\n", fx->label);
                ctx->errors++;
            }
            codebuf_patch8(&ctx->code, fx->patch_offset, (uint8_t)(int8_t)rel);
        }
    }

    /* lines are now owned by ctx->src_lines; freed in asm_free */
    return ctx->errors == 0 ? 0 : -1;
}

/* ------------------------------------------------------------------ */
/* ELF64 writer                                                         */
/* ------------------------------------------------------------------ */
int asm_write_elf64(AsmCtx *ctx, const char *path) {
    uint64_t hdr_size = sizeof(Elf64_Ehdr) + sizeof(Elf64_Phdr); /* 120 = 0x78 */
    uint64_t load_va  = ctx->origin;
    uint64_t total    = hdr_size + ctx->code.size;
    ctx->hdr_size     = hdr_size;  /* used for listing VA */

    Symbol  *entry_sym = sym_find(ctx, ctx->entry);
    uint64_t entry_va;
    if (!entry_sym || !entry_sym->defined) {
        fprintf(stderr, "[elf] warning: entry '%s' not found, defaulting to code start\n", ctx->entry);
        entry_va = load_va + hdr_size;
    } else {
        entry_va = load_va + hdr_size + (uint64_t)entry_sym->addr;
    }

    Elf64_Ehdr ehdr; memset(&ehdr, 0, sizeof(ehdr));
    ehdr.e_ident[EI_MAG0]    = ELFMAG0;
    ehdr.e_ident[EI_MAG1]    = ELFMAG1;
    ehdr.e_ident[EI_MAG2]    = ELFMAG2;
    ehdr.e_ident[EI_MAG3]    = ELFMAG3;
    ehdr.e_ident[EI_CLASS]   = ELFCLASS64;
    ehdr.e_ident[EI_DATA]    = ELFDATA2LSB;
    ehdr.e_ident[EI_VERSION] = EV_CURRENT;
    ehdr.e_ident[EI_OSABI]   = ELFOSABI_SYSV;
    ehdr.e_type      = ET_EXEC;
    ehdr.e_machine   = EM_X86_64;
    ehdr.e_version   = EV_CURRENT;
    ehdr.e_entry     = entry_va;
    ehdr.e_phoff     = sizeof(ehdr);
    ehdr.e_ehsize    = sizeof(ehdr);
    ehdr.e_phentsize = sizeof(Elf64_Phdr);
    ehdr.e_phnum     = 1;
    ehdr.e_shentsize = 64;

    Elf64_Phdr phdr; memset(&phdr, 0, sizeof(phdr));
    phdr.p_type   = PT_LOAD;
    phdr.p_flags  = PF_R | PF_X;
    phdr.p_offset = 0;
    phdr.p_vaddr  = load_va;
    phdr.p_paddr  = load_va;
    phdr.p_filesz = total;
    phdr.p_memsz  = total;
    phdr.p_align  = 0x1000;

    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0755);
    if (fd < 0) { perror(path); return -1; }

    write(fd, &ehdr,          sizeof(ehdr));
    write(fd, &phdr,          sizeof(phdr));
    write(fd, ctx->code.data, ctx->code.size);
    close(fd);

    printf("[elf] %zu code bytes + %llu hdr bytes → %s  (entry=0x%lx)\n",
           ctx->code.size, (unsigned long long)hdr_size,
           path, (unsigned long)entry_va);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Raw binary writer                                                    */
/* ------------------------------------------------------------------ */
int asm_write_bin(AsmCtx *ctx, const char *path) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { perror(path); return -1; }
    write(fd, ctx->code.data, ctx->code.size);
    close(fd);
    printf("[bin] %zu bytes → %s\n", ctx->code.size, path);
    return 0;
}
