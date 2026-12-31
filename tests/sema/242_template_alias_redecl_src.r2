// Bug: la firma de una plantilla se compara con los nombres crudos de los
// tipos (`A` frente a `i32`) en tmpl_sig_key(), no con el tipo canonico. Dos
// plantillas con la misma firma de valor donde una usa un alias al mismo tipo
// deberian ser redeclaracion.
//
// Actual:  compila con 0 errores (solo warnings de no usadas).
// Esperado: error "'g' already declared in this scope" en la segunda.

type A = i32;

fn g<T> (x : i32, y : T) : T { return y; }
fn g<T> (x : A, y : T) : T { return y; }

pub fn main () : i64 { return 0; }
