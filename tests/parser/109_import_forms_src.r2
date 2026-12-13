import "a", "b" as b2,;
from "m" import (
    *,
    a,
    b as c,
);
from "m" import plain;
module "ctx109";
pub type T = i64;
fn priv_local (x : i64) : i64 { return x; }
pub fn main () : i64 {
    var case : i64 = 1;
    var default : i64 = 2;
    var pub : i64 = 3;
    return case + default + pub + priv_local(0);
}
