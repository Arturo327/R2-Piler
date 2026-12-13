// std/io.r2 — entrada/salida: flujos stdio, descriptores unistd, `File` e impresión tipada.
//
// Antes había que importar `io`, `unistd` y `fs` por separado; ahora un solo
// `import "io"` cubre printf, ficheros, E/S de bajo nivel y la clase `File`
// (se cierra sola al morir). `FILE` es un newtype opaco sobre `ptr void`.
//
// Uso:
//   import "io";                   io::printf("x=%d\n", x)
//   from "io" import write, puts, File;

module "io";

pub newtype FILE = ptr void;

// flujos estándar
pub extern var stdin : FILE;
pub extern var stdout : FILE;
pub extern var stderr : FILE;

// apertura y cierre
pub extern fn fopen (path : borrow ptr i8, mode : borrow ptr i8) : own(fclose) FILE;
pub extern fn fclose (stream : consume FILE) : i32;
pub extern fn fdopen (fd : i32, mode : borrow ptr i8) : own(fclose) FILE;
pub extern fn fileno (stream : borrow FILE) : i32;

// salida y entrada formateadas
pub extern fn printf (fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn fprintf (stream : borrow FILE, fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn sprintf (dst : borrow ptr i8, fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn snprintf (dst : borrow ptr i8, n : u64, fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn scanf (fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn fscanf (stream : borrow FILE, fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn sscanf (s : borrow ptr i8, fmt : borrow ptr i8, ... borrow) : i32;

// salida y entrada sin formato
pub extern fn puts (s : borrow ptr i8) : i32;
pub extern fn putchar (c : i32) : i32;
pub extern fn fputs (s : borrow ptr i8, stream : borrow FILE) : i32;
pub extern fn fflush (stream : borrow FILE) : i32;
pub extern fn getchar () : i32;
pub extern fn fgets (dst : borrow ptr i8, n : i32, stream : borrow FILE) : ptr i8;
pub extern fn fgetc (stream : borrow FILE) : i32;
pub extern fn ungetc (c : i32, stream : borrow FILE) : i32;

// bloques y posicionamiento
pub extern fn fread (dst : borrow ptr void, size : u64, n : u64, stream : borrow FILE) : u64;
pub extern fn fwrite (src : borrow ptr void, size : u64, n : u64, stream : borrow FILE) : u64;
pub extern fn fseek (stream : borrow FILE, offset : i64, whence : i32) : i32;
pub extern fn ftell (stream : borrow FILE) : i64;
pub extern fn rewind (stream : borrow FILE) : void;
pub extern fn feof (stream : borrow FILE) : i32;
pub extern fn ferror (stream : borrow FILE) : i32;
pub extern fn clearerr (stream : borrow FILE) : void;

// ficheros en disco
pub extern fn remove (path : borrow ptr i8) : i32;
pub extern fn rename (old : borrow ptr i8, dst : borrow ptr i8) : i32;
pub extern fn perror (s : borrow ptr i8) : void;

// descriptores (unistd.h); ssize_t es i64 en LP64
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

// fichero que se cierra solo: guarda el FILE de fopen y lo cierra en destroy.
// Los métodos se llaman write_all/read_into porque read/write ya son los
// descriptores unistd de arriba.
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

// impresión tipada sobre stdout/stderr: cada `any` se formatea según su tag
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
