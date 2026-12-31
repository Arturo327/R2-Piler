// Bug: al instanciar una plantilla durante resolve_deferred de una llamada
// externa se pisan `s->pre_args`/`s->pre_count` (tmpl_prepare_check no los
// guarda/restaura). El cuerpo de la plantilla llama a una funcion sobrecargada,
// accept_pick instala y limpia pre_args, y al volver el llamador externo
// conserva pre_count > 0 con pre_args == NULL: segfault.
//
// Actual:  SIGSEGV al compilar.
// Esperado: compila y main sale con 5.

fn over (x : i64) : i64 { return x + 1; }
fn over (x : f64) : f64 { return x + 0.5; }

fn tmplfn<T> (x : T) : T {
	var y : i64 = over(1);
	return x;
}

fn tmplfn (x : i64) : i64 { return x * 100; }

fn take (cb : ptr fn(i64) : i64, v : i64) : i64 { return cb(v); }
fn take (cb : ptr fn(f64) : f64, v : f64) : f64 { return cb(v); }

pub fn main () : i64 {
	return take(tmplfn<i64>, 5);
}
