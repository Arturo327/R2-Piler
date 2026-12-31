// Bug: clone_node() convierte todo NODE_FN_CALL cuyo nombre coincide con un
// parametro de tipo en NODE_TMPL_CTOR (construccion T(...)), aunque en el
// cuerpo una local o parametro con ese mismo nombre lo sombree.
//
// Actual:  error "constructor syntax requires a class type, not i32".
// Esperado: compila y main sale con 10 (llama al puntero local T).

fn dbl (x : i64) : i64 { return x * 2; }

fn call<T> (fp : ptr fn(i64) : i64) : i64 {
	var T : ptr fn(i64) : i64 = fp;
	return T(5);
}

pub fn main () : i64 {
	return call<i32>(dbl);
}
