from "stdlib" import malloc, free;

pub fn myfree (p : ptr i64) : void {
	free(p as ptr void);
}

pub fn make_slot () : ptr own(myfree) ptr i64 {
	var slot : ptr ptr i64 = malloc(8) as ptr ptr i64;
	var inner : ptr i64 = malloc(8) as ptr i64;
	@inner = 7;
	@slot = inner;
	return slot;
}

pub fn main () : i64 {
	var s : ptr ptr i64 = make_slot();
	if (@@s != 7) return 1;
	return 0;
}
