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
#include <stdlib.h>
#include <string.h>

void codebuf_init(CodeBuf *b) {
    b->data = (uint8_t *)malloc(CODEBUF_INIT);
    b->size = 0;
    b->cap  = CODEBUF_INIT;
}

void codebuf_free(CodeBuf *b) {
    free(b->data);
    b->data = NULL;
    b->size = b->cap = 0;
}

static void codebuf_grow(CodeBuf *b, size_t need) {
    if (b->size + need <= b->cap) return;
    while (b->cap < b->size + need) b->cap *= 2;
    b->data = (uint8_t *)realloc(b->data, b->cap);
}

void codebuf_emit(CodeBuf *b, uint8_t byte) {
    codebuf_grow(b, 1);
    b->data[b->size++] = byte;
}

void codebuf_emit_bytes(CodeBuf *b, const uint8_t *bytes, size_t n) {
    codebuf_grow(b, n);
    memcpy(b->data + b->size, bytes, n);
    b->size += n;
}

void codebuf_emit16(CodeBuf *b, uint16_t v) {
    codebuf_grow(b, 2);
    b->data[b->size++] = (uint8_t)(v);
    b->data[b->size++] = (uint8_t)(v >> 8);
}

void codebuf_emit32(CodeBuf *b, uint32_t v) {
    codebuf_grow(b, 4);
    b->data[b->size++] = (uint8_t)(v);
    b->data[b->size++] = (uint8_t)(v >> 8);
    b->data[b->size++] = (uint8_t)(v >> 16);
    b->data[b->size++] = (uint8_t)(v >> 24);
}

void codebuf_emit64(CodeBuf *b, uint64_t v) {
    codebuf_grow(b, 8);
    for (int i = 0; i < 8; i++)
        b->data[b->size++] = (uint8_t)(v >> (i * 8));
}

void codebuf_patch32(CodeBuf *b, size_t off, uint32_t v) {
    b->data[off+0] = (uint8_t)(v);
    b->data[off+1] = (uint8_t)(v >> 8);
    b->data[off+2] = (uint8_t)(v >> 16);
    b->data[off+3] = (uint8_t)(v >> 24);
}

void codebuf_patch8(CodeBuf *b, size_t off, uint8_t v) {
    b->data[off] = v;
}
