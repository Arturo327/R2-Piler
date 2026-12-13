// std/std.r2 —API plana de la librería estándar.
//
// Un solo `import "std";` da acceso a todo bajo `std::`: `std::malloc`,
// `std::printf`, `std::sqrt`, `std::sort`, `std::File`, ... Es un espejo de
// los módulos por dominio (`core`, `io`, `str`, `math`, `sort`, `fs`): si solo
// necesitas una parte, importa ese módulo y enlazas menos código.
//
// Uso:
//   import "std";
//   std::println("hola", 42);
//   var p : ptr void = std::malloc(16);
//   std::free(p);

module "std";

depends "m";

// ---------- memoria y proceso (core) ----------
pub extern fn malloc (n : u64) : own ptr void;
pub extern fn calloc (n : u64, size : u64) : own ptr void;
pub extern fn realloc (p : consume ptr void, n : u64) : own ptr void;
pub extern fn reallocarray (p : consume ptr void, nmemb : u64, size : u64) : own ptr void;
pub extern fn free (p : consume ptr void) : void;

allocator malloc;
deallocator free;

pub extern fn strdup (s : borrow ptr i8) : own ptr i8;
pub extern fn strndup (s : borrow ptr i8, n : u64) : own ptr i8;
pub extern fn getline (lineptr : ptr own ptr i8, n : borrow ptr u64, stream : borrow ptr void) : i64;
pub extern fn asprintf (strp : ptr own ptr i8, fmt : borrow ptr i8, ...) : i32;

pub extern fn atoi (s : borrow ptr i8) : i32;
pub extern fn atol (s : borrow ptr i8) : i64;
pub extern fn strtol (s : borrow ptr i8, end : borrow ptr ptr i8, base : i32) : i64;
pub extern fn strtoul (s : borrow ptr i8, end : borrow ptr ptr i8, base : i32) : u64;
pub extern fn strtoll (s : borrow ptr i8, end : borrow ptr ptr i8, base : i32) : i64;
pub extern fn strtoull (s : borrow ptr i8, end : borrow ptr ptr i8, base : i32) : u64;
pub extern fn strtod (s : borrow ptr i8, end : borrow ptr ptr i8) : f64;
pub extern fn strtof (s : borrow ptr i8, end : borrow ptr ptr i8) : f32;

pub extern fn getenv (name : borrow ptr i8) : ptr i8;
pub extern fn setenv (name : borrow ptr i8, value : borrow ptr i8, overwrite : i32) : i32;
pub extern fn unsetenv (name : borrow ptr i8) : i32;

pub extern fn qsort (base : borrow ptr void, n : u64, size : u64, cmp : borrow ptr fn(a : ptr void, b : ptr void) : i32) : void;
pub extern fn bsearch (key : borrow ptr void, base : borrow ptr void, n : u64, size : u64, cmp : borrow ptr fn(a : ptr void, b : ptr void) : i32) : ptr void;

pub extern fn __errno_location () : ptr i32;
pub extern fn strerror (errnum : i32) : ptr i8;

pub fn last () : i32 { return @__errno_location(); }

pub fn clear () : void { @__errno_location() = 0; }

pub fn message (code : i32) : ptr i8 { return strerror(code); }

pub extern fn atexit (cb : borrow ptr fn() : void) : i32;
pub extern fn system (cmd : borrow ptr i8) : i32;
pub extern fn exit (code : i32) : void;
pub extern fn abort () : void;

// ---------- E/S (io) ----------
pub newtype FILE = ptr void;

pub extern var stdin : FILE;
pub extern var stdout : FILE;
pub extern var stderr : FILE;

pub extern fn fopen (path : borrow ptr i8, mode : borrow ptr i8) : own(fclose) FILE;
pub extern fn fclose (stream : consume FILE) : i32;
pub extern fn fdopen (fd : i32, mode : borrow ptr i8) : own(fclose) FILE;
pub extern fn fileno (stream : borrow FILE) : i32;

