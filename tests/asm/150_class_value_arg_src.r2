// Bug: al pasar una clase por valor a una funcion, el destroyer destruye el
// argumento (local o temporal) antes de que el callee se ejecute; la copia del
// parametro es otro handle de la misma identidad y la destruccion deberia ir
// despues de la llamada (como en los punteros). Con recursos compartidos
// provoca use-after-free.
//
// Actual:  main sale con 1 (use ve destroyed == 1).
// Esperado: main sale con 0 (use ve destroyed == 0).

var destroyed : i64 = 0;

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { destroyed += 1; }
}

fn use (c : C) : i64 { return destroyed; }

pub fn main () : i64 {
	var c : C = C(5);
	return use(c);
}
