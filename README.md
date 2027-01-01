# IronC

[![Linux checks](https://github.com/jonathannerd/IronC/actions/workflows/linux.yml/badge.svg?branch=main)](https://github.com/jonathannerd/IronC/actions/workflows/linux.yml)
[![MIT license](https://img.shields.io/badge/license-MIT-147764)](LICENSE)
[![x86-64 target](https://img.shields.io/badge/target-x86--64-385597)](docs/KNOWN_LIMITATIONS.md)
[![Release](https://img.shields.io/badge/release-v0.1.0-56637b)](https://github.com/jonathannerd/IronC/releases/tag/v0.1.0)

IronC is a self-hosting, optimizing **C compiler and x86-64 toolchain written in C**. It implements a C17 subset, a scalar SSA optimizer, an integrated assembler, ELF64 and Mach-O object writers, a static Linux linker and a freestanding runtime.

**[Open the compiler explorer ↗](https://jonathannerd.github.io/IronC/)** · [Build from source](#quick-start) · [Verify self-hosting](#self-hosting) · [Run SQLite](#applications)

On native Linux x86-64, IronC builds itself three times. **Stages 2 and 3 match byte for byte** across the executable and all 16 compiler objects. A separate bootstrap reproduces **44 artifacts** with IronC’s own Linux tools under Unicorn.

[![The IronC explorer shows C source, optimized IronIR and verified program output](docs/assets/explorer.png)](https://jonathannerd.github.io/IronC/)

Choose **Compare → Assembly** to see what happens to a multiply by 33. All eight examples use precomputed IronC output. Seven programs run at both optimization levels during generation. The eighth illustrates a rejected assignment.

## Quick start

Use an LP64 host, a C17 compiler, CMake 3.20+, Python 3.10+ and a system toolchain for x86-64. The tested platforms are Linux x86-64 and macOS on Apple Silicon with the Xcode command-line tools and Rosetta.

```sh
git clone https://github.com/jonathannerd/IronC.git
cd IronC
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
build/ironc -O1 --verify-each -fintegrated-as examples/queens.c -o build/queens
build/queens
```

N-queens prints `1 0 0 2 10 4 40 92`. See [installation](docs/RELEASE_NOTES.md#platforms-and-installation) for a movable prefix with both standalone tools and libiron.

## Architecture

![IronC integrated compilation path from source through the object writers to the hosted or static linker](docs/assets/pipeline.svg)

A handwritten preprocessor and recursive-descent parser produce a typed AST. IronIR makes control flow and memory operations explicit. At `-O1`, the compiler constructs pruned SSA, propagates constants on executable edges, hoists safe loop invariants, lowers phi nodes and allocates registers by local linear scan.

Hosted programs use the system linker, startup files and libc. The static path uses IronC's own encoder, Linux entry point, runtime and linker. Neither path calls another C frontend on candidate input.

```sh
python3 scripts/runtime.py build
build/ironc -O1 -fintegrated-as --linux-static --ld=build/iron-ld examples/queens.c build/libiron.a -o build/queens-linux
```

Run `build/queens-linux` on Linux x86-64. On macOS, [install Unicorn](docs/SELF_HOSTING.md#static-linux-route) and run `python3.12 scripts/elf_runner.py build/queens-linux`.

## Self-hosting

![Each IronC generation builds all 16 compiler units. Stage 2 and Stage 3 match exactly.](docs/assets/bootstrap.svg)

```sh
scripts/verify-bootstrap.sh
```

Each generation compiles and runs test programs in a fresh directory. The separate [ELF bootstrap](docs/SELF_HOSTING.md) rebuilds the compiler, assembler, linker and runtime using their preceding ELF binaries. Under Unicorn, each generation completed 160 compile-link-run checks and one expected rejection.

## Optimization and performance

[The first explorer example](explorer/examples/mix.c) computes `(x * 33u ^ 17u) + 7u`. The optimized code folds the constant branch and encodes 33 directly. These excerpts show the multiply on Darwin x86-64.

```asm
# -O0                               # -O1
movabsq $33, %rax                   movq %r8, %rax
movl %eax, %eax                     imulq $33, %rax
movq %rax, -40(%rbp)                movl %eax, %eax
movq -32(%rbp), %rax
movq -40(%rbp), %rcx
imulq %rcx, %rax
movl %eax, %eax
```

```console
$ build/ironc -O1 --verify-each -fintegrated-as explorer/examples/mix.c -o build/mix
$ build/mix
187
$ build/ironc -O1 -S explorer/examples/mix.c -o build/mix.s
$ grep imulq build/mix.s
  imulq $33, %rax
```

Across five runs of eight kernels on an Apple M4 under Rosetta, median runtime was **820.37 ms at -O0** and **268.67 ms at -O1**, a **3.05× speedup**. Clang -O1 took **94.11 ms**. Against IronC revision 69a7c2f, optimized code size fell 15.2% for the kernels and 9.3% for the compiler itself.

![Median time and executable code size for eight C kernels](docs/results.svg)

[Methodology, variation and reproduction commands](docs/BENCHMARKS.md) · [Raw samples](docs/measurements.json) · [Passes and safety checks](docs/OPTIMIZATIONS.md)

## Applications

| Unmodified upstream source | Workload verified at -O0 and -O1 |
|---|---|
| SQLite 3.46.1 | Transactions, rollback, joins, windows, FTS5, R*Tree, changesets and integrity checks. A second process reopened a 57,344-byte serialized database. |
| Lua 5.4.8 | Interpreter and bytecode compiler, coroutines, modules, sorting and temporary files |
| zlib 1.3.1 | Deflate, inflate, gzip, dictionary and checksum checks |
| LZ4 1.10.0 | 36 block round trips, high compression and a 128 KiB file frame |
| Nokogiri 1.13.8 Gumbo | HTML parser and 64 tree comparisons against Clang |

```sh
python3 scripts/upstream.py --fetch
python3 scripts/upstream.py --sqlite-indexes
build/upstream/lua -E tests/upstream/queens.lua
build/upstream/indexes
```

`--fetch` downloads missing digest-pinned archives for the first four projects. Gumbo uses a separate local source tree. [Source manifests, flags and output](docs/APPLICATIONS.md)

## Testing and verification

```sh
ctest --test-dir build -j3 --output-on-failure
```

See the [verification guide](docs/TESTING.md) for dependencies and the full matrix. Each configuration below passed **58/58 suites** with zero skips.

| Environment | Host builds | Execution |
|---|---|---|
| [Ubuntu 24.04 x86-64](https://github.com/jonathannerd/IronC/actions/workflows/linux.yml) | GCC and Clang, Debug and Release · Clang ASan+UBSan | Native hosted programs and 36 static ELF programs per regular build |
| Apple M4 | Apple Clang, Debug and Release · ASan+UBSan | Darwin x86-64 via Rosetta · Linux x86-64 via Unicorn |

In the macOS run, the [assembler audit](docs/TESTING.md#evidence-for-compiler-3e87131) compared **334,211 decoded instructions** and branch destinations across 127 objects against Clang and llvm-objdump. Mixed IronC/Clang tests exercised both sides of the System V calling convention.

## C17 coverage

Supported examples include nested declarators, aggregate and variadic calls, designated initializers, VLAs, generic selections, bit-fields, complex numbers, atomics and x87 extended precision. The [C17 audit](docs/C17_CONFORMANCE.md) maps each area to source and tests.

### Known limitations and future work

Use trusted input. Diagnostics and library coverage are partial. The standalone linker supports a subset of static x86-64 ELF. The SQLite harness persists images through serialization with a test VFS. Future work includes broader constraint checking, global register allocation and additional runtime coverage. [Known limitations](docs/KNOWN_LIMITATIONS.md)

## Documentation

[Driver](docs/USAGE.md) · [Architecture](docs/ARCHITECTURE.md) · [Compiler internals](docs/INTERNALS.md) · [Design notes](docs/DESIGN.md) · [Worked examples](docs/INTERVIEW_GUIDE.md) · [Verification history](docs/STATUS.md) · [Release notes](docs/RELEASE_NOTES.md)

## License

IronC's original code is available under the [MIT license](LICENSE). External applications retain their [upstream licenses and notices](docs/APPLICATIONS.md#attribution-boundary).
