// Bug: los marcadores de propiedad (TypeFx) de una plantilla no se clonan al
// instanciar: el `own(rel)` del parametro se pierde y `rel` nunca se llama en
// el ultimo uso de `p` dentro de la instancia.
//
// Actual:  main sale con 1 (tf<C> devuelve 0).
// Esperado: main sale con 0 (tf<C> llama a rel y devuelve 1).

import "core";

var called : i64 = 0;

pub class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	destroy (self) { called += 100; }
}

pub fn rel (p : ptr C) : void { called += 1; }

fn tf<T> (p : own(rel) ptr T) : i64 {
	if (p == NULL) { }
	return called;
}

var gp : ptr C = new C(1);

pub fn main () : i64 {
	return tf<C>(gp) == 1 ? 0 : 1;
}
