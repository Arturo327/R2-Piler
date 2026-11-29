// Bucle con acceso indexado: la inducción debe eliminar el mul y el add
// de la dirección en el cuerpo del bucle.
pub fn main() : i64 {
	arr xs : i64[8];
	var total : i64 = 0;
	var i : i64 = 0;
	while (i < 8) {
		xs[i] = i + 1;
		total += xs[i];
		i++;
	}
	if (total != 36) { return 1; }
	return 0;
}
