// Bug: con `defer (c.x)` el cuerpo puede usar y asignar campos hermanos de la
// misma local (`c.y`). defer_walk_node solo compara el nodo contra el path
// objetivo y acepta cualquier ID cuyo simbolo sea el root xsym; la regla es que
// el cuerpo solo puede usar x, globales y sus propias locales.
//
// Actual:  compila sin errores (y c.y = 9 se ejecuta al disparar el defer).
// Esperado: error de compilacion ("a 'defer (c.x)' body cannot use local 'c'"
//           o "cannot assign to ...").

class C {
	x : i64;
	y : i64;
	init (self) { self.x = 1; self.y = 2; }
	destroy (self) { }
}

pub fn main () : i64 {
	var c : C = C();
	defer (c.x) c.y = 9;
	var z : i64 = c.x;
	return c.y;
}
