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

#ifndef RIL_LEXER_H
#define RIL_LEXER_H

#include <stdint.h>
#include <stddef.h>

typedef enum {
    TOK_EOF = 0,
    TOK_NEWLINE,
    TOK_IDENT,          /* instruction mnemonics, label references   */
    TOK_LABEL_DEF,      /* "name:"                                   */
    TOK_DIRECTIVE,      /* ".db", ".dq", ".ascii", ".entry", etc.    */
    TOK_REG,            /* rax, eax, al, r8, r8d, r8b ...            */
    TOK_LBRACKET,       /* [                                         */
    TOK_RBRACKET,       /* ]                                         */
    TOK_PLUS,           /* +                                         */
    TOK_MINUS,          /* -                                         */
    TOK_COMMA,          /* ,                                         */
    TOK_INT,            /* decimal / hex / binary literal            */
    TOK_STRING,         /* "..." quoted string                       */
    TOK_UNKNOWN,
} TokKind;

typedef struct {
    TokKind  kind;
    char     text[256];
    int64_t  ival;
    uint8_t  reg;
    uint8_t  reg_width;  /* 8, 32, or 64                             */
    int      line;
    int      col;
} Token;

typedef struct {
    const char *src;
    size_t      pos;
    size_t      len;
    int         line;
    int         col;
} Lexer;

void  lexer_init(Lexer *l, const char *src, size_t len);
Token lexer_next(Lexer *l);
Token lexer_peek(Lexer *l);

#endif /* RIL_LEXER_H */
