enum f074_Dias : u8 {
    Lunes = 0,
    Martes,
    Miercoles,
}

pub fn f074_main () : i64 {
    var d : f074_Dias = f074_Dias.Martes;
    var r : i64 = 0;

    if (d == f074_Dias.Martes) {
        r = r + 10;
    }
    if (d == f074_Dias.Lunes) {
        r = r + 100;
    }
    if (d < f074_Dias.Miercoles) {
        r = r + 5;
    }

    return r + (f074_Dias.Miercoles as i64);
}

enum f075_Flags : u8 {
    None = 0,
    A = 1,
    B = 2,
    AB = 3,
    Alias = 3,
}

enum f075_Small : i8 {
    Min = -2,
    Zero = 0,
    Two = 2,
}

pub fn f075_main () : i64 {
    var f : f075_Flags = f075_Flags.A;
    var g : f075_Flags = f075_Flags.B;
    var s : f075_Small = f075_Small.Min;
    var q : f075_Small = f075_Small.Two;
    var k : i64 = 2;
    var r : i64 = 0;

    f = f | g;
    g = f & f075_Flags.B;

    if (f == f075_Flags.AB) {
        r = r + 10;
    }
    if (g == f075_Flags.B) {
        r = r + 20;
    }

    r = r + (s + f075_Small.Two) as i64;
    r = r + (f075_Flags.AB << k) as i64;
    r = r + (f075_Flags.Alias ^ f075_Flags.A) as i64;
    r = r + (s / q) as i64;
    r = r + (s * q) as i64;

    return r;
}

type f076_Count = u32;
type f076_Index = f076_Count;

fn f076_sum (n : f076_Index) : f076_Index {
    var i : f076_Index = 0;
    var acc : f076_Index = 0;
    while (i < n) {
        acc += i;
        i++;
    }
    return acc;
}

pub fn f076_main () : i64 {
    var total : f076_Index = f076_sum(100);
    return (total as i64) % 256;
}

newtype f077_Small = i8;
newtype f077_Byte = u8;

fn f077_mix (a : f077_Small, b : f077_Byte) : i64 {
    var s : f077_Small = a;
    var u : f077_Byte = b;
    var three : f077_Small = 3;
    var i : i64 = 0;
    while (i < 1000) {
        s = s + 1;
        u = u + 3;
        i++;
    }
    var q : f077_Small = s / three;
    var m : f077_Small = s % 5;
    var r : f077_Byte = u % 7;
    if (q < m) {
        q = q + 1;
    }
    return (q as i64) + (m as i64) + (r as i64);
}

pub fn f077_main () : i64 {
    var s : f077_Small = 50;
    var u : f077_Byte = 250;
    var x : i64 = f077_mix(s, u);
    return x % 256;
}

enum f078_Color : u8 { Red = 3, Green = 9, Blue = 20 }
newtype f078_Paint = f078_Color;
type f078_Tint = f078_Color;
newtype f078_Shade = f078_Paint;

fn f078_value (p : f078_Paint) : i64 { return p as i64; }

pub fn f078_main () : i64 {
    var p : f078_Paint = f078_Paint.Green;
    var t : f078_Tint = f078_Tint.Red;
    var s : f078_Shade = f078_Shade.Blue;
    var sum : i64 = f078_value(p) + (t as i64) + (s as i64);
    if (p == f078_Paint.Green) {
        sum = sum + 1;
    }
    return sum;
}

newtype f171_P = ptr i64;
newtype f171_Q = ptr i32;
newtype f171_HP = ptr void;

struct f171_S { p : f171_P; x : i64; }

fn f171_get (p : f171_P) : i64 { return @p; }

pub fn f171_main() : i64 {
    arr a : i64[4] = {11, 22, 33, 44};
    var raw : ptr i64 = a;
    var p : f171_P = raw as f171_P;
    var q : f171_P = p + 2;
    var d : i64 = q - p;
    var v : i64 = q[0] + @q;
    var h : f171_HP = NULL;
    if (h != NULL) { return 90; }
    p += 1;
    p++;
    if (p != q) { return 91; }
    var s : i64 = f171_get(p);
    var st : f171_S = {.p = p, .x = 5};
    arr b : i32[3] = {7, 8, 9};
    var br : ptr i32 = b;
    var qq : f171_Q = br as f171_Q;
    return d * 10 + v + s + st.x + qq[1];
}

pub fn main() : i64 {
	if ((f074_main() & 255) != 17) { return 1; }
	if ((f075_main() & 255) != 39) { return 2; }
	if ((f076_main() & 255) != 86) { return 3; }
	if ((f077_main() & 255) != 12) { return 4; }
	if ((f078_main() & 255) != 33) { return 5; }
	if ((f171_main() & 255) != 132) { return 6; }
	return 0;
}
