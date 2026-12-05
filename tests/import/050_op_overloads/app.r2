module "app";

import "ovlops";

pub fn main () : i64 {
	var a : ovlops::V = ovlops::V(3);
	var b : ovlops::V = ovlops::V(4);
	var c : ovlops::V = a + b;
	var d : ovlops::V = a + 10;
	var e : ovlops::V = ovlops::V();
	var x : i64 = a[0];
	var y : i64 = a[1, 2];
	return c.v + d.v + e.v + x * 10 + y;
}
