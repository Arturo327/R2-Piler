var big : i64 = 5000000000;
var neg : i64 = -7;
var ubig : u64 = 5000000000;
var udiv : u64 = 3;

pub fn main() : i64 {
	var q : i64 = big / neg;
	var r : i64 = big % neg;
	if (q != -714285714 || r != 2) { return 1; }

	var a : i64 = 1000;
	var b : i64 = 7;
	if (a / b != 142 || a % b != 6) { return 2; }

	var e : i64 = -1000;
	if (e / b != -142 || e % b != -6) { return 3; }

	var uq : u64 = ubig / udiv;
	var ur : u64 = ubig % udiv;
	if (uq != 1666666666 || ur != 2) { return 4; }
	return 0;
}
