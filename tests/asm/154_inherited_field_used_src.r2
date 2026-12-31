// Bug: acceder a un campo heredado a traves de la clase derivada marca como
// usada la copia del StructField en la derivada, pero no el campo original de
// la base; se emite un warning falso "unused field 'x' of class 'B'" pese a que
// `d.x` se escribe y se lee.
//
// Actual:  warning "unused field 'x' of class 'B'".
// Esperado: sin warnings (el campo se usa via D).

class B {
	x : i64;
}

class D(B) {
	y : i64;
}

pub fn main () : i64 {
	var d : D = D();
	d.x = 1;
	var z : i64 = d.x;
	return z + d.y;
}
