import "core";
import "base";
pub class CB2 { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { base::acc = base::acc * 10 + self.x; } }
pub var gb2 : const ptr CB2 = new CB2(3);
