// Bug: al clonar el cuerpo de una plantilla, clone_node() lee `src.str` como
// nombre de llamada tambien en NODE_FN_CALL indirectas; en ellas la union
// guarda el indice del callee en `u64` (puntero basura). Si la longitud del
// metodo coincide con la del parametro de tipo (`h` y `T`, ambas 1), memcmp
// desreferencia esa basura y el compilador segfaultea.
//
// Actual:  SIGSEGV al compilar.
// Esperado: compila y main sale con 6.

class C {
	x : i64;
	init (self, x : i64) { self.x = x; }
	fn h (self) : i64 { return self.x; }
	fn call<T> (self, v : T) : i64 { return self.h() + 1; }
}

pub fn main () : i64 {
	var c : C = C(5);
	return c.call<i64>(0);
}
