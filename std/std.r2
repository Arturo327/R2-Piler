// std/std.r2 — API plana de la librería estándar.
//
// Un solo `import "std";` da acceso a todo bajo `std::`: `std::malloc`,
// `std::printf`, `std::sqrt`, `std::sort`, `std::File`, ... Es un agregador
// de los módulos por dominio (`core`, `io`, `str`, `math`, `sort`): los
// importa con `from ... import *` y los re-exporta, así que cada símbolo
// sigue siendo el del módulo de origen (una sola copia enlazable). Si solo
// necesitas una parte, importa ese módulo y enlazas menos código.
//
// Uso:
//   import "std";
//   std::println("hola", 42);
//   var p : ptr void = std::malloc(16);
//   std::free(p);

module "std";

depends "m";

allocator malloc;
deallocator free;

from "core" import *;
from "io" import *;
from "str" import *;
from "math" import *;
from "sort" import *;
