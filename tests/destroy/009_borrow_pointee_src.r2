from "stdlib" import malloc, free;

fn bad_borrow (pp : ptr borrow ptr i64) : void {
	free(@pp as ptr void);
}

fn ok_borrow (pp : ptr borrow ptr i64) : i64 {
	return @@pp;
}

fn quiet_borrow (_pp : ptr borrow ptr i64) : void {
	free(@_pp as ptr void);
}

pub fn main () : i64 {
	var p : ptr i64 = malloc(8) as ptr i64;
	@p = 3;
	var r : i64 = ok_borrow($p);
	bad_borrow($p);
	quiet_borrow($p);
	free(p as ptr void);
	return r - 3;
}
