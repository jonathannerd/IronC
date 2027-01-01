# Driver and runtime guide

Start with the [quick start](../README.md) and [verification guide](TESTING.md).

## Driver

Supply one or more .c, .o or .a files to link, or one .c file for a compile-only mode. Use `-o path` for a named output. The driver installs a successful output by rename. Use `-I dir` for headers and `-DNAME=value` for defines. The bundled headers are a partial implementation. Their absolute path is recorded by CMake. Rebuild after relocating the source tree. The installed wrapper instead locates its headers and startup assembly relative to its prefix.

| Option | Result |
|---|---|
| `--version`, `--help` | Print compiler identification or a short usage summary |
| `--dump-tokens` | Expanded spelling, kind and source coordinates, one token per line |
| `-E` | Preprocessed tokens with spaces for inspection |
| `-Dname=value`, `-Uname` | Define or remove macros in command-line order. Omit `=value` to define a macro as 1. |
| `-iquote dir`, `-I dir`, `-isystem dir` | Search quoted-only, ordinary and system paths in that order. Quoted names start in the including file's directory. |
| `-nostdinc` | Omit the bundled include directory. Explicit directories still apply. |
| `-imacros file`, `-include file` | Read macro-only files, then forced headers for each source file. Both groups follow command-line macro definitions and start lookup in the working directory. |
| `-M`, `-MM` | Print a Make rule after preprocessing. The second form omits system headers. |
| `-MD`, `-MMD` | Also write a dependency file when compiling with `-c` or `-S`. The second form omits system headers. |
| `-MF path`, `-MT text`, `-MQ name`, `-MP` | Choose the rule file, add a literal or Make-quoted target, or add empty rules for headers. |
| `--emit-ast`, `--dump-ast` | Typed function bodies |
| `--emit-ir`, `--dump-ir` | IronIR at the selected optimization level |
| `--emit-ssa` | SSA snapshot before sparse constant propagation |
| `--emit-cfg`, `--dump-cfg` | Graphviz DOT |
| `-S`, `--dump-asm` | AT&T x86-64 assembly |
| `-c` | Relocatable object |
| `-fintegrated-as` | Use IronC's machine encoder and object writer |
| `--target=x86_64-linux-gnu -c` | Emit ELF64 even on Darwin |
| `--linux-static --ld=build/iron-ld` | Static ELF executable with a minimal entry point |
| `-O0`, `-O1` | Stack-based default or optimized code |
| `--verify-each`, `--opt-report` or `--optimization-report`, `-v` | Extra pass checks, optimization counts and tool trace |
| `-fvoid-return` | Allow a void return expression in a void function |
| `-mcx16`, `-mno-cx16` | Enable or disable 16-byte atomic records and double complex. Requires CMPXCHG16B and writable, 16-byte aligned storage. Off by default. |
| `-fcommon`, `-fno-common` | On ELF, merge external tentative definitions or give each its own storage (default). Explicit initializers, internal definitions and TLS retain ordinary storage. |
| `-ffreestanding` | Set __STDC_HOSTED__ to zero, as in --linux-static and the compile-only ELF compiler. |
| `-mlong-double-64` | Use binary64 for long double. This changes the ABI. Avoid calls requiring the normal x86 extended type. |

`build/ironc -MMD -MP -fintegrated-as -c src/elf.c -o build/elf.o` creates build/elf.o and build/elf.d. Add `-include build/elf.d` to a Makefile to track the active headers. The driver stages both outputs and attempts to restore the previous rule if installing the object fails. An interruption between the two renames can leave an inconsistent pair.

For a hosted build with IronC itself, use a separate build directory. The toolchain file enables integrated assembly, verification, optimization and dependency generation. CMake can report an unknown compiler ID. The ABI probe still compiles and links with IronC. On Darwin this route selects x86-64 and passes the two supported Darwin linker flags through to the platform driver. Other architectures are rejected.

```sh
cmake -S . -B build-iron -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/IronC.cmake" -DCMAKE_C_COMPILER="$PWD/build/ironc"
cmake --build build-iron -j4
ctest --test-dir build-iron -j4 --output-on-failure
```

## Independent ELF path

```sh
python3 scripts/runtime.py build
build/ironc -v -O1 -fintegrated-as --linux-static --ld=build/iron-ld \
  examples/queens.c build/libiron.a -o build/demo-linux
```

Run `build/demo-linux` on Linux x86-64. On other systems use a compatible runner, for example `python3.12 scripts/elf_runner.py build/demo-linux` with the optional local emulator described in [STATUS](STATUS.md). The runtime script builds an indexed archive from IronC objects. It also exercises the heap, strings, formatting and N-queens. The driver and guest bootstrap share [runtime/start.s](../runtime/start.s). The entry point initializes any local-exec TLS template from the Linux auxiliary vector, passes argc and argv, makes the original environment available to getenv, calls main and exits via a Linux syscall. It has no dynamic loader or hosted process initialization.

The default hosted path delegates assembly and linking to the platform driver. Integrated assembly removes the external assembler. The freestanding route above uses IronC code for every compilation, assembly and link step. Neither path invokes another C frontend or preprocessor on candidate source. The supplied [acceptance pack](../acceptance/) remains unchanged.

