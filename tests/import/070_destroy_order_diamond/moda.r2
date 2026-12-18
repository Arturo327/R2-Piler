import "core";
import "base";
pub class CA { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { base::acc = base::acc * 10 + self.x; } }
pub var ga : const ptr CA = new CA(2);
