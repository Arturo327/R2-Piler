struct f126_Bits {
	a : u3;
	b : i5;
	c : u4;
	d : u8 : 8;
}

struct f126_Wide {
	lo : u16 : 16;
	hi : u32 : 32;
	big : u64 : 64;
}

struct f126_Wide32 {
	lo : u32 : 5;
	hi : u32 : 12;
	neg : i32 : 5;
}

union f126_Pack {
	whole : u32;
	part : u12;
}

fn f126_mix (x : u8, y : i8) : i64 {
	var f : f126_Bits = {.a = x, .b = y, .c = 0, .d = 0};

	f.a += 6;
	f.b = f.b - 1;
	return f.a as i64 + f.b as i64;
}

pub fn f126_main () : i64 {
	var v : f126_Bits = {.a = 7, .b = -16, .c = 15, .d = 200};
	var w : f126_Wide = {.lo = 65535, .hi = 4294967295, .big = 1};
	var u : f126_Pack = {.part = 4095};
	var wrap : i8 = 16;
	var neg : i8 = -20;
	var over : u8 = 20;
	var wrap32 : u32 = 33;
	var over32 : i32 = 16;

	if (v.a as i64 != 7) return 1;
	if (v.b as i64 != -16) return 2;
	if (v.c as i64 != 15) return 3;
	if (v.d as i64 != 200) return 4;

	v.b = wrap;
	if (v.b as i64 != -16) return 5;
	v.b = neg;
	if (v.b as i64 != 12) return 6;
	v.c = over;
	if (v.c as i64 != 4) return 7;
	v.a += 7;
	if (v.a as i64 != 6) return 8;
	v.a++;
	if (v.a as i64 != 7) return 9;
	v.a--;
	v.a--;
	if (v.a as i64 != 5) return 10;
	if (v.d as i64 != 200) return 11;
	if (v.c as i64 != 4) return 12;

	w.lo = 1000;
	w.hi = 3000000000;
	w.big = 123456789012345;
	if (w.lo as i64 != 1000) return 13;
	if (w.hi as i64 != 3000000000) return 14;
	if (w.big as i64 != 123456789012345) return 15;

	u.part = 4095;
	if (u.whole as i64 != 4095) return 16;
	u.whole = 4294967295;
	if (u.part as i64 != 4095) return 17;

	var copy : f126_Bits = v;
	copy.a = 0;
	if (v.a as i64 != 5) return 18;
	if (copy.b as i64 != 12) return 19;

	if (f126_mix(5, 3) != 5) return 20;
	if (f126_mix(7, 15) != 19) return 21;

	var wd : f126_Wide32 = {.lo = 31, .hi = 4095, .neg = -3};
	var sz32 : i64 = sizeof(f126_Wide32) as i64;

	if (wd.lo as i64 != 31) return 22;
	if (wd.hi as i64 != 4095) return 23;
	if (wd.neg as i64 != -3) return 24;
	if (sz32 != 4) return 25;

	wd.lo = wrap32;
	if (wd.lo as i64 != 1) return 26;
	if (wd.hi as i64 != 4095) return 27;
	if (wd.neg as i64 != -3) return 28;

	wd.neg = over32;
	if (wd.neg as i64 != -16) return 29;
	if (wd.lo as i64 != 1) return 30;
	if (wd.hi as i64 != 4095) return 31;

	wd.hi = 0;
	if (wd.hi as i64 != 0) return 32;
	if (wd.lo as i64 != 1) return 33;
	if (wd.neg as i64 != -16) return 34;

	return 0;
}

struct f127_Flags {
	a : u3;
	b : i5;
	c : u8;
	d : u16 : 16;
}

struct f127_Nested {
	hdr : u8;
	struct { lo : u4; hi : u4; };
	tail : u2;
}

struct f127_Wide32 {
	lo : u32 : 5;
	hi : u32 : 12;
	neg : i32 : 5;
}

union f127_Over {
	whole : u32;
	lo : u8;
	half : u16 : 16;
}

