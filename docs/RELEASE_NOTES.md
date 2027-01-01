# IronC 0.1.0

[Explore eight programs](https://jonathannerd.github.io/IronC/) · [Verification](TESTING.md) · [Driver reference](USAGE.md)

IronC is a self-hosting compiler for a C17 subset. The toolchain includes a scalar SSA optimizer, x86-64 code generator, integrated assembler, ELF64 and Mach-O object writers, static Linux linker and freestanding runtime. This is a source release.

## Highlights

- **Self-hosting.** IronC built three successive generations on native Linux x86-64. Stages 2 and 3 produced byte-identical compiler executables and 16 matching objects. A separate ELF bootstrap reproduced 44 artifacts across all three generations under Unicorn.
- **Verification.** All 58 suites passed without skips in GCC and Clang Debug and Release builds and a Clang ASan+UBSan build on Ubuntu 24.04. Independent checks cover mixed-compiler calls, instruction encoding, malformed input and seeded generated programs.
- **Performance.** Over five runs of eight kernels on an Apple M4 under Rosetta, IronC's median runtime fell from 820.37 ms at -O0 to 268.67 ms at -O1, a 3.05× speedup. Clang -O1 took 94.11 ms. The [benchmark report](BENCHMARKS.md) includes raw samples, flags and code sizes for compiler revision 3e87131.
- **Applications.** Hosted and static tests exercised Lua 5.4.8, SQLite 3.46.1, zlib 1.3.1 and LZ4 1.10.0. Two processes saved and reopened a 57,344-byte SQLite database with FTS5 and R*Tree indexes. A separate hosted macOS test compared 64 HTML trees using Nokogiri's Gumbo parser. See [workloads and build flags](APPLICATIONS.md).

## Platforms and installation

Use a C17 toolchain, CMake 3.20+, Python 3.10+ and an x86-64 system linker. The tested environments are Ubuntu 24.04 x86-64 and Apple Silicon macOS with Xcode command-line tools and Rosetta. Linux ELF execution on macOS uses Unicorn 2.1.4.

```sh
git clone --branch v0.1.0 https://github.com/jonathannerd/IronC.git
cd IronC
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
python3 scripts/runtime.py build
cmake --install build --prefix "$PWD/build/prefix"
build/prefix/bin/ironc --version
build/prefix/bin/ironc -O1 -fintegrated-as examples/queens.c -o build/queens
build/queens
```

Expect `IronC 0.1.0 (x86-64)` and `1 0 0 2 10 4 40 92`. The runtime step supplies the optional static archive. Move the installed prefix as a unit to keep the tools, headers, startup code and archive together.

## Reproduce the bootstrap

After installing the [test prerequisites](TESTING.md), run these commands from the checkout.

```sh
ctest --test-dir build -j3 --output-on-failure
scripts/verify-bootstrap.sh
```

The script builds fresh generations and compares the Stage 2 and 3 objects and executables within the same build. Paths, flags and platform linkers can change hashes across machines. The [static Linux procedure](SELF_HOSTING.md#static-linux-route) independently rebuilds the compiler, assembler, linker and runtime.

## Scope and distribution

Use trusted inputs. The C17 implementation and standard library are partial. IronC targets x86-64, and its own linker handles a subset of static ELF. The explorer displays precomputed traces. See [known limitations](KNOWN_LIMITATIONS.md).

The original project code is [MIT licensed](../LICENSE). Upstream applications and SDK sources are excluded from the distribution and retain their [own terms](APPLICATIONS.md#attribution-boundary).
