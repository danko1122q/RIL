CC      = gcc
CFLAGS  = -std=c11 -O2 -Wall -Wextra -Wpedantic \
          -Wno-unused-parameter \
          -fno-strict-aliasing

TARGET  = rilas
SRCS    = main.c ril_asm.c ril_encode.c ril_codebuf.c ril_lexer.c
OBJS    = $(SRCS:.c=.o)

.PHONY: all clean examples test

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

examples: $(TARGET)
	@echo "--- Assembling examples ---"
	./$(TARGET) -v -s examples/exit42.ril   -o examples/exit42
	./$(TARGET) -v -s examples/fib.ril      -o examples/fib
	./$(TARGET) -v -s examples/loop.ril     -o examples/loop
	./$(TARGET) -v -s examples/hello.ril    -o examples/hello
	./$(TARGET) -v -s examples/widths.ril   -o examples/widths
	./$(TARGET) -v -s examples/widths32.ril -o examples/widths32
	./$(TARGET) -v -s examples/setcc.ril    -o examples/setcc
	./$(TARGET) -v -s examples/equ.ril      -o examples/equ
	./$(TARGET) -v -s examples/bitops.ril   -o examples/bitops

test: examples
	@echo ""
	@echo "--- exit42 (expect 42) ---"
	-./examples/exit42;   echo "exit: $$?"
	@echo "--- fib    (expect 55) ---"
	-./examples/fib;      echo "exit: $$?"
	@echo "--- loop   (expect 10) ---"
	-./examples/loop;     echo "exit: $$?"
	@echo "--- hello  (expect 'Hello, RIL!') ---"
	-./examples/hello
	@echo "--- widths  (expect 145) ---"
	-./examples/widths;   echo "exit: $$?"
	@echo "--- widths32 (expect 42) ---"
	-./examples/widths32; echo "exit: $$?"
	@echo "--- setcc  (expect 20) ---"
	-./examples/setcc;    echo "exit: $$?"
	@echo "--- equ    (expect 42) ---"
	-./examples/equ;      echo "exit: $$?"
	@echo "--- bitops (expect 7) ---"
	-./examples/bitops;   echo "exit: $$?"

clean:
	rm -f $(OBJS) $(TARGET)
	rm -f examples/exit42 examples/fib examples/loop examples/hello
	rm -f examples/widths examples/widths32 examples/setcc
	rm -f examples/equ examples/bitops
	rm -f examples/*.lst
