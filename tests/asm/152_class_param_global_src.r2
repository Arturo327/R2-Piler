// Bug: guardar un parametro clase (prestado) en una global/static no lo marca
// como escapado. El analisis solo reconoce source IDENT_STACK en
// store_global_src_ident, y el llamador destruye su local en el ultimo uso
// (la llamada) aunque la global conserva una copia viva; la global no se
// destruye al salir.
//
// Actual:  main sale con 1 (destroyed == 1 ya dentro de main).
// Esperado: main sale con 0 (fuga segura/escape: no destruir el origen mientras
//           la global guarda el handle; no hay doble destruccion).

var destroyed : i64 = 0;

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { destroyed += 1; }
}

var g : C;

fn keep (v : C) : void { g = v; }

pub fn main () : i64 {
	var c : C = C(5);
	keep(c);
	return destroyed;
}
