# RIL Assembler

A tiny x86-64 assembler written in pure C11. You write RIL (Raw Instruction Language), it spits out a working ELF64 binary that runs straight on Linux — no runtime, no libc, nothing in between.

The whole point is simplicity: one instruction maps to one encoding, what you write is literally what ends up in the binary. Good for learning how machine code works, building minimal executables, or just messing around close to the metal.

---

## Building

```bash
cd RIL
make
```

No dependencies other than `gcc` and a Linux system. Produces a single binary called `rilas`.

```bash
make examples   # assemble all example programs
make test       # assemble + run them and check results
make clean      # wipe object files and binaries
```

---

## Usage

```bash
./rilas -s input.ril -o output
```

### Flags

| Flag | What it does |
|------|-------------|
| `-s <file>` | Source `.ril` file to assemble |
| `-o <file>` | Output file |
| `-f elf64` | Output format: ELF64 executable (default, runs on Linux) |
| `-f bin` | Output format: raw machine code bytes, no ELF header |
| `-D NAME=val` | Define a named constant from the command line |
| `-l <file>` | Write a listing file: address + hex bytes + source line |
| `-v` | Verbose — print labels and each parsed instruction |
| `-h` | Show help |

### Examples

```bash
# Basic
./rilas -s examples/fib.ril -o fib && ./fib; echo $?

# With listing and verbose output
./rilas -v -l fib.lst -s examples/fib.ril -o fib

# Define constants from command line
./rilas -D SYS_EXIT=60 -D CODE=42 -s program.ril -o program

# Raw binary (no ELF header)
./rilas -f bin -s code.ril -o code.bin
```

---

## Language Reference

### File structure

```asm
; this is a comment

.org    0x400000        ; load address (optional, default: 0x400000)
.entry  _start          ; entry label  (optional, default: _start)

.equ SYS_EXIT, 60       ; named constant

_start:                 ; label definition
    MOV  rdi, SYS_EXIT  ; instruction
    MOV  rax, 60
    SYSCALL
```

Rules:
- One instruction per line
- Labels end with `:`
- Comments start with `;`
- Mnemonics and registers are case-insensitive

### Literals

| Syntax | Example | Value |
|--------|---------|-------|
| Decimal | `255` | 255 |
| Hexadecimal | `0xFF` | 255 |
| Binary | `0b11111111` | 255 |
| Negative | `-1` | -1 |
| String | `"hello\n"` | raw bytes |

Escape sequences in strings: `\n`, `\t`, `\r`, `\0`, `\\`, `\"`.

### Registers

Three widths supported:

```
64-bit:  rax  rcx  rdx  rbx  rsp  rbp  rsi  rdi  r8..r15
32-bit:  eax  ecx  edx  ebx  esp  ebp  esi  edi  r8d..r15d
 8-bit:  al   cl   dl   bl   spl  bpl  sil  dil  r8b..r15b
```

Width rules:
- Writing to a **32-bit** register **zero-extends** to the full 64-bit register automatically.
- Writing to an **8-bit** register leaves the upper bits untouched. Use `MOVZX` to clear them.
- `MOVZX rax, eax` is not a real instruction — just write `MOV eax, eax`, it zero-extends by definition.

### Memory operands

```asm
MOV  rax, [rbx]         ; load 64-bit from address in rbx
MOV  [rsp+16], rax      ; store to rsp+16
MOV  rax, [r12-8]       ; negative displacement works
MOV  al,  [rbx]         ; 8-bit load
```

Only `[reg]` and `[reg±disp32]` forms are supported. Scale/index (`[rax+rcx*4]`) is not.

RSP and R12 automatically get a SIB byte. RBP and R13 with zero displacement use `mod=01 disp8=0`. The encoder handles all of this transparently.

### Directives

| Directive | Description |
|-----------|-------------|
| `.org N` | Set load address |
| `.entry label` | Set entry point label |
| `.equ NAME, val` | Define a named constant (integer literals only, no expressions) |
| `.align N` | Pad to N-byte boundary with NOP bytes |
| `.db val, ...` | Emit 1-byte values or a string |
| `.dw val` | Emit 2-byte value |
| `.dd val` | Emit 4-byte value |
| `.dq val` | Emit 8-byte value |
| `.ascii "str"` | Emit string bytes (no null terminator) |
| `.asciiz "str"` | Emit string bytes + null terminator |

`.equ` accepts integer literals only — no expressions, no arithmetic. Compute the value yourself and write the result.

