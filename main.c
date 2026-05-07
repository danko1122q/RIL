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
#include "version.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_version(void) {
    fprintf(stderr,
        "RIL Assembler version " RIL_VERSION_STR
        "  Copyright (c) 2026, danko1122q\n");
}

static void print_usage(const char *prog) {
    fprintf(stderr,
        "\nUsage: %s [options] -s <source.ril> -o <output>\n"
        "\n"
        "Options:\n"
        "  -s <file>      Input .ril source file\n"
        "  -o <file>      Output file\n"
        "  -f elf64       Output format: ELF64 executable (default, runs on Linux)\n"
        "  -f bin         Output format: raw machine code bytes only\n"
        "  -l <file>      Write listing: address + hex bytes + source line\n"
        "  -D NAME=val    Define a .equ constant from the command line\n"
        "  -v             Verbose: show labels and encoded instructions\n"
        "  -h             Show this help\n"
        "\n"
        "Register widths:\n"
        "  64-bit: rax rcx rdx rbx rsp rbp rsi rdi r8..r15\n"
        "  32-bit: eax ecx edx ebx esp ebp esi edi r8d..r15d  (zero-extends)\n"
        "   8-bit: al  cl  dl  bl  spl bpl sil dil r8b..r15b\n"
        "\n"
        "Directives: .org .entry .equ .align .db .dw .dd .dq .ascii .asciiz\n"
        "\n"
        "Examples:\n"
        "  %s -s fib.ril -o fib\n"
        "  %s -f bin -s code.ril -o code.bin\n"
        "  %s -l code.lst -s code.ril -o code\n",
        prog, prog, prog, prog);
}

static void usage(const char *prog) {
    print_version();
    print_usage(prog);
    exit(1);
}

static char *read_file(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return NULL; }
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    rewind(f);
    char *buf = malloc((size_t)len + 1);
    if (!buf) { fclose(f); return NULL; }
    fread(buf, 1, (size_t)len, f);
    buf[len] = '\0';
    fclose(f);
    *out_len = (size_t)len;
    return buf;
}

int main(int argc, char **argv) {
    const char *src_path = NULL;
    const char *out_path = NULL;
    const char *lst_path = NULL;
    const char *fmt      = "elf64";
    int         verbose  = 0;

    /* Pre-parse: collect -D definitions before asm_init so we can
       apply them immediately after. Store up to 256 -D defs. */
    struct { char name[256]; int64_t val; } defs[256];
    int ndef = 0;

    for (int i = 1; i < argc; i++) {
        if      (strcmp(argv[i], "-s") == 0 && i+1 < argc) src_path = argv[++i];
        else if (strcmp(argv[i], "-o") == 0 && i+1 < argc) out_path = argv[++i];
        else if (strcmp(argv[i], "-f") == 0 && i+1 < argc) fmt      = argv[++i];
        else if (strcmp(argv[i], "-l") == 0 && i+1 < argc) lst_path = argv[++i];
        else if (strcmp(argv[i], "-v") == 0)                verbose  = 1;
        else if (strcmp(argv[i], "-h") == 0)                usage(argv[0]);
        else if (strcmp(argv[i], "-D") == 0 && i+1 < argc) {
            const char *spec = argv[++i];
            const char *eq   = strchr(spec, '=');
            if (!eq || eq == spec) {
                fprintf(stderr, "-D requires NAME=value (e.g. -D SYS_EXIT=60)\n");
                usage(argv[0]);
            }
            if (ndef >= 256) { fprintf(stderr, "too many -D definitions\n"); return 1; }
            size_t nlen = (size_t)(eq - spec);
            if (nlen >= 256) { fprintf(stderr, "-D name too long\n"); return 1; }
            memcpy(defs[ndef].name, spec, nlen);
            defs[ndef].name[nlen] = '\0';
            defs[ndef].val = strtoll(eq + 1, NULL, 0);
            ndef++;
        }
        else { fprintf(stderr, "unknown option: %s\n", argv[i]); usage(argv[0]); }
    }

    if (!src_path || !out_path) {
        print_version();
        if (argc > 1) {
            if (!src_path) fprintf(stderr, "\nerror: no source file (-s)\n");
            if (!out_path) fprintf(stderr, "\nerror: no output file (-o)\n");
        }
        print_usage(argv[0]);
        exit(argc > 1 ? 1 : 0);
    }

    print_version();

    size_t src_len;
    char  *src_buf = read_file(src_path, &src_len);
    if (!src_buf) return 1;

    if (verbose)
        printf("[ril] assembling '%s' → '%s' (format: %s)\n",
               src_path, out_path, fmt);

    AsmCtx ctx;
    asm_init(&ctx);
    ctx.verbose = verbose;

    /* Apply -D command-line constants */
    for (int i = 0; i < ndef; i++)
        asm_define_equ(&ctx, defs[i].name, defs[i].val);

    if (lst_path) {
        ctx.lst_fp = fopen(lst_path, "w");
        if (!ctx.lst_fp) { perror(lst_path); free(src_buf); return 1; }
        /* hdr_size is set by asm_write_elf64; for the listing we pre-set it
           to the known ELF header size so VAs are correct from the start */
        ctx.hdr_size = 120; /* sizeof(Elf64_Ehdr) + sizeof(Elf64_Phdr) */
    }

    int rc = asm_assemble(&ctx, src_buf, src_len);
    free(src_buf);

    if (ctx.lst_fp) { fclose(ctx.lst_fp); ctx.lst_fp = NULL; }

    if (rc != 0) {
        fprintf(stderr, "[ril] failed: %d error(s)\n", ctx.errors);
        asm_free(&ctx);
        return 1;
    }

    if (strcmp(fmt, "bin") == 0)
        rc = asm_write_bin(&ctx, out_path);
    else if (strcmp(fmt, "elf64") == 0)
        rc = asm_write_elf64(&ctx, out_path);
    else {
        fprintf(stderr, "[ril] unknown format '%s' (use elf64 or bin)\n", fmt);
        rc = 1;
    }

    if (lst_path && rc == 0)
        printf("[lst] listing written to %s\n", lst_path);

    asm_free(&ctx);
    return rc != 0 ? 1 : 0;
}
