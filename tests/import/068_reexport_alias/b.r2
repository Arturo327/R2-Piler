module "b";
import "a";
pub fn fb (x : i64) : i64 { return a::fa(x) * 2; }
