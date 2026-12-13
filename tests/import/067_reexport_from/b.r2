module "b";
from "a" import *;
pub fn fb (x : i64) : i64 { return fa(x) * 2; }
