// std/math.r2 — números y tiempo.
//
// Reúne las operaciones enteras y en coma flotante de `<stdlib.h>`/`<math.h>`
// con el reloj de `<time.h>`. libm no se enlaza por defecto: el `.r2i` lo
// declara con `depends "m"` y `std/Makefile` pasa `-lm`.
//
// Uso:
//   import "math";                 math::sqrt(9.0)
//   from "math" import time, Tm;

module "math";

depends "m";

// valor absoluto y generador pseudoaleatorio
pub extern fn abs (x : i32) : i32;
pub extern fn labs (x : i64) : i64;
pub extern fn llabs (x : i64) : i64;
pub extern fn rand () : i32;
pub extern fn srand (seed : u32) : void;

// coma flotante (libm); las variantes `f` trabajan en f32
pub extern fn fabs (x : f64) : f64;
pub extern fn sqrt (x : f64) : f64;
pub extern fn pow (x : f64, y : f64) : f64;
pub extern fn floor (x : f64) : f64;
pub extern fn ceil (x : f64) : f64;
pub extern fn fmod (x : f64, y : f64) : f64;
pub extern fn log (x : f64) : f64;
pub extern fn exp (x : f64) : f64;
pub extern fn sin (x : f64) : f64;
pub extern fn cos (x : f64) : f64;
pub extern fn fabsf (x : f32) : f32;
pub extern fn sqrtf (x : f32) : f32;

// reloj
pub extern fn time (out : borrow ptr i64) : i64;
pub extern fn clock () : i64;
pub extern fn gettimeofday (tv : borrow ptr void, tz : borrow ptr void) : i32;
pub extern fn nanosleep (req : borrow ptr void, rem : borrow ptr void) : i32;
pub extern fn difftime (end : i64, begin : i64) : f64;

// `struct tm` de glibc en x86-64 (LP64): 9 campos i32, relleno de 4 bytes,
// gmtoff (long) y zone (char*): 56 bytes en total.
pub struct Tm {
	tm_sec : i32;
	tm_min : i32;
	tm_hour : i32;
	tm_mday : i32;
	tm_mon : i32;
	tm_year : i32;
	tm_wday : i32;
	tm_yday : i32;
	tm_isdst : i32;
	tm_gmtoff : i64;
	tm_zone : ptr i8;
}

pub extern fn strftime (dst : borrow ptr i8, n : u64, fmt : borrow ptr i8, tm : borrow ptr void) : u64;
pub extern fn mktime (tm : borrow ptr void) : i64;
pub extern fn localtime (t : borrow ptr i64) : ptr Tm;
pub extern fn gmtime (t : borrow ptr i64) : ptr Tm;
pub extern fn asctime (tm : borrow ptr Tm) : ptr i8;
