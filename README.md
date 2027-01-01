# IronC

**A self-hosting C compiler and static x86-64 toolchain, written in C17.**

IronC takes C source through macro expansion, a typed syntax tree, a scalar SSA optimizer and a handwritten x86-64 encoder. It can write ELF64 or Mach-O objects. Its Linux path includes an assembler, archiver, static linker, startup code and a small C runtime.

[Explore the compiler](docs/explorer.html) · [Reproduce self-hosting](docs/SELF_HOSTING.md) · [Run SQLite](docs/APPLICATIONS.md) · [Inspect the evidence](docs/TESTING.md) · [Release notes](docs/RELEASE_NOTES.md)

**0.1.0-rc.1** is a local portfolio candidate. Hosted x86-64 binaries were tested on Apple Silicon through Rosetta. Static Linux binaries ran under Unicorn. Native Linux and GCC verification remain pending.

| What was verified | Result |
|---|---|
| Hosted self-compilation | Stages 2 and 3 matched byte for byte across 16 compiler objects and the executable. |
| Independent ELF toolchain | Three generations reproduced all 44 compared artifacts. Each passed 160 compile, link and execution checks plus one rejection. |
| Reliability | 58/58 suites passed separately in Release, Debug and ASan+UBSan. The ABI checks include 28 mixed IronC/Clang ELF executions. |
| Applications | Lua 5.4.8, zlib 1.3.1, LZ4 1.10.0, SQLite 3.46.1 and Nokogiri 1.13.8's Gumbo parser ran at both optimization levels. |

## Build and run

Use an LP64 POSIX host with a C17 compiler, CMake 3.20+, Python 3 and an x86-64 system linker and runtime. On Apple Silicon use Xcode command-line tools and Rosetta. On Linux use an x86-64 host. The [test guide](docs/TESTING.md) lists optional verification dependencies.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
build/ironc -O1 --verify-each -fintegrated-as examples/queens.c -o build/queens
build/queens
```

Expected output is `1 0 0 2 10 4 40 92`. To install into a private, movable prefix including the optional static runtime, run

```sh
python3 scripts/runtime.py build
cmake --install build --prefix "$PWD/build/prefix"
build/prefix/bin/ironc --version
```

## See a program become machine code

Open [docs/explorer.html](docs/explorer.html) in a browser from the checkout. The standalone page contains real, precomputed compiler output for seven checked programs and a rejected assignment. Choose **Integer optimization → Compare → Assembly** to see the two versions side by side. Regenerate with `python3 scripts/explore.py`. Passing a source path builds a custom inspection page without running that program.

The [first example](explorer/examples/mix.c) computes 187 for input five.

```c
unsigned mix(unsigned x) {
    unsigned y = x * 33u;
    if (1) return (y ^ 17u) + 7u;
    return 0;
}
```

At -O1 the branch disappears. The multiplication uses an immediate operand. The last instruction here keeps the low 32 bits and clears the upper half.

```asm
movq %r8, %rax
imulq $33, %rax
movl %eax, %eax
```

```sh
build/ironc --dump-tokens explorer/examples/mix.c
build/ironc --dump-ast explorer/examples/mix.c
build/ironc -O1 --emit-ssa explorer/examples/mix.c
build/ironc -O1 --dump-ir --optimization-report explorer/examples/mix.c
build/ironc -O1 --dump-cfg explorer/examples/mix.c
build/ironc -O1 -S explorer/examples/mix.c -o build/mix.s
```

## Architecture

```mermaid
flowchart LR
  A[C source] --> B[Lexer and preprocessor] --> C[Parser and typed AST]
  C --> D[IronIR] --> E[CFG and SSA at O1]
  E --> F[Local register allocation] --> G[x86-64 assembly]
  D -->|O0| G
  G --> H[Integrated assembler]
  H --> I[ELF64] --> J[iron-ld and libiron]
  H --> K[Mach-O] --> L[System linker]
  I --> L
```

The frontend supports a [C17 subset](docs/C17_CONFORMANCE.md) with C99 and C11 modes, nested declarators, aggregate and variadic calls, designated initialization, VLAs, bit-fields, generic selections, atomics, complex arithmetic and x87 extended precision. The optimizer constructs pruned SSA, propagates constants along executable edges, moves safe loop invariants and resolves phi copies before allocation.

**Hosted** builds use platform startup, libc and the system link driver. Integrated assembly removes the external assembler. Add `-v` to inspect the boundary. IronC handles preprocessing and C translation for every candidate file.

**Static Linux** builds use IronC's own startup, objects, archive and linker. After the runtime step above, build a standalone executable with

```sh
build/ironc -O1 -fintegrated-as --linux-static --ld=build/iron-ld examples/queens.c build/libiron.a -o build/queens-linux
```

Run `build/queens-linux` on Linux x86-64. On this Mac the [emulator setup](docs/SELF_HOSTING.md#static-linux-route) enables `python3.12 scripts/elf_runner.py build/queens-linux`.

## Reproduce the results

```sh
ctest --test-dir build -j3 --output-on-failure
scripts/verify-bootstrap.sh >build/host.log
stage=$(tail -1 build/host.log)/stage3/ironc
python3 scripts/upstream.py "$stage" --fetch
python3 scripts/upstream.py "$stage" --sqlite-indexes
build/upstream/lua -E tests/upstream/queens.lua
build/upstream/indexes
```

Stage 0 is host-built. Every subsequent compiler is built by its predecessor in a fresh directory. The verifier executes programs with each generation and compares all Stage 2/3 products. The [independent ELF workflow](docs/SELF_HOSTING.md) also rebuilds the assembler, linker and runtime.

`--fetch` retrieves missing pinned sources. The SQLite runner checks FTS5, R*Tree, joins, window functions, rollback and integrity. It transfers a 57,344-byte serialized database between processes using a test VFS. The [application guide](docs/APPLICATIONS.md) gives exact configurations and output.

## Performance

![Measured runtime and code size for eight deterministic C workloads](docs/results.svg)

Over five measured runs on an Apple M4 under Rosetta, the combined workload took **820.37 ms at -O0** and **268.67 ms at -O1**. Apple Clang -O1 took **94.11 ms**. Direct operand selection cut optimized code bytes by 15.2% on the kernels and 9.3% on the compiler itself relative to 69a7c2f.

```sh
python3 benchmarks/run.py --self-build --out build/timing.json
python3 benchmarks/chart.py build/timing.json build/timing.svg
```

See [method and raw samples](docs/BENCHMARKS.md) for timing variation, memory use, exact flags and scope.

## Limits and next steps

Use trusted inputs. This is an experimental subset with partial diagnostics, library coverage and floating-point environment support. The static linker handles selected ELF relocations. There is no dynamic loader, general Linux userland or production hardening. See [known limitations](docs/KNOWN_LIMITATIONS.md).

The next validation step is native Linux CI. Future work includes broader C17 diagnostics, global register allocation and more library coverage. See the [release checklist](docs/RELEASE_CHECKLIST.md) for priorities and [attribution notes](docs/APPLICATIONS.md#attribution-boundary) for distribution boundaries.

[Driver](docs/USAGE.md) · [Architecture](docs/ARCHITECTURE.md) · [Internals](docs/INTERNALS.md) · [Optimizations](docs/OPTIMIZATIONS.md) · [Design notebook](docs/DESIGN.md) · [Interview guide](docs/INTERVIEW_GUIDE.md) · [Test history](docs/STATUS.md)
