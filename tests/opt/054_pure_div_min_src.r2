fn divmin (a : i64, b : i64) : i64 {
  return a / b;
}

fn modmin (a : i64, b : i64) : i64 {
  return a % b;
}

pub fn main() : i64 {
  return divmin(-9223372036854775807 - 1, -1) + modmin(-9223372036854775807 - 1, -1);
}
