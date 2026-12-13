// std/str.r2 — texto: `string.h`, `ctype.h` y la vista `Str`.
//
// Un solo import para medir, comparar, buscar, copiar memoria, clasificar
// caracteres y usar la vista `Str` (puntero + longitud). `Str` es una vista
// NO PROPIETARIA: no libera nada; el buffer sigue siendo de quien lo creó.
//
// Uso:
//   import "str";                  str::strlen("hola")
//   from "str" import Str, of, equals;

module "str";

// cadenas
pub extern fn strlen (s : borrow ptr i8) : u64;
pub extern fn strnlen (s : borrow ptr i8, n : u64) : u64;
pub extern fn strcmp (a : borrow ptr i8, b : borrow ptr i8) : i32;
pub extern fn strncmp (a : borrow ptr i8, b : borrow ptr i8, n : u64) : i32;
pub extern fn strcasecmp (a : borrow ptr i8, b : borrow ptr i8) : i32;
pub extern fn strncasecmp (a : borrow ptr i8, b : borrow ptr i8, n : u64) : i32;
pub extern fn strcpy (dst : borrow ptr i8, src : borrow ptr i8) : ptr i8;
pub extern fn strncpy (dst : borrow ptr i8, src : borrow ptr i8, n : u64) : ptr i8;
pub extern fn strcat (dst : borrow ptr i8, src : borrow ptr i8) : ptr i8;
pub extern fn strncat (dst : borrow ptr i8, src : borrow ptr i8, n : u64) : ptr i8;
pub extern fn strchr (s : borrow ptr i8, c : i32) : ptr i8;
pub extern fn strrchr (s : borrow ptr i8, c : i32) : ptr i8;
pub extern fn strstr (s : borrow ptr i8, sub : borrow ptr i8) : ptr i8;
pub extern fn strtok (s : ptr i8, delim : borrow ptr i8) : ptr i8;
pub extern fn strtok_r (s : ptr i8, delim : borrow ptr i8, save : borrow ptr ptr i8) : ptr i8;

// memoria en bruto
pub extern fn memchr (s : borrow ptr void, c : i32, n : u64) : ptr void;
pub extern fn memrchr (s : borrow ptr void, c : i32, n : u64) : ptr void;
pub extern fn memcpy (dst : borrow ptr void, src : borrow ptr void, n : u64) : ptr void;
pub extern fn memmove (dst : borrow ptr void, src : borrow ptr void, n : u64) : ptr void;
pub extern fn memset (dst : borrow ptr void, c : i32, n : u64) : ptr void;
pub extern fn memcmp (a : borrow ptr void, b : borrow ptr void, n : u64) : i32;

// clasificación de caracteres (ctype.h); el parámetro es i32 como en C
pub extern fn isalpha (c : i32) : i32;
pub extern fn isdigit (c : i32) : i32;
pub extern fn isalnum (c : i32) : i32;
pub extern fn isupper (c : i32) : i32;
pub extern fn islower (c : i32) : i32;
pub extern fn isspace (c : i32) : i32;
pub extern fn isblank (c : i32) : i32;
pub extern fn iscntrl (c : i32) : i32;
pub extern fn isgraph (c : i32) : i32;
pub extern fn isprint (c : i32) : i32;
pub extern fn ispunct (c : i32) : i32;
pub extern fn isxdigit (c : i32) : i32;
pub extern fn toupper (c : i32) : i32;
pub extern fn tolower (c : i32) : i32;

// vista de cadena con longitud
pub struct Str {
	buf : ptr i8;
	len : i64;
}

pub fn of (s : borrow ptr i8) : Str
{
	var r : Str;
	r.buf = s;
	r.len = strlen(s) as i64;
	return r;
}

pub fn length (s : Str) : i64 { return s.len; }

pub fn cstr (s : Str) : ptr i8 { return s.buf; }

// la vista puede no terminar en NUL (slice): se compara solo `len` bytes
pub fn equals (s : Str, other : borrow ptr i8) : i64
{
	var n : i64 = strlen(other) as i64;
	return n == s.len && strncmp(s.buf, other, s.len as u64) == 0;
}

pub fn compare (s : Str, other : borrow ptr i8) : i64
{
	var n : i64 = strlen(other) as i64;
	var take : i64 = s.len;
	if (n < take) take = n;
	var c : i64 = strncmp(s.buf, other, take as u64) as i64;
	return c != 0 ? c : s.len - n;
}

pub fn find (s : Str, c : i8) : i64
{
	var i : i64 = 0;
	while (i < s.len) {
		if (s.buf[i] == c) return i;
		i++;
	}
	return -1;
}

// `start` y `stop` deben estar en rango
pub fn slice (s : Str, start : i64, stop : i64) : Str
{
	var r : Str;
	r.buf = s.buf + start;
	r.len = stop - start;
	return r;
}
