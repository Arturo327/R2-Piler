import "stdlib";

fn sink (_q : ptr i64) : void { }

fn f (p : borrow ptr i64) : void {
	defer (p) sink (p);
}

pub fn main () : i64 {
	var p : ptr i64 = stdlib::malloc (8);
	f (p);
	return 0;
}
