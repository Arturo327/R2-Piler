module "app";

import "ovl";
from "ovl" import kind, Box;

pub fn main () : i64 {
	var b : ovl::Box = ovl::Box(5);
	var c : Box = Box(1);

	return ovl::kind(1) * 10 + kind(2 as i32) + b.get() + c.get(2);
}