// Bug: la instancia publica `make<C>` reutilizada desde lib.r2i pierde sus
// efectos (no se emite declaracion/fx/ret-destroy por instancia): el llamador no
// destruye la `C` devuelta en su ultimo uso.
//
// Compilar lib.r2 primero (escribe modules/lib.r2i) y luego app.r2.
// Actual:  main sale con 1 (lib::hits == 0).
// Esperado: main sale con 0 (lib::hits == 5).

import "lib";

pub fn main () : i64 {
	var p : ptr lib::C = lib::make<lib::C>();
	var x : i64 = p.x;
	return lib::hits == 5 ? 0 : 1;
}
