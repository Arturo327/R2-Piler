import "core";
from "core" import malloc, free;
var hits : i64 = 0;
var gv : i64 = 1;
fn rel1 (pp : ptr consume ptr i64) : void { free(@pp as ptr void); hits += 1; }
fn rel2 (pp : ptr consume ptr i64) : void { free(@pp as ptr void); hits += 10; }
pub fn main () : i64 {
	var fp : ptr fn (pp : ptr ptr i64) : void = gv > 0 ? rel1 : rel2;
	var p : ptr i64 = malloc(8) as ptr i64;
	@p = 7;
	fp($p);
	p = NULL;
	return hits;
}