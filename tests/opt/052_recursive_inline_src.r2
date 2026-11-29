// Inlinado recursivo acotado: la llamada interna debe expandirse hasta la cota.
fn fact (n : i64) : i64 {
	if (n <= 1) { return 1; }
	return n * fact(n - 1);
}
pub fn main() : i64 {
	return fact(4);
}
