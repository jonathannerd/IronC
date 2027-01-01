# Applications built and executed

The [workload harness](../scripts/upstream.py) pins archive URLs and SHA-256 hashes. Local tests used digest-checked archives. The Linux workflow downloads them in a clean checkout. Only `--fetch` downloads missing archives. Extraction selects the required C files and headers. Each build uses a fresh directory, unmodified upstream sources and separately maintained [drivers](../tests/upstream/).

## Reproduce the hosted run

After [bootstrapping](SELF_HOSTING.md), run the following from the repository root. To use Stage 0 instead, set `stage=build/ironc`.

```sh
stage=$(tail -1 build/host.log)/stage3/ironc
python3 scripts/upstream.py "$stage" --fetch
python3 scripts/upstream.py "$stage" --sqlite-indexes
python3 scripts/upstream.py "$stage" --sqlite-changes
build/upstream/lua -E tests/upstream/queens.lua
build/upstream/sqlite
build/upstream/changes
demo=$(mktemp -d)
binary="$PWD/build/upstream/indexes"
(cd "$demo" && "$binary" save && "$binary" read)
```

On Ubuntu 24.04 x86-64, the hosted Stage 3 compiler built Lua, zlib, LZ4 and SQLite at both optimization levels. All four workloads ran as hosted programs and as static Linux ELF binaries on the native runner. The SQLite index and two-process reopen test passed in both configurations. The Session changeset test ran in the hosted configuration.

On macOS, hosted Stage 3 at compiler revision 3e87131 ran all four projects at -O0 and -O1 with `--verify-each -fintegrated-as`. The 55 upstream translation units per level exclude the extra drivers and SQLite extension configurations. Each case matched an independent Apple Clang x86-64 reference built with `-std=gnu17 -O0`. Hosted links use system startup, libc and libm. The macOS-hosted static Linux runs used the same hosted compiler, IronC's object writer and linker, libiron and Unicorn 2.1.4 at both levels.