pub fn f127_main () : i64 {
	var f : f127_Flags = {.a = 5, .b = -3, .c = 171, .d = 4660};
	var p : ptr u8 = $f as ptr u8;
	var n : f127_Nested = {.hdr = 17, .lo = 10, .hi = 5, .tail = 2};
	var q : ptr u8 = $n as ptr u8;
	var o : f127_Over = {.whole = 287454020};
	var o2 : f127_Over = {.lo = 255};
	var wd : f127_Wide32 = {.lo = 31, .hi = 4095, .neg = -3};
	var r : ptr u8 = $wd as ptr u8;
	var sz : i64 = sizeof(f127_Flags) as i64;

	if (sz != 4) return 1;
	sz = sizeof(f127_Nested) as i64;
	if (sz != 3) return 2;
	sz = sizeof(f127_Over) as i64;
	if (sz != 4) return 3;

	if (@p as i64 != 237) return 4;
	if (@(p + 1) as i64 != 171) return 5;
	if (@(p + 2) as i64 != 52) return 6;
	if (@(p + 3) as i64 != 18) return 7;

	if (@q as i64 != 17) return 8;
	if (@(q + 1) as i64 != 90) return 9;
	if ((@(q + 2) as i64 & 3) != 2) return 10;

	if (o.lo as i64 != 68) return 11;
	if (o.half as i64 != 13124) return 12;
	if (o2.whole as i64 != 255) return 13;

	if (@r as i64 != 255) return 14;
	if (@(r + 1) as i64 != 255) return 15;
	if (@(r + 2) as i64 != 59) return 16;
	if (@(r + 3) as i64 != 0) return 17;
	sz = sizeof(f127_Wide32) as i64;
	if (sz != 4) return 18;

	return 0;
}

packed struct f128_Header {
	tag : u8;
	value : u32;
}

packed struct f128_Bitmix {
	a : u8;
	lo : u32 : 3;
	hi : u32 : 29;
	c : u8;
	d : u16 : 12;
	e : u16 : 4;
}

packed union f128_Bits {
	whole : u32;
	parts : u8[4];
}

struct f128_Outer {
	h : f128_Header;
	o : u8;
}

packed struct f128_Holder {
	n : f128_Outer;
	k : u8;
}

fn f128_hsum (h : f128_Header) : i64 {
	return h.tag as i64 + h.value as i64;
}

fn f128_hmake (t : u8, v : u32) : f128_Header {
	var h : f128_Header = {.tag = t, .value = v};

	return h;
}

