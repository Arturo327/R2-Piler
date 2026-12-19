var f227_seq : i64 = 0;
var f227_bad : i64 = 0;

fn f227_mark (n : i64) : void {
    if (f227_seq != n) f227_bad = 1;
    f227_seq = f227_seq + 1;
}

fn f227_f () : i64 {
    defer f227_mark(2);
    defer f227_mark(1);
    f227_mark(0);
    return 0;
}

pub fn f227_main () : i64 {
    f227_f();
    return f227_bad + (f227_seq == 3 ? 0 : 2);
}

var f228_seen : i64 = 0;

fn f228_add (n : i64) : void { f228_seen = f228_seen * 10 + n; }

fn f228_early (flag : i64) : i64 {
    defer f228_add(1);
    if (flag != 0) {
        defer f228_add(2);
        return 0;
    }
    return 1;
}

pub fn f228_main () : i64 {
    f228_early(1);
    var i : i64 = 0;
    while (i < 3) {
        i++;
        defer f228_add(3 + i);
        if (i == 1) continue;
        if (i == 3) break;
    }
    return f228_seen - 21456;
}

var f249_seen : i64 = 0;
fn f249_add (v : i64) : void { f249_seen = f249_seen * 10 + v; }
pub fn f249_main () : i64 {
	var i : i64 = 0;
	while (i < 3) {
		i++;
		var n : i64 = i * 10;
		defer (n) f249_add(n);
		if (i == 1) continue;
		if (i == 3) break;
	}
	return f249_seen - 1230;
}

var f310_seen : i64 = 0;
fn f310_add (v : i64) : void { f310_seen = f310_seen * 10 + v; }
pub fn f310_main () : i64 {
	{
		defer {
			var k : i64 = 0;
			while (k < 10) {
				k = k + 1;
				if (k == 3) { continue; }
				if (k == 6) { break; }
				f310_add(k);
			}
		}
		f310_add(1);
	}
	return f310_seen - 11245;
}

var f311_seen : i64 = 0;
fn f311_add (v : i64) : void { f311_seen = f311_seen * 10 + v; }
pub fn f311_main () : i64 {
	var d : i64 = 3;
	{
		defer {
			switch (d) {
				case (0) { f311_add(0); }
				case (1) { f311_add(1); }
				case (2) { f311_add(2); }
				case (3) { f311_add(3); }
				case (4) { f311_add(4); }
				case (5) { f311_add(5); }
				case (6) { f311_add(6); }
				case (7) { f311_add(7); }
				default { f311_add(8); }
			}
		}
		f311_add(9);
	}
	return f311_seen;
}

pub fn main() : i64 {
	if ((f227_main() & 255) != 0) { return 1; }
	if ((f228_main() & 255) != 0) { return 2; }
	if ((f249_main() & 255) != 0) { return 3; }
	if ((f310_main() & 255) != 0) { return 4; }
	if ((f311_main() & 255) != 93) { return 5; }
	return 0;
}