### The `-D` flag

Pre-define constants from the shell without touching the source file:

```bash
./rilas -D SYS_EXIT=60 -D SYS_WRITE=1 -D STDOUT=1 -s code.ril -o code
```

Equivalent to writing `.equ SYS_EXIT, 60` etc. at the top of your source. Accepts decimal and `0x` hex values.

---

## Instruction Set

### Data movement

```asm
MOV   dst, src          ; reg←reg, reg←imm, reg←[mem], [mem]←reg
MOVZX dst, src          ; zero-extend narrow→wide (8→32, 8→64, 32→64)
MOVSX dst, src          ; sign-extend narrow→wide
LEA   dst, [base+disp]  ; load effective address (no memory access)
XCHG  dst, src          ; swap two registers
```

### Arithmetic

```asm
ADD   dst, src          ; dst += src
ADC   dst, src          ; dst += src + CF (add with carry)
SUB   dst, src          ; dst -= src
SBB   dst, src          ; dst -= src + CF (subtract with borrow)
IMUL  dst, src          ; signed multiply: dst *= src
IDIV  src               ; signed divide:   rdx:rax ÷ src → rax rem rdx
MUL   src               ; unsigned multiply: rdx:rax = rax * src
DIV   src               ; unsigned divide:   rdx:rax ÷ src → rax rem rdx
INC   dst               ; dst += 1 (does not affect CF)
DEC   dst               ; dst -= 1 (does not affect CF)
NEG   dst               ; dst = -dst (two's complement)
```

### Bitwise and shifts

```asm
AND   dst, src
OR    dst, src
XOR   dst, src
NOT   dst               ; bitwise NOT
TEST  dst, src          ; AND without storing — sets flags only
SHL   dst, count        ; shift left (logical)
SHR   dst, count        ; shift right (logical, zero-fills)
SAR   dst, count        ; shift right (arithmetic, sign-extends)
ROL   dst, count        ; rotate left
ROR   dst, count        ; rotate right
RCL   dst, count        ; rotate left through carry
RCR   dst, count        ; rotate right through carry
```

### Bit manipulation

```asm
BSF    dst, src         ; bit scan forward  — index of lowest set bit
BSR    dst, src         ; bit scan reverse  — index of highest set bit
POPCNT dst, src         ; count set bits (popcount / Hamming weight)
LZCNT  dst, src         ; count leading zeros  (requires LZCNT CPU feature)
TZCNT  dst, src         ; count trailing zeros (requires BMI1 CPU feature)
BSWAP  dst              ; reverse byte order in a 64-bit register
```

### Atomic / exchange

```asm
XADD     dst, src       ; src ← old dst, dst ← dst + src
CMPXCHG  dst, src       ; if rax == dst then dst ← src else rax ← dst
```

Register-register only. Memory operands and `LOCK` prefix not yet supported.

### Compare and conditional jumps

```asm
CMP   dst, src          ; subtract without storing — sets flags

JMP   label             ; unconditional
JE  / JZ    label       ; equal / zero
JNE / JNZ   label       ; not equal / not zero
JL          label       ; less than (signed)
JG          label       ; greater than (signed)
JLE         label       ; less or equal (signed)
JGE         label       ; greater or equal (signed)
JB  / JC    label       ; below (unsigned) / carry set
JAE / JNC   label       ; above or equal (unsigned) / carry clear
JBE         label       ; below or equal (unsigned)
JA          label       ; above (unsigned)
JS          label       ; sign flag set
JNS         label       ; sign flag clear
```

All jumps use `rel32` encoding — forward references work, no range limit within a single file.

### Conditional move (branchless)

```asm
CMOVE  / CMOVZ   dst, src   ; move if equal / zero
CMOVNE / CMOVNZ  dst, src   ; move if not equal / not zero
CMOVL  / CMOVNGE dst, src   ; move if less (signed)
CMOVGE / CMOVNL  dst, src   ; move if greater or equal (signed)
CMOVLE / CMOVNG  dst, src   ; move if less or equal (signed)
CMOVG  / CMOVNLE dst, src   ; move if greater (signed)
```

### Set byte on condition

Writes 0 or 1 into the low byte of a register.

```asm
SETE  / SETZ    dst
SETNE / SETNZ   dst
SETL            dst
SETGE           dst
SETLE           dst
SETG            dst
SETB  / SETC    dst
SETAE / SETNC   dst
SETBE           dst
SETA            dst
SETS  / SETNS   dst
```

