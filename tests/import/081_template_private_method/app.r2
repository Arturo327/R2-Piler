// Bug: un metodo plantilla privado de una clase publica no se emite en la
// interfaz (r2i_make_class no emite metodos plantilla y collect_pub_templates
// se salta los priv; el scan de dependencias no mira nombres de NODE_DOT). Al
// instanciar la plantilla publica en el importador falta `helper`.
//
// Compilar lib.r2 primero (escribe modules/lib.r2i) y luego app.r2.
// Actual:  error "class '_r2_s_3lib_1C' has no method 'helper'".
// Esperado: compila y main sale con 15.

import "lib";

pub fn main () : i64 {
	var c : lib::C = lib::C(10);
	return c.pubm<i64>(5);
}
