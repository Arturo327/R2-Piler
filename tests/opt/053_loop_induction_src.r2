// Inducción de puntero + LICM: la base y la escala salen del bucle y el
// índice se convierte en un puntero incrementado.
pub fn main() : i64 {
	arr xs : i64[4];
	var total : i64 = 0;
	var i : i64 = 0;
	xs[0] = 3;
	xs[1] = 5;
	xs[2] = 7;
	xs[3] = 11;
	while (i < 4) {
		total += xs[i];
		i++;
	}
	return total;
}
