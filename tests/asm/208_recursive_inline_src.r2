// Recursión intensiva en llamadas: el inlinado acotado debe eliminar llamadas
// en el camino caliente sin cambiar el resultado.
fn fib (n : i64) : i64 {
	if (n < 2) { return n; }
	return fib(n - 1) + fib(n - 2);
}
pub fn main() : i64 {
	if (fib(15) != 610) { return 1; }
	return 0;
}
