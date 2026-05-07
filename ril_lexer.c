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

#include "ril_lexer.h"
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdlib.h>
#include <stdio.h>

static const struct { const char *name; uint8_t id; uint8_t width; } REG_TABLE[] = {
    /* 64-bit */
    {"rax",0,64}, {"rcx",1,64}, {"rdx",2,64}, {"rbx",3,64},
    {"rsp",4,64}, {"rbp",5,64}, {"rsi",6,64}, {"rdi",7,64},
    {"r8", 8,64}, {"r9", 9,64}, {"r10",10,64}, {"r11",11,64},
    {"r12",12,64}, {"r13",13,64}, {"r14",14,64}, {"r15",15,64},
    /* 32-bit (zero-extends to 64) */
    {"eax",0,32}, {"ecx",1,32}, {"edx",2,32}, {"ebx",3,32},
    {"esp",4,32}, {"ebp",5,32}, {"esi",6,32}, {"edi",7,32},
    {"r8d", 8,32}, {"r9d", 9,32}, {"r10d",10,32}, {"r11d",11,32},
    {"r12d",12,32}, {"r13d",13,32}, {"r14d",14,32}, {"r15d",15,32},
    /* 8-bit low byte */
    {"al",0,8}, {"cl",1,8}, {"dl",2,8}, {"bl",3,8},
    {"spl",4,8}, {"bpl",5,8}, {"sil",6,8}, {"dil",7,8},
    {"r8b", 8,8}, {"r9b", 9,8}, {"r10b",10,8}, {"r11b",11,8},
    {"r12b",12,8}, {"r13b",13,8}, {"r14b",14,8}, {"r15b",15,8},
    {NULL, 0, 0}
};

static int match_reg(const char *s, uint8_t *out_id, uint8_t *out_width) {
    for (int i = 0; REG_TABLE[i].name; i++) {
        if (strcasecmp(s, REG_TABLE[i].name) == 0) {
            *out_id    = REG_TABLE[i].id;
            *out_width = REG_TABLE[i].width;
            return 1;
        }
    }
    return 0;
}

void lexer_init(Lexer *l, const char *src, size_t len) {
    l->src  = src;
    l->pos  = 0;
    l->len  = len;
    l->line = 1;
    l->col  = 1;
}

static char cur(Lexer *l)   { return l->pos < l->len ? l->src[l->pos] : '\0'; }
static char peek1(Lexer *l) { return (l->pos+1) < l->len ? l->src[l->pos+1] : '\0'; }

static void advance(Lexer *l) {
    if (l->pos < l->len) {
        if (l->src[l->pos] == '\n') { l->line++; l->col = 1; }
        else                        { l->col++; }
        l->pos++;
    }
}

static void skip_ws(Lexer *l) {
    while (cur(l) == ' ' || cur(l) == '\t' || cur(l) == '\r')
        advance(l);
}

static void skip_comment(Lexer *l) {
    if (cur(l) == ';' || (cur(l) == '/' && peek1(l) == '/'))
        while (cur(l) && cur(l) != '\n') advance(l);
}

static Token make_tok(TokKind k, int line, int col) {
    Token t = {0};
    t.kind = k; t.line = line; t.col = col;
    t.reg_width = 64;
    return t;
}

