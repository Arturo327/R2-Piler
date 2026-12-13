from "core" import malloc, free;

fn fill (pp : ptr own ptr i64) : void {
	@pp = malloc(8);
	@@pp = 7;
}

pub fn main () : i64 {
	var a : ptr i64 = malloc(8);
	@a = 3;
	fill($a);
	var v : i64 = @a;
	return v;
}
