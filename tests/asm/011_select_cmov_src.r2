// OPT: SELECT basic (generic + fused) on straight-line calls.
// `f052_pickv` (cond variable) lowers to `testq %rdx + cmove`;
// `f052_pickc` (`a < b`) fuses to `cmpq + cmovge`; `f052_pickm` mixes a local arm
// with a literal arm (`else 99`). O0/O1 emit classic branches
// (`cmp $0 + je` / `cmp + jge` + `jmp` + labels) instead.
// Each helper calls `f052_opaque(0)` so O2 cannot inline it away (else the
// const call args would fold the select into a MOVE and the `cmov`
// would vanish); main only checks results.
// grep O2: `cmove` (f052_pickv/f052_pickm) and `cmovge` (f052_pickc) present;
// grep O0/O1: no `cmov` at all.
fn f052_opaque(x : i64) : i64 {
	return x;
}
fn f052_pickv(c : i64, a : i64, b : i64) : i64 {
	f052_opaque(0);
	var r : i64 = 0;
	if (c) {
		r = a;
	} else {
		r = b;
	}
	return r;
}
fn f052_pickc(a : i64, b : i64, x : i64, y : i64) : i64 {
	f052_opaque(0);
	var r : i64 = 0;
	if (a < b) {
		r = x;
	} else {
		r = y;
	}
	return r;
}
fn f052_pickm(c : i64, a : i64) : i64 {
	f052_opaque(0);
	var r : i64 = 0;
	if (c) {
		r = a;
	} else {
		r = 99;
	}
	return r;
}
pub fn f052_main() : i64 {
	if (f052_pickv(1, 10, 20) != 10) {
		return 1;
	}
	if (f052_pickv(0, 10, 20) != 20) {
		return 1;
	}
	if (f052_pickv(7, -5, 5) != -5) {
		return 1;
	}
	if (f052_pickv(0, -5, 5) != 5) {
		return 1;
	}
	if (f052_pickc(3, 9, 100, 200) != 100) {
		return 1;
	}
	if (f052_pickc(9, 3, 100, 200) != 200) {
		return 1;
	}
	if (f052_pickm(1, 42) != 42) {
		return 1;
	}
	if (f052_pickm(0, 42) != 99) {
		return 1;
	}
	return 0;
}

// OPT: SELECT without else (else keeps the previous value).
// `f053_keep` (`if (c) r = 10;`, cond variable) lowers to `testq + cmove`
// with the else arm wired to the incoming `r`; `f053_keepc` (`if (a == b)`)
// fuses to `cmpq + cmovne`. O0/O1 f053_keep the branch (`je` + `jmp`).
// Helpers call `f053_opaque(0)` so O2 cannot inline them (const args would
// fold the select away); main checks kept vs overwritten values.
// grep O2: `cmove` (f053_keep) and `cmovne` (f053_keepc) present;
// grep O0/O1: no `cmov` at all.
fn f053_opaque(x : i64) : i64 {
	return x;
}
fn f053_keep(c : i64, v : i64) : i64 {
	f053_opaque(0);
	var r : i64 = v;
	if (c) {
		r = 10;
	}
	return r;
}
fn f053_keepc(a : i64, b : i64, v : i64) : i64 {
	f053_opaque(0);
	var r : i64 = v;
	if (a == b) {
		r = 77;
	}
	return r;
}
pub fn f053_main() : i64 {
	if (f053_keep(1, 5) != 10) {
		return 1;
	}
	if (f053_keep(0, 5) != 5) {
		return 1;
	}
	if (f053_keep(0, -3) != -3) {
		return 1;
	}
	if (f053_keep(1, -3) != 10) {
		return 1;
	}
	if (f053_keepc(4, 4, 9) != 77) {
		return 1;
	}
	if (f053_keepc(4, 5, 9) != 9) {
		return 1;
	}
	if (f053_keepc(0, 1, -8) != -8) {
		return 1;
	}
	if (f053_keepc(5, 5, 0) != 77) {
		return 1;
	}
	return 0;
}

