// Bug: un parametro own/own(fn) que el cuerpo no usa se libera en la entrada
// de la funcion (punto 0) en vez de al salir de ella. La especificacion dice
// que se libera al salir (salvo que se devuelva o transfiera).
//
// Actual:  main sale con 1 (REL se imprime antes de BEFORE y `unused` devuelve 1).
// Esperado: main sale con 0 (REL se imprime al salir, despues de AFTER; antes
//           del return `called` sigue 0).

extern fn printf (fmt : ptr i8, ...) : i32;

var called : i64 = 0;

pub fn rel (p : ptr i64) : void { called += 1; printf("REL\n"); }

fn unused (p : own(rel) ptr i64) : i64 {
	printf("BEFORE\n");
	printf("AFTER\n");
	return called;
}

pub fn main () : i64 {
	var x : i64 = 7;
	var s : i64 = unused($x);
	if (s != 0) { return 1; }
	if (called != 1) { return 2; }
	return 0;
}
