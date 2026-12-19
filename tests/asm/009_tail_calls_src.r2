// OPT: tail calls (leave+jmp vs call+ret) with shallow depth.
// `f039_count`/`f039_tick` end in `return f(...)` with <=6 args and same ret type, so the
// backend emits `leave; jmp __r2_f` (no new frame per step). The small depths
// below (1000/500) verify the tail-call semantics and the `jmp` shape via grep
// but no longer probe deep-stack overflow (that needs ~1M nested steps).
// `f039_wrap6` covers the argc==6 boundary (still tail). `011` stays non-tail by design.
// grep: `jmp __r2_count` and `jmp __r2_tick` present, no `call __r2_count` in a loop.
fn f039_count(n : i64, acc : i64) : i64 {
	if (n <= 0) {
		return acc;
	}
	return f039_count(n - 1, acc + 1);
}
fn f039_tick(n : i64) {
	if (n <= 0) {
		return;
	}
	f039_tick(n - 1);
}
fn f039_add6(a : i64, b : i64, c : i64, d : i64, e : i64, f : i64) : i64 {
	return a + b + c + d + e + f;
}
fn f039_wrap6(n : i64) : i64 {
	if (n <= 0) {
		return 0;
	}
	return f039_add6(1, 1, 1, 1, 1, n);
}
pub fn f039_main() : i64 {
	if (f039_count(1000, 0) != 1000) {
		return 1;
	}
	f039_tick(500);
	if (f039_wrap6(7) != 12) {
		return 2;
	}
	return 0;
}

// OPT: tail-call boundary. `f049_wrap7` ends in `return f049_add7(...)` with 7 args but
// has a single parameter, so it only has 0 incoming stack slots and the 7th
// argument does not fit: this must stay a real `call` (7th arg on the stack)
// instead of `leave; jmp`. A wrapper with >= 7 params does tail-call it
// (fixture 092).
// f049_wrap7(7) = 1 + 1 + 1 + 1 + 1 + 1 + 7 = 13.
// grep: `call __r2_add7` present, no `jmp __r2_add7`.
fn f049_add7(a : i64, b : i64, c : i64, d : i64, e : i64, f : i64, g : i64) : i64 {
	return a + b + c + d + e + f + g;
}
fn f049_wrap7(n : i64) : i64 {
	if (n <= 0) {
		return 0;
	}
	return f049_add7(1, 1, 1, 1, 1, 1, n);
}
pub fn f049_main() : i64 {
	if (f049_wrap7(7) == 13) {
		return 0;
	}
	return 1;
}

// P2: tail call con 7 argumentos (el séptimo va en pila). `f091_sum7` tiene 7
// parámetros, así que dispone de un slot entrante (avail = 1) y el self-tail
// se compila a `jmp .LS` escribiendo `acc` en su propio slot de pila: sin
// `call` y sin crecer la pila.
fn f091_sum7(n : i64, a : i64, b : i64, c : i64, d : i64, e : i64, acc : i64) : i64 {
	if (n <= 0) {
		return acc + a + b + c + d + e;
	}
	return f091_sum7(n - 1, a, b, c, d, e, acc + n);
}

pub fn f091_main() : i64 {
	// sum(1..1000) = 500500, más a+b+c+d+e = 15.
	if (f091_sum7(1000, 1, 2, 3, 4, 5, 0) != 500515) { return 1; }
	return 0;
}

// P2: wrapper de 7 parámetros que tail-llama a otra función de 7 parámetros.
// El 7º argumento (`g + n`) se escribe en el área entrante antes del
// `leave; jmp` (avail = 1, extra = 1).
fn f092_add7(a : i64, b : i64, c : i64, d : i64, e : i64, f : i64, g : i64) : i64 {
	return a + b + c + d + e + f + g;
}

fn f092_wrap7(n : i64, a : i64, b : i64, c : i64, d : i64, e : i64, g : i64) : i64 {
	if (n <= 0) { return g; }
	return f092_add7(n, a, b, c, d, e, g + n);
}

pub fn f092_main() : i64 {
	if (f092_wrap7(5, 1, 2, 3, 4, 5, 0) != 25) { return 1; }
	if (f092_wrap7(1, 10, 20, 30, 40, 50, 60) != 212) { return 2; }
	return 0;
}

// P2: límite del área entrante. `f093_wrap8` tiene 7 parámetros (avail = 1) pero
// llama a `f093_add8` con 8 argumentos (extra = 2), así que no cabe y la llamada
// debe seguir siendo un `call` real con sus 2 argumentos de pila.
fn f093_add8(a : i64, b : i64, c : i64, d : i64, e : i64, f : i64, g : i64,
		h : i64) : i64 {
	return a + b + c + d + e + f + g + h;
}

fn f093_wrap8(n : i64, a : i64, b : i64, c : i64, d : i64, e : i64, f : i64) : i64 {
	if (n <= 0) { return 0; }
	return f093_add8(1, a, b, c, d, e, f, n);
}

pub fn f093_main() : i64 {
	if (f093_wrap8(3, 10, 20, 30, 40, 50, 60) != 214) { return 1; }
	if (f093_wrap8(0, 10, 20, 30, 40, 50, 60) != 0) { return 2; }
	return 0;
}

pub fn main() : i64 {
	if ((f039_main() & 255) != 0) { return 1; }
	if ((f049_main() & 255) != 0) { return 2; }
	if ((f091_main() & 255) != 0) { return 3; }
	if ((f092_main() & 255) != 0) { return 4; }
	if ((f093_main() & 255) != 0) { return 5; }
	return 0;
}
