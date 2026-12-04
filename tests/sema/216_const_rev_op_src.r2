class C {
  x : i64;
  init (self, v : i64) { self.x = v; }
  op + (self, k : i64) : C { return C(self.x + k); }
}

pub fn main () : i64 {
  var c : const C = C(1);
  var r : C = 3 + c;
  return r.x;
}
