from "stdlib" import malloc, free;

var seen : i64 = 0;

pub fn make (v : i64) : own(free) ptr i64 {
	var p : ptr i64 = malloc(8) as ptr i64;
	@p = v;
	defer (p) {
		seen = seen * 10 + @p;
		free(p);
	}
	return p;
}

pub fn makeq (v : i64) : own(free) ptr i64 {
	var _p : ptr i64 = malloc(8) as ptr i64;
	@_p = v;
	defer (_p) {
		seen = seen * 10 + @_p;
		free(_p);
	}
	return _p;
}

pub fn makez (v : i64) : own(free) ptr i64 {
	var p : ptr i64 = malloc(8) as ptr i64;
	@p = v;
	defer (p) free(p);
	return p;
}

pub fn main () : i64 {
	var q : ptr i64 = make(1);
	var w : ptr i64 = makeq(2);
	var z : ptr i64 = makez(3);
	return @q + @w + @z - 6;
}
