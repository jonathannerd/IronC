# Known limitations

The local release candidate has no open P0 failure in the [tested matrix](TESTING.md). Its most important remaining validation gap is native Linux x86-64 with GCC and Clang. ELF execution under Unicorn covers real generated instructions and a bounded syscall model. Kernel loading, native signals, dynamic linking and glibc behavior still need the [Linux jobs](../.github/workflows/linux.yml).

## Frontend and language

- The supported dialects are C99, C11 and C17 subsets. The [audit](C17_CONFORMANCE.md) lists partial diagnostics, implementation choices and test paths. There is no blanket support for GNU dialects, system SDK headers, C90, C23 or every inline and function-specifier constraint.
- Source characters and identifiers use a limited character model. Unicode normalization and a general execution character set conversion layer are absent. Unsupported pragmas may be diagnosed.
- Long double defaults to x87 extended storage. Binary64 mode changes the calling convention. Mixing units compiled with different choices is unsafe.
- Dynamic floating-point rounding and exception state are unsupported. A small reproducer is a source file containing `#pragma STDC FENV_ACCESS ON` followed by `int main(void){return 0;}`. `build/ironc -c file.c` diagnoses the unsupported request. Extending this would require representing floating environment effects in the IR and guarding folding and motion. It is outside this release.
- Complex arithmetic has gaps around nonfinite inputs and extreme ratios. Independent scaling and root models validate specific sampled domains. No general correct-rounding guarantee is made for libm.

## Target, optimization and runtime

- Code generation targets x86-64 with LP64 and System V conventions. On Darwin the hosted route needs platform linking and an x86-64 runtime. Apple Silicon runs the generated binaries via Rosetta. There is no native arm64 backend.
- O1 prioritizes scalar optimization. Local allocation leaves stack traffic on calls and loop edges. Functions exceeding 1,024 basic blocks bypass the dense SSA analysis. Requesting an SSA snapshot of such a function fails with a diagnostic. There is no vectorizer, LTO, PGO or general DWARF producer.
- The standalone assembler accepts the project's AT&T subset. The static ELF linker supports selected x86-64 relocation and section types. Shared objects, arbitrary linker scripts, a dynamic loader and Mach-O linking are outside its scope.
- TLS is ELF local-exec. The static runtime initializes the initial thread. There is no C thread library or scheduler. Large atomics are limited. Selected 16-byte operations require `-mcx16`, writable aligned memory and CPU support.
- Bundled declarations and freestanding implementations are partial. The runtime assumes the C locale and UTC, with limited multibyte handling. It lacks a shell and full POSIX, libc and libm coverage. The test SQLite VFS serializes in-memory databases. It provides no ordinary disk database service.

## Operational boundaries

Use trusted inputs. The compiler, linker and emulator have finite resource limits and do not form a security sandbox. The installed driver expects the prefix layout created by CMake. The build-tree compiler embeds a header path. Moving the source tree requires a rebuild. Output replacement is staged, but an interruption between renaming an object and its dependency file can leave them inconsistent.

The offline explorer executes no code in the browser. Its generator runs only the repository examples by default. Custom files are compiled for inspection only. The static page contains the source and dumps, so review snapshots before sharing.
