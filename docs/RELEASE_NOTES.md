# IronC 0.1.0-rc.1

**Local portfolio candidate** · Compiler sources at 3e87131. A pre-1.0 version reflects the experimental language, library and platform boundaries. No tag, push, publication or deployment is part of this candidate.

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

## Prior to publication

Run the native Linux matrix and deep workflow on the intended revision. Review any discrepancies against the [checklist](RELEASE_CHECKLIST.md). The repository contains no project license file. The owner should decide licensing and review [third-party notices](APPLICATIONS.md#attribution-boundary) and acceptance-pack distribution rights. With authorization, select the final revision, tag it, publish the source and optionally serve the precomputed explorer. Keep test archives, SDK sources and build directories out of a distribution.
