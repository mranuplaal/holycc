# holycc

A small compiler for a subset of **HolyC** — the language Terry Davis wrote
TempleOS in — targeting x86-64 Linux.

It is written in C++20 and emits NASM assembly. The generated program is
assembled with `nasm` and linked with `gcc` (for `printf`, `malloc` and `free`).

Executables are ELF64 and use the SysV ABI, so `-o` needs a Linux host. On other
hosts `holycc -S` still emits assembly, which can be assembled and linked on
Linux with `nasm -f elf64`.

```
$ ./holycc examples/fib.HC -o fib
$ ./fib
0
1
1
2
3
5
8
13
21
34
```
## Build

Requires CMake 3.20+, a C++20 compiler, `nasm` and `gcc`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

## Usage

```
holycc [options] <file.HC>

  -o <path>     Write the executable (or assembly) to <path>
  -S            Emit NASM assembly instead of an executable
  -h, --help    Show help
  -V, --version Show the version
```

With `-S` the assembly goes to stdout unless `-o` is given.

## The language subset

HolyC uses its own type names and has no libc, but the syntax is close to C.

```c
I64 Fib(I64 n) {
    if (n < 2) {
        return n;
    }
    return Fib(n - 1) + Fib(n - 2);
}

U0 Main() {
    for (I64 i = 0; i < 10; ++i) {
        Printf("%ld\n", Fib(i));
    }
}

Main;
```

HolyC has no implicit `main()`. A file is a script: statements outside
functions run at start-up, in order. `Main` is an ordinary function, so it only
runs when called — `Main;` is the idiomatic last line.

Other HolyC forms that work here:

```c
U0 Demo() {
    "Hello, TempleOS!\n";          // a string statement prints it
    "%ld apples\n", 42;            // a string with arguments is Print
    '*';                           // a lone char goes to PutChars
}

Demo;                              // a bare name calls a no-argument function
```

Supported:

- Top-level statements executed in order, including implicit prints and bare
  calls to no-argument functions.
- Types: `U0`, `Bool`, `I8`/`I16`/`I32`/`I64`, `U8`/`U16`/`U32`/`U64`, `F64`,
  pointers (`I64*`), fixed and unsized arrays (`U8 buffer[16]`), `auto`.
- Classes, structs and unions, including inheritance, nested anonymous unions,
  field layout and `.`/`->` member access.
- Functions: definitions and prototypes, recursion, up to 6 register parameters
  (more with `...`), default arguments, `auto` return-type inference,
  function pointers and indirect calls, and HolyC `...` variadic functions that
  receive `argc`/`argv`.
- Statements: blocks, `if`/`else`, `while`, `for`, range `for`, `do`/`while`,
  `switch` with ranges and `case:`, `goto`/labels, `break`, `continue`,
  `return`, local declarations and inline `asm { ... }` blocks.
- Expressions: full C precedence, arithmetic, bitwise, shifts, comparisons,
  short-circuit `&&`/`||`, assignment and compound assignment, `++`/`--`,
  casts (prefix and HolyC postfix `x.ToU8`), `sizeof`, `&`/`*`, indexing,
  calls, the conditional operator `?:`, float literals and SSE2 `F64`
  arithmetic.
- Globals with constant or runtime initializers.
- `extern "c"` declarations for libc functions and `_extern` bindings for
  assembly routines.
- A small preprocessor: `#define`, `#undef`, `#ifdef`, `#ifndef`, `#else`,
  `#elifdef`, `#endif`, `#error` and `#include`.
- Runtime: `Print`, `Printf`, `PutS`, `PutI64`, `PutChar`, `Malloc`, `Free`,
  `Exit`. `Print` and `Printf` are aliases for C `printf`.
- **libholyc**, the TempleOS-native routines, always in scope with no include:
  - memory: `MAlloc`, `CAlloc`, `ReAlloc`, `Free`, `MSize`, `MemCpy`,
    `MemMove`, `MemSet`, `MemCmp`
  - strings: `StrLen`, `StrCpy`, `StrNCpy`, `StrCmp`, `StrNCmp`, `StrICmp`,
    `StrNICmp`, `StrCat`, `StrNCat`, `StrChr`, `StrRChr`, `StrStr`, `StrFind`,
    `StrHash`, `StrNew`, `StrOcc`, `StrFirstOcc`, `StrLastOcc`, `StrReverse`,
    `StrFirstRem`, `StrLastRem`, `I64ToStr`, `U64ToStr`, `StrIntToHex`,
    `ToUpper`, `ToLower`, `IsSpace`, `IsDigit`, `IsAlpha`
  - conversion: `AtoI`, `AtoF`, `SPrint`
  - math: `Abs`, `MinI64`, `MaxI64`, `Sqrt`, `Pow`, `Sin`, `Cos`, `Tan`,
    `Asin`, `Acos`, `Atan`, `Atan2`, `Sinh`, `Cosh`, `Tanh`, `Exp`, `Log`,
    `Log10`, `Log2`, `Fabs`, `Floor`, `Ceil`, `Round`, `Trunc`, `Fmod`,
    `Hypot`, `Cbrt`
  - random: `SeedRand`, `Rand`
  - files: `FileRead`, `FileWrite`, `MkDir`, `Rm`, `Cd`

`lib/libholyc.HC` is written in HolyC and compiled into every program, the
way TempleOS keeps its kernel routines in one global namespace.

Not supported yet: JIT, TempleOS graphics and syscalls, full preprocessor
macros with arguments.

## How it works

1. **Preprocessor** — a small `#define`/`#ifdef`/`#include` pass that preserves
   line numbers for diagnostics.
2. **Lexer** — tokens with line/column, HolyC type spellings, comments,
   escapes, hex literals.
3. **Parser** — recursive descent for declarations and statements, precedence
   climbing for binary expressions.
4. **Codegen** — walks the AST and emits NASM for System V AMD64. Locals live
   in a fixed stack frame; expressions evaluate through `rax`/`rcx` with
   short-lived stack spills; calls follow the SysV register argument order with
   16-byte stack alignment.
5. **Driver** — writes the assembly and a small NASM runtime to a temp
   directory, runs `nasm -f elf64`, then `gcc -no-pie` to produce the
   executable.

A `main` shim calls `__holycc_top_level`, the function holding the file's
top-level statements, and returns 0. There is no implicit `Main` call.

## Layout

```
include/holycc/   public headers (diag, lexer, ast, parser, codegen, preprocessor)
src/              implementation + driver
tests/            unit tests and the end-to-end script
examples/         .HC programs with expected output
```

## Verification

CI builds with GCC and Clang, runs the unit tests, then compiles every example,
executes it and diffs its output against the expected file. A program that
should not compile is checked for a non-zero exit code.

## License

MIT — see [LICENSE](LICENSE).
