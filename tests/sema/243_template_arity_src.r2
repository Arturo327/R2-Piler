// Bug: con una unica plantilla candidata y aridad de argumentos incorrecta, el
// fallback `if (ev.args)` de call_single/init_single/etc. instancia con nargs=0
// y emite el error de argumentos de tipo de plantilla en vez del error de
// aridad de la llamada (tambien tapa el error de super obligatorio en hijos).
//
// Actual:  error "wrong number of template type arguments for 'f'".
// Esperado: error "wrong number of arguments in call to 'f'" (como en una
//           funcion concreta).

fn f<T> (x : T, y : T) : T { return x; }

pub fn main () : i64 { return f(1); }
