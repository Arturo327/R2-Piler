// Bug: usar un nombre sobrecargado como valor falla si la sobrecarga concreta
// se declaro antes que la plantilla. check_var_fn_value mira el simbolo que
// devuelve lookup, ve la plantilla (la ultima declarada) y exige argumentos
// explicitos sin considerar el resto de sobrecargas; en el orden inverso si
// elige la concreta por tipo de puntero a funcion.
//
// Actual:  error "template 'f' requires explicit type arguments".
// Esperado: compila y main sale con 7.

fn f (x : i64) : i64 { return x; }
fn f<T> (x : T) : T { return x; }

pub fn main () : i64 {
	var p : ptr fn(i64) : i64 = f;
	return p(7);
}
