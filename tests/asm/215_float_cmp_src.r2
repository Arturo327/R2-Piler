pub fn main() : i64 {
	var nan : f64 = 0.0 / 0.0;
	var z : f64 = 0.0;
	var nz : f64 = -0.0;
	var r : i64 = 0;
	if (nan == nan) { r = r + 1; }
	if (nan != nan) { r = r + 2; }
	if (nan < 1.0) { r = r + 4; }
	if (nan >= 1.0) { r = r + 8; }
	if (z == nz) { r = r + 16; }
	if (nz < z) { r = r + 32; }
	if (nz <= z) { r = r + 64; }
	if (z >= nz) { r = r + 128; }
	return r;
}