Token lexer_next(Lexer *l) {
again:
    skip_ws(l);
    skip_comment(l);

    int ln = l->line, cl = l->col;
    char c = cur(l);

    if (c == '\0') return make_tok(TOK_EOF,      ln, cl);
    if (c == '\n') { advance(l); return make_tok(TOK_NEWLINE,  ln, cl); }
    if (c == '[')  { advance(l); return make_tok(TOK_LBRACKET, ln, cl); }
    if (c == ']')  { advance(l); return make_tok(TOK_RBRACKET, ln, cl); }
    if (c == ',')  { advance(l); return make_tok(TOK_COMMA,    ln, cl); }
    if (c == '+')  { advance(l); return make_tok(TOK_PLUS,     ln, cl); }
    if (c == '-' && !isdigit(peek1(l))) { advance(l); return make_tok(TOK_MINUS, ln, cl); }

    /* Directive */
    if (c == '.') {
        advance(l);
        Token t = make_tok(TOK_DIRECTIVE, ln, cl);
        int i = 0;
        t.text[i++] = '.';
        while (isalnum(cur(l)) || cur(l) == '_') {
            if (i < 255) t.text[i++] = cur(l);
            advance(l);
        }
        t.text[i] = '\0';
        return t;
    }

    /* String literal */
    if (c == '"') {
        advance(l);
        Token t = make_tok(TOK_STRING, ln, cl);
        int i = 0;
        while (cur(l) && cur(l) != '"') {
            char ch = cur(l);
            if (ch == '\\') {
                advance(l);
                switch (cur(l)) {
                    case 'n':  ch = '\n'; break;
                    case 't':  ch = '\t'; break;
                    case 'r':  ch = '\r'; break;
                    case '0':  ch = '\0'; break;
                    case '\\': ch = '\\'; break;
                    case '"':  ch = '"';  break;
                    default:   ch = cur(l);
                }
            }
            if (i < 255) t.text[i++] = ch;
            advance(l);
        }
        if (cur(l) == '"') advance(l);
        t.text[i] = '\0';
        t.ival = i;
        return t;
    }

    /* Integer: decimal, 0x hex, 0b binary, negative decimal */
    if (isdigit(c) || (c == '-' && isdigit(peek1(l)))) {
        Token t = make_tok(TOK_INT, ln, cl);
        char buf[64]; int bi = 0;
        if (c == '-') { buf[bi++] = c; advance(l); c = cur(l); }
        if (c == '0' && (peek1(l) == 'x' || peek1(l) == 'X')) {
            advance(l); advance(l);
            while (isxdigit(cur(l))) { buf[bi++] = cur(l); advance(l); }
            buf[bi] = '\0';
            t.ival = (int64_t)strtoull(buf, NULL, 16);
        } else if (c == '0' && (peek1(l) == 'b' || peek1(l) == 'B')) {
            advance(l); advance(l);
            while (cur(l) == '0' || cur(l) == '1') { buf[bi++] = cur(l); advance(l); }
            buf[bi] = '\0';
            t.ival = (int64_t)strtoull(buf, NULL, 2);
        } else {
            while (isdigit(cur(l))) { buf[bi++] = cur(l); advance(l); }
            buf[bi] = '\0';
            t.ival = (int64_t)strtoll(buf, NULL, 10);
        }
        return t;
    }

    /* Identifier / mnemonic / label / register */
    if (isalpha(c) || c == '_') {
        char word[256]; int wi = 0;
        while (isalnum(cur(l)) || cur(l) == '_') {
            if (wi < 255) word[wi++] = cur(l);
            advance(l);
        }
        word[wi] = '\0';

        /* Label definition: word followed by ':' */
        if (cur(l) == ':') {
            advance(l);
            Token t = make_tok(TOK_LABEL_DEF, ln, cl);
            snprintf(t.text, sizeof(t.text), "%s", word);
            return t;
        }

        uint8_t reg_id, reg_width;
        if (match_reg(word, &reg_id, &reg_width)) {
            Token t = make_tok(TOK_REG, ln, cl);
            t.reg       = reg_id;
            t.reg_width = reg_width;
            snprintf(t.text, sizeof(t.text), "%s", word);
            return t;
        }

        Token t = make_tok(TOK_IDENT, ln, cl);
        snprintf(t.text, sizeof(t.text), "%s", word);
        return t;
    }

    fprintf(stderr, "[lex] unknown char '%c' (0x%02x) at line %d col %d\n",
            isprint((unsigned char)c) ? c : '?', (unsigned char)c, ln, cl);
    advance(l);
    goto again;
}

Token lexer_peek(Lexer *l) {
    Lexer saved = *l;
    Token t = lexer_next(l);
    *l = saved;
    return t;
}
