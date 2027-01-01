# IronC 0.1.0-rc.1

**Release candidate** · Compiler sources at 3e87131. A pre-1.0 version reflects the experimental language, library and platform boundaries.

## Highlights

- Hosted self-compilation reaches Stage 3 with a byte-identical Stage 2 compiler and 16 matching objects. The separate static toolchain reproduces 44 artifacts across three ELF generations.
- Direct integer operands and compact literals reduce the self-built compiler's code section by 9.3% at -O1 relative to 69a7c2f. [Measurements and flags](BENCHMARKS.md) include the Clang comparison.
- Expanded tokens, typed AST, IR, SSA, CFG, assembly and pass reports are inspectable in the driver and [offline explorer](explorer.html).
- Independent integer rounding checks, atomic boolean tests, immediate-encoding regressions and randomized equivalence tests supplement the supplied acceptance pack.
- [Executed workloads](APPLICATIONS.md) cover Lua, SQLite, zlib, LZ4 and a local copy of the Nokogiri Gumbo parser.

## Platforms and installation

Verified locally on an Apple M4 with Apple Clang 21 and Darwin 27. Generated hosted x86-64 code ran through Rosetta. Linux x86-64 static ELF ran under Unicorn 2.1.4. Native Linux and GCC results await CI. The full [verification matrix](TESTING.md) includes clean Release, Debug and ASan+UBSan builds.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
python3 scripts/runtime.py build
cmake --install build --prefix "$PWD/build/prefix"
build/prefix/bin/ironc --version
build/prefix/bin/ironc -O1 -fintegrated-as examples/queens.c -o build/queens
build/queens
```

The runtime step supplies the optional static Linux archive. The installed prefix includes bin/ironc, bin/iron-as, bin/iron-ld, libexec/ironc/ironc, target headers, startup assembly and, when built, lib/libiron.a. Move the directory as a unit. See [driver options](USAGE.md) and [known limitations](KNOWN_LIMITATIONS.md).

## Distribution

Original project code is provided under the [MIT license](../LICENSE). See the [application notices](APPLICATIONS.md#attribution-boundary) for external workloads. Build from source using the commands above.
