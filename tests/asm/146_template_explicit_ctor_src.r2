// Bug: la llamada a una unica plantilla con argumentos de tipo explicitos no
// instala pre_args antes de check_call_args: revisa los argumentos dos veces.
// Con un argumento `new C(5)`, resolve_type_node ya consumio su type_node y
// data_type es ptr C; la segunda revision lo trata como constructor sobre ptr C.
//
// Actual:  error "constructor syntax requires a class type, not ptr C".
// Esperado: compila y main sale con 5.

import "core";

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { }
}

fn pass<T> (p : ptr T) : ptr T { return p; }

pub fn main () : i64 {
	var a : ptr C = pass<C>(new C(5));
	return a.x;
}