pub extern fn printf (fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn fprintf (stream : borrow FILE, fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn sprintf (dst : borrow ptr i8, fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn snprintf (dst : borrow ptr i8, n : u64, fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn scanf (fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn fscanf (stream : borrow FILE, fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn sscanf (s : borrow ptr i8, fmt : borrow ptr i8, ... borrow) : i32;

pub extern fn puts (s : borrow ptr i8) : i32;
pub extern fn putchar (c : i32) : i32;
pub extern fn fputs (s : borrow ptr i8, stream : borrow FILE) : i32;
pub extern fn fflush (stream : borrow FILE) : i32;
pub extern fn getchar () : i32;
pub extern fn fgets (dst : borrow ptr i8, n : i32, stream : borrow FILE) : ptr i8;
pub extern fn fgetc (stream : borrow FILE) : i32;
pub extern fn ungetc (c : i32, stream : borrow FILE) : i32;

pub extern fn fread (dst : borrow ptr void, size : u64, n : u64, stream : borrow FILE) : u64;
pub extern fn fwrite (src : borrow ptr void, size : u64, n : u64, stream : borrow FILE) : u64;
pub extern fn fseek (stream : borrow FILE, offset : i64, whence : i32) : i32;
pub extern fn ftell (stream : borrow FILE) : i64;
pub extern fn rewind (stream : borrow FILE) : void;
pub extern fn feof (stream : borrow FILE) : i32;
pub extern fn ferror (stream : borrow FILE) : i32;
pub extern fn clearerr (stream : borrow FILE) : void;

pub extern fn remove (path : borrow ptr i8) : i32;
pub extern fn rename (old : borrow ptr i8, dst : borrow ptr i8) : i32;
pub extern fn perror (s : borrow ptr i8) : void;

pub extern fn read (fd : i32, buf : borrow ptr void, n : u64) : i64;
pub extern fn write (fd : i32, buf : borrow ptr void, n : u64) : i64;
pub extern fn open (path : borrow ptr i8, flags : i32, ... borrow) : i32;
pub extern fn close (fd : i32) : i32;
pub extern fn lseek (fd : i32, offset : i64, whence : i32) : i64;
pub extern fn dup (fd : i32) : i32;
pub extern fn dup2 (oldfd : i32, newfd : i32) : i32;
pub extern fn pipe (fds : borrow ptr i32) : i32;
pub extern fn fsync (fd : i32) : i32;
pub extern fn getpid () : i32;
pub extern fn isatty (fd : i32) : i32;
pub extern fn access (path : borrow ptr i8, mode : i32) : i32;
pub extern fn unlink (path : borrow ptr i8) : i32;
pub extern fn sleep (seconds : u32) : u32;

// ---------- texto (str) ----------
pub extern fn strlen (s : borrow ptr i8) : u64;
pub extern fn strnlen (s : borrow ptr i8, n : u64) : u64;
pub extern fn strcmp (a : borrow ptr i8, b : borrow ptr i8) : i32;
pub extern fn strncmp (a : borrow ptr i8, b : borrow ptr i8, n : u64) : i32;
pub extern fn strcasecmp (a : borrow ptr i8, b : borrow ptr i8) : i32;
pub extern fn strncasecmp (a : borrow ptr i8, b : borrow ptr i8, n : u64) : i32;
pub extern fn strcpy (dst : borrow ptr i8, src : borrow ptr i8) : ptr i8;
pub extern fn strncpy (dst : borrow ptr i8, src : borrow ptr i8, n : u64) : ptr i8;
pub extern fn strcat (dst : borrow ptr i8, src : borrow ptr i8) : ptr i8;
pub extern fn strncat (dst : borrow ptr i8, src : borrow ptr i8, n : u64) : ptr i8;
pub extern fn strchr (s : borrow ptr i8, c : i32) : ptr i8;
pub extern fn strrchr (s : borrow ptr i8, c : i32) : ptr i8;
pub extern fn strstr (s : borrow ptr i8, sub : borrow ptr i8) : ptr i8;
pub extern fn strtok (s : ptr i8, delim : borrow ptr i8) : ptr i8;
pub extern fn strtok_r (s : ptr i8, delim : borrow ptr i8, save : borrow ptr ptr i8) : ptr i8;

pub extern fn memchr (s : borrow ptr void, c : i32, n : u64) : ptr void;
pub extern fn memrchr (s : borrow ptr void, c : i32, n : u64) : ptr void;
pub extern fn memcpy (dst : borrow ptr void, src : borrow ptr void, n : u64) : ptr void;
pub extern fn memmove (dst : borrow ptr void, src : borrow ptr void, n : u64) : ptr void;
pub extern fn memset (dst : borrow ptr void, c : i32, n : u64) : ptr void;
pub extern fn memcmp (a : borrow ptr void, b : borrow ptr void, n : u64) : i32;

pub extern fn isalpha (c : i32) : i32;
pub extern fn isdigit (c : i32) : i32;
pub extern fn isalnum (c : i32) : i32;
pub extern fn isupper (c : i32) : i32;
pub extern fn islower (c : i32) : i32;
pub extern fn isspace (c : i32) : i32;
pub extern fn isblank (c : i32) : i32;
pub extern fn iscntrl (c : i32) : i32;
pub extern fn isgraph (c : i32) : i32;
pub extern fn isprint (c : i32) : i32;
pub extern fn ispunct (c : i32) : i32;
pub extern fn isxdigit (c : i32) : i32;
pub extern fn toupper (c : i32) : i32;
pub extern fn tolower (c : i32) : i32;

pub struct Str {
	buf : ptr i8;
	len : i64;
}

pub fn of (s : borrow ptr i8) : Str
{
	var r : Str;
	r.buf = s;
	r.len = strlen(s) as i64;
	return r;
}

pub fn length (s : Str) : i64 { return s.len; }

pub fn cstr (s : Str) : ptr i8 { return s.buf; }

pub fn equals (s : Str, other : borrow ptr i8) : i64
{
	var n : i64 = strlen(other) as i64;
	return n == s.len && strncmp(s.buf, other, s.len as u64) == 0;
}

pub fn compare (s : Str, other : borrow ptr i8) : i64
{
	var n : i64 = strlen(other) as i64;
	var take : i64 = s.len;
	if (n < take) take = n;
	var c : i64 = strncmp(s.buf, other, take as u64) as i64;
	return c != 0 ? c : s.len - n;
}

pub fn find (s : Str, c : i8) : i64
{
	var i : i64 = 0;
	while (i < s.len) {
		if (s.buf[i] == c) return i;
		i++;
	}
	return -1;
}

pub fn slice (s : Str, start : i64, stop : i64) : Str
{
	var r : Str;
	r.buf = s.buf + start;
	r.len = stop - start;
	return r;
}

// ---------- números y tiempo (math) ----------
pub extern fn abs (x : i32) : i32;
pub extern fn labs (x : i64) : i64;
pub extern fn llabs (x : i64) : i64;
pub extern fn rand () : i32;
pub extern fn srand (seed : u32) : void;

pub extern fn fabs (x : f64) : f64;
pub extern fn sqrt (x : f64) : f64;
pub extern fn pow (x : f64, y : f64) : f64;
pub extern fn floor (x : f64) : f64;
pub extern fn ceil (x : f64) : f64;
pub extern fn fmod (x : f64, y : f64) : f64;
pub extern fn log (x : f64) : f64;
pub extern fn exp (x : f64) : f64;
pub extern fn sin (x : f64) : f64;
pub extern fn cos (x : f64) : f64;
pub extern fn fabsf (x : f32) : f32;
pub extern fn sqrtf (x : f32) : f32;

pub extern fn time (out : borrow ptr i64) : i64;
pub extern fn clock () : i64;
pub extern fn gettimeofday (tv : borrow ptr void, tz : borrow ptr void) : i32;
pub extern fn nanosleep (req : borrow ptr void, rem : borrow ptr void) : i32;
pub extern fn difftime (end : i64, begin : i64) : f64;

pub struct Tm {
	tm_sec : i32;
	tm_min : i32;
	tm_hour : i32;
	tm_mday : i32;
	tm_mon : i32;
	tm_year : i32;
	tm_wday : i32;
	tm_yday : i32;
	tm_isdst : i32;
	tm_gmtoff : i64;
	tm_zone : ptr i8;
}

pub extern fn strftime (dst : borrow ptr i8, n : u64, fmt : borrow ptr i8, tm : borrow ptr void) : u64;
pub extern fn mktime (tm : borrow ptr void) : i64;
pub extern fn localtime (t : borrow ptr i64) : ptr Tm;
pub extern fn gmtime (t : borrow ptr i64) : ptr Tm;
pub extern fn asctime (tm : borrow ptr Tm) : ptr i8;

// ---------- ordenación (sort) ----------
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

// ---------- impresión tipada ----------
fn emit (stream : FILE, rest : ...any) : void
{
	var i : i64 = 0;
	while (i < rest.len) {
		var v : any = rest[i];
		if (v.tag == "f64") {
			fprintf(stream, "%f", v as f64);
		} elif (v.tag == "f32") {
			fprintf(stream, "%f", (v as f32) as f64);
		} elif (v.tag == "string" || v.tag == "ptr i8") {
			fprintf(stream, "%s", v as ptr i8);
		} elif (v.tag == "nil") {
			fprintf(stream, "(null)");
		} elif (v.tag == "u64") {
			fprintf(stream, "%lu", v.value as u64);
		} else {
			fprintf(stream, "%ld", v.value);
		}
		i++;
	}
}

pub fn print (rest : ...any) : void { emit(stdout, rest...); }

pub fn eprint (rest : ...any) : void { emit(stderr, rest...); }

pub fn println (rest : ...any) : void
{
	print(rest...);
	putchar('\n');
}

pub fn eprintln (rest : ...any) : void
{
	eprint(rest...);
	fprintf(stderr, "\n");
}

// ---------- fichero que se cierra solo (io) ----------
pub class File {
	handle : FILE;

	init (self, path : borrow ptr i8, mode : borrow ptr i8) {
		self.handle = fopen(path, mode);
	}

	destroy (self) {
		if (self.handle != NULL) fclose(self.handle);
	}

	fn ok (self) : i64 { return self.handle != NULL; }
	fn fd (self) : i32 { return fileno(self.handle); }

	fn write_all (self, data : u8[]) : i64
	{
		return fwrite(data, 1, data.len, self.handle) as i64;
	}

	fn read_into (self, dst : u8[]) : i64
	{
		return fread(dst, 1, dst.len, self.handle) as i64;
	}

	fn flush (self) : i64 { return fflush(self.handle) as i64; }

	fn seek (self, offset : i64, whence : i32) : i64
	{
		return fseek(self.handle, offset, whence) as i64;
	}

	fn tell (self) : i64 { return ftell(self.handle); }

	fn eof (self) : i64 { return feof(self.handle) as i64; }
}
