import "core";

var seen : i64 = 0;

fn mark (v : i64) : void { seen = seen * 10 + v; }

fn finish () : void { core::exit(seen as i32); }

defer finish();
defer mark(2);

pub fn main () : i64 {
	mark(3);
	return 0;
}
