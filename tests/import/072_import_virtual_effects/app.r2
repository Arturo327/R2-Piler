import "core";
import "lib";

fn f_virt () : i64 {
	var p : ptr lib::B = lib::make();
	return p.get();
}

fn f_die () : i64 {
	var p : ptr lib::B = lib::make();
	p.die();
	return 0;
}

fn f_wipe () : i64 {
	var p : ptr lib::B = lib::make();
	p.wipe();
	return 0;
}

fn f_touch () : i64 {
	var p : ptr lib::B = lib::make();
	return p.touch();
}

fn f_direct () : i64 {
	var p : ptr lib::C = new lib::C(7);
	return p.touch();
}

fn f_cdie () : i64 {
	var p : ptr lib::C = new lib::C(7);
	p.die();
	return 0;
}

fn f_cwipe () : i64 {
	var p : ptr lib::C = new lib::C(7);
	p.wipe();
	return 0;
}

pub fn main () : i64 {
	lib::zero();
	if (f_virt() != 4 || lib::hits != 21) return 1;
	lib::zero();
	if (f_die() != 0 || lib::hits != 21) return 2;
	lib::zero();
	if (f_wipe() != 0 || lib::hits != 21) return 3;
	lib::zero();
	if (f_touch() != 4 || lib::hits != 21) return 4;
	lib::zero();
	if (f_direct() != 8 || lib::hits != 5) return 5;
	lib::zero();
	if (f_cdie() != 0 || lib::hits != 5) return 6;
	lib::zero();
	if (f_cwipe() != 0 || lib::hits != 5) return 7;
	return 0;
}