pub fn f128_main () : i64 {
	var h : f128_Header = {.tag = 7, .value = 287454020};
	var p : ptr u8 = $h as ptr u8;
	var m : f128_Bitmix = {.a = 1, .lo = 5, .hi = 1023, .c = 2, .d = 1000, .e = 9};
	var mp : ptr u8 = $m as ptr u8;
	var bi : f128_Bits = {.whole = 287454020};
	var o : f128_Outer = {.h = {.tag = 9, .value = 66051}, .o = 4};
	var ho : f128_Holder = {.n = {.h = {.tag = 3, .value = 131072}, .o = 8}, .k = 6};
	var sz : i64 = sizeof(f128_Header) as i64;

	if (sz != 5) return 1;
	sz = sizeof(f128_Bitmix) as i64;
	if (sz != 8) return 2;
	sz = sizeof(f128_Bits) as i64;
	if (sz != 4) return 3;
	sz = sizeof(f128_Outer) as i64;
	if (sz != 6) return 4;
	sz = sizeof(f128_Holder) as i64;
	if (sz != 7) return 5;

	if (@p as i64 != 7) return 6;
	if (@(p + 1) as i64 != 68) return 7;
	if (@(p + 2) as i64 != 51) return 8;
	if (@(p + 3) as i64 != 34) return 9;
	if (@(p + 4) as i64 != 17) return 10;

	if (@mp as i64 != 1) return 11;
	if (@(mp + 1) as i64 != 253) return 12;
	if (@(mp + 2) as i64 != 31) return 13;
	if (@(mp + 3) as i64 != 0) return 14;
	if (@(mp + 4) as i64 != 0) return 15;
	if (@(mp + 5) as i64 != 2) return 16;
	if (@(mp + 6) as i64 != 232) return 17;
	if (@(mp + 7) as i64 != 147) return 18;

	var hp : ptr f128_Header = $h;
	hp.value = 66051;
	if (h.value != 66051) return 19;
	if (@(p + 1) as i64 != 3) return 20;
	if (@(p + 2) as i64 != 2) return 21;
	hp.tag = 8;
	if (@p as i64 != 8) return 22;

	if (f128_hsum(h) != 66059) return 23;
	var c : f128_Header = f128_hmake(1, 287454020);
	if (c.tag as i64 != 1) return 24;
	if (c.value != 287454020) return 25;

	arr hs : f128_Header[2];
	hs[0] = c;
	hs[1] = h;
	if (hs[0].tag as i64 != 1) return 26;
	if (hs[1].tag as i64 != 8) return 27;
	if (hs[1].value != 66051) return 28;
	var hb : ptr f128_Header = hs;
	var q : ptr u8 = hb as ptr u8;
	if (($hs[1] as ptr u8) - q != 5) return 29;
	if (@(q + 5) as i64 != 8) return 30;
	if (@(q + 9) as i64 != 0) return 31;

	m.lo = 3;
	if (m.lo as i64 != 3) return 32;
	if (m.hi as i64 != 1023) return 33;
	if (m.a as i64 != 1) return 34;
	if (m.c as i64 != 2) return 35;
	if (@(mp + 1) as i64 != 251) return 36;
	m.d += 1;
	if (m.d as i64 != 1001) return 37;
	if (m.e as i64 != 9) return 38;
	if (@(mp + 6) as i64 != 233) return 39;
	if (@(mp + 7) as i64 != 147) return 40;
	m.e = 15;
	if (@(mp + 7) as i64 != 243) return 41;
	m.e++;
	if (m.e as i64 != 0) return 42;
	if (@(mp + 7) as i64 != 3) return 43;
	m.a++;
	if (@mp as i64 != 2) return 44;

	if (bi.parts[0] as i64 != 68) return 45;
	if (bi.parts[3] as i64 != 17) return 46;
	bi.parts[1] = 0;
	if (bi.whole != 287440964) return 47;

	if (o.h.tag as i64 != 9) return 48;
	if (o.h.value != 66051) return 49;
	if (o.o as i64 != 4) return 50;
	var op : ptr u8 = $o as ptr u8;
	if (@(op + 5) as i64 != 4) return 51;
	if (ho.n.h.value != 131072) return 52;
	if (ho.n.o as i64 != 8) return 53;
	if (ho.k as i64 != 6) return 54;
	var hop : ptr u8 = $ho as ptr u8;
	if (@(hop + 3) as i64 != 2) return 55;
	if (@(hop + 6) as i64 != 6) return 56;

	return 0;
}

struct f129_P {
	x : i32;
	y : i32;
	z : i8;
}

struct f129_Q {
	p : f129_P;
	n : i32;
}

struct f129_WithArr {
	a : i32[3];
	k : i32;
}

struct f129_Bits {
	lo : u3;
	hi : u5;
}

union f129_V {
	struct { a : u8; b : u8; };
	c : u16;
}

union f129_Wide {
	whole : i64;
	bytes : u8[8];
}

packed struct f129_PB {
	tag : u8;
	w : u32;
	bits : f129_Bits;
}

packed struct f129_Big {
	head : i64;
	body : u8[61];
	tail : i32;
}

var f129_g : f129_P = {.y = 21};
var f129_gq : f129_Q = {.p = {.z = 5}};
var f129_gv : f129_V = {};