Use `build/iron-ld -r a.o b.o -o pair.o` to keep unresolved references for a later Linux link. It accepts the ELF section subset described in [the design notes](DESIGN.md). Both the direct and partial links are tested during Linux bootstrap. The standalone assembler supports `.comm`, `.bss`, `.section .rodata`, and `.section .tbss,"awT",@nobits`.

Linux executables put headers, code, read-only literals and writable storage on separate pages. The Mach-O writer places string literals in `__TEXT,__const`. Arrays initialized from those literals still have their own writable storage unless declared const.

## Language and runtime coverage

The default is `-std=c17`. Use `-std=c99`, `-std=c11` or `-std=c18` to select a language subset. C18 selects C17. The driver also accepts the corresponding `iso9899:` years 1999, 2011, 2017 and 2018. The last selection applies across the invocation. C99 changes the version macro, literal tokenization, keywords, anonymous members, repeated typedefs and bundled headers. C90, C23 and GNU language modes are unavailable. None of these subsets implements every constraint of the corresponding standard.

The supported C17 subset includes integer, real and complex arithmetic, pointers, function pointers, structs, unions, bit-fields, anonymous members, flexible array members, nested and repeated designators, compound literals, identifier-list function definitions, generic selections, alignment, variadics, _Noreturn functions, variable-length arrays and sequentially consistent atomics for integers, pointers, float, double, float complex and records of 1, 2, 4 or 8 bytes. String literals accept UTF-8, UTF-16, UTF-32 and wide prefixes. The default long double uses the x87 extended format with 64 significand bits in a 16-byte object. The compiler evaluates finite extended constants without relying on host long double. All three complex precisions use the corresponding real component format. The bundled complex.h includes constructors, component access, conjugation, square root, magnitude, projection and phase. It lacks the full complex math library.

Identifiers support UTF-8 and universal character names. The lexer processes C17 trigraphs, digraphs and line splices. Preprocessing supports _Pragma and #pragma once with canonical paths. Unsupported pragmas receive diagnostics. The parser checks C17 keywords after macro expansion. Enumerators have type int. The enum type is compatible with unsigned int if all values are nonnegative and int otherwise. It accepts integer bit-fields up to 64 bits. Member alignment can be specified anywhere in the specifier list, with a maximum alignment of 16 bytes. At -O1 the compiler follows references from exported definitions, including pointers in static initializers, and omits unused internal code and data. Unused static inline definitions are also omitted at -O0. IronC resolves inline linkage at the end of the translation unit and can call an external definition without inlining. Thread-local objects currently require Linux x86-64 and the local-exec TLS model. The standalone runtime initializes one thread and has no thread creation library. The parser preserves restrict on pointer typedefs. Qualifiers inside the outer brackets of an array parameter apply to its adjusted pointer, including _Atomic. It does not infer extra aliasing facts for optimization. Standard library coverage is partial.

The Linux library includes aligned_alloc, qsort, bsearch, narrow and wide integer and floating conversions, timespec_get, strftime, wcsftime and Gregorian time conversion. Local time is always UTC. The compiler expands __DATE__ and __TIME__ in UTC. For reproducible timestamps, run either compiler with `SOURCE_DATE_EPOCH=0` or another nonnegative Unix timestamp through year 9999.

Use `build/ironc -O1 --opt-report --verify-each --emit-ir tests/parallel_copy.c` to see how many same-type moves were eliminated and how many temporary saves were needed to resolve cyclic assignments. The verifier checks the final values on each affected edge.

Try a multidimensional array parameter, observe its dynamic stack operations and compare the optimized frames.

```sh
build/ironc -O1 --verify-each --emit-ir tests/vla.c -o build/vla.ir
build/ironc -O1 --opt-report -fintegrated-as tests/vla.c -o build/vla
build/vla
```

The freestanding Linux runtime provides C-locale floating conversions and decimal and hexadecimal formatting, a subset of libm, clocks and nonlocal jumps. The math header provides real classification and ordered comparison macros for all three precisions. The partial tgmath.h dispatches square roots, magnitudes, complex components, phase, projection, extrema, positive differences, adjacent values, copysign, hypot and atan2. The math routines assume default rounding. See the [test ledger](STATUS.md) for the sampled errors and scope.

In the freestanding runtime, output files default to unbuffered writes. Use `setvbuf` for line or full buffering and `setbuf` for a fixed buffer or unbuffered operation. Redirected standard streams use the same path. The scanf family supports integer, real, string, character and scanset conversions in the C locale. Byte-oriented formatted I/O supports `%lc`, `%ls` and `%n`, and scanf accepts wide scansets. The library includes wide string, memory and classification functions plus `swprintf`, `swscanf` and their va_list variants. Wide buffers retain non-ASCII code points directly. C-locale multibyte conversions use single-byte ASCII and report EILSEQ on invalid input. The first byte or wide operation sets stream orientation. The library supports `fwide`, wide character and line I/O, and the wide printf and scanf families on files and standard streams. Only the C locale is available. A successful `freopen` resets orientation. Returning from main and calling `exit` run registered handlers before flushing pending writes. The separate `quick_exit` path runs only quick handlers. Both `quick_exit` and `_Exit` discard pending buffered writes. The freestanding compiler explicitly flushes and closes its intermediate files. Streams support update and append modes, exclusive creation, one byte of pushback, saved positions and temporary files. Use tmpfile or mkstemp to retain ownership of a new file. A path returned by tmpnam is unreserved. The tests exercise seek positions, short writes and error recovery.
