from "stdlib" import malloc, free;

pub fn myfree (p : ptr i64) : void {
	free(p as ptr void);
}

pub fn take2 (p : own(myfree) ptr i64) : void {
	myfree(p);
}

fn drop_priv (p : consume ptr i64) : void {
	free(p as ptr void);
}

pub fn read (p : borrow ptr i64) : i64 {
	return @p;
}

pub fn read_own (p : own ptr i64) : i64 {
	return @p;
}

pub fn main () : i64 {
	var a : ptr i64 = malloc(8) as ptr i64;
	var b : ptr i64 = malloc(8) as ptr i64;
	var c : ptr i64 = malloc(8) as ptr i64;
	@a = 5;
	@b = 6;
	@c = 7;
	var d : ptr i64 = malloc(8) as ptr i64;
	@d = 1;
	var r : i64 = read(c) + read_own(d);
	take2(a);
	drop_priv(b);
	return r - 8;
}