// OPT: SELECT fused cmp+cmovcc over signed, unsigned and narrow types.
// Each helper's pure comparison evaluates late, so `make_cmp_instr`
// fuses it with the select: `a > b` (i64) -> `cmpq + cmovle`,
// `a < b` (u64) -> `cmpq + cmovae` (unsigned), `a == b` -> `cmovne`,
// narrow `a > b` (i8) -> `cmpb + cmovle`, narrow `a < b` (u16) ->
// `cmpw + cmovae`. O0/O1 materialize the compare (`setcc`) and branch
// (`jcc` + `jmp`). Helpers call `f054_opaque(0)` to block O2 inlining.
// grep O2: `cmovle`, `cmovae`, `cmovne` each present (5 `cmov` total);
// grep O0/O1: no `cmov` at all.
fn f054_opaque(x : i64) : i64 {
	return x;
}
fn f054_pickgt(a : i64, b : i64, x : i64, y : i64) : i64 {
	f054_opaque(0);
	var r : i64 = 0;
	if (a > b) {
		r = x;
	} else {
		r = y;
	}
	return r;
}
fn f054_pickult(a : u64, b : u64, x : u64, y : u64) : u64 {
	f054_opaque(0);
	var r : u64 = 0 as u64;
	if (a < b) {
		r = x;
	} else {
		r = y;
	}
	return r;
}
fn f054_pickeq(a : i64, b : i64, x : i64, y : i64) : i64 {
	f054_opaque(0);
	var r : i64 = 0;
	if (a == b) {
		r = x;
	} else {
		r = y;
	}
	return r;
}
fn f054_pick8(a : i8, b : i8, x : i8, y : i8) : i8 {
	f054_opaque(0);
	var r : i8 = 0 as i8;
	if (a > b) {
		r = x;
	} else {
		r = y;
	}
	return r;
}
fn f054_picku16(a : u16, b : u16, x : u16, y : u16) : u16 {
	f054_opaque(0);
	var r : u16 = 0 as u16;
	if (a < b) {
		r = x;
	} else {
		r = y;
	}
	return r;
}
pub fn f054_main() : i64 {
	if (f054_pickgt(9, 3, 11, 22) != 11) {
		return 1;
	}
	if (f054_pickgt(3, 9, 11, 22) != 22) {
		return 1;
	}
	if ((f054_pickult(3 as u64, 9 as u64, 30 as u64, 40 as u64) as i64) != 30) {
		return 1;
	}
	if ((f054_pickult(9 as u64, 3 as u64, 30 as u64, 40 as u64) as i64) != 40) {
		return 1;
	}
	if (f054_pickeq(7, 7, 50, 60) != 50) {
		return 1;
	}
	if (f054_pickeq(7, 8, 50, 60) != 60) {
		return 1;
	}
	if ((f054_pick8(5 as i8, 2 as i8, 70 as i8, 80 as i8) as i64) != 70) {
		return 1;
	}
	if ((f054_pick8(2 as i8, 5 as i8, 70 as i8, 80 as i8) as i64) != 80) {
		return 1;
	}
	if ((f054_picku16(10 as u16, 20 as u16, 300 as u16, 400 as u16) as i64) != 300) {
		return 1;
	}
	if ((f054_picku16(20 as u16, 10 as u16, 300 as u16, 400 as u16) as i64) != 400) {
		return 1;
	}
	return 0;
}

// OPT: SELECT in a small loop body (cmov vs branches per iteration).
// Each of the 800 iterations picks `v = 3` for odd `i` else `v = 7`
// via `(i & 1) != 0`; O2 fuses it to `andq + cmpq $0 + cmove` with no
// branch in the body, while O0/O1 emit `cmpq $0 + je + jmp` per iter.
// s = 400 odd * 3 + 400 even * 7 = 1200 + 2800 = 4000, so O2 measures
// fewer Ir than O0/O1 with the same exit code.
// grep O2 loop body: `cmove` present, no `je .L` between `andq` and `addq`;
// grep O0/O1 loop body: `je` + `jmp` present, no `cmov`.
pub fn f055_main() : i64 {
	var s : i64 = 0;
	for (var i : i64 = 0; i < 800; i = i + 1) {
		var v : i64 = 0;
		if ((i & 1) != 0) {
			v = 3;
		} else {
			v = 7;
		}
		s = s + v;
	}
	if (s == 4000) {
		return 0;
	}
	return 1;
}

pub fn main() : i64 {
	if ((f052_main() & 255) != 0) { return 1; }
	if ((f053_main() & 255) != 0) { return 2; }
	if ((f054_main() & 255) != 0) { return 3; }
	if ((f055_main() & 255) != 0) { return 4; }
	return 0;
}
