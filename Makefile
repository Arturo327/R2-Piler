CC = gcc

CLANG_CFLAGS := $(shell pkg-config --cflags libclang 2>/dev/null)
CLANG_LIBS := $(shell pkg-config --libs libclang 2>/dev/null)
ifeq ($(strip $(CLANG_CFLAGS)$(CLANG_LIBS)),)
CLANG_CFLAGS := $(shell for d in /usr/lib/llvm-*/include; do test -f $$d/clang-c/Index.h && echo -I$$d && break; done)
CLANG_LIBS := $(shell for d in /usr/lib/llvm-*/lib; do test -e $$d/libclang.so && echo -L$$d -lclang && break; done)
endif

CPP_FLAGS = -Isrc $(CLANG_CFLAGS)
WARN_FLAGS = -Wall -Wextra
ARCH_FLAGS ?= -march=native
CFLAGS ?= $(WARN_FLAGS) -O2 $(ARCH_FLAGS)
LDLIBS ?=

BUILD_DIR ?= build
TARGET ?= $(BUILD_DIR)/r2p

SRC := $(shell find src -name '*.c')
MAIN_SRC := $(filter-out src/cimport/%,$(SRC))
OBJ := $(patsubst src/%.c,$(BUILD_DIR)/%.o,$(MAIN_SRC)) $(BUILD_DIR)/cimport/loader.o $(BUILD_DIR)/cimport/ns.o
PLUGIN_SRC := $(filter-out src/cimport/loader.c src/cimport/ns.c,$(filter src/cimport/%,$(SRC)))
PLUGIN_OBJ := $(patsubst src/%.c,$(BUILD_DIR)/plugin/%.o,$(PLUGIN_SRC))
PLUGIN_LIB := $(BUILD_DIR)/libcimport.so
DEP := $(OBJ:.o=.d) $(PLUGIN_OBJ:.o=.d)

.PHONY: all clean test test_lexer test_parser test_sema test_ir test_opt test_destroy test_mangle test_r2i test_headers test_import test_cimport test_dwarf test-perturb test_defer_oracle test_tracked_oracle bench

all: $(TARGET)

$(TARGET): $(OBJ) $(PLUGIN_LIB)
	@mkdir -p $(dir $@)
	$(CC) $(OBJ) $(LDLIBS) -Wl,--export-dynamic -Wl,-rpath,'$$ORIGIN' -ldl -o $@

$(PLUGIN_LIB): $(PLUGIN_OBJ)
	$(CC) -shared $(PLUGIN_OBJ) $(CLANG_LIBS) -Wl,-soname,libcimport.so -o $@

$(BUILD_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CPP_FLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR)/plugin/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CPP_FLAGS) $(CFLAGS) -fPIC -MMD -MP -c $< -o $@

test: test_lexer test_parser test_sema test_ir test_opt test_destroy test_mangle test_r2i test_headers test_import test_cimport test_dwarf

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

test_destroy: $(TARGET)
	@tests/run_suite.sh $(TARGET) --dump-destroy tests/destroy

test_mangle: $(TARGET)
	@tests/run_mangle.sh $(TARGET) tests/mangle

test_r2i: $(TARGET)
	@tests/run_r2i.sh $(TARGET) tests/r2i

test_headers: $(TARGET)
	@tests/run_headers.sh $(TARGET) tests/headers

test_import: $(TARGET)
	@tests/run_import.sh $(TARGET) tests/import

test_cimport: $(TARGET)
	@tests/run_import.sh $(TARGET) tests/cimport

test_dwarf: $(TARGET)
	@tests/run_dwarf.sh $(TARGET) tests/dwarf

test-perturb: $(TARGET)
	@MALLOC_PERTURB_=165 tests/run_suite.sh $(TARGET) --dump-destroy tests/destroy
	@MALLOC_PERTURB_=165 tests/run_suite.sh $(TARGET) --dump-ir tests/ir

test_defer_oracle: $(TARGET)
	@tests/run_defer_oracle.sh $(TARGET) tests/asm

test_tracked_oracle: $(TARGET)
	@tests/run_tracked_oracle.sh $(TARGET) tests/asm

bench: $(TARGET)
	@tests/run_asm.sh $(TARGET) tests/asm

-include $(DEP)

clean:
	rm -rf build/