### Stack and subroutines

```asm
PUSH  src               ; rsp -= 8, [rsp] = src
POP   dst               ; dst = [rsp], rsp += 8
CALL  label             ; push rip, jmp label
RET                     ; pop rip
LEAVE                   ; mov rsp, rbp; pop rbp
```

### Memory fences and synchronization

```asm
MFENCE                  ; full memory barrier (loads + stores)
LFENCE                  ; load fence
SFENCE                  ; store fence
PAUSE                   ; spin-wait hint (saves power in busy loops)
```

### System and miscellaneous

```asm
SYSCALL                 ; Linux system call (rax=number, args: rdi rsi rdx r10 r8 r9)
NOP                     ; no operation
HLT                     ; halt the CPU
INT   imm8              ; software interrupt (INT 3 = breakpoint)
CLC / STC / CMC         ; clear / set / complement carry flag
CLD / STD               ; clear / set direction flag
RDTSC                   ; read timestamp counter → rdx:rax
```

---

## Error Messages

RIL shows the line number and offending source line for every error:

```
error: line 17: unknown mnemonic 'SYSCAL'
    SYSCAL
```

```
error: line 5: invalid MOV operands
    MOV  [rbx], [rcx]
```

```
error: line 12: .equ expects integer
    .equ BUFSIZE, 1024*4
```

---

## Examples

### Exit with a code

```asm
_start:
    MOV  rdi, 42
    MOV  rax, 60
    SYSCALL
```

### Hello, world

The CALL+POP trick gets a position-independent pointer to inline string data:

```asm
.org   0x400000
.entry _start

_start:
    CALL  _after_msg

_msg:
    .ascii "Hello, RIL!\n"

_after_msg:
    POP   rsi              ; rsi now points to _msg
    MOV   rax, 1           ; sys_write
    MOV   rdi, 1           ; stdout
    MOV   rdx, 12          ; length
    SYSCALL

    MOV   rax, 60
    XOR   rdi, rdi
    SYSCALL
```

### Fibonacci

```asm
; fib(10) = 55
_start:
    MOV  rax, 0
    MOV  rbx, 1
    MOV  rcx, 2

fib_loop:
    CMP  rcx, 11
    JGE  fib_done
    MOV  rdx, rbx
    ADD  rbx, rax
    MOV  rax, rdx
    INC  rcx
    JMP  fib_loop

fib_done:
    MOV  rdi, rbx    ; 55
    MOV  rax, 60
    SYSCALL
```

### Branchless absolute value

```asm
; |10 - 30| = 20, no jumps
_start:
    MOV   rax, 10
    MOV   rbx, 30
    MOV   rcx, rax
    SUB   rcx, rbx     ; rcx = -20
    MOV   rdx, rbx
    SUB   rdx, rax     ; rdx = 20
    CMP   rcx, 0
    CMOVL rax, rdx     ; if rcx < 0, rax = rdx
    MOV   rdi, rax
    MOV   rax, 60
    SYSCALL
```

### Measuring cycles with RDTSC

```asm
_start:
    RDTSC                  ; start → rdx:rax
    MOV  r8, rax

    MOV  rcx, 1000
spin:
    DEC  rcx
    JNZ  spin

    RDTSC                  ; end → rdx:rax
    SUB  rax, r8           ; elapsed cycles

    MOV  rdi, rax
    MOV  rax, 60
    SYSCALL
```

### Spin-wait loop with PAUSE

```asm
; Polite busy-wait — PAUSE tells the CPU this is a spin loop
wait_loop:
    MOV  rax, [flag]
    TEST rax, rax
    JNZ  wait_loop
    PAUSE
    JMP  wait_loop
```

---

## Listing output

The `-l` flag writes a human-readable listing:

```bash
./rilas -l fib.lst -s examples/fib.ril -o fib
```

```
; RIL listing — address  hex bytes  source

00400078  48 c7 c0 00 00 00 00      MOV  rax, 0
0040007f  48 c7 c3 01 00 00 00      MOV  rbx, 1
00400086  48 c7 c1 02 00 00 00      MOV  rcx, 2
fib_loop:
0040008d  48 83 f9 0b               CMP  rcx, 11
00400091  0f 8d 1b 00 00 00         JGE  fib_done
...
```

Useful for cross-checking encoding against `objdump -d` or the Intel manual.

---

## What RIL is good for

