// std/io.r2 — entrada/salida de libc (stdio.h).
//
// Los `pub extern fn` variádicos (`...`) mantienen los argumentos extra sin
// comprobar, igual que en C. `stdin`/`stdout`/`stderr` son variables externas
// de tipo FILE.
//
// Uso:
//   import "io" as out;               out::printf("x=%d\n", x);
//   from "io" import printf, puts;    puts("hola");
//   from "io" import FILE, fopen;     var f : FILE = fopen("a.txt", "r");

module "io";

// FILE* de C es un handle opaco: `newtype` sobre `ptr void` lo mantiene
// nominalmente distinto de cualquier otro puntero, sin poder mezclarlo con
// ellos sin un `as` explícito. Se nombra como `io::FILE` o `from "io" import FILE`.
pub newtype FILE = ptr void;

// flujos estándar
pub extern var stdin : FILE;
pub extern var stdout : FILE;
pub extern var stderr : FILE;

// apertura y cierre de flujos
pub extern fn fopen (path : borrow ptr i8, mode : borrow ptr i8) : own(fclose) FILE;
pub extern fn fclose (stream : consume FILE) : i32;

// salida formateada
pub extern fn printf (fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn fprintf (stream : borrow FILE, fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn sprintf (dst : borrow ptr i8, fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn snprintf (dst : borrow ptr i8, n : u64, fmt : borrow ptr i8, ... borrow) : i32;

// entrada formateada (los extra son sin comprobar, como en C)
pub extern fn scanf (fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn fscanf (stream : borrow FILE, fmt : borrow ptr i8, ... borrow) : i32;
pub extern fn sscanf (s : borrow ptr i8, fmt : borrow ptr i8, ... borrow) : i32;

// salida sin formato
pub extern fn puts (s : borrow ptr i8) : i32;
pub extern fn putchar (c : i32) : i32;
pub extern fn fputs (s : borrow ptr i8, stream : borrow FILE) : i32;
pub extern fn fflush (stream : borrow FILE) : i32;

// entrada
pub extern fn getchar () : i32;
pub extern fn fgets (dst : borrow ptr i8, n : i32, stream : borrow FILE) : ptr i8;

// lectura y escritura en bloques (size_t -> u64)
pub extern fn fread (dst : borrow ptr void, size : u64, n : u64, stream : borrow FILE) : u64;
pub extern fn fwrite (src : borrow ptr void, size : u64, n : u64, stream : borrow FILE) : u64;

// posicionamiento y estado del flujo (long -> i64)
pub extern fn fseek (stream : borrow FILE, offset : i64, whence : i32) : i32;
pub extern fn ftell (stream : borrow FILE) : i64;
pub extern fn rewind (stream : borrow FILE) : void;
pub extern fn feof (stream : borrow FILE) : i32;

// diagnósticos
pub extern fn perror (s : borrow ptr i8) : void;