pub fn f129_main () : i64 {
	var a : f129_P = {};
	var b : f129_P = {.x = 1};
	var c : f129_P = {.x = 2, .y = 3, .z = 4};
	var q : f129_Q = {.p = {.x = 6}};
	var w : f129_WithArr = {.k = 7};
	var w2 : f129_WithArr = {.a = {1, 2, 3}};
	var bits : f129_Bits = {.hi = 9};
	var v : f129_V = {.a = 11};
	var v2 : f129_V = {};
	var wide : f129_Wide = {.whole = -1};
	var pb : f129_PB = {.w = 13};
	var big : f129_Big = {.tail = 14};
	static var sp : f129_P = {.z = 15};
	arr arr_p : f129_P[3] = {{.x = 16}, {}, {.y = 18}};
	var bp : ptr u8 = $bits as ptr u8;
	var v2p : ptr u8 = $v2 as ptr u8;
	var pp : ptr u8 = $pb as ptr u8;
	var gp : ptr u8 = $big as ptr u8;
	var sp2 : ptr u8 = $sp as ptr u8;
	var sz : i64 = sizeof(f129_P) as i64;

	if (sz != 12) return 1;
	sz = sizeof(f129_Q) as i64;
	if (sz != 16) return 2;
	sz = sizeof(f129_WithArr) as i64;
	if (sz != 16) return 3;
	sz = sizeof(f129_V) as i64;
	if (sz != 2) return 4;
	sz = sizeof(f129_PB) as i64;
	if (sz != 6) return 5;
	sz = sizeof(f129_Big) as i64;
	if (sz != 73) return 6;

	if (a.x != 0) return 7;
	if (a.y != 0) return 8;
	if (a.z as i64 != 0) return 9;
	if (b.x != 1) return 10;
	if (b.y != 0) return 11;
	if (c.x != 2) return 12;
	if (c.y != 3) return 13;
	if (c.z as i64 != 4) return 14;

	if (q.p.x != 6) return 15;
	if (q.p.y != 0) return 16;
	if (q.p.z as i64 != 0) return 17;
	if (q.n != 0) return 18;

	if (w.k != 7) return 19;
	if (w.a[0] != 0) return 20;
	if (w.a[2] != 0) return 21;
	if (w2.k != 0) return 22;
	if (w2.a[2] != 3) return 23;

	if (bits.hi as i64 != 9) return 24;
	if (bits.lo as i64 != 0) return 25;
	if (@bp as i64 != 72) return 26;

	if (v.a as i64 != 11) return 27;
	if (v.b as i64 != 0) return 28;
	if (v.c != 11) return 29;
	if (v2.c != 0) return 30;
	if (@v2p as i64 != 0) return 31;
	if (@(v2p + 1) as i64 != 0) return 32;
	if (wide.whole != -1) return 33;
	if (wide.bytes[7] as i64 != 255) return 34;

	if (pb.tag as i64 != 0) return 35;
	if (pb.w != 13) return 36;
	if (pb.bits.lo as i64 != 0) return 37;
	if (pb.bits.hi as i64 != 0) return 38;
	if (@pp as i64 != 0) return 39;
	if (@(pp + 1) as i64 != 13) return 40;
	if (@(pp + 5) as i64 != 0) return 41;

	if (big.head != 0) return 42;
	if (big.body[0] as i64 != 0) return 43;
	if (big.body[60] as i64 != 0) return 44;
	if (big.tail != 14) return 45;
	if (@gp as i64 != 0) return 46;
	if (@(gp + 72) as i64 != 0) return 47;

	if (f129_g.x != 0) return 48;
	if (f129_g.y != 21) return 49;
	if (f129_gq.p.x != 0) return 50;
	if (f129_gq.p.z as i64 != 5) return 51;
	if (f129_gq.n != 0) return 52;
	if (f129_gv.c != 0) return 53;

	if (sp.x != 0) return 54;
	if (sp.z as i64 != 15) return 55;
	if (@(sp2 + 4) as i64 != 0) return 56;
	sp.x = 9;
	if (sp.z as i64 != 15) return 57;

	if (arr_p[0].x != 16) return 58;
	if (arr_p[0].y != 0) return 59;
	if (arr_p[1].x != 0) return 60;
	if (arr_p[1].y != 0) return 61;
	if (arr_p[2].x != 0) return 62;
	if (arr_p[2].y != 18) return 63;

	return 0;
}

pub fn main() : i64 {
	if ((f126_main() & 255) != 0) { return 1; }
	if ((f127_main() & 255) != 0) { return 2; }
	if ((f128_main() & 255) != 0) { return 3; }
	if ((f129_main() & 255) != 0) { return 4; }
	return 0;
}
