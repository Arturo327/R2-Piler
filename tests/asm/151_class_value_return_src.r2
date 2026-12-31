// Bug: una funcion que devuelve por valor su parametro clase hace que el
// llamador destruya el origen antes de que el resultado devuelto (otro handle
// de la misma identidad) muera: las copias por valor deberian compartir
// identidad y destruirse una sola vez tras morir el ultimo handle.
//
// Actual:  main sale con 1 (before == 1 al volver de idc).
// Esperado: main sale con 0 (before == 0 mientras d sigue vivo; el destroy va
//           al ultimo uso de d).

var destroyed : i64 = 0;

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { destroyed += 1; }
}

fn idc (v : C) : C { return v; }

pub fn main () : i64 {
	var c : C = C(5);
	var d : C = idc(c);
	var before : i64 = destroyed;
	var x : i64 = d.x;
	return before;
}
