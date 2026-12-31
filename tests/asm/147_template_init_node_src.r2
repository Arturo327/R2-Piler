// Bug: al instanciar una plantilla durante el chequeo de un inicializador
// global, tmpl_prepare_check no guarda/restaura `s->init_node`. La lectura de
// la global `g` dentro del cuerpo de la instancia se confunde con la
// auto-referencia del init de `g`.
//
// Actual:  error "'g' cannot be used in its own initializer".
// Esperado: compila (los ciclos por llamadas no se detectan) y main sale con 1.

fn plain () : i64 { return g; }

fn tmpl<T> (x : T) : i64 { return g + x as i64; }

var g : i64 = plain() + tmpl<i64>(1);

pub fn main () : i64 { return g; }