| Project and source | Files and configuration | Executed evidence and scope |
|---|---|---|
| [Lua 5.4.8](https://www.lua.org/ftp/lua-5.4.8.tar.gz) | All 34 C files under src, with lua.c and luac.c linked as separate frontends. Include src. Hosted builds define `LUA_USE_POSIX` for loslib.c to use mkstemp. The harness checks that os.tmpname creates a file that can be removed. | Interpreter and bytecode compiler ran [queens](../tests/upstream/queens.lua) and [standalone](../tests/upstream/standalone.lua). Tested source and bytecode, closures, temporary files, UTC dates, modules, debug and formatting. A separate six-module embedded host ran calculations. The static runtime has no dynamic module loader or shell. |
| [zlib 1.3.1](https://zlib.net/fossils/zlib-1.3.1.tar.gz) | All 15 top-level C files plus upstream test/example.c. Include the root and set Z_HAVE_UNISTD_H. | Small and large inflate, gzip writes, reads and seeking, synchronization and dictionary tests matched. Combined static test also checks an 8,192-byte round trip and bad checksum. |
| [LZ4 1.10.0](https://codeload.github.com/lz4/lz4/tar.gz/refs/tags/v1.10.0) | lib/{lz4,lz4hc,lz4frame,lz4file,xxhash}.c with LZ4_DISABLE_DEPRECATE_WARNINGS and the lib include path. | [Driver](../tests/upstream/lz4.c) mixes repetitive and pseudorandom data. Default and HC codecs passed 36 block round trips across sizes 1–131,072. The file frame round trip compared all bytes and yielded XXH32 29816daf. |
| [SQLite 3.46.1](https://www.sqlite.org/2024/sqlite-amalgamation-3460100.zip) | sqlite3.c with matching sqlite3.h. THREADSAFE=0, OMIT_LOAD_EXTENSION, OS_OTHER=1 and OMIT_WAL, all with SQLITE_ prefix. Hosted adds SQLITE_WITHOUT_ZONEMALLOC. Static adds HAVE_LOCALTIME_R=1 and IRON_UTC. | A recursive query populated 1,000 rows. Index creation, delete and rollback, aggregation, self-join, JSON, version and integrity queries passed. Sum 500500, mean 500.5. Separate configurations below. |

### SQLite persistence

[The index workload](../tests/upstream/indexes.c) enables SQLITE_ENABLE_FTS5 and SQLITE_ENABLE_RTREE. It binds 100 UTF-8 titles and binary payloads, builds text and spatial indexes, tests a rollback and runs a combined text/spatial join and a moving window. One process serializes a 57,344-byte database. A fresh process deserializes it read-only. The harness checks both outputs, byte stability and SHA-256 `d6924cda27f1a8542729c85158c66ee2cb38350fadbf8f2950003698aa648fa8`.

```text
docs|100|400|6400FF00
phrase|33|1633
prefix|2|[Station] 002
region|16|632
join|[23,25,26,34,35,43,44,46,53,55,56]
window|1|1
window|42|162
window|100|394
ok
ok
```

The two final lines are rtreecheck and integrity_check. The [test VFS](../tests/upstream/sql_vfs.h) supports an in-memory database. The driver persists an exported image. This leaves normal disk VFS locking, journaling, concurrent writers and crash recovery untested. A separate [Session workload](../tests/upstream/changes.c) enables SQLITE_ENABLE_SESSION and SQLITE_ENABLE_PREUPDATE_HOOK to capture, apply, abort on conflict and invert changes. Both hosted levels passed.

### Rebuild with static tools

```sh
python3.12 scripts/upstream.py "$stage" --linux --tools build
python3.12 scripts/upstream.py "$stage" --linux --tools build --sqlite-indexes
guest=$(tail -1 build/elf.log)/stage3
python3.12 scripts/upstream.py "$stage" --guest-stage "$guest" --check-partial --sqlite-indexes --guest-opt=-O1
python3.12 scripts/elf_runner.py --large --files build/upstream/indexes-guest-O1
```

The first two commands cross-compile, then run the static programs natively on Linux x86-64 or through the available runner. The third build uses the previous [ELF bootstrap](SELF_HOSTING.md) and emulates the actual Stage 3 compiler, archiver and linker. The final playback is a single in-memory run. The preceding harness is responsible for the two-process check. At -O1 the guest's 3,800,648-byte sqlite3.o matched the hosted cross-compiler byte for byte. Archive and partial links both produced the same 3,655,744-byte executable. Guest compilation took 121.32 seconds under a 600-second limit. With `--guest-opt=-O0` the same test took 199.48 seconds, matched a 10,093,496-byte object and produced identical 9,939,008-byte images through both link paths. Both guest executions passed the two-process test. These functional runs are excluded from the timing comparison.

## Additional parser

The separate [Gumbo harness](../scripts/gumbo.py) built the unmodified [Nokogiri 1.13.8 Gumbo fork](https://github.com/sparklemotion/nokogiri/tree/v1.13.8/gumbo-parser) from the local macOS 27 SDK. All 17 src/*.c files and [the driver](../tests/gumbo.c) used `-I` pointing at src, `-fvoid-return --verify-each`, platform assembly and hosted linking. Both levels matched 64 parsed trees and printed `greeting: A & B (2 items)`. The reference issued pointer-to-enum size warnings in error.c and parser.c. This optional SDK copy is version-identified and lacks the four archives' digest pin.

```sh
python3 scripts/gumbo.py "$stage" --src /path/to/nokogiri/gumbo-parser/src
build/html
```

## Attribution boundary

No downloaded libraries, SDK sources or application binaries are shipped. The tested sources carry their own notices. Lua's lua.h has the Lua.org and PUC-Rio permission and copyright notice. zlib.h records the zlib terms and origin restrictions. The LZ4 library and xxHash headers contain BSD two-clause notices. SQLite's amalgamation contains copyright disclaimers. The Gumbo headers identify Google, Craig Barnes and Apache 2.0. Preserve applicable notices and review redistribution terms before packaging any of those projects. The supplied acceptance pack is unchanged from the IronC starter project at 43702f4. IronC’s original code is available under the [MIT license](../LICENSE).
