# R2-Piler

A small compiler for the (invented) **R2-Lang** language, written in C.

R2-Piler compiles a `.r2` source file to x86-64 assembly that links with
`gcc`; there is no runtime library to ship.

---

## Status

R2-Piler is a work in progress, but the implemented subset is usable and well
tested.

The only working backend is **x86-64**; ARM, RISC-V and the interpreter are
not implemented.

The test suite currently has 872 fixtures covering the compiler stages and
language features, including 108 end-to-end assembly programs.

See **Features** below for a language overview, and [LANGUAGE.md](LANGUAGE.md)
for the full specification.

---

## Features

- Statically and strongly typed imperative language: eight integer types
  (`i8` to `u64`, with `char` as an alias of `i8`), IEEE 754 `f32`/`f64`,
  explicit `as` casts and implicit widening only when no value can be lost.
- Blocks, `if`/`elif`/`else`, `while`, `do`-`while`, `for` (including
  index loops over arrays and slices), `switch` and `return`, plus top-level
  functions with recursion, references and default arguments.
- Pointers and string literals, arrays and slices of any rank, structs,
  unions and bitfields with C-like layout.
- Classes with methods, initializers, destructors, overloaded operators,
  single inheritance and `virtual` dispatch.
- Heap allocation with `new`/`delete`, automatic destruction at the last use,
  `defer` and ownership markers.
- Function and method overloading, including class constructors and
  operators.
- Modules, imports and visibility (`pub`/`export`), with `extern` and
  `import C` for C interoperability and C/C++ headers for exported APIs.
- Short-circuit `&&`/`||`, the ternary `cond ? a : b`, and diagnostics with
  `file:line:column` positions.
- x86-64 output with optimization levels, source-level debug information and
  inspection options (see `--help`).

---

## Requirements

- A C compiler (the Makefile defaults to `gcc`).
- `make`.
- The libclang development files (`libclang-dev` on Debian/Ubuntu) to read C
  headers from `import C`.

---

## Quick Start

```bash
git clone https://github.com/Arturo327/R2-Piler
cd R2-Piler
make
./build/r2p prog.r2      # writes prog.s
gcc prog.s -o prog
./prog; echo $?          # exit code = value returned by main
```

A plain compile writes assembly next to the source file. Modules are
compiled one at a time and linked afterwards. Run `./build/r2p --help` for
all options, including output paths, module directories, optimization levels,
debug information and inspection options.

A minimal program:

```r2
pub fn main () : i64
{
	return 42;
}
```

---

## Language

R2-Lang is an invented language; see [LANGUAGE.md](LANGUAGE.md) for the full
specification, the grammar, the semantics of each type/operator and the
current limitations.

---

## Architecture

```
src/
├── arena/      memory management
├── cimport/    C header reading
├── codegen/    x86-64 code generation
├── destroy/    automatic destruction and defer analysis
├── error/      diagnostics
├── header/     C/C++ header generation
├── imports/    module import handling
├── ir/         intermediate representation and optimizer
├── lexer/      tokenizer
├── mangle/     symbol naming
├── parser/     syntax analysis
├── r2i/        module interfaces
├── sema/       type checking
└── util/       shared helpers
```

### Pipeline

```
source -> lexer -> parser -> imports -> semantic analysis -> IR -> destroy -> optimizer -> x86-64 asm
```

An error in a stage stops compilation; warnings do not. Optimization never
changes the behavior of a well-defined program.

---

## License

MIT
