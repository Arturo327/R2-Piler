import "core";
extern fn _exit (code : i32) : void;
pub var acc : i64 = 0;
pub class CB { x : i64; init (self, v : i64) { self.x = v; } destroy (self) { acc = acc * 10 + self.x; _exit(acc as i32); } }
pub var gb : const ptr CB = new CB(1);
