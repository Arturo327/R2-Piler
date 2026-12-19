fn f(c : i64) : void {
	do {
		c++;
	} while (c < 3);
	do c++; while (c < 5) else {
		c = 0;
	}
	do c++; while (c < 7) else c--;
	do do c++; while (c); while (c);
}
