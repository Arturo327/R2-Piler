
var f023_g : i64 = 0;
fn f023_set(v : i64) {
	f023_g = v;
}
pub fn f023_main() : i64 {
	f023_set(42);
	if (f023_g == 42) {
		return 0;
	}
	return 1;
}

// OPT: compound assignment and postfix ++/--.
// `+= -= *= /= %= &= |= ^= <<= >>=` must behave exactly like
// `x = x <op> y` (same precedence, narrow wrap, signed shifts);
// `i++`/`i--` are statement-only and also allowed in a `for` update.
var f071_g : i64 = 100;
var f071_h : u8 = 250;

fn f071_bump(v : i64) : i64 {
	v += 10;
	v *= 2;
	return v;
}

pub fn f071_main() : i64 {
	var x : i64 = 10;
	x += 5;
	x -= 3;
	x *= 4;
	x /= 5;
	x %= 4;
	if (x != 1) {
		return 1;
	}

	var b : i64 = 12;
	b &= 10;
	b |= 3;
	b ^= 6;
	b <<= 2;
	b >>= 1;
	if (b != 26) {
		return 2;
	}

	var p : i64 = 1;
	var q : i64 = 2;
	p += q += 3;
	if (p != 6 || q != 5) {
		return 3;
	}

	var i : i64 = 0;
	i++;
	i++;
	i++;
	i--;
	if (i != 2) {
		return 4;
	}

	f071_g += 7;
	f071_g *= 2;
	f071_g--;
	if (f071_g != 213) {
		return 5;
	}

	f071_h += 10;
	if (f071_h != 4) {
		return 6;
	}
	f071_h++;
	if (f071_h != 5) {
		return 7;
	}

	var n : i8 = 127;
	n++;
	if (n != -128) {
		return 8;
	}
	n--;
	if (n != 127) {
		return 9;
	}

	var m : u16 = 65535;
	m += 2;
	if (m != 1) {
		return 10;
	}

	var s : i64 = -8;
	s >>= 1;
	if (s != -4) {
		return 11;
	}
	var u : u64 = 8;
	u >>= 1;
	if (u != 4) {
		return 12;
	}
	var sh : i8 = -128;
	sh >>= 1;
	if (sh != -64) {
		return 13;
	}

	var sum : i64 = 0;
	for (var k : i64 = 0; k < 5; k++) {
		sum += k;
	}
	if (sum != 10) {
		return 14;
	}
	for (; sum > 7; sum--) {
	}
	if (sum != 7) {
		return 15;
	}

	var t : i64 = 1;
	t += 1 << 2;
	if (t != 5) {
		return 16;
	}
	t *= 2 + 3;
	if (t != 25) {
		return 17;
	}
	t -= 2 * 3;
	if (t != 19) {
		return 18;
	}

	var v : i64 = 0;
	v = (x += 4);
	if (v != 5 || x != 5) {
		return 19;
	}

	if (f071_bump(5) != 30) {
		return 20;
	}

	return 0;
}

// P4: peepholes de forma. `xorl` materializa los ceros iniciales e
// `incq`/`decq` sustituyen add/sub $1 (mismo número de instrucciones, menos
// bytes), incluido el RMW en sitio del bucle. El edge condicional del bucle
// no necesita stub `.LE` (no hay moves).
pub fn f095_main() : i64 {
	var a : i64 = 0;
	var b : i64 = 10;
	var i : i64 = 0;

	while (i < 10) {
		a = a + 1;
		b = b - 1;
		i = i + 1;
	}

	if (a != 10) { return 1; }
	if (b != 0) { return 2; }
	return a + b - 10;
}

pub fn f172_main() : i64 {
  var a : i32 = 7;
  var b : i64 = a == 7;
  var c : u8 = a < 8;
  var d : i8 = !a;
  var e : u16 = a > 0 && a < 9;
  arr v : i64[2] = {1, 2};
  var p : ptr i64 = v;
  var q : ptr i64 = v + 1;
  var dist : u8 = q - p;
  return b * 100 + (c as i64) * 10 + (d as i64 + 1) * 4 + (e as i64) * 2 + (dist as i64);
}

pub fn main() : i64 {
	if ((f023_main() & 255) != 0) { return 1; }
	if ((f071_main() & 255) != 0) { return 2; }
	if ((f095_main() & 255) != 0) { return 3; }
	if ((f172_main() & 255) != 117) { return 4; }
	return 0;
}
