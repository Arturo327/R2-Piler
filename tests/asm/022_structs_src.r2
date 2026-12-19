struct f114_Point {
	x: i32;
	y: i32;
}

struct f114_Box {
	tag: i8;
	p: f114_Point;
	size: u16;
}

var f114_base : f114_Point = {.x = 100, .y = 200};

pub fn f114_main() : i64 {
	var b : f114_Box = {.tag = 1, .p = {.x = 10, .y = 20}, .size = 4};
	arr ps : f114_Point[3] = {{.x = 1, .y = 2}, {.x = 3, .y = 4}, {.x = 5, .y = 6}};
	var acc : i64 = 0;

	for (var i : i64 = 0; i < 3; i++) {
		acc += (ps[i].x + ps[i].y) as i64;
	}

	b.p.y = b.p.y + (acc as i32);
	var sz : i64 = sizeof(f114_Box);

	if (sz != 16) return 1;
	if (b.tag != 1) return 2;
	if (b.p.x != 10) return 3;
	if (b.p.y != 41) return 4;
	if (f114_base.x + f114_base.y != 300) return 5;

	return 0;
}

struct f115_Point {
	x: i32;
	y: i32;
}

var f115_g : f115_Point = {.x = 7, .y = 8};

fn f115_bump(p : f115_Point) : i32 {
	p.x = p.x + 100;
	p.y = p.y + 200;
	return p.x + p.y;
}

fn f115_make(x : i32, y : i32) : f115_Point {
	var p : f115_Point = {.x = x, .y = y};

	return p;
}

fn f115_sum(p : f115_Point) : i32 {
	return p.x + p.y;
}

pub fn f115_main() : i64 {
	var a : f115_Point = {.x = 1, .y = 2};
	var r : i32 = f115_bump(a);

	if (a.x != 1) return 1;
	if (a.y != 2) return 2;

	var m : f115_Point = f115_make(30, 40);
	var s : i32 = f115_sum(m);

	if (s != 70) return 3;

	m = f115_make(f115_g.x, f115_g.y);
	if (m.x != 7) return 4;
	if (m.y != 8) return 5;
	if (r + s + m.x + m.y != 388) return 6;

	return 0;
}

union f116_Number {
	i: i64;
	pair: i32[2];
	bytes: u8[8];
}

struct f116_Cpu {
	tag: i8;
	union {
		whole: u32;
		struct {
			lo: u16;
			hi: u16;
		}
	}
}

pub fn f116_main() : i64 {
	var n : f116_Number = {.i = 0};

	n.pair[0] = 1;
	n.pair[1] = 2;
	if (n.i != 0x0000000200000001) return 1;
	if (n.bytes[0] != 1) return 2;
	if (n.bytes[4] != 2) return 3;

	var c : f116_Cpu = {.tag = 1, .whole = 0x00020001};

	if (c.lo != 1) return 4;
	if (c.hi != 2) return 5;

	c.lo = 3;
	if (c.whole != 0x00020003) return 6;
	if (c.tag != 1) return 7;

	return 0;
}

struct f117_Node {
	value: i64;
	next: ptr f117_Node;
}

pub fn f117_main() : i64 {
	var a : f117_Node = {.value = 10, .next = NULL};
	var b : f117_Node = {.value = 20, .next = $a};
	var p : ptr f117_Node = $b;

	if (p.value != 20) return 1;
	if ((@p).value != 20) return 2;
	if (p.next.value != 10) return 3;
	if ((@p.next).value != 10) return 4;

	p.value = 30;
	b.value = b.value + 5;
	if (a.next != NULL) return 5;

	var q : ptr f117_Node = p;

	q.next.value = 15;
	if (a.value != 15) return 6;
	if (b.value + a.value != 50) return 7;

	return 0;
}

struct f125_P {
	x : i32;
	y : i32;
}

struct f125_Q {
	p : f125_P;
	n : i32;
}

fn f125_sum (v : f125_P) : i64 {
	return (v.x as i64) + (v.y as i64);
}

fn f125_make () : f125_P {
	return {.x = 10, .y = 20} as f125_P;
}

fn f125_pair () : f125_P, i64 {
	return {.x = 30, .y = 40} as f125_P, 7;
}

pub fn f125_main () : i64 {
	var p : f125_P = {.x = 1};
	var q : f125_P = {.y = 2} as f125_P;
	var e : f125_P = {} as f125_P;
	var m : f125_P = f125_make();
	var o : f125_Q = {.p = {.x = 7} as f125_P, .n = 8};
	var n : i64 = f125_sum({.x = 5, .y = 6} as f125_P);
	var a : f125_P, b : i64 = f125_pair();
	var pp : ptr f125_P = $p;

	if (p.x != 1) return 1;
	if (p.y != 0) return 2;
	if (q.x != 0) return 3;
	if (q.y != 2) return 4;
	if (e.x != 0) return 5;
	if (e.y != 0) return 6;
	if (m.x != 10) return 7;
	if (m.y != 20) return 8;
	if (o.p.x != 7) return 9;
	if (o.p.y != 0) return 10;
	if (o.n != 8) return 11;
	if (n != 11) return 12;
	if (a.x != 30) return 13;
	if (a.y != 40) return 14;
	if (b != 7) return 15;

	@pp = {.x = 100, .y = 200} as f125_P;
	if (p.x != 100) return 16;
	if (p.y != 200) return 17;

	arr s : f125_P[2] = {{.x = 9} as f125_P, {.y = 10}};

	if (s[0].x != 9) return 18;
	if (s[0].y != 0) return 19;
	if (s[1].x != 0) return 20;
	if (s[1].y != 10) return 21;

	return 0;
}

struct f131_P {
	x : i32;
	y : i32;
}

pub fn f131_main () : i64 {
	var p : f131_P = {.x = 1, .y = 2};
	var h : ptr f131_P = $p;

	// un literal es un objeto nuevo: .x lee el p.y anterior (2), no el 5 recién escrito
	p = {.y = 5, .x = p.y} as f131_P;
	if (p.x != 2) return 1;
	if (p.y != 5) return 2;

	// parcial: .y se zeroa, .x lee el p.x anterior
	p = {.x = p.x + 10} as f131_P;
	if (p.x != 12) return 3;
	if (p.y != 0) return 4;

	var q : f131_P = p;

	q = {.y = q.y + 1, .x = q.x} as f131_P;
	if (q.x != 12) return 5;
	if (q.y != 1) return 6;

	// asignación a través de un puntero: destino no fresco
	@h = {.x = h.x + 100, .y = 77} as f131_P;
	if (p.x != 112) return 7;
	if (p.y != 77) return 8;

	// elemento de array: destino no fresco
	arr s : f131_P[2];

	s[0] = {.x = 1, .y = 2} as f131_P;
	s[1] = {.x = s[0].x + 1} as f131_P;
	if (s[1].x != 2) return 9;
	if (s[1].y != 0) return 10;
	if (s[0].y != 2) return 11;

	return 0;
}

pub fn main() : i64 {
	if ((f114_main() & 255) != 0) { return 1; }
	if ((f115_main() & 255) != 0) { return 2; }
	if ((f116_main() & 255) != 0) { return 3; }
	if ((f117_main() & 255) != 0) { return 4; }
	if ((f125_main() & 255) != 0) { return 5; }
	if ((f131_main() & 255) != 0) { return 6; }
	return 0;
}
