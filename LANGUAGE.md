# R2-Lang — Especificación del lenguaje

Especificación completa de R2-Lang, el lenguaje que compila R2-Piler. Está pensada para dos
lecturas: aprender el lenguaje por partes, siguiendo los ejemplos mínimos de cada punto, y
consultar después una regla exacta o un mensaje de diagnóstico. Ninguna regla se resume
eliminándola: los casos límite y los mensajes exactos quedan en el mismo punto, en las reglas o
en el punto 13.

## Contenido

- [1. Panorama](#1-panorama)
  - [1.1 Un programa mínimo](#11-un-programa-mínimo)
  - [1.2 Cómo leer este documento](#12-cómo-leer-este-documento)
  - [1.3 Mapa del lenguaje](#13-mapa-del-lenguaje)
- [2. Estructura léxica](#2-estructura-léxica)
  - [2.1 Comentarios](#21-comentarios)
  - [2.2 Identificadores y keywords](#22-identificadores-y-keywords)
  - [2.3 Literales enteros](#23-literales-enteros)
  - [2.4 Literales char](#24-literales-char)
  - [2.5 Literales float](#25-literales-float)
  - [2.6 Literales string](#26-literales-string)
- [3. Tipos](#3-tipos)
  - [3.1 Enums](#31-enums)
  - [3.2 Aliases y newtypes](#32-aliases-y-newtypes)
  - [3.3 Arrays y slices](#33-arrays-y-slices)
  - [3.4 Structs y uniones](#34-structs-y-uniones)
  - [3.5 `const`](#35-const)
  - [3.6 Memoria dinámica: `new` y `delete`](#36-memoria-dinámica-new-y-delete)
  - [3.7 Clases y métodos](#37-clases-y-métodos)
  - [3.8 La vida de un valor propio: destrucción automática y `defer`](#38-la-vida-de-un-valor-propio-destrucción-automática-y-defer)
- [4. Operadores: precedencia y asociatividad](#4-operadores-precedencia-y-asociatividad)
- [5. Expresiones](#5-expresiones)
- [6. Sentencias](#6-sentencias)
- [7. Scopes y variables](#7-scopes-y-variables)
- [8. Funciones](#8-funciones)
  - [8.1 `extern` (interoperabilidad con C)](#81-extern-interoperabilidad-con-c)
  - [8.2 Punteros a función](#82-punteros-a-función)
  - [8.3 Sobrecarga de funciones y métodos](#83-sobrecarga-de-funciones-y-métodos)
  - [8.4 Importar headers C](#84-importar-headers-c)
  - [8.5 Plantillas](#85-plantillas)
- [9. Globals](#9-globals)
  - [9.1 Visibilidad (`pub` / `export`) y nombre de módulo](#91-visibilidad-pub--export-y-nombre-de-módulo)
  - [9.2 Módulos e importaciones](#92-módulos-e-importaciones)
- [10. Condiciones](#10-condiciones)
- [11. Entry point y salida](#11-entry-point-y-salida)
- [12. Comportamiento indefinido](#12-comportamiento-indefinido)
- [13. Avisos (warnings)](#13-avisos-warnings)
- [14. Optimizaciones](#14-optimizaciones)
- [15. Gramática (EBNF)](#15-gramática-ebnf)
- [16. Uso del compilador](#16-uso-del-compilador)
- [Apéndice. Glosario](#apéndice-glosario)

---

## 1. Panorama

R2-Lang es un lenguaje imperativo, estática y fuertemente tipado. Las conversiones
explícitas se escriben con `expr as type`; además existen ensanchamientos
implícitos silenciosos cuando el valor no puede perderse (mismo signo a más
ancho, o sin signo a un tipo con signo mayor). Cualquier otra conversión exige
un cast explícito.

### 1.1 Un programa mínimo

```r2
pub fn main () : i64 {
    var total : i64 = 0;
    var i : i64 = 1;
    while (i <= 3) {
        total += i;
        i++;
    }
    return total;   // el programa termina con código 6
}
```

Fíjate en tres ideas que se repiten en todo el lenguaje:

- `main` es `pub`, devuelve `i64` y ese valor es el código de salida del
  programa (el punto 11).
- Cada variable lleva su tipo escrito: no hay tipos inferidos, salvo los
  literales flexibles y las formas con `new` que se indican expresamente.
- `i++` es una sentencia postfija, no una expresión que pueda usarse dentro
  de un `return` (el punto 6).

### 1.2 Cómo leer este documento

- **Si empiezas**: sigue el orden 1.1, los literales del punto 2, la tabla de
  tipos del punto 3, expresiones y sentencias (puntos 5 y 6) y funciones
  (punto 8). Después vienen punteros, memoria dinámica, clases y módulos.
- **Si buscas una regla**: la tabla de contenido enlaza cada punto. Los
  mensajes entre backticks son literales y están en inglés a propósito: son
  el texto exacto que emite el compilador.
- **Si un ejemplo no compila**: el texto que lo acompaña dice por qué. Los
  ejemplos marcados como «no vale» o «error» son intencionadamente inválidos.
- Además de `ERROR:` y `WARNING:`, el compilador emite líneas `note:` con contexto adicional
  de un error o aviso (por ejemplo, la traza de una instanciación de plantilla, el punto 8.5,
  o el motivo del rechazo de una candidata sobrecargada, el punto 8.3). Una línea `note:` no
  cuenta como error ni como aviso y no afecta a `-F`/`--werror`.

### 1.3 Mapa del lenguaje

Esta lista es un mapa, no la definición: cada bullet enlaza el punto donde
está la referencia completa.

#### Tipos y datos


- Tipos primitivos: `i8`, `u8`, `i16`, `u16`, `i32`, `u32`, `i64`, `u64`, los flotantes `f32` y
  `f64` (IEEE 754) y `void`. `char` es un alias de `i8`: en los mensajes siempre aparece
  `i8`.
- Enums nominales definidos por el usuario (`enum Dias : u8 { Lunes, Martes }`), con un tipo subyacente entero (por defecto `u32`). Ver el punto 3.1.
- Aliases de tipo transparentes (`type Index = u32`) y tipos nominales nuevos (`newtype Seconds = u32`). Ver el punto 3.2.
- Punteros (`ptr T`, `ptr void`, `ptr fn(...)`), `$x` dirección, `@p` desreferencia, `p[i]`
  indexación, el literal `NULL`, `sizeof`/`alignof`/`offsetof`, aritmética y comparación de
  punteros y casts solo entre punteros. Ver el punto 3 y el punto 5.
- Literales string, de tipo `string`, que se comportan como `ptr i8` donde se espera uno. Ver el punto 2.6.
- Arrays concretos de rango N (`arr m : i32[2][3]`) con inicializadores exhaustivos/designados,
  `.len`/`sizeof`/`alignof`, indexación y decay a puntero; vistas locales **no propietarias**
  (`var v : i32[2][3] = m`); slices `T[]`/`T[][]`/... y tipos mixtos `T[R][]` como parámetros,
  locales y tipos de retorno (un array concreto se devuelve como puntero). Ver el punto 3.3 y el
  punto 8.
- Structs y uniones (`struct P { x : i32; y : i32; }`, `union V { i : i64; b : u8[8]; }`) con
  layout C (y `packed struct` sin padding), miembros anidados anónimos, **bitfields** (`x : u8 :
  3`, `x : u3`), inicializadores designados parciales con zero-fill y literales `{...} as T`,
  acceso `.` con auto-desreferencia sobre punteros, copia por valor, paso de argumentos y
  retorno por valor.
  - Ver el punto 3.4.
- El tipo builtin `any` es un `struct` de 16 bytes (`tag : ptr i8`, `value : i64`) que empaqueta
  en silencio cualquier escalar, enum, newtype, puntero, string o `NULL`; `.tag` da el nombre
  del tipo original y `x as T` lo desembala. Ver el punto 3.4 y el punto 8.

#### Sentencias, funciones y módulos

- Sentencias: `if`/`elif`/`else`, `while`/`do`-`while`/`for` con `else` opcional (salida
  natural), `for` (C-style y por índice sobre arrays/slices), `break`/`continue` (también con
  nivel: `break N`, `continue N`), `switch` con `case`/`default`, `static var`/`static arr`
  dentro de funciones, la multi-asignación `a, b = f();` y el ternario `?:` como expresión. Ver
  el punto 5 y el punto 6.
- Funciones solo a nivel top-level, con parámetros por valor o por referencia (`&T`), un
  parámetro variádico final opcional (`fn f (fmt : ptr i8, rest : ...i64)`, que dentro de la
  función es un slice `i64[]`, más `...any` para valores heterogéneos), *spread* de un slice en
  una llamada variádica (`f(s...)`) y uno o varios valores de retorno (`fn f() : i64, u32`). Ver
  el punto 8.
- **Punteros a función** (`ptr fn(a : i32, b : i32) : i32`; `fn(...)` sin `ptr` es lo mismo): el
  nombre de cualquier función de firma fija es un valor de ese tipo, se guardan en
  locales/parámetros/retornos/globales/`static`/campos de struct y se llaman con la sintaxis
  postfija normal (`cb(4, 5)`, `s.cb()`, `table[i](x)`), con la firma comprobada al asignar. Ver
  el punto 8.2.
- Plantillas de funciones, métodos, `init` y operadores parametrizadas por tipos, con
  restricciones de operadores o contextuales (`class`, `init`, `[]`), inferencia de argumentos
  de tipo y argumentos explícitos `<T>`. Ver el punto 8.5.
- Interoperabilidad con C vía declaraciones `extern fn` / `extern var`, que no llevan cuerpo ni
  init y conservan su nombre C; una `extern fn` puede terminar en `, ...` sin tipo (`printf`).
  Ver el punto 8.1.
- Visibilidad top-level: privado por defecto (`pub` para exportar a nivel R2) y `export` para
  exponer un símbolo plano enlazable desde C, también en structs/uniones/enums/`type`/`newtype`.
  Un fichero puede renombrar su módulo con `module "nombre";`, que sustituye al nombre derivado
  de la ruta. Ver el punto 9.1.
- Scopes de bloque con shadowing entre scopes.
- Entry point: `pub fn main() : i64`, con argumentos opcionales (`argc`/`argv`, ver el punto 11).
- El compilador genera código para x86-64; el binario se obtiene enlazando con `gcc` (p. ej.
  `gcc prog.s -o prog`).

Un error de compilación detiene el proceso; los warnings no.

---

## 2. Estructura léxica

> **Idea clave:** este punto define cómo se escriben los tokens. El
> significado de cada construcción se explica en los puntos siguientes.


### 2.1 Comentarios

`//` hasta el fin de línea y `/* ... */` para bloques (no anidados: cierran en el primer `*/`).
Solo `\n` termina un comentario de línea: un `\r` solitario no es fin de línea y lo consume como
un carácter más. Un `/*` sin cerrar es error (`block comment is not closed`).

### 2.2 Identificadores y keywords

Identificadores: `[a-zA-Z_][a-zA-Z0-9_]*`.

Keywords (una palabra clave nunca puede usarse como identificador):

```
fn  if    for    arr   i8   u8   i16  u16  i32  u32
i64  u64   f32  f64  var   char  elif  else  void
while  do  return  as  enum  extern  export
break  continue  switch  static
ptr  NULL  sizeof  struct  union  packed
alignof  offsetof  import  any
new  delete  drop  reset  class  const  defer
```

- `::` es un único token (el cualificador de módulo) y no puede aparecer con espacios entre los
  dos `:`.
- `@` y `$` son operadores unarios, no palabras clave.
- `op` tampoco es una keyword: es contextual dentro del cuerpo de una clase, seguido de un
  operador (el punto 3.7); fuera de ahí sigue siendo un identificador normal.
- Igual de contextuales son `module`, `from`, `depends`, `type`, `newtype`, `pub`, `priv`,
  `case` y `default`: solo lo son en la posición en que se esperan y en cualquier otra
  son identificadores normales (puedes declarar `var pub : i64;`, llamar a una función `case(x)`
  o tener un campo `priv : i64;`).
- En concreto: `module`/`from`/`depends` solo lo son antepuestos a un string literal (`module
  "m";`, `from "m" import ...;`), `type`/`newtype` solo seguidos de `IDENT =`, `pub` solo
  anteponiendo una declaración top-level, `priv` solo anteponiendo un método de clase y
  `case`/`default` solo dentro de un `switch`.
- En cambio `import` sigue siendo una keyword reservada en cualquier posición.
- En un bitfield, `uN`/`iN` (`u3`, `i5`, ...) **no** son keywords: son identificadores a los que
  solo el contexto de campo de struct da significado (el punto 3.4).

### 2.3 Literales enteros

- Decimal: `42`. Hexadecimal: `0x10` / `0X10`. Octal: `0o17` / `0O17`. Binario: `0b101` / `0B101`.
- Los decimales con ceros a la izquierda (`007`) son decimales, no octales. `0` solo es decimal.
- Sufijo `u` / `U` → literal `u64`; sin sufijo → literal `i64`, tipado según el contexto.
- Desbordar los 64 bits en cualquier base no es error: emite un **warning** y trunca el valor a
  64 bits (`literal does not fit in 64 bits, truncated to …`). Dígito inválido para la base o
  prefijo sin dígitos: error.
- `2^63` sin sufijo (`9223372036854775808`, `0x8000000000000000`, `0o1000000000000000000000`,
  `0b1` + 63 ceros) se guarda en crudo y se resuelve según el contexto: `-2^63` vale
  `INT64_MIN`, un `2^63` positivo suelto es error (`literal … does not fit in type i64; it is
  too large (the 'u' suffix makes it a u64 literal)`), y en contexto `u64` adopta `u64` en
  silencio.
- Se admite `_` como separador entre dígitos (`1_000`, `0xFF_FF`, `0b1010_1010`); no puede ir al
  inicio, al final ni justo tras el prefijo (`_42`, `42_`, `0x_FF` son error).

### 2.4 Literales char

- `'c'`, exactamente un carácter. Vacío, multichar, newline dentro o sin cerrar: error.
- Escapes válidos: `\n` `\t` `\r` `\0` `\\` `\'` `\"` y `\xHH` (exactamente dos dígitos hexadecimales; `'\x41'` es `'A'`). Escapes desconocidos: error.
- Un literal char tiene tipo `i8` (1 byte con signo, rango -128..127). La keyword `char` puede
  usarse en lugar de `i8` en declaraciones de tipos, parámetros, retornos y casts: es un alias
  de `i8` sin tipo propio.

### 2.5 Literales float

- Formas decimales con exponente opcional: `1.5`, `1e3`, `1.5e-3`, `.5`. El punto debe ir
  seguido de al menos un dígito; `1.` no es un literal float. Se admite `_` entre dígitos en la
  mantisa y el exponente (`1_000.5`).
- Sin sufijo, un literal float tiene tipo `f64`.
  - En un contexto `f32` (init, asignación, argumento, `return` o el otro operando de un binario)
    adopta `f32` en silencio y **redondea al más cercano**; si el redondeo desborda a infinito
    emite un warning (`literal does not fit in type f32; it is rounded to infinity`).
  - No hay sufijos `f`/`f32`/`f64`: escribe `1.5 as f32` si necesitas forzar el tipo.
- Un literal float es **flexible** como los enteros: adopta el tipo flotante del contexto; si el
  contexto es entero, es error (no hay conversión implícita float→entero). Un exponente sin
  dígitos (`1e`), un sufijo (`1.5u`, `1.5f`) o un dígito pegado (`1.5x`) son error léxico.
- Un literal float demasiado grande para `f64` (`1e400`) emite un warning y vale infinito.
- Plegado: las expresiones hechas solo de literales float se pliegan en compilación con
  **semántica IEEE** (divisiones por cero incluidas: `1.0 / 0.0` es infinito y `0.0 / 0.0` es
  NaN).

### 2.6 Literales string

- `"..."` con los mismos escapes que char, más `\<newline>` como continuación de línea.
- Un string no puede contener un newline real sin escapar.
- Un literal string tiene tipo `string` y **adopta `ptr i8`** en cualquier contexto que lo pida:
  `var p : ptr i8 = "abc";`, `f("abc")` con `f(p : ptr i8)`, `return "abc";` desde una función
  `ptr i8`. `sizeof("abc")` vale `4` (los bytes más el terminador nulo) y el literal vive en
  memoria estática de solo lectura.
- Un literal string **no** es un valor de verdad: `if ("abc")`, `!"abc"`, `"abc" && x` son error. Un puntero (`ptr T`) y `NULL` sí lo son.
- En aritmética y comparaciones se comporta como `ptr i8` (es un puntero más): `"abc" + 1` es
  `ptr i8` y `p == "abc"` vale con `p : ptr i8`. Restar dos literales string (`"abc" - "ab"`) es
  válido — da la distancia en elementos (aquí bytes, porque un literal string es `ptr i8`) —
  pero advierte (`subtracting two string literals is probably a mistake`). No hay concatenación
  de strings.

---

## 3. Tipos

> **Idea clave:** la tabla siguiente es el mapa de tipos. Después de la
> tabla están las reglas de conversión: en R2-Lang casi nada se convierte
> en silencio, salvo el ensanchamiento que no puede perder información,
> `NULL`, el literal string y `ptr void`. El glosario final resume términos
> como *lvalue*, *decay* o *literal flexible* la primera vez que importan.


| Tipo | Tamaño | Rango / representación |
|------|--------|------------------------|
| `i8` (`char`) | 1 byte | Con signo, -128..127. |
| `u8` | 1 byte | Sin signo, 0..255. |
| `i16` | 2 bytes | Con signo, -32768..32767. |
| `u16` | 2 bytes | Sin signo, 0..65535. |
| `i32` | 4 bytes | Con signo. |
| `u32` | 4 bytes | Sin signo. |
| `i64` | 8 bytes | Entero con signo, complemento a 2. Aritmética con wrap definido. |
| `u64` | 8 bytes | Entero sin signo, módulo 2^64. |
| `f32` | 4 bytes | Flotante IEEE 754 de precisión simple. Alineación 4. |
| `f64` | 8 bytes | Flotante IEEE 754 de doble precisión. Alineación 8. |
| `enum E : B` | = `B` | Tipo nominal entero; se representa como su tipo subyacente `B` (por defecto `u32`). |
| `type X = T` | = `T` | Alias transparente: `X` **es** `T`. |
| `newtype X = T` | = `T` | Tipo nominal distinto con la misma representación física que `T`. |
| `struct X` / `union X` | calculado | Tipo nominal agregado: campos con offsets C-like y alineación natural; la unión solapa todos sus miembros en el offset 0. |
| `any` | 16 bytes | Struct builtin `{ tag : ptr i8; value : i64; }` (align 8) para valores heterogéneos: empaqueta en silencio escalares (enteros y floats), enums, newtypes, punteros, strings y `NULL` (el punto 3.4). |
| `ptr T` | 8 bytes | Puntero a `T`. |
| `ptr void` | 8 bytes | Puntero sin tipo apuntado. Convierte **en silencio** desde y hacia cualquier `ptr T` (init, asignación, argumento, `return`); sin aritmética ni desreferencia. |
| `ptr fn(params) : R` | 8 bytes | Puntero a una firma de función (el punto 8.2). `fn(...)` sin `ptr` es el mismo tipo, así que `var cb : fn(a : i32) : i32` y `var cb : ptr fn(a : i32) : i32` son idénticos. Una firma **suelta** (sin `ptr`) nunca es un valor. |
| `T[N]` | `N * sizeof(T)` | Array concreto de `N` elementos de tipo `T`, contiguo (row-major). Se declara con `arr` o con `var`; `N` es una constante entera > 0. |
| `T[R][C]…` | `R*C*…*sizeof(leaf)` | Array concreto multidimensional row-major (la primera dimensión es la más externa); se indexa `m[i][j]…`. Con `arr` o `var`. |
| `T[]` | 16 bytes | Slice/vista de rango 1: puntero a los datos + longitud. Parámetros, locales y tipo de retorno. |
| `T[][]` ... `T[]...[]` | `8 * (1 + N)` bytes | Slice genérico de rango N: puntero al elemento hoja + una longitud `i64` por dimensión (rango 2 = 24 bytes, rango 3 = 32, ...). Parámetros, locales y tipo de retorno. |
| `T[2][]`, `T[][3]`, ... | descriptor | Tipo mixto: dimensiones escritas (estáticas, en el tipo) y `[]` (longitudes runtime). `sizeof` es el del descriptor: `8 * (1 + dinámicas)` (el punto 3.3). |
| `nil` (`NULL`) | 8 bytes | Tipo propio del único valor `NULL`. Se convierte en silencio a cualquier `ptr T`. |
| `string` (`"..."`) | 8 bytes | Tipo propio del literal string. Se convierte en silencio a `ptr i8`. |
| `void` | — | Solo como tipo de retorno de función. |

`char` es un alias de `i8` aceptado solo donde se escribe un tipo (`var x : char`, `fn f(a :
char) : char`, `x as char`). No existe como tipo propio: en los mensajes aparece `i8`.

Reglas de tipos (estrictas; los únicos implícitos son el ensanche que no puede perder valor —incluido `f32`→`f64`—, `NULL`, el literal string y `ptr void`):

- **Literales flexibles**: un literal (o `-literal`, o una expresión hecha solo de literales)
  adopta en silencio el tipo que le pide el contexto si su valor cabe en él: `var u : u64 = 1`,
  `take_i64('a')`, `c > 5` (el `5` se vuelve `i8`), `var v : u64 = 9223372036854775808` (sin
  sufijo, cabe en `u64`).
  - Las subexpresiones puramente literales se **pliegan en compilación** con semántica de wrap,
    y el chequeo de rango se hace sobre el valor plegado: `var w : char = 100 * 100` es error
    (`literal 10000 does not fit in type i8`, reportado en el operador).
  - Los casts de literales también pliegan (el valor se trunca al tipo del cast antes de
    plegar): `-(5 as u64)` es la constante `u64` exacta, `(300 as u8) > 200` pliega a `0`.
  - El divisor cero conocido (literal, plegado o tras un cast) es **error de compilación**
    (`division by zero`, reportado en el divisor; `division by zero in constant expression`,
    reportado en el operador, si ambos operandos son literales).
  - No se pliegan y se dejan al hardware: `div`/`mod` con signo por `-1` sobre el mínimo del
    tipo (`INT64_MIN / -1`, `(-128 as i8) / (-1 as i8)`) y los shifts con cuenta `>= 64`.
- **Ancho del plegado**: toda subexpresión hecha solo de literales (untyped) pliega con wrap a
  **64 bits**, sea cual sea el sabor del literal: `var x : i64 = 'a' + 'b';` da **195**.
  - Solo los pares de operandos con tipo concreto narrow (p. ej. dos casts) pliegan con truncado
    al ancho de ese tipo (`(250 as u8) + 10` pliega a `4`, lo mismo que haría `add.u8` en
    runtime).
  - Consecuencia: una constante que no cabe en el tipo destino es error aunque "envolvería" bien
    en un tipo más ancho (`var a : i8 = 1 << 7;` → `literal 128 does not fit in type i8`).
- **Locación de los errores de rango**: un literal suelto se reporta **en el literal** (`c +
  300` marca el `300`); un `-literal` marca el `-literal` **completo**; una subexpresión plegada
  se reporta **en el operador** (el nodo plegado hereda la posición del operador), y un init en
  el nombre declarado.
- **Shifts con izquierda untyped**: si la cuenta es un literal, la constante plegada queda
  flexible y adopta el tipo del contexto (`var v : u64 = 1 << 2;` vale).
  - Si la cuenta **no** es un literal, la izquierda finaliza a su tipo por defecto (`1 << x` es
    `i64`, `'a' << x` es `i8`) y el shift ya no adopta el contexto: `var a : i8 = 1 << x;` es un
    error de estrechamiento, igual que `var a : i8 = 1 << 7;`.
  - Migración: `var v : u64 = 1 << x;` → `var v : u64 = (1 << x) as u64;` (la misma regla que ya
    aplicaba a `var v : u64 = 5 + x;`).
- **Literal fuera de rango**: error (`literal 300 does not fit in type i8; use an explicit cast
  with 'as' to reinterpret the bits`).
  - Si además el destino es con signo y el valor supera `INT64_MAX`, el mensaje añade que el
    sufijo `u` lo convierte en literal `u64`.
  - Un literal negativo hacia un destino sin signo es error, también dentro de binarios (`var u
    : u64 = -5;`, `5u + -1`); los mensajes siempre usan el nombre público del tipo (`u64`, nunca
    el interno).
  - Un literal fuera de rango produce exactamente un diagnóstico, sin cascadas.
- **Literal `u` usado como tipo con signo**: solo un **warning** (`unsigned literal used as signed type i64; remove the 'u' suffix`); compila igual.
- **Ensanchar sin cambiar el valor es silencioso**: mismo signo a mayor tamaño (`i8`→`i64`,
  `u8`→`u32`), sin signo a con signo mayor (`u8`→`i64`) o `f32`→`f64` (exacto). Vale en
  binarios, init, asignación, args y `return`, sin cast explícito.
- **Todo lo demás entre tipos distintos es error** con sufijo `'as'` en el mensaje: estrechar
  (`i64`→`i8`), cambiar de signo (`i8`→`u64`, `u64`→`i64`), o mezclar dos variables de tipos
  distintos en un binario (`type mismatch: i64 vs u64 (use 'as' to convert explicitly)`).
  Mezclar un enum con un entero concreto o con otro enum tampoco es implícito.
- Operadores aritméticos y bitwise (`+ - * / % & | ^`): ambos operandos del **mismo tipo** (tras lo anterior), resultado del tipo de los operandos.
- Shifts (`<< >>`): el resultado es el tipo del operando **izquierdo**; el derecho puede ser cualquier numérico (`a << b` con `a : i64`, `b : u64` vale).
- Comparaciones (`< > <= >= == !=`): ambos operandos del **mismo tipo** (un literal flexible
  adopta el del otro: `c > 5` con `c : char` compara en `i8`); dos variables de tipos distintos
  son error. Dos valores del mismo enum sí se comparan (resultado `i64`). Nunca `void`.
  Resultado siempre `i64` (0 o 1).
- Lógicos binarios (`&&` `||`): aceptan operandos de **cualquier tipo no-`void` sin conversión**; resultado siempre `i64`.
- `-` y `~` unarios: preservan el tipo del operando. Negar una variable sin signo compila pero
  emite un **warning** (`negating an unsigned value; the result wraps`); negar un literal es
  silencioso (se pliega al valor exacto, también a través de un cast). `!` unario: acepta
  cualquier tipo no-`void`, resultado `i64`.
- **Floats (`f32`/`f64`)**: admiten `+ - * /`, `-` unario, `++`/`--`, los compuestos `+= -= *=
  /=`, comparaciones y `!`.
  - `%`, `&`, `|`, `^`, `<<`, `>>` y `~` son error (`operator cannot be applied to a value of
    type f64/f32`).
  - Los dos operandos de un binario deben ser del mismo tipo (un literal float adopta `f32` si
    el otro operando lo es; un `f32` y un `f64` se unifican a `f64`).
  - No hay wrap: el desbordamiento da infinito y una operación inválida da NaN.
  - `x++`/`x--` y `x += 1` suman/restan `1.0`.
  - Usar un float como condición o con `!` equivale a comparar con `0.0` (`-0.0` es falso y NaN
    es verdadero).
  - Las comparaciones son IEEE: con NaN, `==`, `<`, `<=`, `>`, `>=` son falsas y `!=` es
    verdadera; `0.0 == -0.0` es verdadero.
  - El resultado de una comparación es `i64` (0 o 1).
  - No valen como base de `enum`, `newtype`, bitfield ni como expresión de `switch`; sí como
    campos de struct, elementos de array, punteros, `new` y parámetros/retornos.
- **Conversiones float**: `f32`→`f64` es implícita. `f64`→`f32`, entero→float y float→entero
  exigen `expr as type`. Un cast float→entero trunca hacia cero; un valor fuera del rango del
  entero destino (o NaN) tiene comportamiento indefinido, como en C. Un entero sin signo de 64
  bits se convierte exactamente en ambos sentidos.
- **Cast explícito `expr as type`** (`type` = cualquier numérico, incluidos `f32`/`f64`,
  `char` como alias de `i8`, un alias de tipo, un enum o un newtype): acepta cualquier operando
  no-`void` (incluido el resultado de otro cast) y devuelve exactamente el tipo escrito.
  - Reinterpreta/trunca bits en silencio entre tipos enteros; entre enteros y floats convierte
    el valor (truncando hacia cero al pasar a entero) y entre `f32`/`f64` redondea al más
    cercano.
  - Con enums, el cast explícito está permitido entre un enum y cualquier entero (incluido su
    subyacente), pero no entre dos enums distintos (ver el punto 3.1).
  - Con newtypes, el cast explícito está permitido entre un newtype y cualquier entero o enum, y
    entre un newtype de puntero y cualquier puntero, pero no entre dos newtypes distintos (ver
    el punto 3.2).
  - `as void` no existe (error: `expected type`).
  - Castear un `void` (p. ej. `f() as i64` con `f : void`) es error (`cannot cast a
    value of type void`).
  - Castear un operando con error (no declarado, string, etc.) no añade un segundo error: el
    cast propaga `error`.
  - Un cast que involucre un puntero solo vale entre punteros (`p as ptr i64`, `p as ptr void`):
    ver el bloque **Punteros** más abajo.
- `void` no puede aparecer en expresiones (ni en condiciones, ni como operando, ni como init, ni como origen/destino de cast).

#### Punteros: la idea general

> **Idea clave:** un puntero guarda una dirección. `$x` obtiene la
> dirección de `x`, `@p` lee o escribe lo apuntado e `p[i]` es
> exactamente `@(p + i)`.

```r2
pub fn main () : i64 {
    var x : i32 = 7;
    var p : ptr i32 = $x;   // dirección de x
    @p = 8;                 // x vale ahora 8
    var y : i32 = p[0];     // primer elemento apuntado: también 8
    return y as i64;
}
```

No vale `$a` sobre un array en crudo (el array ya decae a `ptr T`, más
abajo) ni desreferenciar un `ptr void` (no se sabe qué tipo hay apuntado).

#### Reglas y diagnósticos exactos

**Punteros.** `ptr T` con `T` = cualquier tipo entero, `enum`, `newtype`, alias de esos, `void`,
**otro puntero** (`ptr ptr i64`) o una **firma de función** (`ptr fn(a : i32) : i32`, el punto
8.2): la base se resuelve recursivamente (los alias se canonicalizan primero, así que `type P =
ptr i64; var q : ptr P;` es `ptr ptr i64`) y `ptr` es idempotente sobre el mismo `T`. Un `ptr`
de un tipo no resoluble o no válido es error (`invalid pointer base type 'X'`).

- **`$x` (dirección de)**: sobre una variable **escalar** — local, global o parámetro —, sobre
  una desreferencia (`$@p`, que devuelve el propio `p`) o sobre una indexación (`$p[i]`, que
  devuelve `p + i`).
  - Da `ptr T` con el tipo del operando.
  - Sobre un array o un slice en crudo es error: el array suelto ya decae a `ptr T` a su primer
    elemento, así que usa `a` directamente en lugar de `$a`.
  - `$f` (función) es error (`'f' is a function; use it directly as a pointer value`) y
    cualquier otro operando también (`operand of '$' must be a variable, a dereference or an
    index`).
- **`@p` (desreferencia)**: `p` debe ser `ptr T`; da un *lvalue* de tipo `T`, así que vale como
  valor y como destino de asignación/`++`/`--`/compuesto (`@p = 7;`, `@p++;`, `@p += 1;`).
  - `@pv` con `p : ptr void` es error (`cannot dereference a value of type ptr void`);
  - `@x` con `x` no puntero, error.
  - Desreferenciar un puntero sin asignar emite el warning normal de "usado sin asignar".
  - Si en ese punto el puntero es conocido `NULL` (su init o su última asignación incondicional
    fue `NULL` y ningún camino vivo lo reasigna), `@p` emite un **warning** (`null pointer
    dereference: 'p' is NULL here`); el análisis es conservador y sensible al flujo, igual que
    el de "asignada" (el punto 7).
- **`p[i]` (indexación)**: `p` debe ser `ptr T` (no `ptr void`) e `i` un valor entero, que se
  finaliza a su tipo por defecto.
  - Es exactamente `@(p + i)`: un *lvalue* de tipo `T` con el offset escalado por `sizeof(T)`,
    así que vale como valor y como destino (`p[i] = 1`, `p[i]++`, `p[i] += 2`, `$p[i]`).
  - Se encadena por la izquierda: `pp[i][j]` es `(pp[i])[j]`.
  - `p[i]` con `p : ptr void` es error (`cannot index 'ptr void'; cast it to a typed pointer
    first`), indexar un no-puntero también (`cannot index a value of type T`) y un índice no
    entero también (`pointer indexing requires an integer index`).
  - Un puntero conocido `NULL` emite el mismo warning que al desreferenciar.
  - Un literal string **no** es indexable directamente (igual que no es desreferenciable):
    `"abc"[i]` es error.
  - No se comprueban límites.
- **`NULL`**: es el único valor de tipo `nil`. Se convierte **en silencio a cualquier `ptr T`**
  (init, asignación, argumento, `return`) y se compara con cualquier puntero. No es un entero:
  `p == 0`, `p + 1` con `0`, `NULL as i64` y `5 as ptr i64` son error.
- **Aritmética**: `p + n` y `p - n` (con `n` de cualquier tipo entero, que se finaliza a su
  tipo por defecto) dan `ptr T`;
  - `n + p` también.
  - `p - q` con **el mismo** tipo puntero da `i64`: la distancia en **elementos**, como en C
    (`(p + 1) - p` vale 1; con `ptr i8` un elemento es un byte).
  - Un array o un slice en cualquiera de los dos lados decae antes a su puntero de datos, así
    que `a + 1`, `1 + a`, `a - 1` y `a - b` valen (el punto 3.3).
  - Tipos distintos son error (`pointer type mismatch`), `ptr void` no admite ninguna aritmética
    (`pointer arithmetic on 'ptr void' is not allowed`) y un `ptr fn` tampoco (`pointer
    arithmetic on a function pointer is not allowed`, el punto 8.2).
  - El **escalado** es automático (`p + 1` avanza `sizeof(T)` bytes; también en `p - n`, `n +
    p`, `p++`/`p--` y `p += n`/`p -= n`), igual que la **desescalada** de `p - q` (dividiendo
    por `sizeof(T)`, con signo).
  - Con `sizeof(T) == 1` el escalado se omite.
- **Comparaciones**: `==`/`!=`/`<`/`>`/`<=`/`>=` entre **el mismo** tipo puntero, o contra
  `NULL`. Resultado `i64`. Un literal string cuenta como `ptr i8`, así que `p == "abc"` vale con
  `p : ptr i8`. Los punteros a función solo admiten `==`/`!=` (y contra `NULL`): el orden
  relacional y la resta son error (el punto 8.2).
- **Casts**: `expr as type` solo está permitido **entre punteros** (`p as ptr i64`, `p as ptr
  void`); `5 as ptr i64` y `p as i64` son error (`cannot cast between pointer and non-pointer
  types; only pointer-to-pointer casts are supported`). Un literal flexible **nunca** adopta un
  tipo puntero: `var p : ptr i32 = 7;` es error y hay que escribir `7 as ptr i32`.
- **`ptr void` ↔ `ptr T` es implícito, en las dos direcciones**: `ptr void` convierte **en
  silencio** a cualquier otro tipo puntero y cualquier `ptr T` convierte a `ptr void`, en init,
  asignación, argumento y `return`, sin `as`.
  - Es el idioma para las funciones C de `void *`: `extern fn malloc (size : u64) : ptr void;
    var p : ptr i32 = malloc(40);` y `extern fn free (p : ptr void) : void; ... free(p);`
    compilan ambos, igual que `memcpy(dst, src, n)` con `dst : ptr void` y `src : ptr i8`.
  - Un **array o un slice** también decaen a `ptr void` (además de a `ptr T` con el elemento
    como base, el punto 3.3), así que `memcpy(dst, src, n)` acepta directamente `dst`/`src` de
    tipo `T[N]` o `T[]`.
  - Dos punteros **no** relacionados (`ptr i32` → `ptr i64`) siguen siendo error (`use an
    explicit cast with 'as'`), y las **comparaciones** siguen exigiendo el mismo tipo puntero
    aunque uno sea `ptr void` (`p == q` con `p : ptr i64` y `q : ptr void` es error): con
    punteros no hay conversión implícita a `ptr void` en comparaciones.
- **`ptr const void`** (el `const void *` de C, el punto 3.5) sigue las reglas de cualificación
  de C.
  - **A** `ptr const void` convierte en silencio cualquier puntero, const o no (`ptr i8`, `ptr
    const i8`, `ptr void`).
  - **Desde** `ptr const void` se convierte en silencio a un pointee const (`ptr const T`,
    `ptr const i8`, ...) y a `ptr const void`.
  - Perder el const (`ptr const void` → `ptr void` o `ptr T`) exige `as`.
  - Igual que `ptr void`, no admite desreferencia, indexación ni aritmética (los mensajes dicen
    `ptr void`).
- **Valores de verdad**: un puntero y `NULL` valen como condición y con `!`, `&&`, `||` (`NULL`
  es falso y advierte `condition is always false`). Un literal string **no** (`!"abc"`, `if
  ("abc")` son error). `-` y `~` sobre un puntero son error.
- **`sizeof`**: ver el punto 5.
- **Globales puntero**: su inicializador debe ser una **constante de enlace**: `NULL` (o un cast
  de `NULL`), un literal string (que adopta `ptr i8`) o la **dirección de una global** (`$g`,
  también a través de un cast como `$g as ptr void`).
  - Cualquier otra cosa es error (`global pointer initializers only support NULL, a string
    literal or the address of a global`).
  - Cuando son constantes de enlace se ligan estáticamente; si no, se escriben en runtime antes
    de `main`.

### 3.1 Enums

Un enum declara un **tipo nominal** entero con variantes con nombre:

```r2
enum Dias : u8 {
    Lunes = 0,
    Martes,        // 1
    Miercoles,     // 2
}
```

- Solo se declaran a nivel top-level; un `enum` dentro de una función o bloque es error (`enums can only be declared at the top level`).
- `: type` es opcional; el tipo subyacente por defecto es `u32`. Debe ser un entero concreto
  (`i8`, `u8`, `i16`, `u16`, `i32`, `u32`, `i64`, `u64` o `char` = `i8`); `void`, un tipo
  desconocido y otro enum se rechazan (`enum underlying type must be an integer type`).
- Un enum debe tener al menos una variante (`enum 'E' must have at least one variant`).
- La primera variante sin valor explícito vale `0`; cada variante siguiente sin valor explícito
  vale la anterior `+ 1`. Si el auto-incremento supera el máximo del tipo subyacente, es error
  (`enum variant value overflows the underlying type u8`).
- Un valor explícito solo puede ser un literal, `-literal`, `~literal` o un cast de una de esas
  formas: `0`, `-1`, `1u`, `(300 as u8)`, `~0`. Cualquier otra expresión (`A + 1`, un
  identificador, una llamada) es error (`enum variant value must be a literal, optionally
  negated, complemented or cast`).
- Los valores se evalúan con el plegado normal y se ajustan al tipo subyacente.
  - `(300 as u8)` vale `44`, `(-1 as u8)` vale `255`; `(200 as u8)` con base `i8` es error de
    rango.
  - `~0` pliega a `-1` (64 bits), así que vale para bases con signo y es error para unsigned;
    `~0u` da el máximo unsigned.
  - Los errores de rango se reportan con el nombre del enum (`literal 200 does not fit in type
    Small`).
- Se permiten **valores duplicados** (alias estilo C), pero no **nombres de variante duplicados** (`duplicate enum variant 'Lunes'`).
- Se aceptan una coma final y un `;` opcional tras `}`.
- El nombre del enum es un nombre top-level normal: compite con variables/funciones en el
  chequeo de duplicados, no puede ser `main` (`'main' must be a function`) y sigue las reglas
  de nombres reservados del punto 9.1.

**Tipado nominal.** `Dias` es un tipo propio, no un alias de `u8`. Se puede usar en cualquier
posición de tipo (`var`, parámetros, retorno y casts). `Dias.Lunes` es una **constante de
compilación** de tipo `Dias` (no un field load) y se puede usar en cualquier expresión. El
tamaño y el signo del enum son los de su tipo subyacente; se comporta como un entero de ese
ancho.

- `var d : Dias = Dias.Lunes;` — sí.
- `var d : Dias = 1;` — sí: un literal flexible adopta `Dias` si su valor cabe en el tipo subyacente.
- `var u : u8 = 1; var d : Dias = u;` — no; hace falta `u as Dias`.
- `var d : Dias = ...; var u : u8 = d;` — no; hace falta `d as u8`.
- `Dias.Lunes + Dias.Martes` — sí; resultado `Dias`. También valen bitwise, shifts,
  comparaciones, `++`/`--` y asignación compuesta entre valores del mismo enum.
- `Dias.Lunes + 1` — sí; el literal adopta `Dias`.
- `Dias.Lunes + u8_var` — no; hace falta `as`. Mezclar un enum con un primitivo concreto o con otro enum nunca es implícito.
- `Dias.Lunes == Dias.Martes` — sí; resultado `i64`.
- `d as u8`, `u as Dias` — sí: el cast explícito está permitido entre un enum y cualquier entero (incluido su subyacente).
- `a as B` entre dos enums distintos — no (`cannot cast between enum types 'A' and 'B'; cast through the underlying integer type`).
- `Dias.Lunes = ...` — error (`left side of '=' must be a variable`); `Dias = ...` — error (`'Dias' is an enum type, not a value`).
- `Dias` usado como valor o como función — error (`'Dias' is an enum type, not a value` / `'Dias' is an enum type, not a function`).
- `Dias.Foo` con una variante inexistente — error (`enum 'Dias' has no variant 'Foo'`).
  - El lado izquierdo del `.` debe ser un nombre cuyo tipo representado sea un enum: `a value of
    type T is not an enum type` si no es un identificador, `'X' is not an enum type` en caso
    contrario; si el nombre es una variable, esta tiene que ser un array o un slice (`'X' is not
    an array or a slice`).
  - Vale un enum, un alias de enum y un newtype (o alias de newtype) sobre un enum; en los dos
    últimos el valor resultante tiene el tipo nominal (`newtype N = Dias; N.Lunes` es de tipo
    `N`, ver el punto 3.2).

### 3.2 Aliases y newtypes

```r2
type Index = u32;          // alias transparente
newtype Seconds = u32;     // tipo nominal nuevo

type Day = Dias;           // D.Lunes es Dias.Lunes
newtype Stamp = Day;       // nominalmente distinto de Dias
```

- Solo se declaran a nivel top-level; dentro de una función o bloque es error (`types can only be declared at the top level`).
- El tipo de la derecha debe ser un tipo conocido: un primitivo (`i8`…`u64`, `char`), un enum,
  un puntero (`ptr T`), otro alias o otro newtype. Un nombre desconocido es `unknown type 'X'` y
  una referencia circular es `circular type definition 'X'`.
- Las declaraciones son **orden-independientes**: se puede usar un tipo antes de su declaración
  en el fichero, igual que los enums (`var x : Index = 1; type Index = u32;` compila).
- El nombre es un nombre top-level normal: compite con variables/funciones/enums en el chequeo
  de duplicados, no puede ser `main` (`'main' must be a function`) y sigue las reglas de
  nombres reservados del punto 9.1.

**`type X = T` (alias transparente).** `X` no es un tipo nuevo: `X` es exactamente `T`. Mismo criterio que `char` → `i8`.

- `type Index = u32; var x : Index = 1;` — `x` es de tipo `u32`; en los mensajes se ve `u32`, nunca `Index`.
- Cadenas: `type A = B; type B = u8;` → tanto `A` como `B` son `u8`.
- `type D = Dias;` — `D` es exactamente `Dias`, así que `D.Lunes` funciona.
- `type A = N;` con `newtype N = u32;` — `A` es exactamente `N` (nominal, no `u32`).

**`newtype X = T` (tipo nominal).** `X` es un tipo distinto, con el mismo tamaño y signo que su
representación física. Se comporta como un entero (o como un puntero, si la base es `ptr T`) de
ese ancho, pero mezclarlo con otros tipos sin `as` es error, igual que un enum.

- La base puede ser un entero concreto (`i8`…`u64`, `char`), un enum, un puntero (`ptr T`), un
  alias que acabe en uno de ellos, u otro newtype. `void`, los arrays, los slices, los structs y
  los tipos untyped no valen (`newtype underlying type must be an integer, enum or pointer
  type`).
- `newtype N = Seconds;` — `N` y `Seconds` siguen siendo distintos aunque compartan representación.
- `newtype N = E;` con `enum E : u8` — tamaño 1 y mismo signo que `E`. `N.A` es válido y produce
  un valor de tipo `N` con los bits de `E.A` (también a través de cadenas: `newtype P = N;` →
  `P.A`, y `type A = N;` → `A.A`). El valor es `N`, no `E`: `var e : E = N.A;` es error y exige
  `as`, igual que `E.A as N` para el sentido contrario.
- `var s : Seconds = 7;` — sí: el literal flexible adopta `Seconds` si cabe en su representación (`literal 300 does not fit in type Seconds` en caso contrario).
- `s + s`, `s + 1`, comparaciones, bitwise, `++`/`--` y asignación compuesta entre valores del mismo newtype — sí, con resultado `Seconds`.
- `u32 + s`, `u32 = s`, `s = u32_var`, argumento `Seconds` en parámetro `u32`, retorno `u32`
  desde función que devuelve `Seconds` — no; hace falta `as`. El mensaje es el genérico (`type
  mismatch: Seconds vs u32 (use 'as' to convert explicitly)`, `cannot assign ...`, etc.).
- Ensanchar un newtype a un entero mayor **no** es implícito (es nominal): `var u : u64 = s;` es error aunque `Seconds` sea `u32`.
- `s as u32`, `u as Seconds`, `e as Seconds` (enum → newtype) y `s as E` — sí: el cast explícito reinterpreta/trunca como entre enteros.
- `a as B` entre dos newtypes distintos — no (`cannot cast between newtype types 'A' and 'B';
  cast through the underlying integer type`, o `... underlying pointer type` si son de puntero).
- `Seconds` usado como valor o como función — error (`'Seconds' is a type, not a variable` / `'Seconds' is a type, not a function`).

**Newtypes de puntero.** `newtype P = ptr T` conserva el nominalismo del newtype y la semántica completa del puntero subyacente:

- Representación de 8 bytes. `sizeof(P) == 8`, `alignof(P) == 8`; el tag en `any` es el nombre del newtype (`"P"`), no el del puntero.
- `NULL` se asigna y se compara con `==`/`!=` sin `as` (`var p : P = NULL; if (p == NULL) ...`), igual que con `ptr T`. `!p` vale como condición.
- `@p`, `p[i]`, `p + n`, `n + p`, `p - q` (distancia en elementos), las comparaciones
  relacionales, `+=`/`-=`/`++`/`--` y el acceso a campos de `ptr struct` funcionan como en `ptr
  T`. El escalado usa `sizeof(T)`. El resultado de tipo puntero conserva `P` (`p + 1` es `P`);
  `@p`/`p[i]` dan `T` y `p - q` da `i64`.
- Sobre `ptr void` no hay desreferencia, indexación ni aritmética (igual que con `ptr void`), pero sí `NULL`, comparaciones y `as`.
- No hay conversión implícita en ningún sentido entre `P` y `ptr T`, ni entre dos newtypes
  (aunque compartan representación): hace falta `as`. `p as ptr T`, `raw as P` y `p as ptr void`
  valen; `p as i64` no (`cannot cast between pointer and non-pointer types`). `0` no inicializa
  un newtype de puntero, igual que no inicializa `ptr T`.
- Un global de tipo newtype de puntero admite los mismos inicializadores link-time constantes
  que `ptr T` (`NULL`, string, `$global`) y un struct/array global con un campo de newtype de
  puntero se inicializa en el arranque, no estáticamente.

### 3.3 Arrays y slices

```r2
arr lista : i32[5] = {2, 4, 6, 8, 10};
arr nombre : i8[16] = "R2-Piler";   // copia + NUL + ceros al resto
arr matriz : i32[2][3] = {{1, 2, 3}, {4, 5, 6}};  // row-major: 2 filas de 3
arr cero : u8[4];                   // sin inicializar

fn suma(v : i32[]) : i64 {          // slice de rango 1: puntero + longitud
    var total : i64 = 0;
    var i : i64 = 0;
    while (i < v.len) {
        total += (v[i] as i64);
        i++;
    }
    return total;
}

fn total_matriz(m : i32[][]) : i64 { // slice genérico de rango 2
    var total : i64 = 0;
    var i : i64 = 0;
    while (i < m.len) {
        var j : i64 = 0;
        while (j < m[i].len) {       // longitud de la fila i (runtime)
            total += m[i][j] as i64;
            j++;
        }
        i++;
    }
    return total;
}

fn fila(v : i32[3]) : i64 {          // array fijo: se pasa solo el puntero
    return (v[0] as i64) + v.len;    // .len es la constante 3
}

pub fn main() : i64 {
    arr local : i32[2][3] = {{1, 2, 3}, {4, 5, 6}};
    var p : ptr i32 = local;         // decay al elemento hoja local[0][0]
    var q : ptr i32 = local[1];      // la fila 1 decae a &local[1][0]
    var n : u64 = local[1].len;      // constante flexible (3)

    return total_matriz(local) + (p[1] as i64) + (q[2] as i64) + (n as i64)
        + fila(local[0]);
}
```

#### Qué guarda cada forma

Un array concreto guarda los datos. Un slice y una vista solo guardan un
descriptor (un puntero y longitudes) que describe datos de otro sitio.

| Forma | ¿Guarda los datos? | ¿Qué viaja en la variable o el parámetro? | `.len` |
|---|---|---|---|
| `arr a : T[N]` | Sí, en memoria local o estática | — | constante, por dimensión |
| `var s : T[]` (slice) | No | puntero a los datos + una longitud por dimensión | runtime |
| `var v : T[N]...` local (vista) | No | puntero + longitud `i64` por cada dimensión `[]` | constante en las escritas, runtime en las `[]` |
| parámetro `T[N]` | No viaja el array | solo el puntero plano al primer elemento hoja | constante, por dimensión |
| parámetro `T[]` / `T[][]` | No | descriptor: puntero + longitudes | runtime |

#### Reglas y diagnósticos exactos

- **Declaración**: `arr ID : T[N]… [= inicializador];` en locales y globales, con cualquier
  rango concreto.
  - `arr` exige un tipo array: `arr x : i64;` es error (`'arr' declarations must have an array
    type`).
  - Las dimensiones pueden dejarse como `[]` **si hay inicializador** y se deducen de él (`arr z
    : i32[] = {1, 2, 3};` es `i32[3]`, `arr m : i32[][] = {{1, 2}, {3, 4}};` es `i32[2][2]`; ver
    *Inicializadores*), mientras que un `arr z : i32[];` sin init sigue siendo error; la
    deducción es solo de `arr`, `var` no la aplica.
  - Un `var ID : T[N]...` **local** declara una **vista** (ver *Vistas*), no almacenamiento; en
    top-level es error (`a view variable can only be declared inside a function; use 'arr' for a
    global array`) y `static var` con tipo array también (`a 'static' view is not supported; use
    'static arr'`).
  - Los slices (`T[]`, `T[][]`, ...) se declaran con `var` y son descriptores normales, no
    vistas.
- **Vistas**: `var v : T[N]...` con un tipo array (incluidas las formas mixtas `T[R][]`, ...)
  declara una vista **local no propietaria**, como un parámetro de ese tipo: guarda en memoria local
  un puntero y una longitud `i64` por cada dimensión `[]` (`8 * (1 + dinámicas)` bytes) y
  **nunca copia** datos.
  - Se inicializa o se asigna (`v = expr`) desde un array o slice del mismo rango y tipo hoja y
    con las mismas dimensiones escritas (la misma comprobación que un argumento);
  - `{...}` y los literales string están prohibidos (`a view cannot be initialized with a
    '{...}' list; ...`) porque el temporal moriría.
  - Sin inicializador queda indefinida, como un slice.
  - `.len` es constante en las dimensiones escritas y runtime en las `[]`;
  - `sizeof` es el del array visto (o el del descriptor si hay `[]`);
  - `$v` no vale; pasar la vista a un parámetro `T[N]`, `T[]` o mixto funciona como pasar el
    array, y la indexación y el decay a `ptr leaf` leen/escriben los datos originales.
  - Asignar a la vista **re-apunta** (no copia) y no se permite sobre un `arr`.
  - Retornar una vista de storage local avisa (`returning a pointer to the local 'v'`), igual
    que un slice.
- **Dimensiones**: cada `[N]` debe ser una expresión entera constante y mayor que cero; una
  variable (`i32[n]`) es `array size must be a constant integer expression`, `0` es `array size
  must be greater than zero` y un tamaño total que no cabe es `array is too large`.
  - Las dimensiones se leen de fuera hacia dentro, como en C: `i32[2][3]` son 2 filas de 3 `i32`
    (row-major, contiguas) y se indexa `m[i][j]`; un array puede tener cualquier rango
    (`i32[2][3][4]`).
  - Los slices pueden tener cualquier rango (`T[]`, `T[][]`, `T[][][]`, ...); cada `[]` vacío
    añade una dimensión al descriptor.
  - Las dimensiones pueden **mezclarse**: `i32[R][]`, `i32[][C]`, `i32[R][][C]`, ...
  - Las escritas son estáticas (constantes, comprobadas también en el índice constante) y cada
    `[]` es una longitud runtime;
  - `sizeof` de un tipo mixto es el del descriptor, `8 * (1 + dinámicas)` (16 para `i32[2][]`,
    `i32[][3]` y `i32[2][][3]`;
  - 32 para `i32[][][]`).
  - No hay puntero-a-array: `ptr i32[2]` se interpreta como `ptr` a un array y se rechaza
    (`invalid pointer base type 'i32[2]'`); para un array de punteros se usan paréntesis, `(ptr
    i64)[2]`.
  - Se aceptan como máximo 16 dimensiones en una especificación de tipo (`i32[1][1]...`);
    excederlo reporta `type has too many dimensions (max 16)` y sigue consumiendo sin construir
    más niveles.
- **Memoria**: los arrays `arr` locales viven en memoria local y los globales en memoria estática;
  las vistas y los slices solo reservan su descriptor (puntero + longitudes) y apuntan a datos
  ajenos.
  - Los slices también pueden ser globales y `static`.
  - Un global con inicializador **totalmente constante** (sin punteros, slices ni bitfields) se
    inicializa estáticamente, incluso arrays y structs como imagen de bytes; los descriptores de
    slice y los inicializadores con punteros, llamadas o bitfields se escriben en runtime antes
    de `main`.
  - Un global sin inicializador ya vale cero.
  - Un array local sin inicializador queda indefinido, como un `var` sin init.
- **Inicializadores**: un `{...}` **posicional** debe ser **exhaustivo y exacto en cada
  nivel** (`array initializer must have exactly N elements (found M)`); no hay zero-fill
  implícito en la forma posicional.
  - También se admite la forma **designada** `{[i] = valor, ...}` (solo designada: no se mezcla
    con posicionales ni con `.campo =`, y los índices pueden ir en cualquier orden): cada
    elemento se escribe en el índice indicado y **el resto se zero-inicializa** (el array entero
    se zeroa antes de las escrituras en locales; en globales y `static` el almacenamiento ya
    nace a cero).
  - El índice es una expresión entera constante `>= 0` y menor que la longitud de esa dimensión;
    fuera de rango, repetido o solapado (un designador cuya ruta es prefijo de otro, p. ej.
    `[0]` y `[0][1]`) es error (`array initializer index N is out of bounds...`, `duplicate
    array initializer index`).
  - Se permite el multi-índice `[i][j] = valor` (el valor inicializa el objeto que designa la
    ruta; si quedan dimensiones debe ser lista/string como en posicional) y anidar `{[1] = {[0]
    = 5}}`.
  - Los valores siguen las reglas normales (listas, strings, literales de struct).
  - En un `arr` con dimensiones `[]`, la forma designada participa en la deducción: cada nivel
    toma `máximo índice + 1` (también con multi-índice) y los valores anidados aportan sus
    longitudes.
  - En un `arr` cuyo tipo deja dimensiones como `[]`, cada nivel deduce su longitud del número
    de elementos **directos** de su lista.
    - `arr x : i32[3][] = {{1, 2}, {3, 4}, {5, 6}};` deduce `i32[3][2]`.
    - `arr x : i32[][3] = {{1, 2, 3}, {4, 5, 6}};` deduce `i32[2][3]`.
    - Las listas deben ser rectangulares en cada nivel (el primer elemento fija la forma y el
      resto se comprueba como siempre).
  - Un literal string en el `[]` hoja de `i8`/`u8` aporta `len + 1` bytes (`arr s : i8[] =
    "hola";` es `i8[5]`).
  - Un `{}` en un `[]` deduce longitud 0, que es error (`array size must be greater than zero`).
  - Un elemento de tipo array exige a su vez una lista `{...}` (`array element of type T
    requires a '{...}' initializer`) o, si su array hoja es `i8`/`u8`, un literal string; una
    lista donde el elemento es escalar es error (`array element of type T cannot be initialized
    with a '{...}' list`).
  - Así, `i32[2][3] = {{1, 2, 3}, {4, 5, 6}}` e `i8[2][4] = {"ab", "cd"}`.
  - Para `i8[]`/`u8[]` se admite un literal string en cualquier nivel: se copian los bytes más
    el terminador NUL y, en locales, el resto de esa fila se rellena con ceros; si `len + 1 > N`
    es error (`string literal needs ... but the array has room for ...`) y en un array que no
    sea `i8`/`u8` también (`string initializer requires an i8, u8 or char array`).
  - Los elementos escalares siguen las reglas de asignación (literal flexible o ensanche
    silencioso); un valor no convertible es error en el elemento.
  - Un `{...}` sobre un tipo no array es error (`'{...}' initializer requires an array type`).
- **`.len`**: en un array concreto se pliega al tamaño de **esa** dimensión y es una constante
  **flexible** (como `sizeof`), así que adopta el tipo del contexto si cabe (`var n : u64 =
  lista.len;`); sin contexto es `i64`.
  - En `m : i32[2][3]`, `m.len` es 2 y `m[i].len` es 3 (constantes, independientes de `i`); en
    un array de rango 3 hay un `.len` por nivel.
  - En un slice es un valor **runtime** y también **flexible**: `v.len` en `T[]` es la única
    longitud, y en un rango N cada nivel da su dimensión (`m[i].len`, `m[i][j].len`, ...; las
    matrices son rectangulares, así que no depende de los índices).
  - Al ser runtime no se comprueba el rango en compilación: se lee al ancho del tipo que pide el
    contexto (`var b : u8 = v.len;` trunca a 8 bits, `var n : i32 = v.len;` a 32) y truncar
    queda a cargo del programador; sin contexto es `i64`.
  - Es **solo lectura**: `lista.len = 3;` es error (`left side of '=' must be a variable`).
  - En un array/slice, un campo distinto de `len` es `type T has no field 'X'`; sobre una
    variable que no sea array ni slice es `'x' is not an array or a slice`.
- **Decay a puntero**: un array de rango R usado en contexto de puntero (`var p : ptr T = a;`,
  asignación, argumento de tipo `ptr T`, `return`, llamada `extern`, `$a`, y los operandos de
  `+`/`-` con un puntero o un entero) decae a un `ptr leaf` **plano** al elemento hoja 0: para
  `m : i32[2][3]`, tanto `m` como `m[0]` dan `&m[0][0]` y `m[1]` da `&m[1][0]`.
  - El paso es siempre `sizeof(leaf)`, no el de la fila, así que `m + 1` apunta a `m[0][1]` (no
    a `m[1][0]`); para avanzar una fila usa `m[1]`.
  - No hay puntero-a-array ni copia por valor.
  - `a[i]`, `a.len`, `sizeof(a)` y la conversión a slice se resuelven sobre el array **antes**
    de decaer.
  - Un slice en contexto de puntero da su puntero de datos (también en `+`/`-`).
- **Índice**: `a[i]` es un *lvalue* exactamente como `p[i]`/`@(p + i)`, con el offset escalado
  por `sizeof(T)` (el elemento de esa dimensión).
  - Se encadena por la izquierda: en `m : i32[2][3]`, `m[i]` tiene tipo `i32[3]` (se puede
    volver a indexar, pedir `.len`/`sizeof` o dejar que decaiga) y `m[i][j]` es el lvalue hoja.
  - En un slice genérico `m : i32[][]`, `m[i]` tiene tipo `i32[]` y `m[i][j]` calcula `datos +
    (i * len_y + j) * sizeof(leaf)`, con `len_y` en runtime (`m[i].len`); la fila es contigua.
  - El índice se finaliza a su tipo por defecto; un no entero es `array indexing requires an
    integer index` / `slice indexing requires an integer index`.
  - Si el índice es una constante conocida, se comprueba en compilación **en ese nivel** (`index
    3 is out of bounds for an array of size 3`, también para negativos); un índice variable
    **no** se comprueba (UB, como en C).
- **Aritmética**: en `+` y `-` el array (de cualquier rango) o el slice decae a su `ptr leaf`
  plano y la operación sigue las reglas de punteros: `a + i`, `i + a` y `a - i` dan `ptr leaf`
  con el offset escalado por `sizeof(leaf)` (para `m : i32[2][3]`, `m + 1` es `&m[0][1]`), y `a
  - b` (dos arrays/slices con el mismo tipo hoja) da la distancia en **elementos hoja** como
  `i64`.
  - `a + b` es error (`cannot add two pointers`).
  - El resto de operadores no acepta arrays.
    - No se puede asignar un array entero (`a = b` →
      `cannot assign a value of type ...; arrays and slices must be modified element by element`);
      la excepción es una **vista**, que se re-apunta con comprobación de dimensiones (ver
      *Vistas*).
    - Tampoco valen `+=`, `++`/`--`, `-a`, `a * 2`, comparaciones o usar el array como condición
      (`operator cannot be applied to a value of type ...` / `expression with resulting type ...
      is not valid as a condition`).
  - Se modifica elemento a elemento: `a[i] = ...`, `a[i] += ...`, `a[i]++`, `m[i][j] = ...`.
- **Parámetros**: `fn f(v : T[])` recibe un slice de rango 1 (puntero + longitud) y `fn f(m :
  T[][])` un slice genérico de rango 2 (puntero plano al elemento hoja + una longitud por
  dimensión); en general un slice de rango N pasa el puntero y N longitudes.
  - Pasar una vista `m[i]` a un parámetro de un rango menos pasa su puntero de fila y las
    longitudes restantes.
  - En ambos la llamada acepta un array o un slice del **mismo rango** y **mismo tipo hoja** (`a
    slice parameter requires an array or slice of the same rank and element type`), y con un
    array las longitudes se toman de sus dimensiones (`sum(m)` con `m : i32[2][3]` pasa
    `&m[0][0]`, 2 y 3).
  - Un parámetro puede además **mezclar dimensiones escritas y `[]`** (`i32[R][]`, `i32[][C]`,
    `i32[R][][C]`, ...).
    - Las escritas son **estáticas** (van en el tipo y se comprueban como en un array, incluido
      el índice constante fuera de rango).
    - Cada `[]` es una longitud **runtime** que viaja en el descriptor tras el puntero, en orden.
    - `sizeof` del tipo es el del descriptor, `8 * (1 + dinámicas)`, o sea 16, 24, ...
  - Un tipo con dimensiones mezcladas vale como parámetro y como tipo de retorno (`:
    i32[2][3][]`), pero no en `extern` (`extern functions cannot take slice parameters`).
  - Un **local** de ese tipo con inicializador `{...}` es error (`an array type with '[]'
    dimensions cannot be initialized with '{...}'`).
  - Un valor mixto se obtiene de otro parámetro/array mediante una vista `var m : T[R][] = ...`
    (el punto 3.3, *Vistas*).
  - En la llamada cada `[]` acepta cualquier longitud, pero cada `[N]` exige exactamente `N` (`a
    parameter with some unsized dimensions requires an array or slice of the same rank and
    element type, with the same size in every sized dimension`).
  - `fn f(x : T[R][C])` recibe un array concreto de cualquier rango: se pasa únicamente el
    puntero plano al primer elemento hoja (no viaja ninguna longitud) y el array es modificable
    desde dentro, como en C.
  - En la llamada el argumento debe ser un array de **exactamente** ese tipo (mismo elemento
    hoja y mismas dimensiones); cualquier otra cosa es error (`argument type ... does not match
    parameter type ...; an array parameter requires an array of exactly that length and element
    type`), incluidos un `ptr T`, un `T[]`, un `T[][]` o un `T[M]…` distinto.
  - Dentro de la función `x.len`/`x[i].len` pliegan a las constantes de cada dimensión,
    `sizeof(x)`/`sizeof(x[i])` son los bytes de ese nivel y `x[i][j]` con índices constantes se
    comprueba igual que en un array local.
  - Una función **sí** puede devolver un array o un slice: `: T[N]` devuelve solo el puntero y
    `: T[]` un descriptor (el punto 8).
  - Una función `extern` tampoco puede tomar slices de ningún rango (`extern functions cannot
    take slice parameters`), aunque sí arrays concretos `T[N]`/`T[R][C]`, que para C son un
    `ptr` al primer elemento; para las longitudes por separado se usan parámetros aparte.
- **`sizeof`**: `sizeof(a)` es el total de bytes del array (`R*C*…*sizeof(leaf)`), no 8;
  - `sizeof(a[i])` es el tamaño de ese subarray y `sizeof(a[i][j])` el del elemento hoja.
  - El de un slice es el descriptor: `8 * (1 + rank)` (16 bytes para `T[]`, 24 para `T[][]`, 32
    para `T[][][]`) y `8 * (1 + dinámicas)` para un tipo mixto.
  - `alignof` de un slice es siempre 8, porque el descriptor contiene un puntero (el punto 5).
  - Como cualquier `sizeof`, el resultado es una constante flexible.
  - Ojo: `sizeof(i32[4])` y `sizeof(i32[])` valen los dos 16, y `sizeof(i64[2])` también; es una
    coincidencia, no una regla (`sizeof(u8[8])` es 8 y `sizeof(u8[])` 16).
- **Tipos de elemento**: entero, `char`, enum, `newtype`, alias, **struct/unión** de esos o un
  **puntero** (`(ptr i64)[2]`; con paréntesis, porque `ptr i64[2]` es “puntero a array” y se
  rechaza), en cualquier dimensión.

### 3.4 Structs y uniones

```r2
struct Punto { x : i32; y : i32; }
union Valor { i : i64; b : u8[8]; }

struct Cpu {
    tag : i8;
    union {
        whole : u32;
        struct { lo : u16; hi : u16; }
    }
}

var origen : Punto = {.x = 1, .y = 2};

fn suma (p : Punto) : i32 { return p.x + p.y; }

pub fn main () : i64 {
    var p : Punto = {.x = 3, .y = 4};
    var q : Punto = p;            // copia por valor
    q.x = 10;
    var v : Valor = {.i = 0};
    return suma(p) + q.x + (v.i as i64);
}
```

- **Declaración**: `struct Nombre { ... }` / `union Nombre { ... }` solo a nivel top-level.
  - El nombre es obligatorio (`a top-level struct needs a name`), compite con
    variables/funciones/tipos/enums en el chequeo de duplicados, no puede ser `main` (`'main'
    must be a function`) y sigue las reglas de nombres reservados del punto 9.1.
  - Cada miembro es `campo : tipo;`, un **bitfield** `campo : tipo : ancho;` / `campo : uN;` /
    `campo : iN;` o una declaración anidada **anónima** `struct { ... }` / `union { ... }` (sus
    campos se aplanan dentro del padre, con los offsets sumados); una declaración anidada **con
    nombre** se acepta sintácticamente pero se rechaza (`a named struct cannot be declared inside another
    struct`).
  - Un struct/union vacío es error (`struct 'X' must have at least one field`) y un campo no
    puede contener al propio struct ni directa ni a través de arrays: `field 'x' has incomplete
    type 'X'; a struct cannot contain itself, use a pointer`.
  - Los **slices sí valen como campo** (`s : i32[];`): ocupan el descriptor (`sizeof` 16,
    `alignof` 8) y se copian como cualquier campo.
  - Nombres de campo duplicados, incluidos los aplanados, son error (`duplicate field 'x'`).
  - Los structs y las uniones son tipos nominales: dos structs con los mismos campos son tipos
    distintos.
- **Bitfields**: `x : u8 : 3` es un campo de 3 bits en una unidad de 1 byte.
  - Forma corta `uN`/`iN` (`u3`, `i5`, ..., `u63`, `i63`): el holder es el entero estándar más
    pequeño de esa signedness con ancho `>= N` (`u1..u7` → `u8`, `u9..u15` → `u16`, `u17..u31` →
    `u32`, `u33..u63` → `u64`); los anchos 8/16/32/64 se escriben en la forma explícita `u8 :
    8`, `i16 : 16`, ... porque `u8`/`i8`/... son keywords.
  - El tipo explícito debe ser entero (`i8..u64`, `char`, alias;
  - `bitfield type must be an integer type`), el ancho un literal con `1 <= N <= 8 * sizeof(T)`
    (`bitfield width must be between 1 and 64`, `bitfield width N does not fit in type T (M
    bits)`), y no hay bitfields anónimos de relleno ni arrays/punteros de bitfields.
  - Un bitfield es un *lvalue* de su **tipo holder**: se lee y se escribe como cualquier entero
    (aritmética, condiciones, argumentos, `return`, casts, comparaciones), `$` es error (`cannot
    take the address of bitfield 'x'`), `sizeof`/`alignof` dan los del holder y `offsetof` lo
    rechaza (`offsetof cannot be applied to bitfield 'x'`).
  - Asignar una constante que cabe en el holder pero no en el ancho avisa (`value V does not fit
    in a N-bit bitfield; it will be truncated`).
- **Layout**: C-like, en orden de declaración.
  - Cada campo empieza en el siguiente offset alineado a la alineación natural del campo (los
    arrays usan la alineación de su elemento hoja; un campo slice alinea a 8) y el tamaño del
    struct se redondea al máximo align; una unión pone todos sus miembros en el offset 0, con
    tamaño = máximo tamaño y align = máximo align.
  - Ejemplo: `struct Inner { a : u8; b : u32; }` mide 8 con align 4;
  - `struct Outer { c : i8; i : Inner; v : u16[3]; }` mide 20 con align 4.
  - La alineación de un struct es la de su miembro más alineado.
  - Los bitfields empaquetan en unidades de su holder: se aprovechan los bits libres mientras el
    siguiente quepa y, al no caber (o al aparecer otro tipo de holder o un campo normal), se
    abre una unidad nueva alineada al tamaño del holder; la unidad completa cuenta para el
    tamaño aunque queden bits sin usar; en una unión cada bitfield es una alternativa en el
    offset 0.
  - `packed struct` / `packed union` ponen `align = 1` y quitan todo el padding (incluida la
    alineación de las unidades de bitfield): `packed struct H { tag : u8; value : u32; }` mide 5
    con align 1.
  - `packed` solo puede preceder a una declaración top-level (`a nested struct cannot be
    declared packed`), se propaga a los structs/uniones anónimos anidados y no existe como tipo
    (`type P = packed struct ...` no se escribe).
  - Los accesos no alineados son válidos en x86-64.
- **Inicializadores**: designados `{.campo = valor, ...}`.
  - Se puede **omitir campos** (inicialización parcial): los omitidos se zero-inicializan, así
    que `var p : P = {.x = 1}` deja `y` a cero y `var p : P = {};` zero-inicializa el struct
    entero; en una unión se elige exactamente una alternativa (`field 'x' overlaps another
    initialized member of the same union`, `missing a member of the union that contains ...`) y
    `{}` deja la unión a cero.
  - Los arrays **posicionales** siguen siendo **exhaustivos** (`array initializer must have
    exactly N elements (found M)`), aunque cada elemento struct puede ser parcial (`{{.x = 1},
    {}, {.y = 2}}`); las listas designadas de array (el punto 3.3) pueden omitir elementos y se
    zero-rellenan.
  - El zero-fill ocurre antes de los campos escritos, así que un campo puede leer el valor
    anterior del destino (`p = {.y = 5, .x = p.y} as P`).
  - No hay inicializadores **posicionales**: mezclarlos con designados es error
    (`cannot mix '.field = value', '[index] = value' and positional initializers`) y un `{...}`
    posicional sobre un struct es `positional '{...}' initializers are not valid for struct 'X';
    use '.field = value'`.
  - Un campo desconocido es `struct 'X' has no field 'y'` y uno duplicado `duplicate field 'y'
    in the initializer`.
  - Un campo struct anidado usa otro `{...}` designado, un campo array usa `{...}`/string
    (reglas del punto 3.3) y un campo escalar sigue las reglas de asignación (literal flexible o
    ensanche; si no, `cannot initialize field ...`).
- **Literales de struct generales**: la forma con tipo explícito `{...} as T` (o `{} as T`) es
  un literal de struct/unión válido en cualquier posición de expresión: `return {.x = 1, .y = 2}
  as P;`, `p = {.y = 3} as P;`, `f({.x = 7} as P)`, elemento de un array de structs, valor de un
  campo de otro literal.
  - Sin `as`, un `{...}` en posición de expresión es `a '{...}' literal needs an explicit type;
    write '{...} as T'`.
  - El `as` sobre un `{...}` es una anotación de tipo, no una conversión: no emite el warning de
    cast redundante.
  - El literal es un objeto nuevo: si el destino ya existía, se materializa en un temporal y se
    copia después, así que los campos leen el estado anterior del destino.
  - En la declaración de una `var`/`arr`/`static` el tipo ya está en el nodo y `var p : P = {.x
    = 1};` no necesita `as` (`var p : P = {.x = 1} as P;` también vale).
  - Un literal de struct no se puede usar en `?:`, comparaciones ni aritmética, y `sizeof({...}
    as P)` no es válido (usa `sizeof(P)`).
  - Un `{...}` al principio de un statement se parsea como bloque: para usarlo como sentencia
    hay que parentetizarlo, `({.x = 1} as P);`.
- **Acceso**: `p.campo` da un *lvalue* del tipo del campo (también en el lado izquierdo de `=`,
  compuesto, `++`/`--`, `$` y `sizeof`).
  - `ptr.campo` sobre un `ptr struct` desreferencia automáticamente (`(*ptr).campo`) y emite el
    warning de `NULL` conocido;
  - `arr[i].campo` funciona sobre arrays/slices de structs.
  - Un campo inexistente es `struct 'X' has no field 'y'`.
  - `.len` sigue siendo exclusivo de arrays y slices.
  - Un struct no es valor de verdad ni admite comparaciones, aritmética ni casts (salvo a través
    de un tipo puntero: `p as ptr Punto`).
- **Copia y paso**: `=`, el paso de argumentos y el `return` copian el struct **por valor**
  (bytes y padding); modificar la copia no afecta al original.
  - Un struct de hasta 16 bytes se pasa y se devuelve como un valor pequeño; uno mayor se pasa
    por referencia a una copia y un retorno grande usa un puntero oculto, todo transparente en
    el lenguaje.
  - `packed` no cambia cómo se pasa un valor por tamaño y los bitfields se copian como parte
    de su holder.
  - No se puede asignar un array de structs entero (valen las reglas de arrays del punto 3.3) ni
    devolver un array.
- **Memoria y `sizeof`**: un struct local vive en memoria local, uno global/`static` en memoria
  estática.
  - Un global/`static` con inicializador **totalmente constante** (sin punteros, slices ni
    bitfields) se inicializa estáticamente como imagen de bytes; en caso contrario se escribe
    campo a campo en el arranque, incluido el zero-fill de un inicializador parcial.
  - `sizeof(struct)` es el tamaño del layout y **`alignof(struct)` es su align** (el punto 5).
- **`any` (valores heterogéneos)**: `any` es un struct builtin de 16 bytes (`tag : ptr i8` en
  el offset 0, `value : i64` en el 8, align 8) pensado para colecciones de valores de tipos
  distintos.
  - Cualquier **escalar** (los ocho enteros, `char`, `f32` y `f64`), un **enum**, un
    **newtype**, un **puntero**, un **string** o **`NULL`** se empaqueta en silencio en un `any`
    en init, asignación, argumento, `return` y campo de struct (`var a : any = 41;`, `var b :
    any = NULL;`), sin `as`.
  - El empaquetado guarda en `value` el valor canónico de 64 bits (extendiendo los enteros más
    estrechos; los floats guardan sus bits) y en `tag` un puntero al nombre del tipo
    **original** (`"i64"`, `"u8"`, `"f32"`, `"f64"`, `"ptr i8"`, `"string"`, `"nil"`, `"ptr
    fn(i32) : i32"`, el nombre de un enum/newtype...).
  - `a.tag` es un `ptr i8` que apunta al nombre **canónico** del tipo, así que `a.tag == "i8"`
    compara con el literal string; los alias no cambian el tag (se canonicalizan), pero un
    `newtype` conserva el suyo.
  - Un `any` se desembala con un **cast explícito** `a as T`;
  - T puede ser cualquier tipo empaquetable y el resultado es el valor guardado (truncado al
    ancho de T si es más estrecho), **sin comprobación de tipo** en runtime: `a as i64` sobre un
    `any` que guarda un `u8` reinterpreta el payload.
  - No se empaqueta un array, un slice, un struct ni un `any` (un `any` se copia tal cual), y un
    cast a/desde un struct sigue siendo `cannot cast to or from a struct type`.
  - Un `any` en un global/`static` contiene un puntero, así que se inicializa en el arranque, no
    estáticamente.
  - `.tag`/`.value` son de solo lectura por sí; se modifican asignando el `any` entero.
- **Tipos**: `struct`/`union` se pueden usar en `var`, `arr`, parámetros, retorno, punteros y
  alias (`type A = Punto;`); no hay conversión implícita entre structs distintos ni con otros
  tipos.
  - El cast explícito entre punteros (`p as ptr Punto`, `p as ptr void`) sigue las reglas del
    punto 3.
  - **Limitación conocida**: un alias cuyo destino es un array de structs (`type SA = S[2];`)
    falla con `array element type cannot be void`, porque los alias se resuelven antes de que el
    struct tenga layout; se evita usando una variable/parámetro de tipo `S[2]` o declarando el
    array con `arr`/`var` directamente.

### 3.5 `const`

`const` es un **calificador de tipo**, no un prefijo de declaración: se escribe en el tipo y se aplica al **átomo de tipo** que sigue.

```r2
var x : const i64 = 3;          // objeto const
var p : ptr const i64 = $x;     // puntero a i64 const: @p no se puede escribir
var q : const ptr i64 = $g;     // puntero const: q no se puede reasignar, @q = ... sí
arr a : const i32[2] = {1, 2};  // array cuyos ELEMENTOS son const i32
```

- **Dónde se pega**: `const` califica al siguiente átomo **antes** de los sufijos `[...]`.
  - Por eso `const T[N]` es `(const T)[N]` —un array de elementos const, así que `v[i] = ...` se
    rechaza— y `const (T[N])` es equivalente: los arrays y los slices son const a través de sus
    elementos (no existe la “vista const” independiente; una forma para eso queda pendiente).
  - En punteros, `ptr const T` es “puntero a `T` const” y `const ptr T` es “puntero const a
    `T`”, igual que en C leído de derecha a izquierda.
  - Repetir el calificador (`const const T`) no es error: se colapsa.
  - La sintaxis antigua (`const var x : T`, `const arr a`, y `const` delante de un parámetro o
    del tipo de retorno) ya no existe: es error con el aviso `write the type as 'var x
    : const T'`.
- **Tipos que no admiten `const`**: `void`, `any` y una firma `fn(...)` desnuda son error al
  resolver el tipo (`'const' cannot be applied to type void; only object types can be const`).
  - La única excepción es `void` **detrás de un puntero**: `ptr const void` es válido (el `const
    void *` de C, p. ej. el `src` de `memcpy`) porque el pointee no es un objeto que se lea o
    escriba;
  - `const void` como valor, parámetro o retorno sigue siendo error.
  - Sí valen enteros, `char`, enums, `newtype`, alias, structs/uniones, punteros, arrays, slices
    y `const ptr fn(...)` (el puntero a función sí es un objeto).
- **Inicialización obligatoria**: una `var`/`arr`/`static` cuyo tipo es const **necesita
  inicializador** (`const variable 'x' requires an initializer`, también para arrays); las
  declaraciones `extern` y las importadas de otro módulo están exentas.
- **Escrituras**: el tipo de un *lvalue* const es de solo lectura.
  - Se rechazan `x = ...`, `x += ...`, `x++`, `@p` con `p : ptr const T`, `p[i]` con `p : ptr
    const T`, un campo declarado `f : const T` (`s.f = ...`), y `q = ...` cuando `q : const ptr
    T` (el objeto puntero es const), aunque `@q = ...` sí vale (el pointee no lo es).
  - Mensajes: `cannot modify const variable 'x'` / `cannot modify const parameter 'x'` cuando el
    objeto raíz es const, y `cannot modify a const value of type T` cuando el const viene del
    tipo del lvalue (pointee, campo, elemento).
- **Propagación (como C)**: un miembro de un valor `const S` es de solo lectura aunque el campo
  esté declarado sin `const` (`var s : const S; s.x = 1;` es error), y un parámetro `const S` no
  puede modificar sus campos. Los elementos de un array/slice de elementos const se comportan
  igual.
- **Lectura**: leer un objeto const da un **rvalue sin const** (conversión lvalue-to-rvalue de
  C): `var y : i32 = x;` con `x : const i32` vale, y `x + 1` tiene tipo `i32`. Las operaciones
  (aritmética, bitwise, shifts, comparaciones, `-`, `~`, `!`) nunca propagan el const externo.
  **El const anidado no se descarta nunca al leer**: `ptr const i32` sigue siendo “puntero a
  const” como valor.
- **Conversiones implícitas**: añadir const es implícito (`i32` → `const i32`, `ptr i32` → `ptr
  const i32`, `i32[4]`/`i32[]` → `const i32[4]`/`const i32[]`, y un lvalue no-const como
  argumento de un parámetro `&const T`); **quitar const nunca es implícito**: pasar `p : ptr
  const i64` a una `var` de tipo `ptr i64`, o a `ptr void`, es error (`use an explicit cast with
  'as'`).
  - El cast explícito `x as T` sí puede quitar const.
  - Las comparaciones y la resta de punteros aceptan el mismo pointee salvo por su const (`p ==
    cp` vale).
- **Firmas de función**: el const **externo** de un parámetro o del valor de retorno no forma
  parte de la firma `ptr fn(...)`: `fn f(x : const i32) : const i32` tiene tipo `ptr fn(i32) :
  i32` y una variable de ese tipo se puede llamar con cualquier `i32`.
  - El const **anidado** sí cuenta (`ptr const i32` en la firma es distinto de `ptr i32`).
  - En el cuerpo, el parámetro const sigue siendo de solo lectura.
- **Interfaces**: el calificador forma parte de la interfaz pública del módulo y se traduce a
  `const` de C en las cabeceras (`const int64_t * p;`, `int64_t * const q;`).
- **`sizeof`/`alignof`**: aceptan `const T` (`sizeof(const i64)` es 8).

---

### 3.6 Memoria dinámica: `new` y `delete`

```r2
import "core";                         // el new/delete por defecto usan malloc/free

var a : i32[]   = new i32[60];         // slice i32[]: malloc(60 * sizeof(i32))
var m : i32[][] = new i32[3][4];       // slice i32[][]: 3*4 i32 contiguos y 2 longitudes
var p : ptr i32 = new i32;             // ptr i32: malloc(sizeof(i32))
var b : i32[]   = new(my_alloc(240)) i32[60];  // allocator propio (no llama a malloc)

delete a;                              // free del puntero de datos
delete(mi_free) m;                     // llamada indirecta al deallocator
```

- **Formas**: `new T` reserva `sizeof(T)` bytes y da un `ptr T`;
  - `new T[N]` da un slice `T[]`; `new T[D1][D2]...` da un slice de rango N (`T[][]...`) con una
    longitud runtime por dimensión.
  - El tamaño reservado es `sizeof(T)` para `new T` y `sizeof(T) * D1 * D2 * ...` en el resto.
  - Cada `[D]` es una expresión entera **runtime** (no hace falta que sea constante); una
    dimensión vacía es error (`expected the allocation size after '['`).
  - La memoria no se inicializa (semántica de `malloc`), así que su contenido es indefinido
    hasta que se escriba.
- **Tipo base**: es un **átomo de tipo** (el punto 3), no una especificación con sufijos: el
  primer `[...]` que sigue al átomo es una dimensión de la reserva, no parte del tipo base.
  - Los paréntesis **inmediatamente** tras `new` son el allocator (`new(expr) ...`); los que
    siguen al tipo son argumentos de un constructor de clase (`new P(args)`, el punto 3.7), así
    que un tipo base que necesite paréntesis en la posición del allocator se declara con un
    alias: `type P = ptr i32; new P[4]`.
  - No se puede reservar `void` ni un tipo de tamaño cero (`cannot allocate a value of type T
    with 'new'`), ni un tipo con rank dinámico (`type Slice = i32[]; new Slice[3]` es error: el
    elemento sería un slice).
  - El tipo base se resuelve como en un cast, así que admite nombres cualificados (`m::T`),
    structs, uniones, enums, `newtype`, alias, punteros y arrays concretos.
- **Tipo del resultado**: un slice (`T[]`, `T[][]`, ...) si hay al menos una dimensión y un `ptr
  T` si no la hay. Se comporta como cualquier slice: `.len` por nivel, indexación `x[i][j]`,
  decay a `ptr leaf`, paso a parámetros `T[]...`, `for` por índice y `sizeof` del descriptor.
  `var x = new i32[4];` infiere `i32[]` y `var p = new i32;` infiere `ptr i32`.
- **Allocator por defecto**: `new ...` sin allocator (incluido `new P(args)`) y `delete x;` sin
  deallocator exigen un par allocator/deallocator alcanzable (declarado en el propio fichero o
  en un módulo importado, directo o indirecto; `core` y `std` lo declaran con `malloc`/`free` de
  libc); si no: `'new' requires an allocator pair; add 'import "core";'` (y el equivalente
  `'delete' ...`).
  - El compilador emite llamadas directas a los símbolos del par alcanzado.
- **Allocator personalizado**: `new(expr) T[N]...` exige que `expr` sea un **puntero** (`the
  allocator expression of 'new' must be a pointer, not i32`); no se llama a `malloc`, sino que
  ese puntero se usa como datos (el usuario calcula el tamaño dentro de `expr`, p. ej.
  `new(mi_arena_alloc(6 * sizeof(i32))) i32[6]`).
  - Las dimensiones solo se evalúan para guardar las longitudes del slice.
  - Estas formas **no** exigen un par allocator/deallocator alcanzable.
  - Si `T` es una clase y no hay dimensiones, `expr` debe ser `ptr T` o `ptr void` (placement,
    el punto 3.7).
- **Constructores de clase**: `new P(args)` reserva con `malloc` y llama al `init` de `P` (el
  punto 3.7);
  - `new(slot) P(args)` ejecuta el `init` sobre la memoria de `slot` (que debe ser `ptr P` o
    `ptr void`) sin llamar a `malloc` y devuelve el mismo puntero.
  - `new P` sin paréntesis **no** llama a `init` (solo reserva, como cualquier `new T`);
  - `new P()` sí lo llama con cero argumentos/defaults.
  - Sin `init`, `new P()`/`new(slot) P()` solo reservan y `new P(args)` con argumentos es error.
  - `new P[N]` sigue siendo una reserva de un slice de clases sin construir;
  - `new P[N](args)` no está soportado.
  - El `new P(args)` por defecto exige un par allocator/deallocator alcanzable; la forma
    placement no.
- **`delete`**: `delete x;` acepta un `ptr T` (libera ese puntero), un slice (libera su
  **puntero de datos**, nunca el descriptor) o `NULL` (`free(NULL)` es válido); cualquier otra
  cosa es `'delete' requires a pointer or a slice, not T`.
  - Si `T` es una clase con `destroy`, el destructor se llama **antes** de `free`/del
    deallocator, pero solo si el valor pasó por `init`.
    - Un `ptr Clase` que vino de `new Clase` sin paréntesis (sin `init`), de un `malloc`
      casteado o de otro valor nunca construido se libera **sin** llamar al destructor: el
      compilador sigue la procedencia del valor y suprime esa llamada.
    - Lo mismo vale para `drop` y para la parte de destrucción de `reset`.
  - Si el compilador no puede seguir la procedencia, se conserva el comportamiento por tipo:
    - con una clase polimórfica (con vtable), `drop`, `delete`, `reset` y la destrucción
      automática despachan al destructor de la clase dinámica aunque la clase estática no
      declare `destroy`: un objeto de la clase exacta sin destructor no ejecuta nada (en
      `delete` solo se libera);
    - con una clase sin vtable se usa el destructor del tipo estático.
  - Y no se comprueba `NULL` en runtime (un `delete p` con `p == NULL` y destructor peta; sin
    destructor, `free(NULL)` sigue siendo válido).
  - Un `delete` de un slice de clases **no** destruye los elementos: solo libera la memoria
    (esos elementos pueden no estar construidos).
  - La forma `delete(expr) x;` exige que `expr` sea un puntero a función con **exactamente un
    parámetro puntero** (el operando debe convertir a él en silencio) y retorno `void` o escalar
    (struct, slice, array y multi-retorno están rechazados); se emite una llamada indirecta con
    el puntero de datos como único argumento y el valor de retorno se descarta.
  - Si el operando empieza por `(`, `delete(x);` es el mismo `delete x;`; solo cuando hay otra
    expresión detrás del paréntesis se interpreta como deallocator (`delete(mi_free) x;`).
  - `delete` sobre un parámetro (incluido `self`) es error: los parámetros son prestados.
- **Globals y `static`**: `new` y los constructores de clase (`P(args)`) también valen en
  inicializadores de globales y de `static var`/`static arr`, que se ejecutan una vez en el
  arranque.
  - Son la excepción a la regla de "inicializador constante" de `static`, pero no pueden
    referenciar variables locales (`a 'static' initializer with 'new' cannot reference locals`).
  - Un global `ptr` inicializado con `new` es, por tanto, init dinámico y no una constante de
    enlace.
- **Propiedad**: el compilador sigue los valores que posee (los de `new`, los retornos
  marcados `own` y los out-params con `ptr own`) y destruye las clases y libera los punteros
  propios cuando muere su último uso;
  - `defer` adelanta esa destrucción a un punto elegido.
  - El cuándo y el porqué de la destrucción automática se explican con ejemplos en el punto 3.8.
  - `delete` libera con `free` (o el deallocator indicado) y, si el tipo es una clase con
    `destroy`, antes llama al destructor.
  - Un binding declarado con `new(allocator)` (placement) queda marcado: `delete p;` sobre él es
    error y hay que usar `delete(deallocator) p;`.
  - `drop`/`reset` (el punto 3.7) son las formas explícitas de destruir sin liberar y de
    reinicializar.
  - `drop` repetido no vuelve a destruir; `delete` tras `drop` libera la memoria sin repetir
    el destructor; `reset` tras `drop` omite el destructor viejo y reinicializa (el punto 3.7).
  - Liberar un slice que apunta a memoria local, liberar dos veces la misma memoria o usar
    memoria tras `delete` es comportamiento indefinido (el punto 12).
- **Marcadores de propiedad**: en parámetros `extern`, en las interfaces públicas de los
  módulos y en los retornos de funciones `pub`/`export`, el tipo puede llevar `borrow`,
  `consume` u `own` justo antes del nivel de puntero al que se aplica.
  - `consume ptr T` significa que la callee libera el puntero pasado; `ptr consume T` que
    libera `*p`; y `&consume T` que libera el referente.
  - `borrow` significa que la callee no retiene el valor.
  - En retornos: `own ptr T` transfiere la propiedad del puntero devuelto y `ptr own T` la de su
    pointee (al morir el valor devuelto se libera el pointee, p. ej. `ptr own ptr T`).
  - `own(fn)` libera con `fn` (un símbolo C externo o una función `pub` de R2, simple o
    cualificada `mod::fn`);
  - sobre un `ptr` a una clase con destructor, `own(fn)` llama solo a `fn`, sin llamar antes
    al destructor; `own(delete)` destruye y libera, y `own(drop)` solo destruye;
  - `own(delete)` y `own(drop)` piden destruir+liberar o solo destruir.
  - `own` sin función infiere: clase → `drop`, `ptr` a clase con destructor → `delete`, y el
    resto → el deallocator por defecto o el par `allocator`/`deallocator` del módulo.
  - Un parámetro puntero sin marcador **escapa**: el llamador deja de seguir ese valor.
  - En funciones con cuerpo los parámetros también pueden anotarse (públicas o privadas): lo
    anotado **manda** sobre lo inferido, y si el cuerpo hace otra cosa (`borrow` pero libera,
    `consume` pero no libera…) se emite un warning que se silencia nombrando el parámetro con
    `_` inicial.
  - `own(fn)` en un parámetro de una función con cuerpo significa que en el último uso de ese
    valor se llama a `fn` (el compilador lo inserta; si el cuerpo ya lo liberó con una callee
    `consume`, no inserta nada);
  - un parámetro `own`/`own(fn)` que no llega a usarse se libera al salir de la función, salvo
    que el cuerpo lo devuelva o lo transfiera a otro dueño;
  - `own` a secas en un parámetro infiere el liberador por el tipo (clase con destructor →
    destruir y liberar, el resto de punteros → el deallocator por defecto) y es error si el tipo
    no encaja con ninguna de las dos.
  - Por un parámetro `own` nunca se emite warning.
  - `ptr borrow T` también se comprueba: la callee puede leer el pointee, pero si lo libera, lo
    guarda o lo deja escapar se emite warning (silenciable con `_`).
  - Sin marcador, la propiedad del pointee también se infiere (`consume` si el cuerpo libera
    `*p`, `own`/`own(fn)` si deja un valor propio en `*p`, recuperando el liberador del valor
    almacenado) y esa inferencia cruza funciones con cuerpo sin anotar.
  - En una variádica tipada (`...T`), el marcador del parámetro se aplica a los elementos:
    `...consume ptr T` significa que la callee libera cada elemento pasado. Sin marcador, en
    una función con cuerpo los elementos se tratan como escapados (ver el punto 3.8).
- **Par allocator/deallocator**: `allocator <fn>;` y `deallocator <fn>;` top-level declaran el
  par que usan `new`/`delete` por defecto en el módulo que los importa.
  - Gana el par declarado en el propio fichero; si no, el de un import directo y después el de
    uno indirecto; si hay empate en el nivel ganador, usar `new`/`delete` emite un warning.
  - Sin ninguna declaración alcanzable, `new`/`delete` por defecto son error, como se describe
    arriba.

### 3.7 Clases y métodos

Una **clase** es un struct con funciones miembro, un **inicializador** y un **destructor**
opcionales, operadores sobrecargables (`op`) y herencia simple opcional. Una clase se construye
con `Clase(args)` (o se deja sin inicializar), nunca con un literal `{...}`.

```r2
class Caja {
	x : i64;

	init (self, x : i64) { self.x = x; }

	destroy (self) { }

	priv fn base(self) : i64 { return self.x; }

	fn add(self, v : i64) : void { self.x = base(self) + v; }

	fn doble(x : i64) : i64 { return x * 2; }   // asociada: Caja::doble(21)
}

pub fn main () : i64 {
	var c : Caja = Caja(1);
	c.add(4);
	var p : ptr Caja = $c;
	p.add(2);
	return c.x + Caja::doble(3) + p.doble(4);
}

class Vec {
	x : i64;
	y : i64;

	init (self, x : i64, y : i64) { self.x = x; self.y = y; }

	op + (self, b : Vec) : Vec { return Vec(self.x + b.x, self.y + b.y); }
	op - (self) : Vec { return Vec(-self.x, -self.y); }
	op [] (self, i : i64) : ptr i64 { return $self.x + i; }
}
```

- **Declaración**: `class Nombre { ... }` o `class Nombre(Base) { ... }` solo a nivel
  top-level.
  - El nombre es obligatorio y compite con structs, uniones, enums, tipos, variables y
    funciones.
  - La base opcional debe ser una clase y no puede formar ciclos (ver «Herencia de clases»).
  - Una clase tiene la misma representación en memoria y en la interfaz con C que un struct:
    admite campos con tipo,
    bitfields, structs anidados, `sizeof`, `alignof`, copia por valor, punteros, arrays y un
    `init` opcional.
  - Debe tener al menos un campo (`class 'X' must have at least one field`).
  - Los literales `{.campo = valor}` y `{...} as Clase` están **prohibidos** para clases (el
    punto 3.7).
- **Métodos con `self`**: `fn nombre(self, ...)` declara un método. Un método, un `init` o un
  `op` puede ser además plantilla (el punto 8.5): `fn nombre<T>(...)`, `init<T>(...)`,
  `op +<T>(...)`.
  - `self` se escribe **sin tipo**, solo como **primer** parámetro y solo dentro de una clase;
    su tipo implícito es `ptr Clase` (mutable), así que `self.campo` escribe la instancia con el
    auto-deref normal de punteros a struct.
  - `self` no admite valor por defecto y, si el cuerpo no lo usa, avisa como cualquier otro
    parámetro (`unused parameter 'self'`).
  - En cualquier otra posición (`fn` normal, segundo parámetro, `self : T`) es error (`'self' is
    only valid as the first parameter of a method`, `'self' must be the first parameter of a
    method`, `'self' has an implicit type and cannot declare one`).
- **Retorno `void` → `self`**: un método con `self` (incluso `priv`) declarado sin tipo de
  retorno o con `: void` se trata como si devolviera `ptr Clase`: el compilador inserta `return
  self;` al final del cuerpo y convierte los `return;` explícitos en `return self;`.
  - Así `c.m().n()` encadena llamadas.
  - El `ptr` devuelto es el de la **clase del receptor**: un método `void`→`self` heredado de
    `B` llamado sobre un receptor `D` (valor o `ptr D`) devuelve `ptr D`, así que encadena con
    métodos propios de `D` (`d.m().onlyd()`); un retorno explícito `: ptr B` sigue siendo
    `ptr B`.
  - No aplica a operadores (`op`), ni a `init`/`destroy`, ni a funciones asociadas sin `self`.
  - La firma pública (y la de la cabecera C/C++) es `ptr Clase`, no `void`.
- **Inicializador `init`**: se declara dentro de la clase **sin** `fn` y **sin** tipo de
  retorno: `init (self, ...) { ... }`.
  - `self` es obligatorio y debe ser el primer parámetro; puede haber varias `init` en la clase
    (se eligen por los argumentos con las mismas reglas que una llamada sobrecargada, el punto
    8.3), y dos `init` con los mismos parámetros son redeclaración.
  - Sus parámetros admiten lo mismo que los de un método normal (defaults, argumentos con
    nombre, `&T`, variádicos tipados) y el cuerpo puede usar `return;`.
  - Un `init` no es un método llamable: `p.init(...)`, `Clase::init(...)` y `init(...)` dentro
    de la clase son error (`the initializer of class 'X' cannot be called directly; use
    'X(...)'`).
  - No puede ser `priv`, ni asociado (sin `self`), ni declararse con `fn` (`fn init(self)` es
    error).
  - `init` y `destroy` solo son especiales como miembros de una clase; fuera de ella son
    identificadores normales (`var init : i64;` y `fn init` top-level valen).
  - `drop` y `reset` sí son keywords del lenguaje.
  - Un campo de la clase no puede llamarse `init` ni `destroy`.
- **Destructor `destroy`**: se declara dentro de la clase **sin** `fn` y **sin** tipo de
  retorno: `destroy (self) { ... }`.
  - `self` es opcional: también vale `destroy () { ... }`, que no recibe el objeto y no puede
    acceder a sus campos.
  - Si se escribe, debe ser el único parámetro (nada de parámetros extra, defaults ni
    variádicos); no puede ser `priv` y hay uno por clase (`class 'X' already has a destructor`).
  - El cuerpo admite `return;` y puede llamar a otros métodos, incluidos los `priv`.
  - El destructor **no** se puede llamar directamente: `p.destroy()`, `Clase::destroy(...)`,
    `destroy(...)` dentro de la clase y usar `Clase::destroy` como valor son error; solo lo
    invocan `drop`, `delete` y `reset`.
  - `fn destroy(self)` también es error (`the destructor ... must be declared as 'destroy (self)
    { ... }' without 'fn'`).
- **Operadores `op`**: dentro de la clase, `op` seguido de un operador declara una sobrecarga.
  - Es contextual, no una keyword: fuera del cuerpo de una clase `op` sigue siendo un
    identificador normal.
  - Formas:
    - Binaria `op + (self, b : C) : C { ... }`, unaria `op - (self) : C { ... }` (la aridad
      distingue el binario del unario) y `op [] (self, i : i64, j : i64) : ptr T { ... }`.
    - Asignación de copia `op = (self, b : C) : void { ... }`.
    - Compuestos `op += (self, b) : void { ... }` (también `-=`, `*=`, `/=`, `%=`, `&=`, `|=`,
      `^=`, `<<=`, `>>=`).
    - Incremento/decremento `op ++ (self) : void` / `op -- (self) : void`.
  - Se admiten `+ - * / % == != < <= > >= & | ^ << >>` binarios, `- ! ~` unarios, `=`, los
    compuestos, `++`/`--` unarios y `[]` con uno o más índices **enteros** (también enums).
  - `self` es el primer parámetro, implícito `ptr C`; no hay defaults, variádicos ni parámetros
    extra.
  - El mismo operador puede declararse varias veces con **tipos de parámetro distintos** (una
    firma repetida es redeclaración): `op + (self, b : C)` y `op + (self, k : i64)` conviven y
    el despacho elige por el tipo del operando con las mismas reglas de coste que las funciones
    (el punto 8.3).
  - Sin candidato que encaje es `no overload of operator '+' matches the arguments`, y un empate
    es `ambiguous call to overloaded operator '+'`.
  - Los operadores sin operando además de `self` (`- ! ~ ++ --` unarios y `op =`, que solo
    admite la propia clase) no pueden tener firmas distintas.
  - En el despacho inverso (`5 + c`) se elige la sobrecarga que acepta el operando izquierdo; en
    `[]` se elige por aridad y tipo de los índices; en los compuestos (`+=`, ...) se usa la
    sobrecarga que acepta el RHS, y si no hay ninguna no se desazucara al binario.
  - El retorno es explícito: `== != < <= > >=` y `!` deben devolver `i64`;
  - `[]` debe devolver `ptr T` (también `ptr fn`/`ptr void`);
  - `=` debe tomar un valor de la propia clase; el resto admite cualquier tipo (los compuestos,
    `++` y `--` suelen devolver `void`, pero se permite cualquier tipo y el resultado se
    descarta).
  - El operando izquierdo debe ser un **valor** de la clase; el receptor se pasa por dirección,
    como un método, y se evalúa una sola vez.
  - Un `ptr C` **no** despacha al operador: `p + 1`, `p[i]` y `p == q` siguen siendo operaciones
    nativas de puntero; para usar la sobrecarga se aplica al valor (`@p + d`, `(@p)[i]`).
  - `a[i]` (o `a[i, j]`) se traduce a la llamada de `[]`: si `T` no es `void` ni una función, el
    resultado es un lvalue (lectura, escritura, `$a[i]`, `drop`/`reset`); si es `ptr fn`/`ptr
    void`, `a[i]` vale el puntero y no es lvalue (asignar o `$` da error).
  - Los índices múltiples solo existen para `op []`; en arrays/slices nativos `a[i, j]` da
    `native indexing takes a single index; use 'a[i][j]'`.
  - No hay sobrecarga de `&&`/`||`/`?:`; tampoco se puede llamar al operador por nombre ni
    usarlo como valor (`c.add` solo encuentra un método normal llamado `add`, si existe).
- **Asignación `op =`**: `op = (self, b : C) : void` define la copia del valor.
  - Si existe, `a = b` (con `a` un valor clase y `b` convertiblable al tipo del parámetro) se
    traduce en una llamada normal con el receptor `$a`: variables, campos (`s.c = b`), elementos
    (`arr[i] = b`), `@p` y globales.
  - La expresión de la asignación tiene el **tipo de retorno del operador** (normalmente `void`,
    así que `x = (a = b)` ya no vale; con `: ptr C` sí se puede usar el resultado).
  - Sin `op =` se conserva la copia campo a campo de siempre.
  - La **inicialización** también lo usa: `var a : C = b;` (y las globales/`static`) llama a `op
    =` sobre el destino si el inicializador es un valor clase que no sea ya una construcción
    `C(...)` (esa sigue inicializando en el sitio, sin copia); un valor devuelto por una función
    o por otro operador también pasa por `op =`.
  - `op =` puede ser `priv` (entonces solo vale dentro de la clase).
- **Compuestos y `++`/`--`**: `a += b` (idem `-=`, `*=`, `/=`, `%=`, `&=`, `|=`, `^=`, `<<=`,
  `>>=`) llama a la sobrecarga de `op +=` que acepta el RHS; si `op +=` no existe, se desazucara
  a `a = a + b` (con la copia de `op =` o campo a campo).
  - Si `op +=` existe pero ninguna sobrecarga encaja, es error (`no overload of operator '+='
    matches the arguments`) y no se desazucara.
  - Si no hay ninguno de los dos es error (`class 'X' has no operator '+=' or '+'`).
  - El desazucarado reevalúa el lvalue (`a[i] += b` evalúa `i` dos veces).
  - `a++;` y `a--;` (solo sentencia, también en el update de un `for`) llaman a `op ++`/`op --`;
    no hay fallback a `+=`; si faltan, error (`class 'X' has no operator '++'`).
  - Estos operadores mutan a través de `self` y no se componen con el valor de la expresión.
- **Valor de verdad (condiciones)**: un valor de clase puede usarse como condición en
  `if`/`elif`/`while`/`do`-`while`/`for`/`?:` y como operando de `&&`/`||`.
  - El compilador prefiere `c != 0` (si hay una sobrecarga de `op !=` con un operando entero),
    después `!(c == 0)` (con una de `op ==`) y por último `!(!c)` (con `op !`); los operadores
    de comparación deben devolver `i64`, que se interpreta como «distinto de cero».
  - `!c` usa `op !` si existe y, si no, la misma conversión (o sea, `c == 0`).
  - Sin ninguno de los tres operadores es error (`class 'X' cannot be used as a truth value;
    ...`).
  - Un `ptr C` **no** cambia: sigue siendo verdadero si no es `NULL`.
- **Comparación `==`/`!=` sin operador**: si la clase no define ninguna sobrecarga de `op ==`
  ni de `op !=`, `a == b` (y `a != b`) entre **valores de la misma clase** compara los campos
  uno a uno: escalares y punteros por su valor, structs/clases y arrays de forma recursiva,
  slices por el puntero y las longitudes de su descriptor, bitfields por el valor extraído (sin
  comparar padding).
  - Si solo hay sobrecargas de uno de los dos, el otro se deriva negándolo (`a != b` = `!(a ==
    b)` y viceversa) con la sobrecarga que acepte los operandos; si el operador existe pero
    ninguna sobrecarga encaja, es error y **no** se cae a la comparación por campos.
  - Comparar clases distintas, o un valor de clase con otro tipo, sigue siendo error.
  - Los punteros `ptr C` no se ven afectados: `p == q` compara direcciones.
- **Despacho inverso**: cuando el operando izquierdo **no** es un valor de clase y el derecho
  sí, `5 + c` despacha a la sobrecarga **conmutativa** de la clase derecha que acepta `5` como
  operando (si ninguna encaja, `no overload of operator '+' matches the arguments`).
  - Solo valen `+ * & | ^ == !=`; para el resto (`5 - c`, `5 < c`, ...) sigue siendo error, y si
    el izquierdo es una clase sin el operador el error de despacho normal (izquierdo) manda.
- **`priv op`**: `priv op + (...) { ... }` declara el operador visible solo desde métodos de la
  misma clase; el despacho implícito desde fuera es error (`operator '+' of class 'X' is
  private`). Otro módulo no lo ve: allí la copia cae a campo a campo y los compuestos usan el
  binario o fallan.
- **Construcción `Clase(args)`**: una llamada a un nombre cuyo tipo canónico es una clase
  construye un valor.
  - Se acepta en cualquier posición de expresión (inicializador de `var`, `return`, argumento,
    campo de struct, elemento de array, ternario, etc.) y también en globales y `static`.
  - Los argumentos se chequean contra los parámetros de la `init` elegida **sin contar `self`**
    (si hay varias `init`, se elige por sobrecarga); sin `init`, `Clase()` es válido (el objeto
    queda sin inicializar) y `Clase(args)` con argumentos es error.
  - Si `init` existe, `Clase()` también lo llama (con defaults si los hay).
  - La construcción en un destino fresco (`var p : Clase = Clase(args)`, global, `static`,
    `return Clase(args)`, elemento de array o campo de un literal) ejecuta `init` **directamente
    sobre ese destino** (recibe su dirección); en el resto se construye en un temporal y se
    copia por valor.
  - No se pone nada a cero: los campos que `init` no escriba quedan indefinidos.
  - Un alias transparente (`type A = Clase; A(args)`) vale;
  - `newtype` sobre una clase no está permitido (el tipo subyacente de `newtype` sigue limitado
    a entero, enum o puntero).
- **`new` y almacenamiento**: `new Clase(args)` reserva con `malloc` y llama a `init`;
  - `new(slot) Clase(args)` llama a `init` sobre `slot` (que debe ser `ptr Clase` o `ptr void`)
    sin `malloc`, y devuelve el mismo puntero.
  - `new Clase` sin paréntesis **no** llama a `init`; `new Clase()` sí.
  - `new Clase[N]` no construye los elementos y `new Clase[N](args)` no está soportado.
  - Un binding declarado con `new(allocator)` queda marcado como placement: `delete p;` sobre él
    es error y hay que usar `delete(deallocator) p;`.
- **`drop` y `reset`**: son sentencias, no expresiones.
  - `drop expr;` llama al `destroy` de la clase y **no libera memoria**;
  - `expr` puede ser un valor de clase lvalue (variable, campo, `a[i]`, `@p`) o cualquier
    expresión `ptr Clase` (incluida `make()`;
  - `drop` sobre un puntero de `new` deja la reserva sin liberar, fuga intencional).
  - `drop` repetido sobre un objeto ya destruido es un no-op: no vuelve a llamar a `destroy`.
  - Exige que la clase tenga destructor (`class 'X' has no destructor; 'drop' is not
    available`), salvo que el target sea un `ptr` a una clase con vtable (el punto 3.6): en ese
    caso despacha al destructor de la clase dinámica, y un objeto de la clase exacta sin
    destructor no hace nada.
  - Sobre un parámetro o `self` es error (son prestados) y sobre un target `const` también.
  - `reset target(args);` exige un target lvalue (`variable`, campo, `a[i]` o `@p`) de tipo
    clase o `ptr Clase`, que la clase tenga **destructor e inicializador** (misma excepción de
    `ptr` con vtable que `drop`, el punto 3.6), y hace `destroy` y después `init` sobre el mismo
    slot (la dirección se evalúa una sola vez); los argumentos se chequean contra `init` sin
    `self` (defaults, argumentos con nombre, `&T` y variádicos tipados incluidos).
  - Si el target de `reset` ya recibió `drop`, se omite el `destroy` viejo y se hace solo
    `init` sobre el mismo slot; si es un puntero ya pasado por `drop`, `delete` libera la
    memoria sin volver a llamar al destructor.
  - Sobre parámetros y `self` sí vale (termina con el objeto inicializado); el target no puede
    ser `const`.
  - Ninguna de las dos comprueba `NULL` en runtime: un target nulo con destructor peta, como en
    C.
- **Literales y `destroy`**: `{.campo = valor}` y `{...} as Clase` son siempre error (`class 'X'
  cannot be initialized with '{...}'; use 'X(...)'`), también para un campo de tipo clase dentro
  del literal de un struct (`{.c = {...}}`); en ese campo sí se puede usar una expresión
  constructora (`{.c = Clase(...)}`).
  - Omitir un campo de clase en un literal de struct sigue rellenándolo a cero como ahora.
  - Un campo de la clase no puede llamarse `destroy`; el destructor solo existe en la forma
    especial `destroy (self) { ... }` (ver arriba).
- **Llamadas**: `p.m(args)` sobre un valor clase o un `ptr Clase` inserta el receptor como
  primer argumento de `m` (con métodos sobrecargados se elige por firma, el punto 8.3).
  - Sobre un valor se pasa su dirección; sobre un puntero se pasa el puntero.
  - Vale cualquier receptor, incluidos temporales (`make().m()`, `arr[i].m()`, `s.campo.m()`).
  - Dentro de la clase, `m(args)` resuelve primero a un método de la clase actual (oculta una
    función global del mismo nombre).
  - `Clase::m(args)` siempre vale como llamada directa; para un método con `self` hay que pasar
    el receptor explícitamente (`Caja::add($c, 4)`).
  - El `init` no se llama directamente (ver arriba); `Clase(args)` es la única forma de
    construir un valor local de la clase.
- **`priv`**: `priv fn m(...)` es visible solo desde métodos de la misma clase (cualquier
  instancia). Desde fuera, una llamada `p.m()`, `Clase::m(...)` o el uso de `Clase::m` como
  valor es error (`method 'Clase::m' is private`). `priv` vale también para funciones asociadas.
- **Nombres**: el campo y el método de una clase no pueden llamarse igual (`class 'X' already
  has a field named 'm'`) y no puede haber dos métodos con la **misma firma** (los métodos sí se
  pueden sobrecargar por tipos, aridad, `&T` y variádica, el punto 8.3; `'X::m' already declared
  in this scope` si coinciden).
  - Un método normal no puede llamarse como su clase (`a method cannot have the same name as its
    class`).
  - `init` y `destroy` están reservados como miembros de clase; los nombres canónicos de
    operadores (`add`, `sub`, `index`, ...) **no** están reservados, así que un método normal
    puede llamarse `add` y convive con `op +` (el operador no se llama por nombre).
- **Exportación**: `pub class` se escribe en la interfaz del módulo (campos, `init`, `destroy`
  y métodos/operadores no-`priv`, como prototipos sin cuerpo); otro módulo puede construir
  (`M::C(...)`), copiar, llamar métodos (`c.m()`, `M::C::asoc()`), usar operadores y
  `drop`/`delete`/`reset` la clase importada.
  - `export class` además sale en el header C: `struct C {...}` en C y una `class C` en C++ con
    métodos inline;
  - `init` se expone como constructor y `destroy` como método `destroy()` (nunca como
    destructor, porque eso cambiaría el comportamiento en C++), las comparaciones/`!` devuelven `bool`, `op
    =`/los compuestos/`++`/`--` se exponen como `operator=`, `operator+=`, `operator++`, ... (el
    `++`/`--` de R2 es de sentencia; en C++ queda como prefijo) y un `op []` con varios índices
    como `index`.
  - En una clase `export` no se permiten nombres de método que sean keywords de C/C++, métodos
    variádicos, retornos múltiples, parámetros struct/clase de más de 16 bytes por valor, slices
    de rango > 1 como parámetro ni retornos de array/slice.
  - Los tipos expuestos por sus firmas deben ser `pub`/`export`.
- **Estado**: la destrucción automática de los valores propios al morir su último uso, y
  `defer`/`defer (x)` para adelantarla a un punto elegido, están implementados y se explican en
  el punto 3.8;
  - `destroy`, `drop`, `reset`, los operadores `op` (incluidos `op =`, compuestos, `++`/`--`,
    despacho inverso y `priv op`) y el destructor dentro de `delete` también.
  - Los métodos no-`priv`, incluido `init`/`destroy`, no disparan el warning de no usados; los
    `priv` sí cuando la clase se usa.

#### Herencia de clases

> **Idea clave:** una clase puede heredar de una sola clase base los campos, métodos,
> operadores, `init` y `destroy`; `virtual` y `super` permiten reemplazar y llamar a la base.

```r2
class Animal {
	name : i64;

	init (self, name : i64) { self.name = name; }

	virtual fn speak (self) : i64 { return self.name; }

	fn base_name (self) : i64 { return self.name; }
}

class Dog(Animal) {
	breed : i64;

	init (self, name : i64, breed : i64) {
		super(name);
		self.breed = breed;
	}

	fn speak (self) : i64 { return super.speak() + self.breed; }
}

pub fn main () : i64 {
	var d : Dog = Dog(3, 4);
	var a : ptr Animal = $d;
	return a.speak() + d.speak() + d.base_name();
}
```

El ejemplo devuelve `17`: `a.speak()` despacha a `Dog::speak` (7), `d.speak()` devuelve 7 y
`d.base_name()`, heredado con `self` apuntando a la parte `Animal`, devuelve 3.

- **Base y layout**: `class D(B)` solo admite una base (`B` debe ser una clase).
  - `class 'X' cannot inherit from itself`, `class 'X' can only inherit from a class, not T`
    y `circular inheritance involving class 'X'` son los errores de base inválida.
  - Los campos de la base se colocan primero y se copian al layout de la derivada; `sizeof`,
    `alignof`, copia por valor y comparación por campos los incluyen.
  - Un campo con el mismo nombre que uno de la base es error (`duplicate field 'x'`).
  - Si la cadena de herencia tiene algún método `virtual`, la clase lleva un puntero oculto de
    vtable (`vptr`) de 8 bytes; una clase sin virtuales conserva el layout de struct.
  - La primera clase de la cadena que introduce virtuales coloca su `vptr` tras los campos de su
    base, alineado a 8; las derivadas lo heredan en ese mismo offset.
  - La parte de la base queda siempre en el offset 0, así que convertir `ptr D` en `ptr B` no
    desplaza la dirección.
- **Miembros heredados**: la derivada hereda campos, métodos, operadores (`op`, `op =`,
  `op []`, ...), `init` y `destroy`.
  - Si la derivada no define `op =` y la base sí, asignar `a = b` entre valores `D` aplica el
    `op =` de la base a la subparte base de `a` y después copia campo a campo los campos
    propios de `D`.
  - Un método de la derivada con la misma firma que uno virtual de la base lo sobrescribe
    aunque no repita `virtual`; con otros parámetros convive como sobrecarga (el punto 8.3).
  - Si el método de la base no era virtual, una misma firma en la derivada la oculta para la
    derivada y sigue siendo accesible con `super.m(...)` o `Base::m(...)`.
  - Los campos y métodos de la base se acceden desde fuera igual que los propios (`d.campo`,
    `d.metodo(...)`); `priv` sigue limitando el acceso a la clase que lo declara.
- **Despacho virtual**: `virtual fn m(self, ...)` abre una ranura de la vtable.
  - Una llamada `x.m(...)` a un método virtual carga la vtable del objeto y llama a la
    implementación de su tipo dinámico; `Base::m(...)` y `super.m(...)` son llamadas directas.
  - Solo son virtuales los métodos normales con `self`; un operador, `init`, `destroy` o un
    método asociado no admiten `virtual` (`a virtual method must be a normal method with
    'self' as its first parameter`).
  - `priv` no se admite en métodos virtuales ni en los que los sobrescriben (`a virtual method
    cannot be private`, `a method overriding a virtual method cannot be private`).
  - Los métodos virtuales no admiten parámetros variádicos tipados ni valores por defecto
    (`a virtual method cannot have typed variadic parameters`, `a virtual method cannot have
    default arguments`).
  - La firma de una sobrescritura debe coincidir en parámetros y tipo de retorno (`virtual
    method 'm' has a different return type from the base method it overrides`).
  - No hay RTTI ni herencia múltiple; el `vptr` oculto no se puede usar por nombre.
- **Inicialización**: la base se construye antes que los campos propios.
  - Dentro de `init`, `super(args)` llama al `init` de la base sobre la parte base de `self`
    y sobrecarga igual que `Clase(args)` (solo puede aparecer en un `init`; en otro sitio es
    `'super(...)' is only valid inside an initializer`).
  - `super(args)` puede aparecer en cualquier sentencia del `init`, no solo al principio; cuenta
    como llamada explícita si está garantizado en todos los caminos (por ejemplo en las dos
    ramas de un `if`/`else` o dentro de un bloque).
  - `super(args)` se ejecuta exactamente una vez por camino: una llamada en cada rama de un
    `if`/`elif`/`else` o de un `switch` cuenta como una sola, pero dos llamadas en el mismo
    camino son error (`the initializer of class 'D' calls 'super(...)' more than once on some
    path`).
  - Si la derivada declara `init` y no escribe `super(...)` en ningún sitio, se inyecta
    automáticamente un `super()` al principio del cuerpo si la base se puede invocar sin
    argumentos (contando valores por defecto).
  - Si la base exige argumentos y no hay `super(...)`, es error (`the initializer of class 'D'
    must call 'super(...)' because the initializer of 'B' requires arguments`).
  - Si hay algún `super(...)` en el cuerpo pero no está garantizado en todos los caminos, es
    error (`the initializer of class 'D' must call 'super(...)' on every path`) y no se inyecta
    ningún `super()`.
  - Si la base no tiene `init`, no se llama nada; si la derivada no declara `init`, hereda los
    `init` de la base (seleccionados por sobrecarga).
  - Si `super(...)` se usa sobre una base sin `init` es error (`base class 'B' has no
    initializer`).
  - `super(...)` dentro del cuerpo de un `defer` es error (`'super(...)' inside a 'defer' body
    does not count as the base initializer call`): no cuenta como llamada al inicializador y
    no se inyecta ningún `super()`.
  - La construcción en un destino fresco (`var`, global, `static`, `new`, `reset`, retorno)
    inicializa el `vptr` de la clase derivada y pasa la dirección correcta al `init`
    heredado.
  - Con vtable, cada `init` fija al entrar la vtable de su clase: una llamada virtual dentro del
    `init` de la base despacha a la base, no a la derivada.
  - Tras volver de `super(args)`, el `init` derivado restaura la vtable de la derivada antes de
    continuar su cuerpo; si la derivada no declara `init` y usa el heredado, la construcción
    deja igualmente la vtable de la derivada.
- **Destrucción**: derivada y base se destruyen en orden inverso a la construcción.
  - El `destroy` de la derivada ejecuta su cuerpo y después llama al `destroy` de la base;
    con varios niveles la cadena se recorre de abajo arriba.
  - Con vtable, cada `destroy` fija al entrar la vtable de su clase; al encadenar al `destroy`
    de la base, esta recupera su vtable, así que una llamada virtual dentro del `destroy` de la
    base despacha a la base, no a la derivada.
  - Si la derivada no declara `destroy`, hereda el de la base (con el ajuste de puntero que
    corresponda).
  - Un `destroy` que no toma `self` no puede destruir una base cuyo `destroy` sí lo toma
    (`destructor of class 'D' needs 'self' to destroy base class 'B'`).
  - `drop`, `delete`, `reset` y la destrucción automática usan la cadena completa, también en
    clases importadas; con un tipo estático polimórfico (con vtable) despachan al destructor de
    la clase dinámica (el punto 3.6).
- **`super`**: solo existe dentro de métodos, `init` y `destroy` con `self` de una clase
  derivada.
  - `super` como expresión tiene tipo `ptr Base` y apunta a la parte base de `self`
    (`'super' is only available in a derived class`, `'super' is only available in a method
    with 'self'`).
  - `super.campo` accede a un campo de la base; `super.metodo(...)` llama estáticamente a la
    implementación de la base sin despacho virtual.
  - En funciones asociadas (sin `self`) no existe `super`.
- **Conversión de punteros**: `ptr D` se convierte implícitamente en `ptr B` cuando `B` es
  base de `D` (en asignaciones, argumentos, retornos, comparaciones y casts explícitos),
  ajustando el offset si la parte base no está en 0.
  - Un valor de clase derivada no se convierte implícitamente en valor de la clase base; solo
    los punteros son polimórficos.
- **Exportación e imports**: `pub class`/`export class` conservan base, `virtual` y los
  métodos necesarios en la interfaz pública del módulo y en la cabecera C/C++; la cabecera
  aplana los campos y métodos heredados y expone el campo oculto de la tabla virtual para
  conservar el layout.

### 3.8 La vida de un valor propio: destrucción automática y `defer`

> **Idea clave:** un valor **propio** tiene un dueño que lo destruye en su último uso; un valor
> **prestado** nunca se destruye en la callee.

Este punto explica el **cuándo** se destruye un valor; la referencia completa de formas está
en el punto 3.6 (`new`/`delete`), el punto 3.7 (`init`/`destroy`/`drop`/`reset`) y el punto 6
(`defer`).

**Dueño y prestado**

- Los valores **propios** nacen de `new`, de una construcción `Clase(...)` y de los retornos y
  out-parámetros marcados `own` (el punto 3.6, *Marcadores de propiedad*).
- Un parámetro llega **prestado** salvo que su tipo lleve `own`/`consume` (el punto 3.6): puedes
  leerlo, pero no destruirlo tú (un `drop`/`delete` sobre un parámetro es error).
- La regla es siempre la misma: **el dueño destruye el valor; un prestado, nunca**.

**Cuándo corre la destrucción automática**

- Corre en el **último uso**, no al salir del scope: si tras un punto ya no queda ningún handle
  vivo, la destrucción se inserta justo ahí.
- Las copias por valor de una clase y los alias de puntero cuentan como handles de la misma
  identidad: hay un solo `destroy`, tras morir el último handle.
- Al morir un agregado (array o slice de clases), sus elementos se destruyen en orden inverso
  al de índice: de mayor a menor, coherente con el orden LIFO de locales y de la cadena
  derivada→base; el mismo orden rige los barridos de globales.

| Valor propio | Al morir se... |
|---|---|
| `ptr Clase` de un `new` | destruye **y libera** |
| valor `Clase` local | solo destruye (no hay memoria que liberar) |
| puntero o slice propio sin clase | libera |

Para verlo —y comprobar el orden de ejecución—, los ejemplos usan un contador global
`destruidas` al que cada `destroy` suma el `x` de su caja (el truco es solo hacer observable
cuándo corre):

```r2
var destruidas : i64 = 0;

class Caja {
    x : i64;
    init (self, x : i64) { self.x = x; }
    destroy (self) { destruidas += self.x; }   // cada caja "cuesta" su x al morir
}
```

```r2
pub fn main () : i64 {
    var c : Caja = Caja(5);
    var a : i64 = c.x;          // último uso de c
    destruidas += 100;
    return a + destruidas;
}
```

Tras `c.x` el compilador ya no necesita `c`, así que inserta su `destroy` ahí: `destruidas` suma
5, luego 100, y el programa devuelve `5 + 105` = **110**. Si `c` se volviera a usar más abajo,
la destrucción se movería a ese uso posterior: el análisis busca el último, no el primero.

**Cuando el valor escapa**

- Si el valor escapa (a un `extern` sin marcador, a una llamada indirecta o a un contenedor que
  no rastrea), no se inserta destrucción: es una fuga segura (nunca una doble liberación).
- Se emite un aviso en la línea de nacimiento del valor, silenciable dando a la variable un
  nombre con `_` inicial.
- La opción `--leak-report` (el punto 16) añade los avisos de valores «no probados» y de
  `defer (x)` que nunca disparan (el punto 6).

| Quiero... | Escribo | ¿Libera la memoria? |
|-----------|---------|----------------------|
| destruir ya, sin liberar | `drop x;` | no |
| destruir y liberar ya | `delete x;` | sí |
| destruir y recrear en el mismo sitio | `reset x(args);` | no (reutiliza el sitio) |
| que el compilador destruya al morir el valor | nada, si es propio | según el tipo |
| destruir al salir de este bloque, sí o sí | `defer drop x;` | no |
| correr código justo cuando muere `x` | `defer (x) ...` | lo que haga el cuerpo |

**`defer` a secas corre al salir del scope**

- Se ejecuta en un `return`, un `break`, un `continue` o al llegar al final.
- Varios `defer` corren en orden LIFO.
- Corre **después de evaluar el `return`**: el valor devuelto se calcula primero y la limpieza
  después.
- Por eso es el sitio para lo que debe pasar siempre al salir (cerrar, soltar, registrar),
  aunque el camino sea una salida de control.

```r2
fn f () : i64 {
    var c : Caja = Caja(5);
    defer drop c;
    return c.x;
}
pub fn main () : i64 {
    var v : i64 = f();        // v == 5
    return v + destruidas;    // 5 + 5 = 10: el defer ya destruyó c al salir de f
}
```

- El cuerpo de un `defer` no puede contener `return` ni otro `defer`.
- `break` y `continue` solo pueden salir de bucles abiertos dentro del propio cuerpo; `switch`
  sí está permitido (el punto 6).
- Si un `defer` plano ejecuta `drop`/`delete` sobre una local que la función devuelve por valor
  o como puntero, esa liberación no se ejecuta: las copias por valor y los alias son la misma
  identidad, que sobrevive en el llamador y se destruye allí una sola vez.

**`defer (x)` corre cuando muere el valor de `x`, no al salir del bloque.** Hace tres cosas a la
vez:

- adelanta la destrucción automática a un punto que eliges;
- corre *tu* código en ese momento;
- es por identidad: todos los alias y copias cuentan, así que dispara una sola vez, cuando muere
  el último handle (también por iteración, en bucles).

```r2
pub fn main () : i64 {
    var c : Caja = Caja(5);
    defer (c) destruidas += 10;
    var a : i64 = c.x;
    c = Caja(7);              // <- aquí: primero el cuerpo (+10), después el destroy de la primera caja (+5)
    var b : i64 = c.x;        // la caja de 7 muere en su último uso (+7)
    return destruidas + a * 0 + b * 0;   // 22
}
```

- En una reasignación, **primero corre tu cuerpo y después la destrucción automática** de la
  identidad que muere.
- Si el cuerpo ya libera el valor (`free(x)`, una callee `consume`, un `drop x`), no se añade
  además la destrucción automática de esa identidad.
- Si no se puede demostrar el punto de muerte, no se añade nada (la fuga segura de antes).
- Restricciones de forma: `x` debe ser una local/parámetro o una celda suya, y el cuerpo solo
  puede usar `x`, globales y sus propias locales. Los casos de parámetros prestados y de
  funciones `pub` que devuelven el valor están en el punto 6.

- **`delete x` y `reset x(v)` también disparan el `defer (x)`.** Las dos matan la identidad de
  `x`: el cuerpo corre antes del `destroy` y del `free` que ya hacen esas sentencias (cuerpo →
  destroy → free). En `reset` la caja vieja se destruye después del cuerpo, y el `init` de la
  nueva no vuelve a disparar el cuerpo.
- **En un `destroy`, `defer (self)` corre al terminar la cadena completa de destructores**, es
  decir, después de los `destroy` de las clases base, porque la identidad no desaparece hasta
  ahí.
- **El orden entre `defer (x)` de variables distintas no es LIFO.** Cada cuerpo corre cuando
  muere su propia identidad, así que el orden entre identidades distintas es el de su muerte,
  no el inverso al de declaración. El orden LIFO solo rige entre varios `defer (x)` sobre la
  *misma* identidad (como en `defer` a secas).
- **Un `defer (x)` sobre un parámetro devuelto por varias funciones corre en el último
  eslabón.** Si `p1` y `p2` devuelven su parámetro `p` con un `defer (p)` cada uno y el
  llamador final ya era dueño del valor, al morir el valor corren los dos cuerpos en orden
  LIFO (primero el de `p2`, después el de `p1`) y luego la destrucción automática.
  - Si el llamador final solo tenía el valor prestado, no corre ningún cuerpo (la regla de
    siempre: el dueño destruye; un prestado, nunca).
  - Con slices el caso es distinto: un `defer (s)` sobre un parámetro slice devuelto no
    propaga su cuerpo al llamador (ver «Límites del análisis de destrucción»).
- **Un alias de slice es la misma identidad que su dueño.** Devolver un slice que llegó como
  parámetro, o copiar su descriptor a otra variable, no crea una segunda vida para los datos ni
  para los elementos.
  - Leer o borrar elementos a través del alias actúa sobre los mismos elementos.
  - El cuerpo de un `defer (s)` del dueño dispara una sola vez y los datos se liberan una sola
    vez (al morir el dueño o al borrar el alias, igual que con un puntero devuelto).

**Valores que viven hasta el final del programa**

- Los `defer` top-level, las globales `const` públicas, las `static` y los módulos importados se
  destruyen una vez al salir el programa (también si termina con `exit()`), en el orden
  descrito en el punto 6.
- Una global privada sigue la misma regla, aunque nadie la toque después de su inicializador:
  no muere al terminar los inits, sino al salir el programa.

```r2
import "core";

var _caja : ptr Caja = new Caja(5);   // privada y sin tocar tras el init
pub fn main () : i64 {
    return destruidas;   // 0: la caja aún vive; se destruye al salir del programa
}
```

- **Sobrescribir una global propia destruye el valor anterior.** Si asignas un valor
  propio nuevo a una global o a una `static` que ya guarda un valor propio, el compilador
  destruye y libera el anterior justo antes de la asignación, siempre que pueda demostrar
  que no queda ningún handle vivo: en un bucle, esa destrucción corre en cada iteración
  que sobrescribe.
  - Si el valor anterior escapó o todavía tiene handles vivos (un alias, un campo que lo
    apunta…), no inserta la destrucción: liberarlo queda en manos del usuario.
  - La regla aplica a globales y a `static`; el valor nuevo debe ser propio (un `new`, una
    construcción o un retorno `own`).
  - Lo mismo rige al sobrescribir un campo o un elemento de un agregado global (struct, array o
    slice) cuando el análisis puede probar qué slot se sobrescribe.
    - El valor anterior de ese slot se destruye y libera antes de la asignación, y el barrido de
      fin de programa sigue destruyendo el valor final.
    - Si el slot no es probado (índice dinámico no trazado a la misma expresión sin cambios
      intermedios, por ejemplo), el valor anterior se fuga de forma segura y no se destruye.

```r2
import "core";

var _g : ptr Caja;
pub fn main () : i64 {
    _g = new Caja(3);
    _g = new Caja(4);   // destruye y libera primero la caja de 3
    return destruidas;  // 3
}
```

**Límites del análisis de destrucción.** El análisis que busca el último uso tiene topes;
al alcanzarlos degrada sin romper el programa (nunca destruye dos veces):

- **Función demasiado grande**: avisa con el mensaje literal `function 'main' is too large
  for destruction analysis; automatic destruction skipped` y no inserta destrucción
  automática en esa función.
- **Más de 64 campos o elementos rastreados a la vez**: los que exceden el tope se tratan como
  escapados y no probados, así que ese valor no recibe destrucción automática y puede avisar
  como escape (o como no probado con `--leak-report`).
- **Llamada indirecta con más de 16 funciones posibles**: la llamada se trata como opaca que
  escapa; el argumento no se libera automáticamente y puede avisar como escape por llamada
  indirecta.
- **Valores unidos en bifurcaciones**: cuando dos valores propios distintos se unen en un
  punto común (un ternario o las ramas de un `if`, por ejemplo), el análisis no puede seguir
  cuál de los dos llega y ambos escapan sin destrucción automática. Esos escapes no avisan
  por defecto; `--leak-report` los anuncia como valores no probados.
  - Los valores de clase por valor son la excepción: cada rama destruye el suyo antes del
    punto común, igual que si la rama terminara ahí.
  - Con punteros, el análisis conserva una de las dos identidades y la destrucción al morir
    la variable destruye el objeto que la variable tenga en tiempo de ejecución, venga de
    la rama que venga; la otra identidad queda marcada como escapada a efectos de
    `--leak-report`.
    - Esto incluye los `return` con ternario o con ramas: el llamador recibe la identidad
      conservada y la destruye al morir el valor devuelto (un solo `destroy`, sin fuga).
    - Si el tipo estático no tiene vtable y las identidades unidas tienen destructores
      distintos, la destrucción usa el destructor del tipo estático (el punto 3.6).
- **Elementos de slices y variádicas tipadas**: lo que la callee hace con los elementos (leer,
  liberar, descartar o guardar) se infiere de su cuerpo y se aplica en el llamador, así que
  no hay doble destrucción. Sin marcador en una variádica tipada de una función con cuerpo,
  los elementos se tratan como escapados: hay una fuga segura y avisada.
- **Índice dinámico en arrays de clases**: si todos los elementos del array estaban
  construidos, al morir el array se destruyen los valores finales de cada elemento. Si
  algún elemento no estaba construido, no hay destrucción automática de esos elementos
  y se avisa como escape por índice dinámico.
- **Sobrescritura con índice dinámico**: para elementos que son punteros propios, si el
  análisis puede probar en línea recta que la segunda escritura apunta al mismo slot que
  la primera (misma expresión de índice sin cambios intermedios), el valor anterior se
  destruye y libera justo antes de la segunda escritura, igual que con índice constante.
  - Sin esa prueba (el índice cambia, hay una bifurcación de por medio o una llamada que
    puede tocar el índice), el valor sobrescrito se fuga de forma segura: nunca se lee un
    slot sin inicializar ni se destruye un valor prestado.
  - Con elementos de clase por valor el sobrescrito dinámico no probado se fuga igual y
    se avisa como escape por índice dinámico: un slot a cero no distingue un objeto sin
    construir de uno construido.
  - Los valores finales guardados por índice dinámico siguen la fuga segura descrita
    arriba (con el barrido parcial de contenedor que ya existía); nunca hay doble
    destrucción.
- **`defer (s)` sobre un parámetro slice devuelto**: el cuerpo no se propaga al llamador
  (solo los punteros propagan su `defer (x)` a través de retornos); los elementos sí se
  destruyen una sola vez por la identidad del dueño, sin doble liberación.
- **Liberación condicional en una rama**: si un valor propio se libera explícitamente solo en
  una rama (`if (c) { delete p; }`) y en la otra sigue vivo hasta su último uso, el análisis
  no puede probar el punto de muerte común: no inserta destrucción y puede quedar una fuga
  (nunca una doble liberación). `--leak-report` la anuncia como no probada.
- **Agregados globales con valores propios** (structs, arrays y slices de clases o con
  punteros propios): al salir el programa se destruyen los elementos y campos que el
  análisis vio recibir un valor propio, y se libera la memoria del contenedor. Los
  elementos nunca asignados no se tocan.
  - Si un elemento o campo recibe un valor prestado, o se guarda con un índice
    dinámico, el análisis no puede garantizar el barrido y ese agregado
    queda sin destrucción de módulo (fuga segura, nunca una doble liberación).
  - Los campos de clase por valor en structs y arrays globales se destruyen siempre
    al salir, aunque no se haya podido seguir su asignación.
- **Demasiados efectos encadenados**: avisa con el mensaje literal `effect summary
  iteration limit reached; automatic destruction may be incomplete` y conserva los últimos
  efectos inferidos (degrada a fugas seguras o avisos de contrato incorrectos, nunca a
  dobles destrucciones).
- **Demasiados valores propios**: avisa con el mensaje literal `ownership analysis ran out of
  identities; automatic destruction skipped for some values`; los valores siguientes no
  reciben destrucción automática.

---

## 4. Operadores: precedencia y asociatividad

> **Idea clave:** la tabla se lee de arriba abajo, de mayor a menor
> precedencia. Después se explican los tres casos que suelen inducir
> a error: el ternario, el cast `as` y los prefijos `@`/`$`.

De mayor a menor precedencia. Todos los binarios son asociativos por la izquierda excepto las asignaciones (`=`, `+=`, …), que lo son por la derecha.

| Prec | Operadores | Resultado |
|------|-----------|-----------|
| postfijo | `expr "[" expr "]"` / `expr "." IDENT` / `expr "(" args ")"` | tipo del elemento (lvalue) / tipo del campo (lvalue) / tipo del primer retorno (llamada, el punto 8.2) |
| unario | `-` `!` `~` `@` `$` (prefijo), `sizeof`, `alignof`, `offsetof` | `-`/`~` preservan tipo, `!` → `i64`, `@e` → tipo apuntado, `$e` → `ptr T`, `sizeof`/`alignof`/`offsetof` → literal flexible (`i64`) |
| cast | `expr as type` (postfijo, asociativo por la izquierda) | el `type` escrito (cualquier numérico, o un puntero si el operando ya es `ptr`) |
| 11 | `*` `/` `%` | tipo de los operandos |
| 10 | `+` `-` | tipo de los operandos |
| 9 | `>>` `<<` | tipo del operando izquierdo |
| 8 | `<` `>` `<=` `>=` | `i64` |
| 7 | `==` `!=` | `i64` |
| 6 | `&` | tipo de los operandos |
| 5 | `^` | tipo de los operandos |
| 4 | `\|` | tipo de los operandos |
| 3 | `&&` | `i64` |
| 2 | `\|\|` | `i64` |
| 1.5 | `cond ? a : b` | tipo unificado de las ramas (ver el punto 5) |
| 1 | `=` `+=` `-=` `*=` `/=` `%=` `&=` `\|=` `^=` `<<=` `>>=` | tipo del LHS |

- **Valores de clase**: si el operando izquierdo es un **valor** de clase, `a + b`, `-a`,
  `a == b`, `a[i]`, etc. pueden resolverse a un `op` de esa clase (el punto 3.7). La precedencia
  y la asociatividad no cambian.
  - `a[i, j]` solo vale para un `op []` de clase: arrays, slices y punteros nativos siguen
    tomando un único índice (`a[i][j]`).
- **Compuestos**: `+=`, `-=`, `*=`, `/=`, `%=`, `&=`, `|=`, `^=`, `<<=`, `>>=` son tokens
  propios, no `+` seguido de `=`; `<<=`/`>>=` son tokens de tres caracteres.
  - Para valores no clase, `x OP= e` es exactamente `x = x OP e` (misma precedencia de
    asignación y misma asociatividad por la derecha).
  - Sobre un valor de clase llama a `op OP=` si existe y, si no, se desazucara igual (el punto
    3.7).
- **Ternario**: `cond ? a : b` se sitúa entre `||` y la asignación.
  - `x = c ? a : b` es `x = (c ? a : b)`; `c ? a : b = x` es `(c ? a : b) = x`.
  - Las condiciones y ramas admiten cualquier expresión de mayor precedencia sin paréntesis.
  - La rama `else` se analiza a la precedencia del ternario, así que `a ? b : c ? d : e` es
    `a ? b : (c ? d : e)` (asociativo por la derecha).
  - Una rama `then` puede contener otro ternario sin paréntesis: `a ? b ? c : d : e` es
    `a ? (b ? c : d) : e`.
- **Indexación y llamada**: son postfijas y se encadenan por la izquierda.
  - `p[i][j]` es `(p[i])[j]`.
  - Una llamada `expr "(" args ")"` se encadena igual: `table[i](x)`, `s.cb()`,
    `(c ? f : g)(x)`, `pick(1)(3, 4)` (el punto 8.2).
- **Unario y prefijos**: el unario tiene la precedencia más alta tras la indexación y su
  operando es otro unario.
  - `-x + y` es `(-x) + y`; `- -x` y `@$x` están permitidos.
  - `sizeof`, `alignof` y `offsetof` van a la misma altura que el unario, pero su operando no es
    una expresión cualquiera.
  - `sizeof`/`alignof` admiten un tipo o una expresión «cerrada»: una variable, una
    desreferencia `@p`, una indexación `p[i]`, un campo `p.y` o un literal string.
  - Por eso `sizeof(i64)`, `sizeof(x)`, `sizeof(@p)`, `sizeof(p[0])`, `alignof(p.y)` y
    `sizeof("abc")` valen, y `sizeof($x)` o `sizeof(1 + 2)` son error.
  - `offsetof(T, campo)` es una forma propia con un tipo y una ruta de campos.
- **Cast `as`**: está justo debajo del unario y por encima de todos los binarios (como en Rust:
  `unary > as > *`).
  - `-x as i64` es `(-x) as i64`; `1 as i64 + 2` es `(1 as i64) + 2`; `1 + 2 as u64` es
    `1 + (2 as u64)`.
  - Se encadena por la izquierda: `x as i64 as u64` es `(x as i64) as u64`.
  - Los paréntesis fuerzan otro agrupamiento: `(1 + 2) as i64`.
  - Con punteros: `@p + 1` es `(@p) + 1` (suma al *valor* apuntado, no al puntero) y
    `$x as ptr i64` es `($x) as ptr i64`.

---

## 5. Expresiones

> **Idea clave:** este punto describe la **forma** de cada expresión
> (qué se puede escribir y qué efecto tiene). Las reglas de tipos que
> deciden si dos operandos encajan están en el punto 3; la precedencia,
> en el punto 4.


- Literales enteros, char y string; identificadores; llamadas `f(a, b)`; llamadas **indirectas**
  `expr(args)` sobre un valor `ptr fn` (el punto 8.2); expresiones entre paréntesis.
- **Acceso a variante `Tipo.Variante`**: `Tipo` debe ser el nombre de un enum y `Variante` una
  variante existente; la expresión es una constante de compilación del tipo del enum (ver el
  punto 3.1). El `.` se resuelve dentro del primario, así que `Dias.Lunes as u8` es
  `(Dias.Lunes) as u8`.
- **Cast `expr as type`** (cualquier tipo numérico, `char` = `i8`): conversión explícita que
  acepta cualquier operando no-`void` y devuelve exactamente el tipo escrito.
  - Sobre un valor `any` el cast es el **desembalaje** (`a as T`, el punto 3.4) y `v as any`
    empaqueta explícitamente.
  - Todas las combinaciones están permitidas (incluido el cast identidad `x as i64` con `x :
    i64`), pero el cast identidad emite un **warning** (`redundant cast to 'i64'; the value
    already has that type`); un cast que cambia el tipo nunca advierte.
  - Entre 64 bits (`i64<->u64`) es reinterpretación de bits (wrap/módulo 2^64); hacia un tipo
    narrow es truncado al ancho; hacia 64 bits desde un narrow es extensión con el signo del
    origen (`i8`→`i64` extiende con signo, `u8`→`u64` con ceros).
  - El cast no es asignable: `(x as i64) = 1` es error (`left side of '=' must be a variable`).
  - Como cualquier expresión, puede aparecer en inits, args, `return` y condiciones.
- **Asignación `=`**: es una expresión.
  - El lado izquierdo debe ser una variable; el derecho debe ser del mismo tipo o ensanchar a él
    en silencio (ver el punto 3; si no, error `cannot assign X to a variable of type Y; use an
    explicit cast with 'as'`, reportado en el `=`).
  - Devuelve **el valor asignado**, por lo que puede encadenarse (`x = y = 1`) y usarse como
    expresión, incluso como condición.
  - Asignar una variable a sí misma (`x = x;`) emite un **warning** (`'x' is assigned to itself;
    this has no effect`).
- **Asignación compuesta `x OP= e`** (`+= -= *= /= %= &= |= ^= <<= >>=`): es una expresión que
  lee `x` una sola vez, calcula `x OP e` y guarda el resultado en `x`, devolviéndolo; puede
  encadenarse (`a += b += 1` es `a += (b += 1)`).
  - El LHS debe ser una variable (si no, error `left side of compound assignment must be a
    variable`, reportado en el operador).
  - Para `+= -= *= /= %= &= |= ^=`, el RHS se adapta al tipo del LHS con las reglas de
    asignación (mismo tipo, literal flexible o ensanche implícito); si no, error `cannot assign
    X to a variable of type Y; use an explicit cast with 'as'` en el operador, igual que `x = x
    OP e`.
  - `<<=` y `>>=` siguen las reglas del desplazamiento binario: el RHS puede ser cualquier
    numérico y el resultado tiene el tipo del LHS.
  - `x /= 0` y `x %= 0` reportan `division by zero` en el `0`.
- **`&&` y `||`**: short-circuit. Si el resultado queda decidido por el operando izquierdo, el
  derecho no se evalúa. Un operando constante emite un **warning** (`constant operand of '&&' is
  always true/false`), también a través de un cast (`(1 as i64) && x` advierte). Un puntero y
  `NULL` son operandos válidos (y `NULL` advierte); un literal string no.
- **`$x` (dirección de)**: sobre una **variable escalar**, una desreferencia o una indexación
  (`$@p` da el propio `p`; `$p[i]` da `p + i`). Da `ptr T` con el tipo del operando. Sobre un
  array o slice en crudo es error: el array suelto ya decae a puntero a su primer elemento, usa
  el array directamente.
- **`@p` (desreferencia)**: sobre un `ptr T` no-`void`. Es un **lvalue**: vale como valor (`var
  y : i64 = @p;`) y como destino (`@p = 1;`, `@p++;`, `@p += 2;`). `@` y `$` son prefijos de la
  máxima precedencia, así que `@p + 1` es `(@p) + 1` (y `$x as ptr i64` es `($x) as ptr i64`).
- **`p[i]` (indexación)**: sobre un `ptr T` no-`void` y un índice entero.
  - Es azúcar exacta de `@(p + i)` y produce el mismo *lvalue* (`p[i] = 1;`, `p[i]++;`, `p[i] +=
    2;`, `var y : i64 = p[i];`, `$p[i]`).
  - Se encadena: `pp[i][j]` es `(pp[i])[j]`.
  - Mismos errores que `@`: `ptr void` (`cannot index 'ptr void'; cast it to a typed pointer
    first`), no puntero (`cannot index a value of type T`) e índice no entero (`pointer indexing
    requires an integer index`).
  - El warning de `NULL` conocido también aplica.
  - Un literal string no es indexable (`"abc"[i]` es error).
  - No hay comprobación de límites.
  - Los arrays y slices usan la misma sintaxis postfija (`a[i]`, `m[i][j]`), con el offset
    escalado y las reglas del punto 3.3.
- **`new`**: expresión primaria `new [ "(" expr ")" ] type_atom ( { "[" expr "]" } | "(" [
  args ] ")" )` (el punto 3.6).
  - Sin allocator usa el par por defecto (exige un par allocator/deallocator alcanzable, p. ej.
    `import "core";`); con `(expr)` usa ese puntero.
  - El resultado es un slice de rango N si hay dimensiones, un `ptr T` si no, y `ptr Clase` en
    la forma con constructor.
  - El tipo base es un átomo de tipo y el primer `[` es siempre una dimensión de la reserva;
    para indexar el resultado inmediatamente se escribe `(new ...)[i]`.
  - Si el tipo es una clase, el `(...)` tras el nombre son argumentos de `init` (no un
    allocator).
  - Es una expresión con efectos (asigna memoria y puede llamar a `init`), así que una `new`
    usada como sentencia no emite el warning de "expresión sin efecto" (pero pierde la
    referencia y filtra la reserva).
- **`sizeof`**: acepta un **tipo** (`sizeof(i64)`, `sizeof(ptr i32)`, `sizeof(MiEnum)`,
  `sizeof(Alias)`, `sizeof(Punto)`) o una **expresión** que sea una variable, una desreferencia,
  una indexación, un campo o un literal string (`sizeof(x)`, `sizeof(@p)`, `sizeof(p[0])`,
  `sizeof(p.y)`, `sizeof("abc")`).
  - Cualquier otra cosa (`sizeof(f())`, `sizeof(1 + 2)`, `sizeof(sizeof(x))`) es error (`operand
    of sizeof must be a variable, dereference, index, string literal or type`), igual que
    `sizeof(void)`.
  - El resultado es una constante plegada en compilación y **flexible como cualquier literal**:
    adopta el tipo que pida el contexto si cabe (`var t : i64 = sizeof(i32)`, `var u : u64 =
    sizeof(i32)`, `var a : i8 = 1 + sizeof(i8)`), así que no hay que castear.
  - Un literal string mide sus bytes más el terminador (`sizeof("abc")` = 4).
- **`alignof`**: acepta los mismos operandos que `sizeof` (un tipo o una variable,
  desreferencia, indexación, literal string o campo) y se pliega igual a una constante
  **flexible** `i64`.
  - `alignof(i32)` = 4, `alignof(ptr i64)` = 8, `alignof('a')` = 1, `alignof("abc")` = 1.
  - De un **array** da la alineación de su elemento hoja (`alignof(i32[4])` = 4,
    `alignof(u16[3])` = 2, `alignof((ptr i64)[2])` = 8).
  - De un **slice** da siempre **8**, porque el descriptor contiene un puntero (`alignof(u8[])`
    = `alignof(i32[])` = `alignof(i32[][])` = 8), y lo mismo una variable o un parámetro de
    tipo slice.
  - De un **struct/unión** da su alineación (`alignof(Pk)` = 1 para un `packed`); de un
    **bitfield**, la de su holder.
  - `alignof(void)` y `alignof(función)` son error, igual que en `sizeof`, y un struct cuyo
    layout falló da `type 'T' is incomplete`.
  - La alineación reportada es la que usa el layout: `alignof(T)` predice el offset de un campo
    (ver `offsetof`).
- **`offsetof`**: `offsetof(T, campo)` o `offsetof(T, campo.subcampo...)`, con `T` un
  struct/unión (también a través de un alias).
  - Se pliega a una constante flexible `i64`.
  - Un `T` que no sea struct/unión es error (`offsetof requires a struct or union type, not
    'i32'`).
  - Un campo inexistente da `struct 'X' has no field 'y'`.
  - Un segmento bitfield da `offsetof cannot be applied to bitfield 'x'`.
  - Un segmento intermedio que no sea struct/unión da
    `offsetof cannot traverse field 'u' of type u8` (arrays y punteros incluidos; un segmento
    **final** array o puntero sí vale y devuelve el offset del campo).
  - Un campo de unión está en 0 y una ruta a través de una unión suma 0 y sigue con los campos
    de la alternativa elegida.
  - Los campos aplanados de structs/uniones anónimos se resuelven como si fueran del padre
    (`offsetof(Cpu, lo)` = 4) y en `packed` devuelve los offsets reales sin padding.
- **Acceso a campo `expr . IDENT`**: sobre un struct o una unión da un *lvalue* del tipo del
  campo (ver el punto 3.4).
  - Sobre un `ptr struct` desreferencia automáticamente (`p.campo` ≡ `(*p).campo`); sobre un
    array/slice de structs el lado izquierdo puede ser una indexación (`arr[i].campo`).
  - Sobre un enum o un tipo cuyo tipo representado sea un enum, el `.` resuelve a una variante
    (`Dias.Lunes`), una constante de compilación del tipo del enum (ver el punto 3.1).
  - Sobre un array o un slice, solo `.len` es válido.
  - Cualquier otra combinación es error (`struct 'X' has no field 'y'`, `'x' is not an array or
    a slice`, `'X' is not an enum type`, etc.).
  - El acceso a campo es lvalue: `p.x = 1;`, `p.x += 2;`, `p.x++;`, `var y : i32 = p.x;`,
    `$p.x`.
- **Ternario `cond ? a : b`**: la condición debe ser de tipo no-`void` (mismas reglas que una
  condición normal).
  - Las dos ramas se unifican como en un binario: primero decaen arrays/slices y se convierten
    los literales string a `ptr i8`, un `NULL` adopta el tipo puntero de la otra rama, y después
    se aplican las reglas de unificación (literal flexible, ensanche implícito); dos tipos
    nominales distintos o dos punteros no relacionados son error (`type mismatch` / `pointer
    type mismatch`).
  - Dos valores de la **misma** clase también se unifican; otros agregados siguen siendo error.
  - El resultado tiene el tipo unificado y es un valor (no un lvalue).
  - Solo se evalúa la rama elegida; los efectos laterales ocurren exactamente una vez y en orden
    de fuente.
  - Ejemplos: `var x : i64 = c ? 1 : 2;`, `var p : ptr i64 = c ? a : NULL;`, `f(c ? x : y);`.
- **Aritmética y comparación de punteros**: ver el punto 3 (bloque "Punteros"). `p + n`/`p - n`
  dan `ptr T`, `p - q` da la distancia en elementos (`i64`) y las comparaciones solo valen entre
  punteros del mismo tipo o contra `NULL`. Los literales string entran aquí como `ptr i8`;
  restar dos literales string advierte.

---

## 6. Sentencias

> **Idea clave:** una sentencia ejecuta y no produce un valor utilizable,
> salvo las asignaciones, que también son expresiones (el punto 5). Por
> eso `i++` solo vale aquí, como sentencia.

```r2
pub fn main () : i64 {
    var total : i64 = 0;
    for (var i : i64 = 1; i <= 3; i++) {
        total += i;
        if (i == 2) { continue; }
    }
    return total;   // 6
}
```

Un ejemplo inválido típico es usar `i++` dentro de una expresión (`x = i++;`): error
(`'++' is only valid as a standalone statement on a variable`).

- Declaración de variable: `var ID : type (= expr)? ;`
- Expresión: `expr ;`. Una sentencia de expresión cuyo resultado se descarta y que no tiene
  efectos — sin llamada, asignación, asignación compuesta ni `++`/`--` en toda la expresión —
  emite un **warning** (`expression has no effect; its result is discarded`): `x + 1;`, `@p;`,
  `p[0];`, `x as i64;`.
- **`i++;` / `i--;`**: solo postfijo y solo como sentencia (también vale como update de un
  `for`).
  - El operando debe ser una variable y equivale a `i = i + 1` (o `i = i - 1`) en el tipo del
    operando.
  - `++i` es error (`'++' cannot be used as a prefix; use the postfix form as a statement`) y
    usarlo dentro de una expresión también (`x = i++;`, `return i++;` → `'++' is only valid as a
    standalone statement on a variable`).
- Bloque: `{ statement* }`
- `if (cond) body { elif (cond) body } [ else body ]` — el cuerpo es cualquier statement, normalmente un bloque.
- `while (cond) body [ else body ]`
- `for (init; cond; updt) body [ else body ]`:
  - `init`: declaración `var` (con su `;`), expresión, o vacía.
  - `cond`: expresión o vacía (vacía = verdadero: `for(;;)` es un bucle infinito válido).
  - `updt`: una o varias expresiones separadas por comas (ej. `i++, j--`), o vacía.
- `do body while (cond) [ else body ]` — el cuerpo se ejecuta **al menos una vez** y `cond` se
  evalúa **después** de cada iteración.
  - Sin `else`, el `;` tras `)` es obligatorio: `do body while (cond);`.
  - Con `else`, no se escribe `;` entre `)` y `else`: `do body while (cond) else body`.
  - `continue` salta a evaluar `cond` (no al inicio del cuerpo); `break` sale del bucle.
  - El `else` funciona como en `while`/`for` (ver abajo) y un `break` lo salta.
  - El cuerpo sin bloque abre un scope propio y `cond` está fuera de ese scope: no ve las
    variables declaradas dentro del cuerpo.
  - En el análisis de retorno (el punto 8) garantiza retorno si ningún `break` sale del bucle y,
    además, el cuerpo garantiza, `cond` es constante verdadera o el `else` garantiza.
- **`break;` / `continue;` / `break N;` / `continue N;`** — solo dentro de un `while`, un
  `do`-`while` o un `for`; fuera de un bucle es error (`'break' is only valid inside a loop`,
  `'continue' is only valid inside a loop`).
  - `N` es siempre un **literal entero** (por defecto `1`) y cuenta los bucles desde el más
    interno: `break 2` sale de dos bucles y `continue 2` abandona el bucle interno y continúa el
    siguiente (en un `for`, por su update; en un `do`-`while`, por su condición).
  - `N = 0` es error (`'break 0' is invalid; the loop level must be at least 1`) y un nivel
    mayor que el anidamiento también (`'break 2' exceeds the 1 enclosing loop`).
  - En un `for`, `continue` ejecuta el **update** antes de volver a la condición; en un
    `do`-`while`, salta a la condición.
  - El `for` por índice equivale a bucles anidados, así que cada nivel cuenta como un bucle real:
    `break` dentro de `for (i, j : m)` rompe solo el bucle de `j` y hay que usar `break 2` para
    salir de la matriz.
  - Un `break` que sale de un bucle invalida la garantía de retorno de `while (1)`,
    `do ... while (1)` o `for (;;)` (el punto 8), y el código que sigue a un salto en el mismo
    bloque avisa (`code will never be executed`).
- **`else` en bucles**: `while (cond) body else body`, `do body while (cond) else body` y
  `for (...) body else body`.
  - Se ejecuta **solo** cuando el bucle termina de forma natural, es decir, cuando su condición
    se vuelve falsa.
  - Un `break` —también `break N` que salga de este bucle— y un `continue N` (N > 1) que lo
    abandone lo **saltan**; un `continue` normal del propio bucle no impide que el `else` corra
    más tarde.
  - En un `for`, el `else` ve las variables declaradas en el init (su scope abarca todo el
    statement).
  - En un `for` por índice, el `else` pertenece al bucle exterior (el recorrido completo), no a
    cada dimensión.
  - El `else` está léxicamente **fuera** del bucle: un `break`/`continue` escrito dentro de él
    apunta a los bucles que lo envuelven (error si no hay ninguno).
  - Si el `else` siempre retorna y ningún `break` sale del bucle, el bucle garantiza retorno
    para el análisis del punto 8.
- `for (var idx : T : arr) body [ else body ]`, `for (var idx : arr) body [ else body ]` y
  `for (idx : arr) body [ else body ]` — recorren un array o un slice (de rango 1 o N) con **un
  índice por dimensión**, y `idx` es el **índice**, no el elemento.
  - Con varios índices (`for (var i : i64, j : i64 : mat)`, `for (var i, j : mat)`, `for (i, j :
    mat)`) equivale a bucles **anidados**, uno por índice.
    - El nivel k recorre `arr[idx0]...[idxk-1]` con la cota `arr[idx0]...[idxk-1].len`.
    - O sea: `for (var i : i64 = 0; i < mat.len; i++) for (var j : i64 = 0; j < mat[i].len;
      j++) body`.
    - `idx = 0` al reutilizar una variable; sin tipo, el índice es `i64`.
    - El **último** índice de la forma con tipos puede omitir el suyo.
  - Se admiten hasta 8 índices (`too many index variables in the 'for' (max 8)`).
  - `arr` es cualquier expresión con `.len` (un nombre, `m[i]`, ...).
  - Con menos índices que dimensiones se recorren las primeras (una matriz con un solo índice
    itera filas); con más, el error sale del `.len` de más.
  - Si una longitud constante no cabe en el tipo de su índice, salta el error del literal
    plegado (`literal 300 does not fit in type i8`); en un slice la longitud es runtime y no se
    comprueba.
  - El índice de cada dimensión debe ser un objetivo asignable: un identificador, una
    desreferencia `@p` o un índice `a[k]` (`for (1 : a)` y `for (a + 1 : a)` dan un único error,
    nunca un crash).
- **`switch (expr)`**: `switch (expr) { case (v1, v2) { ... } ... default { ... } }`.
  - `expr` debe ser numérico o un enum (también a través de un alias o newtype: se mira la
    representación) y se evalúa **una sola vez**.
  - Cada `case` lleva entre paréntesis una lista, separada por comas y con al menos un valor, de
    **expresiones constantes** (`case value must be a constant expression`) que se convierten al
    tipo del switch con las reglas de asignación (literal flexible o cast explícito; si no,
    `case value of type X does not match the switch type Y; use an explicit cast with 'as'`).
  - Los valores duplicados, también entre cláusulas distintas, son error (`duplicate case
    value`).
  - No hay fallthrough: al terminar el cuerpo de una cláusula se sigue después del `switch`.
  - Todo `switch` necesita un `default` (`switch requires a 'default' clause`), que puede ir en
    cualquier posición; un segundo `default` es error (`duplicate default clause`).
  - El cuerpo de una cláusula puede ser un bloque o una sola sentencia (se envuelve en un bloque
    implícito), y las variables declaradas dentro no escapan.
  - Ejemplo: `switch (d) { case (Dias.Lunes, Dias.Martes) { return 1; } default { return 0; }
    }`.
- **`delete [ "(" expr ")" ] expr ;`** — libera el puntero (o el puntero de datos de un slice)
  con `free`, o con el deallocator `expr` cuando se escribe `delete(expr) x;`.
  - El operando debe ser un `ptr T`, un slice o `NULL`; las formas sin paréntesis exigen un par
    allocator/deallocator alcanzable (p. ej. `import "core";`) y las reglas completas (firma del
    deallocator, allocator propio, globals y `static`) están en el punto 3.6.
  - Si el tipo es una clase con destructor, `destroy` corre antes de liberar.
  - El operando no se modifica ni se pone a `NULL`: sigue conteniendo la dirección liberada.
- **`drop expr;` / `reset target(args);`** — destrucción y reinicialización explícitas de una
  clase (el punto 3.7). `drop` llama solo a `destroy` (sin liberar); `reset` exige destructor e
  inicializador y hace `destroy` + `init` sobre el mismo lvalue (salvo que el target ya venga
  de `drop`, en cuyo caso omite el `destroy` viejo). `drop`/`reset` sobre parámetros tienen
  reglas de préstamo: `drop`/`delete` no valen sobre parámetros (incluido `self`), pero `reset`
  sí.
- **`defer stmt`** — ejecuta `stmt` al salir del scope (en `return`, `break`, `continue` y al
  llegar al final), en orden LIFO si hay varios.
  - El cuerpo no puede contener `return` ni otro `defer`
    (`a 'defer' body cannot contain 'return'`,
    `a 'defer' body cannot contain another 'defer'`).
  - `break` y `continue` solo pueden salir de bucles abiertos dentro del propio cuerpo: el nivel
    cuenta únicamente esos bucles. Un nivel mayor es error
    (`'break 2' exceeds the 1 enclosing loop of the 'defer' body`); sin ningún bucle dentro
    del cuerpo, cualquier nivel excede
    (`'break 1' exceeds the 0 enclosing loops of the 'defer' body`).
  - `switch` sí puede aparecer en el cuerpo, incluidos los `case` densos.
  - A nivel top-level corre al salir del módulo y su cuerpo no puede declarar variables.
  - La destrucción de módulo (defers top-level, globales `const` públicas, `static` y módulos
    importados, en ese orden) se registra con `atexit` de libc en el arranque y corre
    exactamente una vez: también cuando el programa termina con `exit()` desde cualquier
    función;
  - Entre módulos, el orden es el inverso al de inicialización (cada módulo se destruye
    antes que sus dependencias), también cuando una dependencia es compartida por varios
    módulos: se destruye una sola vez, después de todos ellos;
  - `_exit` y `abort` la saltan, igual que en C.
  - Ver el punto 3.8 para un recorrido con ejemplos de cuándo corre cada forma de destrucción.
- **`defer (x) stmt`** — como `defer`, pero el cuerpo se dispara cuando la identidad del valor
  que contiene la variable local `x` desaparece por completo: justo antes de la reasignación que
  mata el último handle, o en la muerte del último alias/handle (con `x` rebindado a él), por
  iteración en bucles.
  - El cuerpo solo corre si la sentencia `defer (x)` llegó a ejecutarse: si está en una rama
    que no se toma o en un bucle con cero iteraciones, no dispara nunca.
  - Si la sentencia se ejecuta varias veces para la misma identidad antes de que esta muera (por
    ejemplo en un bucle), el cuerpo corre una vez por registro, en orden LIFO, al morir la
    identidad.
  - Los alias de puntero comparten identidad, y las copias por valor de una clase se rastrean
    como alias de la original: el cuerpo y el destructor disparan una sola vez, al morir el
    último handle entre la variable y sus copias.
  - Si el cuerpo libera el valor (`free(x)`, una callee `consume`, `drop x`), no se inserta
    además la destrucción automática de esa identidad; si no lo libera, la destrucción
    automática sigue tras el cuerpo.
  - Si no se puede demostrar el punto de muerte, no se inserta nada (una fuga segura, nunca una
    doble liberación).
  - Un valor propio que escapa sin liberarse (a un `extern` sin anotar, una indirecta, un
    contenedor no seguido…) emite un warning por defecto en su línea de nacimiento, silenciable
    con `_` inicial en la variable;
  - La opción `--leak-report` (el punto 16) añade además los avisos de valores no probados y de
    `defer (x)` que nunca dispara.
  - `x` debe ser una variable local o parámetro, o una celda de una local/parámetro (un campo
    `s.p` o un elemento con índice constante plegable en compilación como `a[1]` o `a[1 + 1]`,
    comprobado en límites; el índice dinámico es error), y el cuerpo solo puede usar `x` (sin
    asignarle), globals y las variables que el propio cuerpo declare: cualquier otra local es
    error.
  - Sobre un parámetro prestado se avisa de que el cuerpo correrá al morir el handle local pero
    el valor no se libera automáticamente.
  - Si la función devuelve ese valor, el valor escapa al llamador y el cuerpo de `defer (x)` se
    ejecuta en el llamador cuando muere el valor devuelto, antes de su destrucción automática.
    - Si el cuerpo es una sola llamada `f(x)`, se usa `f` como liberador del retorno (`own(f)`).
    - Si el cuerpo ya libera el valor, lo descarta o lo hace escapar, no se añade esa
      destrucción automática.
    - Si el parámetro o el retorno ya llevaban `own(...)` con otro liberador, manda el
      marcador explícito y se emite un warning (silenciable con `_` en `x`).
  - Ver el punto 3.8 para el recorrido con ejemplos.
- **`static var` / `static arr`**: declaración de duración estática **dentro de una función**
  (a nivel top-level es error: `static variables can only be declared inside a function`).
  - `static var x : T [= expr];` y `static arr a : T[N] [= expr];` reservan **una sola**
    instancia (`static var` con tipo array es error: `a 'static' view is not supported; use
    'static arr'`; las vistas son locales) para toda la ejecución, aunque la declaración esté en
    un bloque o en el cuerpo de un `case`; el nombre sigue las reglas de scope normales
    (shadowing incluido).
  - El inicializador, si existe, debe ser una **expresión constante**: literal, `-literal`,
    `~literal`, literal string, `NULL`, `$global`, o un inicializador de array o struct
    recursivamente hecho de esos, designado y parcial incluido (`static var q : P = {.y = 2};` y
    `static var r : P = {};` valen;
  - `a 'static' initializer must be a constant expression` si no).
  - La excepción son `new` y los constructores de clase `Clase(args)` (el punto 3.6/el punto
    3.7): se ejecutan una vez en el arranque, no pueden referenciar variables locales (`a
    'static' initializer with 'new' cannot reference locals`) y el `static` con dimensiones
    dinámicas funciona como un global.
  - La inicialización ocurre una sola vez, **antes de los inicializadores dinámicos de
    globales** (así un global init que llame a una función que lea un `static` ve el valor ya
    inicializado), y el almacenamiento es estático; sin inicializador empieza a cero.
  - Ejemplo: `static var calls : i64 = 0; calls += 1;`.
- `return expr? ;` — en una función `void`: `return;` (devolver un valor es error: `function
  returning void cannot return a value`).
  - En una función `T`: `return expr;` con tipo `T`, un array/slice compatible con `T` o algo
    que ensanche a `T` en silencio; si no, error (`cannot return X from a function returning Y;
    use an explicit cast with 'as'`); sin valor, error (`missing return value of type T`).
  - En una función de varios retornos, `return a, b;` devuelve exactamente tantos valores como
    tipos declarados (el punto 8).
- **`a, b = f();`** — multi-asignación.
  - El lado derecho debe ser una llamada a una función con varios retornos (`the right side of a
    multi-assignment must be a call to a function that returns several values`) y el número de
    destinos no puede superar el de valores (`this function returns N values, but M are
    assigned`); con menos destinos se descartan los sobrantes (`a = f();` se queda con el
    primero).
  - Cada destino es un lvalue cualquiera — `a`, `p.x`, `v[0]`, `@p`, un global — y se valida
    como el lado izquierdo de `=` (un destino de tipo array es error).
  - La sentencia se reconoce por la coma: el primer destino se analiza como expresión y, si lo
    que sigue es una `,`, el resto de destinos se analizan con precedencia 2 para que el `=` no
    se consuma dentro del segundo.
- **`var a : i64, b : u32 = f();`** — la forma declarativa de la multi-asignación: se reconocen
  dos o más declaraciones cuando **ninguna salvo la última** lleva inicializador y la última sí
  lo lleva; los destinos quedan declarados y asignados desde el principio.
  - Consecuencia: `var a : i64, b : i64 = 3;` (varios destinos con un inicializador que no es
    una llamada multi) pasa a ser error, mientras `var a : i64 = 1, b : i64 = 2;` y `var a :
    i64, b : i64;` siguen siendo declaraciones normales en cadena.
  - `static var a, b = f();` es error (`a 'static' declaration cannot initialize several
    variables`).
- Una llamada multi-retorno usada en cualquier otro contexto vale **su primer valor**: `a =
  f();`, `var a : i64 = f();`, `f(g())`, `x + g()`, `if (g() > 6)`, `return g();`. Como
  sentencia descarta todos los valores.

---

## 7. Scopes y variables

> **Idea clave:** cada bloque `{}` abre un scope; una local no puede usarse antes de su
> declaración y no se puede redeclarar en el mismo scope.

```r2
pub fn main () : i64 {
    var x : i64 = 1;
    var y : i64 = 0;
    {
        var x : i64 = 2;
        y += x;            // usa la x interior: y = 2
    }
    return x + y;          // 1 + 2 = 3
}
```

Redeclarar en el mismo scope es error; el ejemplo sería inválido sin las llaves interiores.
Un ejemplo inválido típico es leer una local antes de asignarla: compila, pero emite
`'n' is used without being assigned` (véase más abajo).

- Cada bloque `{}` abre un scope. Los cuerpos de `if`/`while`/`do`-`while`/`for` sin bloque
  abren un scope propio.
- Redeclarar un nombre **en el mismo scope** es error. Shadowing de scopes exteriores está permitido.
- Una `static` sigue las reglas de scope del nombre (shadowing incluido) pero su
  **almacenamiento es único por declaración** y se inicializa una sola vez, antes de los
  inicializadores dinámicos de globales (ver el punto 6).
- Una local no puede referenciarse antes de su declaración (el init se chequea antes de declarar la variable).
- **Local sin init**: permitida. Si se lee sin haberse asignado, se emite un **warning** (no
  error). Su valor en runtime es **indefinido** (lo que haya en memoria).
- **Local `const`**: un tipo const exige inicializador (el punto 3.5) y el lvalue es de solo
  lectura: `var x : const i64;` es error y `x = ...`, `x += ...` y `x++` se rechazan (`cannot
  modify const variable 'x'`). Un `static var y : const i64 = ...` sigue las mismas reglas.
- El análisis de "asignada" es conservador y sensible al flujo: una variable cuenta como
  asignada si tiene init, si es parámetro, si se le asignó antes en el mismo flujo
  incondicional, o si **todas** las ramas de un `if`/`elif`/`else` la asignan (un `if` sin
  `else` no cuenta; lo asignado dentro de un `while`/`do`-`while`/`for` tampoco escapa del
  cuerpo).
  - En otro caso la lectura emite el warning (`'x' is used without being assigned`).
  - El cuerpo de un `if` con condición siempre-true se trata como incondicional.
- **Local no leída**: una local que nunca se lee emite un **warning** (`unused variable 'x'`) al
  cerrar su scope, salvo que su nombre empiece por `_`.
  - Escribirla no cuenta como leerla: `var x : i64 = 1; x = 2;` también advierte.
  - Leerla en cualquier expresión (incluidas una condición, un `return`, `$x`, `@p`, el destino
    de una asignación compuesta o un `++`/`--`) cuenta.
  - La advertencia se reporta en el nombre declarado.
- **Valor asignado no usado**: si a una local o parámetro se le asigna un valor que una
  escritura posterior del mismo flujo sobrescribe sin que se haya leído antes, se emite un
  **warning** (`value assigned to 'x' is not used`) en el punto del init o de la asignación:
  `var x : i32 = 7; x = 6; return x;` advierte sobre el `7`.
  - Una lectura de la variable anula el seguimiento pendiente; entrar en una región condicional
    (cuerpo de un `if` con condición no constante, `elif`/`else`, cuerpo de
    `while`/`do`-`while`/`for`, RHS de `&&`/`||`) o volver de una bifurcación lo descarta, de
    modo que el análisis solo puede omitir avisos, nunca inventarlos.
  - No se aplica a globales ni a variables cuya dirección se toma (`$x`).
  - Si la variable nunca se lee, se emite solo el warning de local no leída.
- **`NULL` conocido**: análisis conservador y sensible al flujo, análogo al de "asignada": un
  puntero es conocido `NULL` si su init o su última asignación incondicional fue `NULL` y todos
  los caminos vivos llegan con `NULL` (un `if`/`elif`/`else` lo conserva solo si **todas** las
  ramas asignan `NULL`; un `if` sin `else`, un `while`/`do`-`while`/`for` o el RHS de `&&`/`||`
  no lo conservan).
  - Cualquier otra escritura (incluida una copia `p = q`) lo pierde.
  - Solo alimenta el warning de desreferencia nula (el punto 3); nunca es un error.

---

## 8. Funciones

> **Idea clave:** las funciones se declaran solo a nivel superior y sus
> cuerpos pueden llamarse entre sí sin importar el orden. Los subpuntos
> separan la interoperabilidad con C (el punto 8.1), los punteros a
> función (el punto 8.2), la sobrecarga (el punto 8.3), los headers de C
> (el punto 8.4) y las plantillas (el punto 8.5).

```r2
fn doble (x : i64) : i64 { return x * 2; }

pub fn main () : i64 {
    return doble(21);   // 42
}
```

Un ejemplo inválido típico es declarar una función dentro de otra: solo se permiten en
top-level.

- Solo top-level. Declarar una función dentro de otra es error. El nombre de una función es también un **valor** de tipo `ptr fn(...)` (el punto 8.2).
- `fn nombre(params)? (: ret_type)? block` — sin `: tipo` el retorno es `void`.
- **Varios retornos**: `fn nombre(params) : T1, T2, ... block`.
  - El primer tipo es el del nodo de retorno y los demás se encadenan como tipos adicionales.
  - Cada uno se comprueba igual que un retorno único (no valen `void` en la lista: `void cannot
    be used as one of several return types`; un array concreto `T[N]` sí, y devuelve solo el
    puntero).
  - `return a, b;` debe dar **exactamente** tantos valores como tipos declarados: `this function
    returns N values, but M were returned` (en singular si `N == 1`), y cada pareja se convierte
    con las reglas de retorno.
  - En una función de un solo valor, `return a, b;` es ese mismo error.
- **Retorno de slices y arrays**: `: T[]` / `: T[R][C][]` devuelve un **descriptor** igual que
  el de un parámetro slice, construido desde el valor devuelto y comprobando las dimensiones
  definidas como en un argumento (mismo rango, mismo elemento hoja y el mismo tamaño en cada
  dimensión concreta);
  - `: T[N]` / `: T[R][C]` devuelve **solo el puntero** al primer elemento (como un parámetro
    `T[N]`), nunca una copia del array.
  - Devolver almacenamiento local avisa: `returning a slice of the local 'x'; it dangles when
    the function returns` (o `returning a pointer to the local 'x'` si el tipo de retorno no es
    un slice).
  - Se detectan el array local, sus sub-vistas (`m[0]`), el campo array de un struct local,
    `$local` y los slices locales que provienen de un array local (`var s : i64[] = local_arr;
    return s;`, propagando por más copias); el análisis es conservador (mira las ramas y solo
    avisa si el taint sobrevive en todas) y no cruza llamadas, globales, punteros ni campos
    slice.
- Parámetros: `ID : type [= expr]`, por valor. Siempre se consideran asignados. Un parámetro que
  nunca se lee emite un **warning** (`unused parameter 'a'`), con la misma regla que las locales
  (el punto 7), salvo que empiece por `_`.
- **Referencias (`&T`)**: solo como tipo de un parámetro (`fn inc(x : &i64)`);
  - `&` en cualquier otra posición es `references are only allowed as function parameter types`
    (también en locales y dentro de otro tipo, `ptr &i64`).
  - El llamador pasa un **lvalue** directamente (`f(v)`, `f(s.f)`, `f(a[i])`, `f(@p)`), nunca un
    `ptr T` ni un literal (`argument for reference parameter 'x' must be a variable`), y el tipo
    del referente debe coincidir exactamente (`argument type ... does not match reference
    parameter ...`).
  - Dentro el parámetro se usa como una variable normal: leer o escribir desreferencia
    automáticamente (`x += 1`, `x = 5`, `p.x`), `$x` da la dirección del referente (`ptr T`) y
    `@x` es error.
  - `sizeof`/`alignof` describen `T`.
  - No hay *rebinding*: `x = ...` siempre escribe el referente.
  - Un parámetro `&` puede pasarse a otro parámetro `&` sin `$` (se reutiliza el puntero), y a
    un parámetro normal se le pasa el valor (auto-`@`).
  - El referente puede ser cualquier tipo salvo `void`, arrays y slices (`references to arrays
    and slices are not supported`), no admite valor por defecto (`a reference parameter cannot
    have a default value`) y en `extern` se traduce al puntero C `T *`.
- **Argumentos opcionales**: `fn foo (a : i64, b : i64 = 33) : void` declara `b` con valor por
  defecto; al llamar `foo(3)` el argumento se expande en el **llamador** a `foo(3, 33)`.
  - El default debe ser una **constante** evaluable en el llamador: literal, `-literal`, string,
    `NULL`, variante de enum, `$global`, `sizeof`/`alignof`/`offsetof`, o un agregado `{...} as
    T` de esos.
    - Una expresión aritmética de literales también vale porque se pliega en compilación.
  - Se adapta al tipo del parámetro como un argumento normal (`default argument type X does not
    match parameter type Y; ...`).
  - Los opcionales van **siempre al final** (`required parameter 'y' cannot follow an optional
    parameter`); puede haber tantos como se quiera.
  - No se permiten defaults de tipo array o slice (`an array or slice parameter cannot have a
    default value`).
  - Los defaults forman parte de la interfaz pública del módulo (el punto 9.2) y el importador
    hace la misma expansión en la llamada.
- **Parámetros variádicos**: `fn foo (fmt : ptr char, rest : ...i64) body` declara `rest` como
  variádico.
  - Debe ser el **último** parámetro (`the variadic parameter must be the last parameter`), el
    nombre es obligatorio (`a typed variadic parameter must be named ('name : ...Type')`) y el
    tipo también (`rest : ...T`).
  - Dentro de la función `rest` es un **slice** `T[]`: valen `rest.len`, `rest[i]`, `for (var i
    : rest)`, `sizeof` y pasarlo a cualquier parámetro `T[]`.
  - La llamada acepta **cero o más** argumentos de ese tipo: cada extra se comprueba y convierte
    a `T` como un argumento normal (`variadic argument type X does not match the element type Y;
    use an explicit cast with 'as'`), se empaqueta en un array temporal del llamador y se pasa
    como descriptor (puntero + longitud); sin extras se pasa `NULL` y longitud 0.
  - `T` puede ser cualquier tipo con tamaño —enteros, enums, punteros, structs o arrays
    concretos como `...i64[2]`—, pero no un slice ni un tipo mixto (`a variadic parameter cannot
    have a slice element type`) ni una referencia (`...&T` → `a variadic parameter cannot be a
    reference`).
  - Los parámetros fijos anteriores se comprueban como siempre y los extras van
    **posicionalmente**: una llamada variádica no admite argumentos con nombre (`a variadic call
    cannot use named arguments`).
  - Una función variádica **no admite defaults** en ningún parámetro (`a variadic function
    cannot have default arguments`). **Spread** `f(s...)`: un slice del tipo **exacto** del
    variádico se pasa directamente (se reutilizan su puntero y su longitud, sin empaquetar ni
    copiar), escribiendo `...` tras la expresión.
  - Un **array** del mismo rango y elemento que el slice del variádico también se expande
    (`add(x...)` con `x : i32[5]`), con la misma ruta que su decay: se pasa la dirección del
    array y una longitud **constante** (la dimensión).
  - El spread debe ser el **último** argumento (`a spread argument must be the last argument`).
  - No puede ir con nombre (`a spread argument cannot be named`), ni combinarse con otros extras
    del variádico (`a spread argument cannot be combined with other variadic arguments`), ni
    ocupar un parámetro fijo (`a spread argument cannot be passed to a fixed parameter`).
  - Solo existe en una llamada variádica tipada (`spread arguments ('...') are only allowed in a
    typed variadic call`) y su tipo debe coincidir con el slice del variádico (`spread argument
    type X does not match the variadic type Y`).
  - Así `sum(v...)`, `sum(make()...)` y `add(x...)` reenvían/expanden sin bucle.
  - **`rest : ...any`** declara un variádico de elemento `any` (el punto 3.4).
    - Acepta en una sola llamada valores de tipos **distintos** (`total(1, n, "hi", NULL)`).
    - Dentro `rest` es un `any[]` normal (`.len`, `rest[i]`, index-`for`) y cada elemento se
      desembala con `rest[i] as T`.
    - El spread también vale (`total(v...)` con `v : any[]`).
  - Esta forma tipada es exclusiva de las `fn` normales: `extern` y `export` la rechazan (`typed
    variadic parameters ('name : ...T') are only allowed in non-extern functions`, `export
    functions cannot be variadic`); el `...` **sin tipo** de `extern` es otra cosa (el punto
    8.1).

#### Ejemplo: referencias, `&T`, defaults y argumentos con nombre

```r2
fn inc (x : &i64) : void { x += 1; }

fn saluda (quien : i64, puntos : i64 = 2) : i64 { return quien * puntos; }

pub fn main () : i64 {
    var n : i64 = 1;
    inc(n);                      // n pasa como lvalue: ahora vale 2
    var r : i64 = saluda(3);     // usa el default: 3 * 2 = 6
    var s : i64 = saluda(3, puntos = 4);   // argumento con nombre: 12
    return n + r + s;            // 20
}
```

- Un parámetro `&T` no recibe una copia: recibe el propio objeto, y el
  llamador escribe el lvalue directamente, sin `$`.
- El default se expande en el llamador: `saluda(3)` equivale a
  `saluda(3, 2)` con las reglas de arriba.

- Forward references y recursión permitidas: las funciones se declaran todas antes de chequear los cuerpos.
- Las llamadas comprueban arity (contando los defaults) y, parámetro a parámetro, tipo `T` o
  ensanche silencioso a `T` (los literales adoptan el tipo del parámetro si caben); si no, error
  (`argument type X does not match parameter type Y; use an explicit cast with 'as'`).
  - Los argumentos pueden ser **posicionales** o **con nombre**: `foo(3, b = 10)` elige `b` por
    nombre y los nombrados pueden ir en cualquier orden (`foo(3, c = 4, b = 2)`, `foo(3, c = 3)`
    omitiendo el del centro).
  - Un argumento con nombre no puede repetirse (`argument for parameter 'b' is given more than
    once`), debe existir (`unknown parameter 'b' in call to 'foo'`) y no puede haber argumentos
    posicionales después de uno con nombre (`positional argument cannot follow a named
    argument`).
  - Los **opcionales** que se pasen deben ir **todos con nombre o todos posicionales** (`foo(3,
    10, c = 20)` es error: `optional argument for parameter 'b' must be named; name all optional
    arguments or pass them all positionally`); los requeridos pueden seguir posicionales aunque
    haya nombrados, y también se pueden nombrar (`foo(a = 3, b = 10)`).
- **Return obligatorio en todos los caminos** para funciones no-`void` (chequeo conservador):
  - Un `return` garantiza.
  - Un bloque garantiza si alguno de sus statements garantiza.
  - Un `if` garantiza solo si tiene `else` final y todas las ramas (then/elif/else) garantizan.
  - `while`/`do`-`while`/`for` garantizan si **ningún `break` sale de ese bucle** y, además, se
    cumple una de estas condiciones:
    - su condición es constante verdadera (`while (1)`, `do ... while (1)`, `for (;;)`), o
    - su `else` garantiza.
  - En un `do`-`while` también garantiza si el **cuerpo** garantiza, porque se ejecuta al menos
    una vez.
  - Sin `break`, un bucle con condición no constante solo puede salir por el `else`.
  - Si un `break` sale del bucle, nunca garantiza retorno.

### 8.1 `extern` (interoperabilidad con C)

- `extern fn nombre(params)? (: ret_type)? ;` declara una función definida fuera del programa
  (típicamente libc), y `extern var nombre : type ;` una variable global definida fuera. Ambas
  son solo top-level. Una `extern fn` puede declararse **variádica** terminando la lista con `,
  ...` (`extern fn printf (fmt : ptr i8, ...) : i32;`).
- Nunca llevan cuerpo ni inicializador: `extern var x : i64 = 1;` es error (`extern variables cannot have an initializer`).
- Se comprueban arity y tipos en cada llamada igual que con una función propia (salvo los
  argumentos extra de una variádica, ver abajo), pero no se exige cuerpo. Una `extern var`
  cuenta como siempre asignada (no dispara el warning de lectura sin asignar).
- **Variádicas sin tipo**: `...` solo puede ser el **último** elemento de la lista, tras una
  coma (`extern fn printf (fmt : ptr i8, ...) : i32;`) o como único parámetro (`extern fn trace
  (...) : void;`) y no lleva tipo ni nombre.
  - Solo vale en `extern`: en una `fn` (y en `export fn`) es error (`variadic parameters ('...')
    are only allowed in extern functions`).
  - Es distinta de la variádica **tipada** `rest : ...T` de las funciones normales (el punto 8);
    una `extern` no puede declararla (`typed variadic parameters ('name : ...T') are only
    allowed in non-extern functions`).
  - En una llamada a una variádica los parámetros declarados se siguen comprobando como siempre
    (tipo, `&T`, defaults y la obligación de pasar los requeridos), pero los argumentos **extra
    no se comprueban**: se acepta cualquier número, de cualquier tipo, y se pasan en orden tras
    los declarados (cada uno ocupa 8 bytes).
  - No se admiten argumentos con nombre en una llamada variádica (`a variadic call cannot use
    named arguments`).
  - Los enteros menores de 64 bits se pasan extendidos (con signo o sin él según el tipo), así
    que `%d`/`%u`/`%c` de `printf` reciben el valor correcto.
- El nombre `extern` es el nombre C sin prefijo; la resolución queda para el enlazador
  (`gcc`). La dirección `$optind` también usa el nombre plano.
- No puede llamarse `main`: `'main' cannot be declared extern` (`extern fn`) y `'main' must be a
  function` (`extern var`). Los nombres con prefijo `__r2_` o `_r2_` siguen reservados.
- `extern` usa la convención de llamada de C: los punteros/`ptr void` se pasan como punteros
  C y los enteros menores de 64 bits se pasan extendidos (con signo o sin él según el tipo),
  así que `%d`/`%u`/`%c` de `printf` reciben el valor correcto.

---

### 8.2 Punteros a función

- `ptr fn(a : i32, b : i32) : i32` es **un puntero** (el punto 3) a una firma de función;
  `fn(...)` sin `ptr` es un alias del mismo tipo.
- La firma lleva tipos, no nombres (los nombres de los parámetros son opcionales:
  `fn(i32, i32) : i32`).
- Los parámetros `&T` se guardan ya bajados a `ptr T` (a través del puntero se pasa `$x`, como
  en cualquier `ptr T`).
- `void` no vale como tipo de parámetro ni de retorno (error: `expected type`).
- Los varios retornos se escriben entre paréntesis **en el tipo**:
  `ptr fn(a : i32) : (i32, u32)`; el `void` de un único retorno se puede omitir, así que
  `fn(i32)` y `fn(i32) : void` son el mismo tipo.
- El `...` final marca un variádico estilo C (`ptr fn(fmt : ptr i8, ...) : i32`).
- Dos firmas son el mismo tipo si coinciden sus parámetros, sus retornos y el `...`; dos
  escrituras equivalentes son intercambiables sin cast.
- El `const` **externo** de un parámetro o del retorno se ignora al construir la firma (el punto
  3.5): `fn f(x : const i32) : const i32` encaja con `ptr fn(i32) : i32`; el const **anidado**
  (`ptr const i32`) sí forma parte del tipo.
- Un parámetro puede ser a su vez un puntero a función (`ptr fn(cmp : ptr fn(a : i64, b : i64)
  : i32) : void`).

**Valores de tipo función**

- Son **valores** las funciones de firma fija —`fn`, `extern fn` y `export fn`—: el nombre de la
  función, usado como expresión, tiene tipo `ptr fn(...)` y vale en init, asignación, argumento,
  `return`, elemento de array, campo de struct y global.
- No son valores las que tienen **valores por defecto** ni las **variádicas tipadas** de R2
  (`'f' cannot be used as a value; it has optional or variadic parameters`); un `extern fn`
  variádico de C **sí** encaja con un tipo `ptr fn(..., ...)` y se llama con argumentos extra.
- `$f` sigue siendo error (`'f' is a function; use it directly as a pointer value`): el nombre
  suelto ya es el puntero.
- La firma se comprueba al usar el valor: init (`can't initialize 'p' (...) with a value of type
  ...; use an explicit cast with 'as'`), asignación (`cannot assign ... to a variable of type
  ...`), argumento (`argument type ... does not match parameter type ...`), `return` (`cannot
  return ... from a function returning ...`) y campo de un literal.
- Dos firmas **distintas** solo se convierten con un cast explícito entre punteros
  (`q as ptr fn(a : i32) : i32`), que es un cast de puntero normal y **no** comprueba la firma:
  úsalo a sabiendas.

**Llamadas indirectas**

Una llamada indirecta es cualquier expresión postfija seguida de `(`: `callback(4, 5)`,
`s.cb()`, `table[i](x)`, `(c ? f : g)(x)`, `pick(1)(3, 4)`. Un nombre que resuelve a una `var` o
a un parámetro de tipo `ptr fn` se llama igual que una función (véase el ejemplo al final de
este punto). Las llamadas indirectas:

- son **posicionales** y de **aridad exacta** (`wrong number of arguments in indirect call: got
  N, expected M`): no admiten argumentos con nombre (`an indirect call cannot use named
  arguments`), ni defaults, ni spread (`a spread argument ('...') is not supported in an
  indirect call`);
- comprueban cada argumento contra la firma como una llamada normal (mismo tipo, literal
  flexible, ensanche silencioso, `ptr fn`↔`ptr void`, arrays/slices/structs y `&T` → `ptr T`);
- en un tipo variádico de C aceptan argumentos **extra sin comprobar**, pasados en orden tras los declarados (como `printf`);
- con varios retornos valen como llamada multi (`a, b = cb();`, `var a, b = cb();`) y en un contexto de un solo valor dan el primero;
- No se optimizan como llamadas en posición de cola.

**Operaciones permitidas**

- `==`/`!=` entre el mismo tipo `ptr fn` o contra `NULL` (resultado `i64`).
- Las cuatro formas de valor de verdad: `!p`, `p && q`, `p || q`, `if (p)`.
- Todo lo demás tiene diagnóstico propio: `<`/`>`/`<=`/`>=` (`comparison of function pointers is
  not allowed; only '==' and '!=' are supported`), `+`/`-` y `+=`/`-=` (`pointer arithmetic on a
  function pointer is not allowed`), `@p` (`cannot dereference a function pointer; call it
  directly`) y `p[i]` (`cannot index a function pointer; call it directly`).
- `ptr fn` ↔ `ptr void` es implícito en las dos direcciones como cualquier puntero (para pasar un
  callback por una API C de `void *`), `$p` da `ptr ptr fn`, y `sizeof`/`alignof` de un `ptr fn`
  son 8 (una firma suelta no se puede medir: es `ptr fn` o nada).

**Dónde se declaran**

Se pueden declarar en locales, parámetros, retornos, `static`, globales, campos de struct/unión
y elementos de array. Un array de punteros a función se escribe con paréntesis:
`(ptr fn(a : i32) : i32)[4]`.

```r2
type Op = ptr fn(a : i32, b : i32) : i32;

fn suma (a : i32, b : i32) : i32 { return a + b; }
fn resta (a : i32, b : i32) : i32 { return a - b; }

fn pick (flag : i32) : Op { return flag ? suma : resta; }

struct Handlers { op : Op; count : i32; }

var global_cb : Op = suma;              // global con inicializador constante

pub fn main () : i64
{
    var callback : fn(a : i32, b : i32) : i32 = suma;   // `fn` == `ptr fn`
    arr table : Op[2] = {suma, resta};
    var h : Handlers = {.op = resta, .count = 1};
    var raw : ptr void = table[1];
    var back : Op = raw;                // ptr void -> ptr fn, implícito
    var a : i32 = callback(4, 5);       // 9
    var b : i32 = table[0](1, 2);       // 3
    var c : i32 = h.op(9, 4);           // 5
    var d : i32 = pick(1)(7, 8);        // 15
    var e : i32 = global_cb(2, 2);      // 4
    if (back == resta) a += 1;
    if (back != NULL) a += 1;
    return a as i64 + b as i64 + c as i64 + d as i64 + e as i64;
}
```

- Un `static var cb : Op = suma;` guarda el puntero en almacenamiento estático y lo inicializa
  una sola vez, antes de los inits dinámicos de globales, igual que cualquier otro `static`.
- Un inicializador global de tipo `ptr fn` sigue la regla de las globales puntero (el punto 9):
  es una **constante de enlace** si es `NULL`, `$g` o el **nombre de una función**, y se liga
  estáticamente; un campo `ptr fn` de un struct global no se liga y se inicializa en runtime.

### 8.3 Sobrecarga de funciones y métodos

- Varias declaraciones pueden compartir nombre si sus **firmas de parámetros** difieren: tipos,
  aridad, `&T` frente a `T`, variádica tipada frente a slice y `...` cuentan; el tipo de retorno
  **no** participa, así que dos declaraciones con los mismos parámetros son redeclaración (`'f'
  already declared in this scope`) aunque cambien el retorno. Las sobrecargas pueden mezclar
  `pub`/`priv`. Las plantillas son candidatos adicionales con sus propias reglas de
  redeclaración, inferencia y precedencia (el punto 8.5).
- Se aplica a funciones top-level, a métodos de clase (con `self` y asociados), a los `op` (el
  punto 3.7) y a las `init`. `extern`/`export` usan el nombre C plano y no se sobrecargan;
  `main` y `destroy` tampoco.
- **Resolución**: en una llamada con más de un candidato se comprueban los argumentos una sola
  vez y se puntúa cada candidato argumento a argumento.
  - Coste `0`: coincidencia exacta; literal entero sin tipo que coincide con su tipo por
    defecto (`i64`/`u64`/`i8`); literal float con parámetro `f64`.
  - Coste `1`: literal sin tipo que cabe en el parámetro (un literal float puntúa `0` si el
    parámetro es `f64` y `1` si es `f32`).
  - Coste `2`: literal entero que adopta un parámetro float, por detrás de un parámetro entero;
    y conversión implícita (ensanche, `f32`→`f64`, `NULL`/string a puntero, decay de array,
    array→slice, empaquetado en `any`, ...).
  - Un `&T` exige un lvalue y que `$arg` encaje con `T` (admitiendo añadir `const`) y puntúa `0`.
  - Un candidato solo es viable si todos los argumentos encajan y todo parámetro no pasado tiene
    default.
- **Desempate**:
  - Gana la menor suma de costes.
  - Si empatan, menos argumentos por defecto usados; después no-variádica antes que variádica.
  - En métodos, `p.m(...)` prefiere el candidato con `self` y `C::m(...)`/`m(...)` el asociado.
  - Si aún empatan: `ambiguous call to overloaded 'f'`. Si ninguno encaja:
    `no overload of 'f' matches the arguments`.
- **Diagnóstico sin candidata viable**:
  - Con varias candidatas (concretas o plantillas) y ninguna viable, detrás de
    `no overload of 'f' matches the arguments` (o del error de operador/inicializador) se
    emite una línea `note:` por cada candidata distinta, en su declaración, con el motivo del
    rechazo (`candidate '<firma>' rejected: <motivo>`).
  - Motivo de aridad: `note: candidate 'f(i64) : i64' rejected: wrong number of arguments (got 1, expected 2)`;
    con defaults o variádicas se usa `too few arguments (got N, expected at least M)` o
    `too many arguments (got N, expected at most M)`.
  - Motivo de argumento: `note: candidate 'f(i64) : i64' rejected: argument 1 has type 'f64', expected 'i64'`;
    para un `&T` el esperado se escribe `&T`, y si el argumento no tiene tipo comprobable se
    usa `argument 1 does not match parameter type '<tipo>'`.
  - Argumento con nombre desconocido o repetido: `unknown named argument 'x'` y
    `argument for parameter 'x' is given more than once`. Spread inválido:
    `spread argument does not match parameter type '<tipo>'` o
    `spread argument is not valid for this candidate`.
  - En plantillas también aparecen `cannot infer template argument 'T'`,
    `wrong number of template arguments (got N, expected M)`,
    `type 'S' does not satisfy constraint '+'` (con varias restricciones del mismo tipo:
    `does not satisfy constraints 'class', 'init'`; tipos distintos se separan con `; `),
    `cannot instantiate template with these arguments` y `arguments do not match`.
  - Las candidatas de método, `op` e `init` usan la misma forma en su declaración:
    `candidate 'C::m(i64) : i64' rejected: ...`, `candidate 'C::op +(i32) : C' rejected: ...`
    y `candidate 'C::init(i64)' rejected: ...`; el error principal es el del punto 8.3 o
    `no overload of operator '+' matches the arguments` /
    `no overload of the initializer of class 'C' matches the arguments`.
  - Cada línea `note:` muestra su propio fichero, línea, columna y fragmento de código; no
    cuenta como error ni como aviso (el punto 1.2). Las declaraciones de plantillas importadas
    usan su fichero original (el punto 8.5).
  - Con una **única** candidata que falla no se usa `no overload ...` + nota: se conserva el
    error específico de conversión, de inferencia (`cannot infer template argument ...`) o de
    restricción (`type 'S' does not satisfy constraint ...`).
- Los argumentos con nombre y el spread (el punto 8) siguen sus reglas sobre el candidato
  elegido. Los argumentos se comprueban y evalúan una sola vez; un argumento que es a su vez un
  nombre sobrecargado se resuelve con el tipo del parámetro del candidato.
- **Valor `ptr fn`**: usar un nombre sobrecargado como valor exige un tipo esperado `ptr
  fn(sig)` estático: declaración con tipo explícito (local, global o `static`), asignación,
  argumento, `return`, campo o elemento de literal, default de parámetro, o el cast `f as ptr
  fn(...)`.
  - Se elige la única sobrecarga cuyo tipo de puntero a función coincide exactamente con ese
    tipo.
  - Sin contexto (`var x = f;`, un ternario sin tipo) es error (`overloaded function 'f' cannot
    be used here without an explicit function-pointer type`); una sobrecarga con defaults o
    variádica tipada no tiene un tipo de puntero a función y no puede usarse así.
  - La visibilidad `priv` de un método se comprueba después de elegir candidato.
- **Módulos**: la interfaz pública de un módulo expone un prototipo por sobrecarga `pub`;
  `M::f(...)` y `from M import f` consideran todas las sobrecargas del módulo, con sus defaults
  y variádicos.
- **Warnings**: cada sobrecarga no usada avisa por separado (`unused function 'f'`).

#### Ejemplo de sobrecarga

```r2
fn suma (a : i64, b : i64) : i64 { return a + b; }
fn suma (a : f64, b : f64) : f64 { return a + b; }

pub fn main () : i64 {
    return suma(2, 3) + (suma(1.5, 2.5) as i64);   // 5 + 4 = 9
}
```

Un ejemplo inválido típico es declarar dos sobrecargas con los mismos parámetros y distinto
retorno: es error (`'f' already declared in this scope`) porque el retorno no participa en la
firma.

### 8.4 Importar headers C

> **Idea clave:** `import C "header.h";` declara lo visible del header bajo un namespace C,
> siempre con acceso cualificado (`ns::nombre`).

```r2
import C "dma.h";

pub fn probe (d : ptr dma::DMA) : u8 { return d.active; }
```

- `import C "header.h";` declara las funciones (`extern fn`), variables (`extern var`),
  structs/unions, enums y typedefs del header bajo un **namespace C**.
  - El namespace es el stem del basename (`dma/dma.h` → `dma::`, `r2boy_ffi.h` → `r2boy_ffi::`).
  - Si no es un identificador R2 válido (espacios, `-`, empieza por dígito, keyword...) o ya
    está en uso, hace falta `as`: `import C "mi-lib.h" as lib;` → `lib::`.
  - Solo vale en top-level; la etiqueta de lenguaje es un identificador (hoy solo `C`).
- El acceso es **solo cualificado**: `dma::DMA`, `dma::printf(...)`, `dma::Color.VARIANTE`. No
  hay nombres C sin namespace y `from dma import ...` no existe. Todo lo visible en la unidad
  de traducción del header (incluidos sus includes transitivos) cuelga del namespace de la
  directiva.
- La búsqueda del header sigue la de C: se busca en el directorio del fuente y en las rutas de
  inclusión configuradas al compilar; si no aparece, se resuelve como include del sistema
  (`#include <...>`). Las macros también se pueden definir al compilar. Los avisos del lector
  C se pueden silenciar; los errores siguen apareciendo (véase `--help`).
- Se importa **todo lo visible** en la unidad de traducción (incluidos los headers que este
  incluya), deduplicado.
  - Subconjunto soportado: escalares y `_Bool`, incluidos `float`/`double` (que se mapean a
    `f32`/`f64`, también en campos de struct), punteros, `const`, arrays, structs y uniones POD
    (también anónimos promovidos), enums con su tipo subyacente, typedefs, prototipos variádicos
    (`...`) y punteros a función.
  - En una llamada variádica de C, un argumento `f32` se promociona a `f64` (la promoción por
    defecto de C).
- Dentro de un namespace, los nombres C mantienen su spelling; si un tipo choca con una función
  o variable del mismo namespace (p. ej. `struct foo` e `int foo(void)`), la función conserva el
  nombre y el tipo se renombra (`foo` → `foo_t`; si está ocupado, `_C_foo`) con un aviso. Entre
  namespaces distintos no hay colisión.
- **Propagación**: los tipos y símbolos C forman parte de la interfaz pública del módulo.
  - Un módulo que importa otro que usa `import C` obtiene el mismo namespace sin necesitar la
    cabecera; la propagación es transitiva.
  - Namespaces idénticos de varios módulos se fusionan; si difieren (misma cabecera con otras
    definiciones, u otra ruta) es error.
  - Cada declaración C tiene un tipo canónico compartido por todos los namespaces: si
    `b.h` incluye `a.h`, `a::T` y `b::T` son el mismo tipo y los typedefs son transparentes;
    también coinciden entre módulos que ven la misma declaración con `as` distintos.
  - Al fusionar se valida la firma de layout/ABI (tamaño, alineación, offsets y tipos de
    campo); dos definiciones distintas de la misma declaración son error.
  - Un `import C` directo que coincide con un namespace ya recibido no se vuelve a procesar; si
    no coincide, error.
- La API pública puede usar tipos C: `pub`/`export` pueden exponer `ptr dma::DMA`, y todo
  importador recibe el namespace. La cabecera C/C++ generada incluye solo las cabeceras C
  usadas por la API (`#include "dma/dma.h"` o `<...>`) y escribe el nombre C original
  (`DMA *`, `struct foo *`, `enum Color`).
- **Limitaciones**: no se importan macros ni constantes `#define`; los structs por valor en
  `extern`, `static inline`, punteros a array y `_Atomic`/`__int128`/complejos se **omiten con
  un aviso**.
  - Un struct importado con campos `f32`/`f64` se puede usar; pasar ese struct **por valor** a
    C no sigue la convención de C para structs con floats (limitación general de los structs
    por valor en la frontera C).
  - Un struct con bitfields, flexible array member o un layout que R2 no reproduce se importa
    como **tipo opaco** del mismo tamaño y alineación (se puede usar por puntero y en firmas,
    pero no acceder a sus campos).

### 8.5 Plantillas

> **Idea clave:** una plantilla es una función, método, `init` u operador parametrizado por
> tipos que se **monomorfiza**: por cada tupla de tipos concretos se genera una versión propia,
> sujeta a las restricciones declaradas.

```r2
fn suma<T: +>(a : T, b : T) : T { return a + b; }

pub fn main () : i64 {
    var x : i32 = suma<i32>(2, 3);   // 5
    var y : f64 = suma(1.5, 2.5);    // 4.0
    return x as i64 + y as i64;      // 9
}
```

Un ejemplo inválido típico (error) es instanciar una plantilla con un tipo que no cumple su
restricción:

```r2
struct S { a : i64; }
fn dobla<T: +>(x : T) : T { return x + x; }

pub fn main () : i64 {
    var s : S = { .a = 1 };
    return dobla(s).a;   // error: type 'S' does not satisfy constraint '+' of template 'dobla'
}
```

#### Declaración y alcance

- La declaración lleva los parámetros de tipo entre `<` y `>` tras el nombre:
  `fn nombre<T; U: ...>(...)`. Los parámetros se separan con `;` y las restricciones de un
  parámetro con `,` tras `:`; sin `:` el parámetro no tiene restricciones y no se escribe `;`
  final (`<T>` y `<T; U: +, *>`).
- Los parámetros son **solo tipos**, no valores: cada nombre de parámetro es un tipo
  genérico que puede usarse en cualquier posición donde se espere un tipo (firma, locales,
  casts, `ptr T`, `T[]`, `T[N]`, `const T`, `fn(T)`, `sizeof`/`alignof(T)`, `offsetof(T,
  campo)`, `new T` y `T(...)`).
- Se admiten plantillas en funciones top-level con y sin `pub`, en métodos de clase (con o
  sin `self`), en `init` y en `op` (el punto 3.7). **No** hay clases plantilla.
- Restricciones de declaración:
  - No pueden ser variádicas: `templates cannot have variadic parameters`.
  - No puede haber dos parámetros con el mismo nombre: `duplicate template parameter 'T'`.
  - `main` no puede ser plantilla: `'main' cannot be a template`.
  - `export fn` no puede ser plantilla: `export functions cannot be templates`.
  - Un método de una clase `export` no puede ser plantilla:
    `exported class methods cannot be templates`.
  - Un `destroy` no puede ser plantilla: `a destructor cannot be a template`.
  - Un método `virtual` no puede ser plantilla: `a virtual method cannot be a template`.
- Una plantilla **sin instanciar** solo se analiza sintácticamente: su cuerpo no se comprueba
  y, si es privada y no se usa, avisa `unused function 'nombre'` como cualquier función. Los
  errores del cuerpo aparecen al instanciar, en la línea del cuerpo original; cada aviso del
  cuerpo se emite una sola vez por ubicación de origen y mensaje, con la traza de la primera
  instancia que lo pidió, y no se repite en las demás instancias.
- Las referencias privadas del módulo de una plantilla (funciones, variables, tipos,
  métodos) se resuelven en el contexto del módulo que la declara, aunque la instanciación
  ocurra en otro módulo (el punto 9.2).

#### Restricciones

| Restricción | Significado |
|---|---|
| operadores binarios y comparaciones (`+`, `-`, `*`, `/`, `%`, `&`, `\|`, `^`, `<<`, `>>`, `==`, `!=`, `<`, `<=`, `>`, `>=`) | `T` soporta el operador con operandos de tipo `T` |
| unarios (`!`, `~`, `-`) | `T` soporta el operador unario; `-` vale también por el binario |
| `=` y compuestos (`+=`, `-=`, `*=`, `/=`, `%=`, `&=`, `\|=`, `^=`, `<<=`, `>>=`) | `T` soporta la asignación o el compuesto correspondiente |
| `++`, `--` | `T` soporta incremento o decremento |
| `[]` | `T` es indexable (puntero, array, slice o clase con `op []`) |
| `class` | `T` es un tipo de clase |
| `init` | `T` es una clase con inicializador propio o heredado |

- Varias restricciones se escriben separadas por comas: `<T: +, *>`; cada restricción
  incumplida produce su propio error en la llamada.
- En tipos nativos rigen las reglas normales de operadores del punto 4. En clases vale
  cualquier sobrecarga visible aplicable a operandos de tipo `T`; `priv` solo cuenta si la
  instanciación está dentro de la clase dueña. `==` y `!=` de una clase con `op` definido
  siguen las reglas del punto 3.7; sin `op`, la comparación campo a campo cuenta como
  soporte.
- Las restricciones **no** eximen de comprobar el cuerpo: si una operación no cubierta por la
  restricción no es válida para el tipo concreto, el error sale en la línea del cuerpo
  instanciado con el diagnóstico normal de esa operación.
- Mensaje de restricción incumplida en el call site:
  `type 'S' does not satisfy constraint '+' of template 'dobla'`; `class` e `init` aparecen
  con esos mismos nombres (`type 'i64' does not satisfy constraint 'class' of template
  'make'`).

#### Inferencia y argumentos de tipo explícitos

- En una llamada sin `<...>`, los argumentos de tipo se **infieren solo de los argumentos de
  valor**; no se infieren del tipo esperado del resultado, del tipo de retorno ni del tipo
  esperado de un puntero a función.
- Los literales flexibles se resuelven por su tipo por defecto (`i64`, `u64`, `i8`, `f64`,
  `string`/`ptr i8`, y `nil` para `NULL`); `NULL` como argumento de una plantilla infiere
  `T = nil`. Se prueba primero la coincidencia exacta y después las conversiones implícitas
  admitidas (`f32` a `f64`, ensanchamientos, array a slice, etc.).
- La inferencia es estructural: `ptr T` deduce `T` del puntero o del decay de array/slice,
  `T[]`/`T[N]` del slice/array, `const T` del tipo sin `const`, `fn(T) : U` de un puntero a
  función de esa aridad, y un mismo `T` repetido debe unificar al mismo tipo.
- Si un parámetro de tipo no se puede deducir de los argumentos, el error es
  `cannot infer template argument 'T' for 'f'; use explicit type arguments`. Usar una
  plantilla como valor sin `<...>` ni tipo esperado da `template 'f' requires explicit type
  arguments`.
- Los argumentos explícitos se escriben entre `<...>` tras el nombre:
  `f<T>(...)`, `obj.m<T>(...)`, `C::m<T>(...)`, `f<T>` como valor, `C<T>(...)`,
  `new C<T>(...)`, `reset x<T>(...)` y `super<T>(...)`.
- Todos los parámetros de tipo deben darse en orden (`f<T, U>`, nunca parciales); el número
  incorrecto da `wrong number of template arguments in call to 'f': got N, expected M` en
  llamadas o `wrong number of template arguments in 'f': got N, expected M` en valores.
- Como valor, `f<T>` solo se reconoce si `<` está **pegado** al nombre de la función; si no,
  `<` es comparación. En llamadas, tras `>` debe venir `(` para reconocer la lista de tipos;
  la misma regla de desambiguación se usa en `obj.m<T>(...)` y `C<T>(...)`.
- Los argumentos de tipo no pueden ser `void` ni `any`
  (`template type argument cannot be 'void'`, `template type argument cannot be 'any'`); más
  de 64 argumentos da `too many template type arguments`.
- `f<T>` sobre algo que no es plantilla da `'f' is not a template`; sobre un método,
  `'m' is not a template method`; sobre un `init`, `'C' is not a template`.
- La **clave de instancia** usa el tipo canónico: un alias `type A = i32` instancia lo mismo
  que `i32`, mientras que `const i32` es un tipo distinto válido.

#### Sobrecarga, instancias y módulos

- Una plantilla convive con funciones y métodos concretos del mismo nombre; una concreta
  viable gana en una llamada sin `<...>`, y `<...>` explícito fuerza la plantilla aunque
  exista una concreta. Dos plantillas con el mismo nombre coexisten si difieren en aridad de
  parámetros de tipo o en la firma de valor; si coinciden ambas son redeclaración
  (`'f' already declared in this scope`) aunque cambien las restricciones.
- La selección entre varios candidatos sigue las reglas de sobrecarga del punto 8.3; si no
  hay candidato viable se informa del fallo de restricción o de inferencia, o de
  `no overload of 'f' matches the arguments`, y si empate persiste,
  `ambiguous call to overloaded 'f'`. Con una sola candidata se conserva el error específico;
  con varias se emite `no overload of 'f' matches the arguments` y una nota por candidata con
  el motivo (el punto 8.3).
- **Traza de instanciación**: todo error emitido durante la comprobación de una instancia va
  seguido de una línea `note: in instantiation of 'f<i32>' requested here` por cada
  instanciación activa, de la más interna a la llamada original, cada una con la ubicación y
  el fragmento de la petición. Se muestran como máximo 16 niveles y, si hay más, se añade
  `note: ... (N more instantiations)`. Las instrucciones de la traza usan el fichero original
  de la plantilla (el punto 9.2) y son líneas `note:` (el punto 1.2), también para la traza
  que acompaña a un aviso.
- Cada tupla distinta de tipos concretos produce **una instancia** propia de la función,
  método, `init` u operador, con su propio código y sus propios `static` locales (un contador
  estático de `contador<i32>()` no se comparte con `contador<i64>()`). Una llamada recursiva
  con la misma tupla reutiliza la instancia ya creada.
- Hay un tope de **256 instancias distintas** en total, contando las de plantillas públicas
  ya instanciadas por módulos importados. La llamada que lo supera emite el error con el
  prefijo `too many template instantiations (max 256)`; el texto completo es
  `too many template instantiations (max 256): cannot instantiate 'f<i32>'` en la posición que
  pide la instancia, seguido de la cadena de instanciaciones activas. Al cargar una interfaz
  importada que supera el tope, el error es
  `too many template instantiations (max 256) while importing module 'lib'`.
- En módulos, las plantillas `pub` forman parte de la interfaz pública: el importador puede
  instanciarlas para tipos nuevos y reutiliza las instancias públicas que ya trae la interfaz
  del módulo origen. Las dependencias privadas usadas por una plantilla pública se incluyen
  de forma oculta en la interfaz y no son accesibles directamente al importador.
- Los diagnósticos de una plantilla importada muestran el fichero, línea y columna
  originales del módulo que la declaró, con el fragmento de esa línea; no hace falta que el
  fuente original esté presente al compilar el importador.

#### Constructores y formas especiales

- Dentro de una plantilla, si `T` es un parámetro de tipo que en la instancia es una clase,
  `T(...)` construye un valor de esa clase y `new T(...)` reserva y construye; los argumentos
  se comprueban contra el `init` del tipo concreto.
- `C<T>(...)`, `new C<T>(...)`, `reset x<T>(...)` y `super<T>(...)` admiten `<...>`
  explícito; si se omite, los tipos se infieren de los argumentos del `init`. El `reset`
  aplica `<...>` al `init` del tipo de `x` y requiere que la clase tenga inicializador y
  (como siempre) destructor.
- `drop` y `delete` no llevan argumentos de tipo: se escriben con su sintaxis normal.

#### Diagnósticos sintácticos de plantillas

- `expected at least one template parameter`, `expected a template parameter name`,
  `expected '>' after the template parameters`, `expected a template parameter after ';'`.
- `expected at least one constraint after ':'`,
  `expected an operator, 'class' or 'init' in the constraint list`,
  `expected ']' after '[' in template constraint`.
- `expected at least one type argument`, `expected '>' after the type arguments`.

---

## 9. Globals

> **Idea clave:** las globales se declaran a nivel top-level, pueden referenciarse entre sí y
> se inicializan antes de `main`; `pub`/`export` controlan su visibilidad.

```r2
var contador : i64 = 0;

pub fn main () : i64 {
    contador += 3;
    return contador;   // 3
}
```

Un ejemplo inválido típico es `var x : i64 = x;` (auto-referencia, error).

- `var ID : type (= expr)? ;` a nivel top-level. Cualquier otra cosa a nivel top-level es error:
  `only variable, function, enum and type declarations are allowed at the top level`.
- Todas se declaran antes de chequear los inits, así que las **forward references están permitidas**: `var x : i64 = y; var y : i64 = 73` es válido.
- Una global **sin init vale 0** en runtime, pero su lectura **sí advierte** igual que una local
  sin asignar: solo la evitan un init o una asignación previa en el flujo (una asignación en una
  función chequeada antes también la silencia, en orden fuente).
- **Auto-referencia** (`var x : i64 = x;`): error.
- **Cadenas circulares** entre inits (`var y : i64 = x; var x : i64 = y;`): error. Al chequear
  el init de una global, si el init referencia a otra global cuyo init aún no se chequeó, ese
  init se chequea en ese momento (recursivamente); referenciar una global cuyo init está a medio
  chequear es el ciclo, y se reporta en el ref que lo cierra (un error por ciclo).
- Solo se siguen **referencias directas** a globals en los inits. Los ciclos a través de llamadas a funciones dentro de inits no se detectan.
- Las referencias a través de casts cuentan igual que las directas: `var y : u64 = x as u64;`
  fuerza el init de `x` antes que el de `y`, y `var x : i64 = y as i64; var y : i64 = x as i64;`
  es circular. Lo mismo para escrituras (`var y : i64 = (x = 1 as i64);` cuenta como referencia
  a `x`).
- Los inits pueden llamar funciones; esas llamadas se ejecutan en orden fuente durante el arranque.
- El init de una global de tipo puntero debe ser una **constante de enlace**: `NULL` (o un cast
  de `NULL`), un literal string (a `ptr i8`), la dirección de una global (`$g`) o, para un `ptr
  fn`, el **nombre de una función** (`var cb : Op = suma;`).
  - Un valor es error: `var p : ptr i64 = q;` (`global pointer initializers only support NULL, a
    string literal or the address of a global`);
  - `$@p` tampoco vale, porque depende de un valor.
  - Los inits constantes de enlace se ligan estáticamente; los demás se escriben en runtime
    antes de `main`.
- **Vida de una global propia**: una global privada no tocada tras su init se destruye al
  salir el programa, y sobrescribir una global o una `static` propia destruye el valor
  anterior antes de la asignación (ver el punto 3.8).

### 9.1 Visibilidad (`pub` / `export`) y nombre de módulo

- Por defecto cada `fn`/`var`/`arr` top-level es **privada del fichero**: no es visible desde otros módulos.
- `pub fn`, `pub var`, `pub arr` los hacen públicos; también se acepta `pub` en `enum`,
  `struct`, `union`/`packed` y `type`/`newtype`. `export` se acepta en los mismos sitios que
  `pub` salvo `extern`; en tipos fija su nombre plano en la cabecera y en la interfaz pública.
  Una función `pub` puede ser plantilla (el punto 8.5); `export fn` y los métodos de una clase
  `export` no pueden serlo.
- `pub` solo vale en top-level (`'pub' is only valid on top-level declarations`). `pub extern`
  sí existe: expone una declaración C con su nombre plano (una `extern` sin `pub` sigue siendo
  privada del fichero y no se expone). `pub static` no existe (error:
  `'static' cannot be 'pub'`).
- `fn main` debe ser `pub`, devolver `i64` y usar una de las firmas del punto 11; cualquier otra
  firma da el error de `'main' must be declared as ...` indicado allí.
- **`export`** es el inverso de `extern`: expone una definición R2 con su **nombre C plano**
  para llamarla desde C (`export fn callback(...)` → símbolo `callback`; `export var contador` →
  símbolo `contador`).
  - Implica `pub`, vale para `fn`/`var`/`arr` y para
    `struct`/`union`/`packed`/`enum`/`type`/`newtype`, y no se combina con `pub` ni con `extern`
    (`'export' cannot be combined with 'pub'` y viceversa; `expected a declaration after
    'export'`).
  - Los símbolos planos siguen protegidos por los prefijos reservados y `main` no se puede
    exportar (`'main' cannot be exported`).
  - Un nombre exportado que sea keyword de C/C++ es error (`exported name 'int' is a C/C++
    keyword; rename it`).
- **Firma de `export`**: como el símbolo es plano, la firma debe ser representable en C.
  - Se rechazan los `export fn` con structs por valor en parámetros o retorno (`export functions
    cannot take structs by value yet`, `... cannot return structs by value yet`).
  - También se rechazan con slices como parámetro
    (`export functions cannot take slice parameters`), con retorno array o slice
    (`export functions cannot return arrays or slices yet`) y con multi-retorno
    (`export functions cannot return multiple values yet`).
  - Los parámetros `&T` sí valen (se traducen a `T *`).
- **Tipos alcanzables**: toda firma, tipo global o campo alcanzable desde una declaración
  `export` debe ser a su vez `export`; si no, error (`export declaration exposes non-export type
  'T'`). Así la cabecera puede nombrar todos los tipos que aparecen en la API.
- **Arranque desde C**: los inicializadores no constantes se ejecutan en el init del módulo, que
  el `main` generado llama si el módulo define `main`. Un host C que use `export`/`pub` debe
  llamarlo una vez antes de tocar globals con init dinámico; solo existe si hay inicializadores
  dinámicos.
- **Cabeceras C/C++**: las declaraciones `export` pueden generar una cabecera C/C++ con solo
  lo marcado `export` (fns, vars, arrays y tipos; no `pub` ni `pub extern`).
  - Se genera solo si hay declaraciones `export`; la opción que la escribe y su directorio se
    describen en `--help`.
  - Usa tipos de ancho fijo, declara las funciones con enlazaje C en C++ y comprueba
    `sizeof`/`offsetof` para detectar diferencias de layout.
  - El `const` se respeta según el punto 3.5.
- **`module "nombre"`**: `module "nombre";` **renombra** el módulo del fichero y sustituye al
  nombre derivado de la ruta. Es solo top-level (`'module' can only be declared at the top
  level`), como máximo una vez (`duplicate 'module' declaration`) y el nombre no puede estar
  vacío (`module name cannot be empty`).
- **`depends "lib"`**: declara una librería nativa de la que depende el módulo.
  - Solo vale en top-level (`'depends' can only be declared at the top level`); se admiten
    varias sentencias y varias cadenas por sentencia (`depends "m", "z"; depends "m";`),
    deduplicando por orden de aparición.
  - El nombre no puede estar vacío (`library name in 'depends' cannot be empty`) y solo admite
    `[A-Za-z0-9_+.-]` (`invalid library name '...'; use only [A-Za-z0-9_+.-]`), para poder
    pasarlo tal cual al enlazador.
  - No afecta al código generado: solo informa a una herramienta externa de gestión de proyectos
    de qué librerías añadir.
- **Prefijos reservados**: a nivel top-level no se puede declarar nada que empiece por `__r2_`
  ni por `_r2_` (`identifiers starting with '__r2_' are reserved` / `identifiers starting with
  '_r2_' are reserved`), porque ambos están reservados para símbolos generados. Las locales y
  los parámetros sí pueden usarlos.

### 9.2 Módulos e importaciones

> **Idea clave:** cada fichero es un módulo; quien lo importa usa sus símbolos `pub`
> cualificados con `modulo::`, o los liga sin cualificar con `from ... import`.

```r2
// En el módulo de math.r2:
//   pub fn twice (x : i64) : i64 { return x * 2; }

import "math";
from "math" import twice as doble;

pub fn main () : i64 {
    return math::twice(21) + doble(1);   // 42 + 2 = 44
}
```

- Un fichero es un módulo: se compila de uno en uno y se enlaza después. La **interfaz pública**
  de un módulo son sus declaraciones `pub`/`export`/`pub extern`.
- Las plantillas `pub` (el punto 8.5) viajan en la interfaz pública: el importador las
  instancia para tipos nuevos y reutiliza las instancias ya generadas por el módulo origen;
  sus dependencias privadas se incluyen de forma oculta para poder resolver el cuerpo en su
  módulo de origen.
- `import "m";` hace visibles los símbolos `pub`/`export`/`pub extern` de `m` con el
  cualificador `m::`: `m::add(1, 2)`, `m::g`, `m::tabla[0]`, `m::Pair`, `m::E.Two`, `$m::g`,
  `sizeof(m::Pair)`, `offsetof(m::Pair, b)` y `var f : ptr fn(i64) : i64 = m::twice;`.
  - El módulo va entre comillas, igual que en `module "name"`; una ruta de carpetas se escribe
    con `/` dentro del string (`"std/math"`), con segmentos no vacíos; `::` dentro del string es
    error.
  - En las cabeceras el nombre se escribe con `/`; los calificadores del código siguen usando
    `::` (`std::math::abs`).
  - `import "m" as x;` cambia el cualificador (`x::add`); el nombre `m::` ya no existe en ese
    fichero.
  - Varios módulos pueden importarse en una sola sentencia separando las rutas por comas, cada
    una con su `as` propio, y se admite una coma final: `import "a", "b" as b2,;` equivale a una
    sentencia `import` por módulo (la forma con etiqueta de lenguaje, `import C "cabecera.h"`,
    sigue llevando una sola ruta).
- `from "m" import a;` trae `a` sin cualificar (`a(1, 2)`).
  - `from "m" import a as b, Pair, E;` permite alias y tipos.
  - `*` trae **todos** los símbolos públicos del módulo (funciones, variables y tipos) sin
    cualificar, como si se listaran uno a uno: puede mezclarse con nombres y alias (`from "m"
    import *, extra;`) pero no admite `as` (`* as x` es error).
  - La lista puede ir entre paréntesis, útil en varias líneas (los saltos de línea no importan),
    y admite una coma final: `from "m" import (\n a,\n b as c,\n);`.
  - Cargar con `from` no liga el cualificador: para `m::otro` hace falta además `import "m";`
    (se pueden mezclar).
  - No hay `use`.
  - Con carpetas, `from "std" import math;` carga **solo** `std::math`, no los módulos hermanos;
    si un nombre es a la vez submódulo y símbolo exportado por un módulo `std` suelto, gana el
    submódulo y se emite un aviso.
- Los `import`/`from` son de ámbito de fichero y pueden aparecer en cualquier punto top-level
  (dentro de una función o bloque es error: `import declarations are only allowed at the top
  level`).
  - `import` es una palabra reservada; `from` es contextual (el punto 2.2): solo es keyword
    antepuesta a un string en un `from` top-level, y en cualquier otra posición es un
    identificador normal.
  - `import C "header.h";` (el punto 8.4) crea un namespace C (no un módulo R2); sus
    declaraciones forman parte de la interfaz pública y se propagan a los importadores.
- Solo lo declarado `pub` (o `export`/`pub extern`) es visible para el importador; un símbolo
  privado no existe fuera de su módulo (`module 'm' does not export 'x'`). Un nombre traído por
  `from` no puede repetirse en top-level (error de colisión); una variable o parámetro
  **local** sí puede hacer shadowing. Dos `from` con el mismo nombre local y dos
  cualificadores iguales son error.
- **Re-exportación**: lo que un módulo importa pasa a formar parte de su interfaz.
  - Los nombres ligados con `from "a" import ...` (explícitos o vía `*`) se re-exportan bajo su
    nombre de origen: quien importa este módulo puede usarlos como `m::nombre` y con `from "m"
    import nombre`, y la cadena sigue a través de varios módulos.
  - El `as` es solo local al módulo que importa: se re-exporta siempre el nombre de origen.
  - Un `import "a";` se re-exporta como cualificador anidado (`m::a::nombre`, o `m::x::nombre`
    si `a` se importó `as x`).
  - Así, un módulo agregador puede limitarse a `from "core" import *; from "io" import *; ...` y
    sus importadores usan `m::sqrt`, por ejemplo.
  - El importador carga también los módulos de origen necesarios para resolver la re-exportación.
  - Excepción de colisión: dos `*` de módulos **distintos** pueden ligar el mismo nombre; en
    llamadas se fusionan como sobrecargas de ambos módulos.
  - Repetir un nombre explícito, o traérselo dos veces del mismo módulo, sigue siendo error
    (`imported name '...' is already bound`).
- Si el compilador no encuentra el módulo, emite `cannot find module 'm' (.r2i not found in the
  source directory, the modules directory or a -p path)`. Los módulos compilados no se
  reconstruyen automáticamente: si cambia un módulo, recompílalo antes que a sus importadores
  (las rutas de búsqueda se describen en el punto 16 y en `--help`).
- **Carpetas de módulos**: si en vez de un módulo suelto hay un directorio con ese nombre en
  alguna ruta de búsqueda, se importan **todos** los módulos que contiene, recursivamente.
  - Cada módulo queda bajo un cualificador con la ruta completa: con `std/math`,
    `std/time` y `std/net/http`, `import "std";` permite `std::math::abs(x)`,
    `std::time::now()` y `std::net::http::get()`.
  - Un directorio sin ningún módulo (ni en subcarpetas) no cuenta como módulo.
  - `import "std" as s;` cambia el prefijo (`s::math::abs`), `import "std/math";` importa solo
    ese submódulo (mantiene `std::math::abs`), `from "std" import math;` liga `math::abs` y
    `from "std/math" import abs;` liga `abs` directamente.
  - `from "std" import *;` sobre una carpeta liga los calificadores de sus submódulos (`math::`,
    `time::`, ...), como un `from "std" import math, time;`; si además existe un módulo `std`
    suelto, `*` también trae sus símbolos públicos sin cualificar, salvo un nombre que sea a la
    vez submódulo (gana el submódulo, con el aviso de arriba), como con un nombre explícito.
  - Las rutas también valen en tipos (`std::base::Point`).
- La interfaz pública de un módulo puede referenciar tipos de terceros importados; el importador
  los carga recursivamente. Un ciclo de imports, dos módulos con el mismo nombre y un módulo que
  se importa a sí mismo son error.
- Las cabeceras generadas incluyen además todos los módulos importados, directos y transitivos,
  para que una herramienta externa pueda recorrerlos y reunir sus `depends` sin importar qué
  símbolos sean públicos.
- Inicialización: los inits dinámicos de los módulos importados se ejecutan antes del init del
  importador, en orden de dependencia, y **como máximo una vez**, también en un grafo diamante o
  si un host C los llama dos veces.

---

## 10. Condiciones

> **Idea clave:** cualquier valor distinto de cero (o un puntero no nulo) es verdadero; cero y
> `NULL` son falsos. Un literal string no es una condición válida.

```r2
pub fn main () : i64 {
    var p : ptr i32 = NULL;
    if (!p) { return 1; }   // p es NULL: la condición es verdadera
    return 0;
}
```

Un ejemplo inválido típico es `if ("abc")`: error
(`expression with resulting type string is not valid as a condition`).

- Toda condición (`if`, `elif`, `while`, `do`-`while`, `for`) es una expresión de tipo no-`void` (un cast vale como condición: `if (x as i64)` es válido si `x` no es `void`).
- Cualquier valor **distinto de cero es verdadero**; cero es falso.
- Un **puntero** (y `NULL`) es una condición válida: `if (p)` es falso si `p` es `NULL`. `NULL`
  es una constante, así que advierte (`condition is always false`). Un **literal string** no es
  una condición válida (`expression with resulting type string is not valid as a condition`).
- La cond vacía de `for` cuenta como verdadera.
- Una condición constante (literal o expresión plegada a literal, también tras un cast: `if
  (1)`, `if (0)`, `if (1 == 1)`, `while (0)`, `do ... while (0)`) emite un **warning**
  (`condition is always true` / `condition is always false`). La cond vacía de `for` no advierte.

---

## 11. Entry point y salida

> **Idea clave:** el punto de entrada es `pub fn main() : i64` (con variantes para recibir los
> argumentos) y su valor de retorno es el código de salida del programa.

- El entry point es `pub fn main() : i64` y admite estas firmas (los nombres de los parámetros son libres):
  - `pub fn main() : i64`.
  - `pub fn main(argc : i32) : i64` o con `i64`.
  - `pub fn main(args : (ptr i8)[]) : i64` o con `(ptr u8)[]`: `args.len` vale `argc` y `args[i]` es el string `argv[i]`.
  - `pub fn main(argc : i32|i64, argv : ptr ptr i8|u8) : i64`: equivalente a `int argc, char **argv` de C; `argv[argc]` es `NULL`.
  - Cualquier otra aridad o tipo es error: `'main' must be declared as 'pub fn main() : i64',
    'pub fn main(argc : i32|i64) : i64', 'pub fn main(args : (ptr i8)[]|(ptr u8)[]) : i64' or
    'pub fn main(argc : i32|i64, argv : ptr ptr i8|u8) : i64'`.
- El wrapper generado conserva `argc`/`argv` aunque haya inicializadores dinámicos de globales. El valor de retorno de `main` es el exit code del programa.
- Los inits dinámicos de las globales se ejecutan antes de `main` (ver el punto 9).
- Aplican las reglas de prefijos reservados del punto 9.1 (`__r2_` y `_r2_` no valen a nivel
  top-level; las locales y los parámetros sí pueden empezar por ellos).
- Si el programa no define `main`, no es un error de compilación.

---

## 12. Comportamiento indefinido

> **Idea clave:** estas operaciones no se comprueban en runtime; el resultado es el que da el
> hardware. El wrap aritmético y los shifts con cuenta válida sí están definidos.

No se añade ninguna lógica para evitarlo; el resultado es lo que haga el hardware:

- Shifts con cuenta `>= 64` (una cuenta negativa se interpreta como un valor sin signo enorme, así que cae en este caso).
- División o módulo por cero en runtime (divisor no conocido en compilación): fault del hardware
  (`SIGFPE`). Un divisor cero conocido en compilación (literal, plegado o tras un cast) es error
  de compilación.
- División o módulo con el mínimo negativo de un narrow (`INT8_MIN / -1`, `INT16_MIN / -1` y
  análogos): fault del hardware (`#DE`), porque la división corre al ancho nativo del tipo.
  También cuando es constante: no se pliega (a diferencia de otras constantes, que sí se
  pliegan), así que el fault es el mismo que en runtime.
- Leer una local sin asignar: valor indefinido. El compilador no garantiza ninguna invariancia
  para esas lecturas: el valor puede diferir entre niveles de optimización (p. ej. una constante
  condicional que antes se materializaba en todo uso ya no lo hace).
- **Desreferenciar un puntero inválido** (`NULL`, uno sin inicializar, o uno que apunte a
  memoria que el programa no posee): no se comprueba nada, es responsabilidad del programador.
  La aritmética de punteros y la indexación `p[i]` tampoco se validan contra ningún límite.
- **Memoria dinámica mal usada**: `delete` de un puntero que no venga de un allocator compatible
  con `free` (p. ej. un slice que apunta a un array local o a datos de un
  `new(mi_alloc(...))` liberado con `delete x;`), un `free` doble, usar memoria después de
  `delete`, o desajustar el allocator de `new(expr) ...` con el deallocator de `delete(expr)
  x;`.
  - El destructor no se repite en `drop`/`delete`/`reset` sobre un valor ya destruido (el punto
    3.7), pero leer después de `drop` (la compilación avisa) o usar un objeto que nunca se
    inicializó es comportamiento indefinido si el destructor o el programa dependen de esos
    bytes; liberar dos veces la misma memoria o usar memoria tras `delete` también lo es.
  - No hay comprobaciones de `NULL` ni de propiedad.
- **Llamar a un `ptr fn` inválido** (`NULL`, uno sin inicializar, o uno cuya firma real no
  coincide con la del tipo): no se comprueba nada en runtime.
  - La llamada usa la firma **declarada**, así que un cast explícito entre firmas distintas (el
    punto 8.2) compila y puede corromper los argumentos o el retorno; verificar la firma es
    responsabilidad del programador.
  - Las llamadas indirectas no se optimizan como llamadas en posición de cola.

El **wrap** aritmético NO es indefinido: está definido como complemento a 2 (y módulo 2^64 para
`u64`). Tampoco lo son los shifts con cuenta menor que 64: se calculan a 64 bits sobre el valor
extendido y el resultado se trunca al tipo del operando izquierdo (p. ej. `u8 << 9` vale 0 y `i8
>> 9` rellena con el signo).


---

## 13. Avisos (warnings)

> **Idea clave:** los avisos no detienen la compilación ni cambian el comportamiento; señalan
> código sospechoso o probablemente no intencionado.

El compilador emite los siguientes avisos. No bloquean la compilación ni afectan a los códigos
de salida ni a las salidas de diagnóstico. La columna de detalle recoge las precisiones de cada
aviso.

| Aviso | Detalle |
|---|---|
| Literal que no cabe en 64 bits (truncado). | — |
| Variable, parámetro, función, tipo (`struct`/`union`/`enum`/`type`/`newtype`), campo de struct o variante de enum no usada. | Contar como uso cualquier mención del nombre (init, lectura, escritura, `offsetof`, `sizeof`/`alignof` del campo). Las declaraciones `pub`/`export` nunca avisan (ni los campos/variantes de un tipo `pub`), ni los nombres que empiezan por `_`. Un tipo que no se usa avisa una sola vez, no por cada campo; los campos de un struct alcanzable desde C a través de un `extern`/`export` tampoco avisan. Una plantilla privada no usada avisa igual (`unused function`); las referencias privadas mencionadas en cuerpos de plantilla cuentan como usadas. |
| Cuenta de shift literal fuera del ancho del tipo (o negativa): `shift count N is out of range for type T (W bits)` / `negative shift count`. | — |
| Comparación de un valor sin signo con 0 que es siempre verdadera o falsa (`x < 0`, `x >= 0`, `0 > x`, `0 <= x`). | — |
| Variable, campo o elemento usado sin asignar. | — |
| Valor asignado no usado (variable, campo o elemento). | — |
| Cast redundante (el valor ya tiene ese tipo). | — |
| Autoasignación (`x = x`). | — |
| Expresión sin efecto (`expression has no effect; its result is discarded`). | — |
| Condición siempre verdadera/falsa. | — |
| Operando constante en `&&`/`\|\|`. | — |
| Comparación de una expresión consigo misma. | — |
| Negación de un valor `unsigned`. | — |
| Desreferencia de un puntero conocido `NULL`. | — |
| Resta de dos literales string. | — |
| Literal `u` usado como tipo con signo. | — |
| Valor truncado en un bitfield. | — |
| Código inalcanzable. | — |
| Retorno de un puntero o slice a un local (almacenamiento local). | — |
| Función demasiado grande para el análisis de destrucción. | Mensaje literal `function 'main' is too large for destruction analysis; automatic destruction skipped`: esa función no recibe destrucción automática. Los topes de 64 celdas rastreadas y de 16 destinos posibles en llamadas indirectas degradan a escape avisado, no a este aviso (ver el punto 3.8). |

## 14. Optimizaciones

> **Idea clave:** ningún nivel de optimización cambia el comportamiento de un programa bien
> definido; la única diferencia observable es el valor de una local leída sin asignar (el punto
> 12).

- `-O` selecciona el nivel (`0` a `3`, defecto `2`).
- `-O0` no optimiza; `-O1`, `-O2` y `-O3` activan niveles crecientes de optimización.
- Ninguna optimización cambia el comportamiento de un programa bien definido.
- Las declaraciones `extern` quedan fuera de las optimizaciones: una `extern fn` no se inlinia
  y una `extern var` nunca se considera constante, porque cualquier llamada a C puede
  modificarla.
- Con `-g` se conserva la información de depuración y el comportamiento del programa bien
  definido tampoco cambia.

---

## 15. Gramática (EBNF)

```
program        = { top_decl } ;
top_decl       = [ "pub" | "export" ] ( fn_decl | var_decl | arr_decl | enum_decl
                           | type_decl | newtype_decl | struct_decl | class_decl )
               | extern_decl
               | module_decl
               | depends_decl
               | import_decl
               | from_decl ;
extern_decl    = "extern" ( "fn" IDENT "(" [ params ] ")" [ ":" ret_type ] ";"
                          | "var" IDENT ":" type ";" ) ;
module_decl    = "module" STRING_LIT ";" ;
depends_decl   = "depends" STRING_LIT { "," STRING_LIT } ";" ;
module_name    = STRING_LIT ;
import_decl    = "import" ( IDENT module_name [ "as" IDENT ]
                          | module_name [ "as" IDENT ] { "," module_name [ "as" IDENT ] } [ "," ] ) ";" ;
from_decl      = "from" module_name "import" ( from_item { "," from_item } [ "," ]
                                             | "(" from_item { "," from_item } [ "," ] ")" ) ";" ;
from_item      = IDENT [ "as" IDENT ] | "*" ;
fn_decl        = "fn" IDENT [ tmpl_params ] "(" [ params ] ")" [ ":" ret_type { "," ret_type } ] block ;
tmpl_params    = "<" tmpl_param { ";" tmpl_param } ">" ;
tmpl_param     = IDENT [ ":" tmpl_cons { "," tmpl_cons } ] ;
tmpl_cons      = op_token | "class" | "init" ;
tmpl_args      = "<" type { "," type } ">" ;
params         = param { "," param } ;
param          = "self"
               | IDENT ":" [ "&" | "..." ] type [ "=" expr ] ;
ret_type       = "void" | type ;
type           = type_atom { "[" [ expr ] "]" } ;
type_atom      = [ "const" ] ( "(" type ")" | "ptr" type | fn_type | builtin_or_ident ) ;
fn_type        = "fn" "(" [ fn_param_list ] ")" [ ":" fn_ret ] ;
fn_param_list  = "..." | fn_param { "," fn_param } [ "," "..." ] ;
fn_param       = [ IDENT ":" ] ( "&" type | type ) ;
fn_ret         = "(" type { "," type } ")" | type ;
enum_decl      = "enum" IDENT [ ":" type ] "{" enum_val { "," enum_val } [ "," ] "}" [ ";" ] ;
enum_val       = IDENT [ "=" expr ] ;
type_decl      = "type" IDENT "=" type ";" ;
newtype_decl   = "newtype" IDENT "=" type ";" ;
struct_decl    = [ "packed" ] ( "struct" | "union" ) IDENT "{" { field_decl | struct_decl } "}" [ ";" ] ;
class_decl     = "class" IDENT [ "(" type ")" ] "{" { field_decl | struct_decl | method_decl
                                   | init_decl | destroy_decl | op_decl
                                   | priv_op_decl } "}" [ ";" ] ;
method_decl    = [ "priv" ] [ "virtual" ] fn_decl ;
priv_op_decl   = "priv" op_decl ;
init_decl      = "init" [ tmpl_params ] "(" "self" [ "," param { "," param } ] ")" block ;
destroy_decl   = "destroy" "(" [ "self" ] ")" block ;
op_decl        = "op" op_token [ tmpl_params ] "(" "self" [ "," param { "," param } ] ")" ":" type block ;
op_token       = "+" | "-" | "*" | "/" | "%" | "==" | "!=" | "<" | "<=" | ">"
               | ">=" | "&" | "|" | "^" | "<<" | ">>" | "!" | "~" | "[" "]"
               | "=" | "+=" | "-=" | "*=" | "/=" | "%=" | "&=" | "|=" | "^="
               | "<<=" | ">>=" | "++" | "--" ;
field_decl     = IDENT ":" ( bitfield_type | type [ ":" INT_LIT ] ) ";" ;
bitfield_type  = ( "u" | "i" ) INT_LIT ;
block          = "{" { statement } "}" ;
statement      = var_decl | arr_decl | static_decl | block | if_stmt | while_stmt
               | do_stmt | for_stmt | switch_stmt
               | "return" [ expr { "," expr } ] ";"
               | jump_stmt
               | multi_assign
               | inc_dec_stmt
               | delete_stmt
               | drop_stmt
               | reset_stmt
               | expr ";" ;
jump_stmt      = ( "break" | "continue" ) [ INT_LIT ] ";" ;
delete_stmt    = "delete" [ "(" expr ")" ] expr ";" ;
drop_stmt      = "drop" expr ";" ;
reset_stmt     = "reset" lvalue [ tmpl_args ] "(" [ args ] ")" ";" ;
multi_assign   = ( lvalue { "," lvalue } | multi_decl { "," multi_decl } ) "=" expr ";" ;
multi_decl     = ( "var" | "arr" ) IDENT ":" type ;
inc_dec_stmt   = lvalue ( "++" | "--" ) ";" ;
lvalue         = IDENT | "@" unary | postfix ;
var_decl       = "var" IDENT ":" type [ "=" expr ] ";" ;
arr_decl       = "arr" IDENT ":" type [ "=" expr ] ";" ;
static_decl    = "static" ( var_decl | arr_decl ) ;
if_stmt        = "if" "(" expr ")" statement
                 { "elif" "(" expr ")" statement }
                 [ "else" statement ] ;
while_stmt     = "while" "(" expr ")" statement [ "else" statement ] ;
do_stmt        = "do" statement "while" "(" expr ")" ( ";" | "else" statement ) ;
switch_stmt    = "switch" "(" expr ")" "{" { case_clause | default_clause } "}" ;
case_clause    = "case" "(" expr { "," expr } ")" statement ;
default_clause = "default" statement ;
for_stmt       = "for" "(" for_init for_cond for_updt ")" statement [ "else" statement ]
               | "for" "(" for_range ")" statement [ "else" statement ] ;
for_init       = var_decl | [ expr ] ";" ;
for_cond       = [ expr ] ";" ;
for_updt       = [ upd { "," upd } ] ;
upd             = expr | lvalue ( "++" | "--" ) ;
for_range      = "var" IDENT ":" type { "," IDENT ":" type } [ "," IDENT ] ":" expr
               | "var" IDENT { "," IDENT } ":" expr
               | IDENT { "," IDENT } ":" expr ;
expr           = assignment ;
assignment     = ternary [ ( "=" | "+=" | "-=" | "*=" | "/=" | "%="
                            | "&=" | "|=" | "^=" | "<<=" | ">>=" ) assignment ] ;
ternary        = logic_or [ "?" expr ":" ternary ] ;
logic_or       = logic_and { "||" logic_and } ;
logic_and      = bit_or { "&&" bit_or } ;
bit_or         = bit_xor { "|" bit_xor } ;
bit_xor        = bit_and { "^" bit_and } ;
bit_and        = equality { "&" equality } ;
equality       = relational { ( "==" | "!=" ) relational } ;
relational     = shift { ( "<" | ">" | "<=" | ">=" ) shift } ;
shift          = additive { ( "<<" | ">>" ) additive } ;
additive       = multiplicative { ( "+" | "-" ) multiplicative } ;
multiplicative = cast { ( "*" | "/" | "%" ) cast } ;
cast           = unary { "as" type } ;
unary          = ( "-" | "!" | "~" | "@" | "$" ) unary
               | "sizeof" "(" ( type | sizeof_arg ) ")"
               | "alignof" "(" ( type | sizeof_arg ) ")"
               | "offsetof" "(" type "," IDENT { "." IDENT } ")"
               | postfix ;
postfix        = primary { "[" expr "]" | "." IDENT [ tmpl_args ] | "(" [ args ] ")" } ;
sizeof_arg     = "@" unary | postfix ;
primary        = INT_LIT | FLOAT_LIT | CHAR_LIT | STRING_LIT | "NULL"
               | IDENT [ tmpl_args ] [ "(" [ args ] ")" ]
               | "new" [ "(" expr ")" ] type_atom [ tmpl_args ] ( { "[" expr "]" } | "(" [ args ] ")" )
               | "(" expr ")"
               | "{" [ init_item { "," init_item } ] "}" ;
init_item      = expr
               | "." IDENT "=" expr
               | "[" expr "]" { "[" expr "]" } "=" expr ;
arg            = expr [ "..." ] ;
args           = arg { "," arg } ;
```

Notas:

- `var_decl` dentro de `for_init` incluye su propio `;`.
- Los literales se definen en el punto 2.
- `char` es alias de `i8` en cualquier posición de `type`.
- `pub` y `export` solo preceden a declaraciones top-level: `pub` vale para todas menos
  `static`, `export` vale para las mismas salvo `extern` e implica `pub` (el punto 9.1).
- Un `type` puede ser una **firma de función** (`ptr fn(...)`, el punto 8.2): `ptr fn(a : i32) :
  i32` es un puntero, `fn(...)` sin `ptr` es idéntico y los varios retornos van entre paréntesis
  (`fn(a : i32) : (i32, u32)`); el `...` final es el variádico estilo C, cada parámetro puede
  omitir su nombre y `void` no vale como tipo de parámetro ni de retorno (`expected type`).
- El sufijo `(` de `postfix` es una **llamada indirecta** sobre un valor `ptr fn` (el punto 8.2)
  y se encadena como los demás.
- Por leniencia se acepta una coma final en parámetros (`fn f(a : i64,)`), argumentos
  (`f(a,)`) y en las listas de `import`/`from` (el punto 9.2), aunque la EBNF no la muestra en
  todos.
- En una lista de argumentos, una asignación `IDENT = expr` en el nivel superior se interpreta
  como **argumento con nombre** (`f(3, b = 10)`), no como una asignación posicional; el nombre
  debe coincidir con un parámetro.
- El cast es postfijo y asociativo por la izquierda (`x as i64 as u64` = `(x as i64) as u64`);
  el tipo tras `as` nunca puede ser `void`.
- En `type`, un `IDENT` se resuelve contra los enums, los structs/uniones y las declaraciones
  `type`/`newtype` (también las declaradas más tarde); un nombre no declarado es `unknown type
  'Foo'`.
- `enum_decl` exige al menos una variante (`{}` da el error `enum 'E' must have at least one
  variant`); la coma final y el `;` tras `}` son opcionales.
- El valor de una variante debe ser un literal, `-literal`, `~literal` o un cast de esas formas;
  cualquier otra expresión es error.
- En `IDENT "." IDENT` y, en general, en `expr "." IDENT`, el `.` puede ser acceso a campo de un
  struct/unión (ver el punto 3.4) o acceso a variante de un enum (ver el punto 3.1): si el lado
  izquierdo es un nombre cuyo tipo representado sea un enum (alias o newtype), el `.` resuelve a
  una variante `Tipo.Variante`, una constante de compilación; en cualquier otro caso es acceso a
  campo.
- La indexación es un sufijo postfijo que se encadena (`p[i][j]` = `(p[i])[j]`) y se aplica
  antes que el unario (`-p[0]` = `-(p[0])`).
- `@` y `$` son operadores prefijos del nivel `unary`, así que `@p + 1` es `(@p) + 1`;
- `sizeof` también es prefijo y su operando está restringido a `type`, `IDENT`, `@` sobre una
  expresión unaria, una indexación o un literal string (cualquier otra cosa es `operand of
  sizeof must be a variable, dereference, index, string literal or type`).
- La recursión de `ptr` en `type` también está limitada por el anidamiento (`type nested too
  deeply`).
- El objetivo de `++`/`--` puede ser una variable, una desreferencia (`@p++`) o una indexación
  (`p[i]++`), nunca una dirección (`$x++`).
- En `for_range` lo que sigue al `:` se lee primero como tipo y, si lo que viene después es `)`,
  se reinterpreta como la expresión iterada: así `var i : lista` no se confunde con `var i : T`,
  y `T[i]` en esa posición se reinterpreta como indexación.
- Tras `var IDENT`, un `:` abre la forma con tipos y una `,` la forma sin ninguno (los índices
  sin tipo son `i64`); el último índice de la forma con tipos puede omitir el suyo.
- Los bucles de array se comportan como bucles anidados (uno por índice), idénticos al `for`
  escrito a mano.
- El ternario se analiza entre la asignación y `||` (ver el punto 4): su rama `then` es una
  expresión completa (admite asignación) y la rama `else` se queda en el nivel del ternario, así
  que `a ? b : c = d` es `(a ? b : c) = d`.
- `switch` exige un `default`; cada valor de un `case` es una expresión constante, el cuerpo de
  cada cláusula es un statement cualquiera (normalmente un bloque) y no hay fallthrough; un
  segundo `default` es error (`duplicate default clause`).
- `static` solo aparece dentro de una función y su inicializador debe ser una expresión
  constante (ver el punto 6).
- `arr_decl` usa `arr` para almacenamiento; un `var IDENT : T[N]...` local declara una vista no
  propietaria (no equivale a `arr`; ver el punto 3.3), y `arr` exige que el tipo sea array
  (`'arr' declarations must have an array type`).
- `sizeof`, `alignof` y `offsetof` aceptan un tipo o una expresión con las restricciones del
  punto 5 y se pliegan en compilación.
- En un `{...}`, cada elemento es posicional, `.campo = valor` o `[índice] = valor`; las tres
  formas no se mezclan (`cannot mix '.field = value', '[index] = value' and positional
  initializers`).
- Un `{...}` de expresión es un literal de struct/unión (nunca de clase, el punto 3.7) y solo
  vale con un `as type` que lo acompañe (`cast` ya lo cubre); sin `as` el error es `a '{...}'
  literal needs an explicit type; write '{...} as T'`.
- Los bitfields se escriben con el ancho (`u8 : 3`) o con un entero sin keyword (`u3`, `i5`,
  ...);
- `uN`/`iN` son identificadores, no keywords.
- Un `else` tras un `while`/`do`-`while`/`for` pertenece al bucle o `if` más interno que lo pueda consumir:
  si el cuerpo es un `if`, lo consume ese `if`; si es otro bucle, ese bucle.
- `any` es un tipo builtin (el punto 3.4) y no puede usarse como identificador;
- `module` sí puede (es contextual, el punto 2.2), igual que el resto de keywords contextuales.
- En `param`, el prefijo `...` marca el variádico tipado (`rest : ...i64`, que dentro es `rest :
  i64[]`), solo en `fn` normales y siempre como último parámetro; el `...` **sin tipo** de
  `extern` (`extern fn f (a : T, ...)` o `extern fn f (...)`) no se muestra en esta gramática y
  se describe en el punto 8.1.
- El `...` de `arg` es el *spread* de un slice en una llamada variádica tipada (el punto 8) y
  debe ser el último argumento.
- `module_decl` es único y solo top-level (el punto 9.1).
- `import_decl` y `from_decl` pueden aparecer en cualquier punto top-level y valen para todo el
  fichero (el punto 9.2).
- La forma con etiqueta de lenguaje (`import C "header.h" [ "as" IDENT ]`) solo reconoce hoy `C`
  y el alias, si aparece, es el namespace del header (el punto 8.4); la lista de varios módulos
  es solo de la forma R2.
- En `from_decl`, el comodín `*` no admite `as` y la lista entre paréntesis no puede ir vacía
  (el punto 9.2).
- Un `qual_path` (`IDENT { "::" IDENT }`) es un nombre cualificado de módulo: se acepta donde se
  acepta un `IDENT` en un `type` (incluidos `ptr`, arrays, firmas `fn` y casts), en expresiones
  (`m::f(...)`, `m::g`, `m::E.Var`, `$m::g`, `sizeof(m::T)`) y en `import`/`from`
  (`std::math::abs`, `from std::math import abs`).
- `class_decl` (el punto 3.7) acepta una base opcional `(Tipo)`, campos como un struct, structs
  anidados, métodos `fn` (con `virtual` contextual delante dentro de la clase) y
  las formas contextuales `init (...) { }`, `destroy (...) { }` y `op <operador> (...) : type {
  }` (solo dentro de una clase;
- `init`/`destroy` solo si el identificador va seguido de `(`, y `op` solo si va seguido de un
  operador; ninguna de las tres es keyword).
- En `op_decl` no hay defaults ni variádicos: unario (`-`, `!`, `~`, `++`, `--`) = solo `self`,
  binario (incluidos `=` y los compuestos) = `self` y un operando, `[]` = `self` y uno o más
  índices enteros; el retorno es obligatorio y `priv` puede preceder a `op` igual que a `fn`.
- `super` y `virtual` son palabras contextuales: `virtual` solo introduce un método dentro de
  una clase y `super` solo tiene significado como expresión, receptor o llamada `super(...)`
  (o `super<T>(...)`, el punto 8.5) dentro de métodos, `init` y `destroy` con `self` de una
  clase derivada (el punto 3.7).
- Solo el primer parámetro de un método, del `init` o del `destroy` puede ser el identificador
  `self` sin tipo, y `priv` solo precede a un método dentro de una clase.
- `pub`/`export class` son válidos (el punto 3.7).
- Una llamada `IDENT(args)` cuyo nombre resuelve a una clase es una **construcción** (el punto
  3.7); los literales `{...}` de una clase son error.
- `new` (el punto 3.6) reserva memoria.
  - Su tipo base es un `type_atom` (sin sufijos) y cada `[...]` posterior es una dimensión de la
    reserva.
  - Los paréntesis inmediatamente tras `new` son el **allocator** (`new(expr) T[N]...`).
  - Los que siguen al tipo, si es una clase, son argumentos de `init` (`new Clase(args)`); así
    que un tipo base que necesite paréntesis en la posición del allocator se escribe mediante
    un alias.
- `delete` (el punto 3.6) acepta un operando (`delete x;`) o un deallocator (`delete(expr) x;`),
  y `delete(x);` libera `x` porque no hay nada tras el paréntesis.
- `drop` y `reset` (el punto 3.7) son keywords de sentencia: `drop expr;` y `reset
  lvalue(args);`; el target de `reset` se analiza como un lvalue (variable, `@`, campo o índice)
  y los argumentos usan la gramática normal de llamada. `reset` admite además una lista de
  argumentos de tipo opcional antes de `(` (`reset x<T>(args);`, el punto 8.5).
- Los `tmpl_params` declaran plantillas (el punto 8.5) en funciones, métodos, `init` y `op`;
  `destroy` no los admite. `tmpl_param` es un parámetro de tipo opcionalmente restringido con
  `tmpl_cons` separados por comas, y `tmpl_params` separa parámetros con `;`.
- `tmpl_args` es una lista de tipos separada por comas y solo se reconoce tras un nombre cuando
  el análisis anticipado ve una lista de tipos válida: en una llamada (`f<T>(...)`,
  `obj.m<T>(...)`, `C<T>(...)`, `new C<T>(...)`) tras `>` debe venir `(`; como valor
  (`f<T>`) `<` debe estar pegado al nombre; si no, `<` es el operador de comparación. `T`
  puede ser cualquier `type`, incluido otro parámetro de tipo.
- Dentro de una plantilla, `T(...)` y `new T(...)` construyen el tipo concreto sustituido por
  `T` (el punto 8.5); `T` también vale en `sizeof`/`alignof`/`offsetof`, `ptr T`, `T[]`,
  `T[N]`, `const T` y `fn(T)`.

---

## 16. Uso del compilador

```bash
make
./build/r2p [FLAGS] codefile.r2
```

- `./build/r2p --help` documenta todos los flags: rutas de salida, búsqueda de módulos, niveles
  de optimización, depuración, avisos e inspección.
- Sin flags de volcado se escribe `<fuente>.s` (o la ruta de `-o`; `-` = stdout).
- Solo se genera código para x86-64: las opciones `-a arm`, `-a riscv` y `-e` no están
  implementadas; los modos de volcado funcionan igual. Si se pasan varios ficheros, solo se
  compila el primero y se avisa por stderr.
- Los módulos se compilan de uno en uno y se enlazan después. La búsqueda empieza en el
  directorio del fuente, sigue por el directorio de módulos (por defecto `modules`) y luego por
  las rutas configuradas; `--help` detalla las opciones.
- `-O0`..`-O3` seleccionan el nivel de optimización (por defecto `-O2`); `-g` añade información
  de depuración para `gdb`/`lldb`; `--leak-report` añade los avisos de valores no probados y de
  `defer (x)` que nunca disparan.

Para ejecutar un programa:

```bash
./build/r2p prog.r2      # escribe prog.s
gcc prog.s -o prog       # ensambla y enlaza
./prog; echo $?          # el exit code es el valor que devuelve main
```

Ejemplo de programa completo:

```r2
// factorial iterativo

fn fact (n : i64) : i64
{
	var r : i64 = 1;
	var i : i64 = 2;

	while (i <= n) {
		r = r * i;
		i = i + 1;
	}

	return r;
}

var start : i64 = 5;

pub fn main () : i64
{
	var f : i64 = fact(start);
	if (f == 120) {
		return 0;
	}
	return 1;
}
```

---

## Apéndice. Glosario

Términos que el documento usa con un significado concreto. La definición
normativa de cada uno está en el punto indicado.

| Término | Significado en este documento | Punto |
|---|---|---|
| *lvalue* | Una expresión designa un objeto con sitio: una variable, `@p`, `p[i]`, un campo. Puede ser destino de asignación, de `++`/`--` y de `$`. | 3, 5 |
| *rvalue* | Valor obtenido al leer un objeto. No es asignable por sí mismo. Al leer un objeto `const`, el const externo desaparece, pero el anidado (`ptr const T`) permanece. | 3.5 |
| literal flexible | Literal entero, float, `sizeof`, `.len` constante o expresión plegada de literales que adopta el tipo del contexto si el valor cabe en él. | 3 |
| plegado | Evaluación en compilación de una expresión hecha solo de constantes, con la semántica indicada en cada caso (wrap a 64 bits, IEEE en floats). | 3, 2.5 |
| ensanchamiento | Conversión implícita sin pérdida: mismo signo a mayor ancho, sin signo a signo mayor o `f32` a `f64`. Cualquier otra conversión exige `as`. | 3 |
| decay | Caída de un array a `ptr leaf` plano a su primer elemento hoja cuando se usa en contexto de puntero. | 3.3 |
| slice | Descriptor de 16 bytes (rango 1) o más: puntero a los datos y una longitud por dimensión. No guarda los datos. | 3.3 |
| vista | Variable local `var v : T[N]...` que re-apunta a datos ajenos sin copiarlos, como un parámetro de ese tipo. | 3.3 |
| descriptor | El valor que viaja en un slice, un parámetro slice o una vista: puntero más longitudes. | 3.3 |
| nominal / transparente | Un `enum` y un `newtype` son tipos propios (nominales): mezclarlos sin `as` es error. Un `type X = T` no crea tipo: `X` *es* `T`. | 3.1, 3.2 |
| constante de enlace | Inicializador que el enlazador puede resolver: `NULL`, un literal string, `$global` o el nombre de una función. | 3, 9 |
| dirección de / desreferencia | `$x` es la dirección de un objeto escalar; `@p` es el objeto apuntado por `p`. | 3, 5 |
| identidad / handle | A efectos de propiedad, copias y alias de un mismo valor cuentan como handles de una sola identidad: se destruye una vez, al morir el último. | 3.8 |
| propio / prestado | Un valor propio lo destruye su dueño (automático, `drop` o `delete`). Un parámetro llega prestado salvo `own`/`consume`: se lee, pero no se destruye en la callee. | 3.6, 3.8 |
| plantilla | Declaración de función, método, `init` u operador parametrizada por tipos que se repite por cada tupla concreta usada. | 8.5 |
| parámetro de tipo | Nombre genérico (`T`, `U`, ...) declarado entre `<...>` que representa un tipo concreto en cada instancia; puede llevar restricciones. | 8.5 |
| restricción | Requisito de un parámetro de tipo (`+`, `==`, `[]`, `class`, `init`, ...): el tipo concreto debe soportarlo o la instancia es error. | 8.5 |
| argumento de tipo | Tipo concreto que sustituye a un parámetro de tipo, inferido de los argumentos o escrito explícitamente como `<T>`. | 8.5 |
| instanciación / monomorfización | Generación de una versión concreta de la plantilla por cada tupla distinta de argumentos de tipo; la misma tupla reutiliza la instancia. | 8.5 |