**Learning x86-64 from scratch** — every byte in the output is something you explicitly wrote. No hidden prologues, no compiler-inserted padding. If you want to understand how MOV encodes a REX prefix or why RSP needs a SIB byte, RIL makes it visible.

**Minimal Linux programs without libc** — talk directly to the kernel via `SYSCALL`. No startup code, no dynamic linker, no runtime. The binary is exactly the ELF header plus your instructions.

**Microbenchmarking** — use `RDTSC` to count cycles precisely. No compiler reordering, no inlining decisions, no mystery instructions in the output.

**Shellcode and low-level security research** — full control over every byte. `-f bin` outputs raw machine code with no ELF wrapper.

**A readable encoding reference** — when you need to know exactly what bytes `IMUL r64, r/m64` produces, `ril_encode.c` is a clean, auditable reference organized by instruction.

## What RIL is not good for

**Large programs** — no linker, no includes, no libraries. Everything is in one file. Use NASM or FASM for anything beyond a few hundred lines.

**Floating point / SIMD** — SSE2, AVX, x87 not implemented. Integer general-purpose registers only.

**Windows or macOS** — output is ELF64 Linux only. No PE, no Mach-O.

**Bootloaders** — real-mode BIOS bootloaders require 16-bit encoding and `TIMES`-style padding. UEFI would require PE output. Neither is in scope.

**Embedded / microcontrollers** — ARM Cortex-M, AVR, RISC-V, Xtensa, MIPS all need different instruction sets entirely. RIL only speaks x86-64. Even embedded x86 boards (industrial PCs) typically boot in 16-bit real mode, which RIL does not support.

---

## How it works

**Single pass with a fixup table.** The assembler reads the source once. Forward jumps emit a `rel32=0` placeholder and record a fixup. After the full pass, all fixups are patched with the real offsets.

**ELF layout.** Output has a single `PT_LOAD` segment mapping the entire file — headers included — at `p_vaddr=0x400000`, `p_offset=0`. Entry VA is `0x400000 + 0x78 + label_offset` where `0x78` is the combined ELF + program header size. This satisfies `p_offset ≡ p_vaddr (mod 0x1000)`.

**Width-aware encoding.** Register width (8/32/64) is carried from the lexer through to the encoder. For 32-bit ops, REX.W is dropped and the CPU zero-extends. For 8-bit ops on `spl/bpl/sil/dil`, a bare `REX=0x40` is emitted to disambiguate from `AH/BH/CH/DH`.

**Two ModRM conventions.** Classic ALU (`ADD r/m, r` — opcode `01`) puts source in `reg`, destination in `r/m`. Two-byte instructions (`IMUL r, r/m` — opcode `0F AF`) flip it. The encoder keeps these separate with helpers `emit_rr_w` and `emit_rr2`.

**REX prefix rules:**
- `REX.W` (bit 3) = 1 for 64-bit operand size
- `REX.R` (bit 2) = 1 when `reg` field references r8–r15
- `REX.B` (bit 0) = 1 when `r/m` field references r8–r15
- Bare `REX=0x40` needed for `spl/bpl/sil/dil` even with no other bits set

**SIB byte edge cases:**
- `[rsp]` and `[r12]` always need SIB `0x24` — `rm=100` in ModRM means "SIB follows"
- `[rbp]` and `[r13]` with zero displacement use `mod=01 disp8=0` — `mod=00 rm=101` means `[RIP+disp32]`

---

## Source layout

```
main.c          — CLI: -s -o -f -v -l -D flags
ril_opcodes.h   — RilOpcode enum: single source of truth for the instruction set
ril_lexer.h/c   — tokenizer: registers, integers (dec/hex/bin), strings, directives
ril_asm.h/c     — parser, symbol table, .equ table, fixup resolver, ELF writer
ril_encode.c    — x86-64 encoder: one case per opcode, width-aware
ril_codebuf.c   — growable byte buffer (emit8/16/32/64, patch32/patch8)
Makefile
examples/       — exit42, fib, loop, hello, widths, widths32, setcc, equ, bitops
```

### Adding an instruction

1. Add the opcode(s) to `ril_opcodes.h`
2. Add the mnemonic → opcode entry in the `MN_TABLE` in `ril_asm.c`
3. Add it to the right predicate (`is_zero_op`, `is_one_reg_op`, etc.) or `resolve_op()`
4. Add the encoding case in `ril_encode.c`
5. Write a small test and add it to `make test`

---

## License

Do whatever you want with it.
