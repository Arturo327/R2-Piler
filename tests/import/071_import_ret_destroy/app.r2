import "core";
import "lib";

struct Holder { p : ptr lib::B; }
var g : ptr lib::B = NULL;

fn f_auto () : i64 { var p : ptr lib::B = lib::make(); return p.x; }
fn f_delete () : i64 { var p : ptr lib::B = lib::make(); delete p; return 0; }
fn f_drop () : i64 { var p : ptr lib::B = lib::make(); drop p; return 0; }
fn f_defer () : i64 { var p : ptr lib::B = lib::make(); defer (p) {} return p.x; }
fn f_chain () : i64 { var p : ptr lib::B = lib::make2(); return p.x; }
fn f_field () : i64 {
	var h : Holder = {.p = lib::make()};
	return h.p.x;
}
fn f_global () : i64 {
	g = lib::make();
	g = lib::make();
	return g.x;
}

pub fn main () : i64 {
	lib::zero();
	if (f_auto() != 3 || lib::hits != 21) return 1;
	lib::zero();
	if (f_delete() != 0 || lib::hits != 21) return 2;
	lib::zero();
	if (f_drop() != 0 || lib::hits != 21) return 3;
	lib::zero();
	if (f_defer() != 3 || lib::hits != 21) return 4;
	lib::zero();
	if (f_chain() != 3 || lib::hits != 21) return 5;
	lib::zero();
	if (f_field() != 3 || lib::hits != 21) return 6;
	lib::zero();
	if (f_global() != 3 || lib::hits != 21) return 7;
	return 0;
}
