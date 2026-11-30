CC ?= gcc

CPP_FLAGS = -Isrc
WARN_FLAGS = -Wall -Wextra
ARCH_FLAGS ?= -march=native
CFLAGS ?= $(WARN_FLAGS) -O2 $(ARCH_FLAGS)
LDLIBS ?=

BUILD_DIR ?= build
TARGET ?= $(BUILD_DIR)/r2p

SRC := $(shell find src -name '*.c')
OBJ := $(patsubst src/%.c,$(BUILD_DIR)/%.o,$(SRC))
DEP := $(OBJ:.o=.d)

.PHONY: all clean test test_lexer test_parser test_sema test_ir test_opt test_mangle test_r2i test_headers test_import test_dwarf bench

all: $(TARGET)

$(TARGET): $(OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(OBJ) $(LDLIBS) -o $@

$(BUILD_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CPP_FLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

test: test_lexer test_parser test_sema test_ir test_opt test_mangle test_r2i test_headers test_import test_dwarf

test_lexer: $(TARGET)
	@tests/run_suite.sh $(TARGET) --dump-tokens tests/lexer

test_parser: $(TARGET)
	@tests/run_suite.sh $(TARGET) --dump-ast tests/parser

test_sema: $(TARGET)
	@tests/run_suite.sh $(TARGET) --dump-symbols tests/sema

test_ir: $(TARGET)
	@tests/run_suite.sh $(TARGET) --dump-ir tests/ir

test_opt: $(TARGET)
	@tests/run_suite.sh $(TARGET) --dump-opt tests/opt

test_mangle: $(TARGET)
	@tests/run_mangle.sh $(TARGET) tests/mangle

test_r2i: $(TARGET)
	@tests/run_r2i.sh $(TARGET) tests/r2i

test_headers: $(TARGET)
	@tests/run_headers.sh $(TARGET) tests/headers

test_import: $(TARGET)
	@tests/run_import.sh $(TARGET) tests/import

test_dwarf: $(TARGET)
	@tests/run_dwarf.sh $(TARGET) tests/dwarf

bench: $(TARGET)
	@tests/run_asm.sh $(TARGET) tests/asm

-include $(DEP)

clean:
	rm -rf build/
