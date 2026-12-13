// std/core.r2 — memoria, conversiones, entorno, errno y proceso.
//
// Todo lo básico de proceso en un solo dominio: memoria, texto a número,
// entorno y errno, para no abrir varios módulos para hacer lo habitual.
// `std.r2` ofrece las mismas funciones en el namespace plano `std::`.
//
// Uso:
//   import "core";                 core::malloc(16)
//   from "core" import malloc, free, last;

module "core";

// memoria dinámica
pub extern fn malloc (n : u64) : own ptr void;
pub extern fn calloc (n : u64, size : u64) : own ptr void;
pub extern fn realloc (p : consume ptr void, n : u64) : own ptr void;
pub extern fn reallocarray (p : consume ptr void, nmemb : u64, size : u64) : own ptr void;
pub extern fn free (p : consume ptr void) : void;

allocator malloc;
deallocator free;

// cadenas y memoria en bruto (las funciones de texto están en `str`)
pub extern fn strdup (s : borrow ptr i8) : own ptr i8;
pub extern fn strndup (s : borrow ptr i8, n : u64) : own ptr i8;
pub extern fn getline (lineptr : ptr own ptr i8, n : borrow ptr u64, stream : borrow ptr void) : i64;
pub extern fn asprintf (strp : ptr own ptr i8, fmt : borrow ptr i8, ...) : i32;

// conversiones de texto a número
pub extern fn atoi (s : borrow ptr i8) : i32;
pub extern fn atol (s : borrow ptr i8) : i64;
pub extern fn strtol (s : borrow ptr i8, end : borrow ptr ptr i8, base : i32) : i64;
pub extern fn strtoul (s : borrow ptr i8, end : borrow ptr ptr i8, base : i32) : u64;
pub extern fn strtoll (s : borrow ptr i8, end : borrow ptr ptr i8, base : i32) : i64;
pub extern fn strtoull (s : borrow ptr i8, end : borrow ptr ptr i8, base : i32) : u64;
pub extern fn strtod (s : borrow ptr i8, end : borrow ptr ptr i8) : f64;
pub extern fn strtof (s : borrow ptr i8, end : borrow ptr ptr i8) : f32;

// entorno
pub extern fn getenv (name : borrow ptr i8) : ptr i8;
pub extern fn setenv (name : borrow ptr i8, value : borrow ptr i8, overwrite : i32) : i32;
pub extern fn unsetenv (name : borrow ptr i8) : i32;

// ordenación C (en R2 usa `sort`)
pub extern fn qsort (base : borrow ptr void, n : u64, size : u64, cmp : borrow ptr fn(a : ptr void, b : ptr void) : i32) : void;
pub extern fn bsearch (key : borrow ptr void, base : borrow ptr void, n : u64, size : u64, cmp : borrow ptr fn(a : ptr void, b : ptr void) : i32) : ptr void;

// errno de glibc (macro `errno` -> `__errno_location()`)
pub extern fn __errno_location () : ptr i32;
pub extern fn strerror (errnum : i32) : ptr i8;

pub fn last () : i32 { return @__errno_location(); }

pub fn clear () : void { @__errno_location() = 0; }

// mensaje estático de libc; no se libera
pub fn message (code : i32) : ptr i8 { return strerror(code); }

// proceso
pub extern fn atexit (cb : borrow ptr fn() : void) : i32;
pub extern fn system (cmd : borrow ptr i8) : i32;
pub extern fn exit (code : i32) : void;
pub extern fn abort () : void;
