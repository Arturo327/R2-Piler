// std/sort.r2 — ordenación y búsqueda en R2 puro.
//
// A diferencia de `core::qsort`, estos fn reciben un slice y leen su `.len`,
// así que no hay que pasar puntero, tamaño ni comparador `ptr fn`. No hay
// genéricos en R2: se proporciona una sobrecarga por tipo hoja.
//
// Uso:
//   from "sort" import sort, find;
//   sort(vals);                 // vals : i64[]
//   var i : i64 = find(vals, 3); // -1 si no está (vals debe estar ordenado)

module "sort";

// inserción directa: estable y suficiente para arrays pequeños
pub fn sort (v : i64[]) : void
{
	var i : i64 = 1;
	while (i < v.len) {
		var x : i64 = v[i];
		var j : i64 = i;
		while (j > 0 && v[j - 1] > x) {
			v[j] = v[j - 1];
			j--;
		}
		v[j] = x;
		i++;
	}
}

pub fn sort (v : u64[]) : void
{
	var i : i64 = 1;
	while (i < v.len) {
		var x : u64 = v[i];
		var j : i64 = i;
		while (j > 0 && v[j - 1] > x) {
			v[j] = v[j - 1];
			j--;
		}
		v[j] = x;
		i++;
	}
}

pub fn sort (v : f64[]) : void
{
	var i : i64 = 1;
	while (i < v.len) {
		var x : f64 = v[i];
		var j : i64 = i;
		while (j > 0 && v[j - 1] > x) {
			v[j] = v[j - 1];
			j--;
		}
		v[j] = x;
		i++;
	}
}

// búsqueda binaria sobre un slice ordenado; devuelve -1 si no está
pub fn find (v : i64[], x : i64) : i64
{
	var lo : i64 = 0;
	var hi : i64 = v.len - 1;
	while (lo <= hi) {
		var mid : i64 = lo + ((hi - lo) / 2);
		if (v[mid] == x) return mid;
		if (v[mid] < x) lo = mid + 1; else hi = mid - 1;
	}
	return -1;
}

pub fn find (v : u64[], x : u64) : i64
{
	var lo : i64 = 0;
	var hi : i64 = v.len - 1;
	while (lo <= hi) {
		var mid : i64 = lo + ((hi - lo) / 2);
		if (v[mid] == x) return mid;
		if (v[mid] < x) lo = mid + 1; else hi = mid - 1;
	}
	return -1;
}

pub fn find (v : f64[], x : f64) : i64
{
	var lo : i64 = 0;
	var hi : i64 = v.len - 1;
	while (lo <= hi) {
		var mid : i64 = lo + ((hi - lo) / 2);
		if (v[mid] == x) return mid;
		if (v[mid] < x) lo = mid + 1; else hi = mid - 1;
	}
	return -1;
}
