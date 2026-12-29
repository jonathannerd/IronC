# IronC verified state

The end-to-end release checkpoint at 12de2ca was built on Apple M4 with Apple Clang 21 and CMake. Hosted output is Darwin x86-64 via Rosetta. ELF output is Linux x86-64 tested with Unicorn 2.1.4 and bounded syscall hooks. Native Linux, Linux system libc, GCC and a Linux kernel were unavailable.

A follow-up at 2d620b9 fixed an x87 complex division failure and passed all 20 Release CTest groups in build-range. The earlier program dividing a value with both components equal to 2^12000 by itself returned a non-unit result at -O1 while Clang returned 1. The fix scales by a common exact power of two. tests/complex.c retains this case and tests/complex.py now matches Clang on 2,560 complex results at each level, including 1,280 executed operations.

Atomic operations now cover naturally aligned integer and pointer loads, stores, exchange and compare-exchange, flags, scaled pointer increments, integer add/subtract and bitwise updates. All valid explicit order requests receive sequential consistency. The tests cover four host threads and adjacent bytes around narrow objects. The initial extension missed a header dependency, inspected the wrong output for assembly and emitted the operand-size and lock prefixes in a different order. These issues were fixed and the checks rerun.

## Rebuild and demo

```sh
cmake -S . -B build-tls -DCMAKE_BUILD_TYPE=Release
cmake --build build-tls -j4 && ctest --test-dir build-tls -j4 --output-on-failure
build-tls/ironc -v acceptance/01_pipeline/answer.c -o build-tls/answer
build-tls/answer; echo $?    # 42
build-tls/queens-demo         # 1 0 0 2 10 4 40 92
python3 scripts/explore.py --compiler build-tls/ironc -o build-tls/explorer.html
BUILD=build-tls scripts/verify-bootstrap.sh >build-tls/boot.log
stage=$(tail -1 build-tls/boot.log)/stage3/ironc
python3 scripts/upstream.py "$stage" --out build-tls/upstream
build-tls/upstream/sqlite
build-tls/upstream/lua -E tests/upstream/queens.lua
```

Add `--fetch` to the upstream command if the four archives are absent from build/vendor. Source URLs and verified digests are in scripts/upstream.py. Third-party project source stays in ignored build directories. The in-memory SQL demo creates a table and index, rolls back a deletion, runs an aggregate and a self-join, extracts JSON and checks database integrity.

```text
1000|500500|500.5|row-0001|row-1000
0|199|99699
1|200|99900
2|200|100100
3|200|100300
4|200|100500
IronC|3.46.1
ok
```

## Independent Linux route

Unicorn is optional and installed only in build/emulator. The guest filesystem is virtual and limited to the supplied files. The freestanding runtime uses single-threaded allocation and I/O, with a subset of formatting and other libc functions. The normal build, hosted tests and hosted bootstrap do not require it.

```sh
# Only when the local emulator is absent
python3.12 -m pip --isolated install --no-deps --only-binary=:all: --target "$PWD/build/emulator" unicorn==2.1.4
python3.12 scripts/linux_bootstrap.py build-tls >build-tls/elf-boot.log
python3.12 scripts/guest_checks.py "$(head -1 build-tls/elf-boot.log)/stage3"
python3.12 scripts/upstream.py "$stage" --guest-stage "$(head -1 build-tls/elf-boot.log)/stage3" --out build-tls/upstream
python3.12 scripts/upstream.py "$stage" --linux --tools build-tls --out build-tls/upstream
python3.12 scripts/elf_runner.py --large build-tls/upstream/sqlite-linux
python3.12 scripts/elf_runner.py build-tls/upstream/compress-linux
python3.12 scripts/elf_runner.py --large build-tls/upstream/lua-guest-O1
python3.12 scripts/elf_runner.py build-tls/upstream/lua-linux 'print(math.sqrt(1764))'
```

The guest-built Lua program runs N-queens, table sorting, error recovery, UTF-8, floating math, collection and a coroutine. It prints the following lines.

```text
Lua 5.4	1 0 0 2 10 4 40 92
pi=3.141592653590	1.4142135623731
item-042	22	42	ok
```

## Bootstrap evidence

- Hosted Stage 0 uses Apple Clang. The full generation suite ran under build-tls. Stages 1–3 compiled all 16 compiler C units with the preceding compiler at -O1 --verify-each -fintegrated-as. Each ran queens with status 92 and passed the same fixed and independent configurations as Stage 0. The 16 Stage 2 and 3 objects matched byte for byte. All three executable SHA-256 digests were 721b1fb052ffb92d56405c75407b5fa77bf79102b7fa42c1006cc85522029b6d. External components were the platform link driver, linker, SDK startup support, libSystem and Rosetta. The earlier 1/7 and 5/7 mixed builds were partial.
- Linux Stage 1 was cross-built by hosted IronC, iron-as and iron-ld. Stages 2 and 3 ran the previous ELF tools in Unicorn. Python orchestrated the processes and supplied in-memory files. Each compiled 26 C units including 16 compiler units and eight runtime units, assembled three .s files, archived libiron.a and linked three tools. All 33 products matched across the three stages. Compiler digest 603e4edc5f92488bb6c8b31aaf7ecaf15db728f36f583139178a99ff7d877ac9. This configuration changes IRON_HEADERS to include and defines IRON_COMPILE_ONLY. It has no subprocess launcher. Each stage passed 36 compile-link-run tests and one failed-output preservation test. Stage 3 also passed 19 supplied source groups and four diagnostic checks per level, -O0 and -O1, plus IR folding inspection. The standalone and integrated object outputs matched in each run.
- Commands and per-generation logs are under the unique bootstrap directories printed by the scripts. Hosted and ELF identities are separate claims. No system assembler or system linker participated in the freestanding bootstrap.

## Test ledger

| Check | Result |
|---|---|
| Release and ASan/UBSan CTest | 20/20 groups each, zero failures or skips |
| Unchanged acceptance suite on each hosted generation | 28/28 default -O0, 24/24 through level 5 at -O1, 28/28 integrated -O1. The four level 6 cases explicitly select their own flags. |
| Independent hosted tests | 222 checks each at -O0, -O1 and integrated -O1 per generation, including threaded integer atomics and bidirectional Clang ABI |
| Stage 3 differential vs Clang x86-64 at 7c55832 | 1,000 distinct programs at -O1 with integrated assembly and verification, seeds 12000–12999, 6,000 input pairs. Another 128 distinct two-unit programs at both levels, seeds 97768–97895. |
| Constant and optimizer checks | 1,050 binary32 and binary64 literal encodings matched Clang. The x87 suite matched all 2,558 results at each level, including 944 runtime operations. 65,536 input pairs matched the independent arithmetic model at each level. |
| Complex arithmetic and TLS | Per hosted generation, 2,304 complex results per level and 12 TLS diagnostics plus four TLS object checks. Stage 0 and Stage 3 each passed 20 Linux TLS executions and two cross-unit storage mismatch rejections. |
| Numeric runtime | 3,484 math results per level. Exact bit comparisons for splitting, scaling, rounding, remainder and square root. Largest sampled transcendental error was two ulps. All 258 string conversions and end positions per level matched, plus 14,837 bytes of formatted output. For subnormal %a, the test computes the Linux spelling independently of Darwin. |
| Damaged inputs under sanitizers | 4,096 mutations, 3,809 diagnosed, 287 accepted, no crashes, timeouts or sanitizer findings. Some mutations remain valid. |
| Object encoders | 296,137 decoded instructions and branch targets matched Clang across 101 objects. Standalone tools passed 22 rejection checks plus archive and image comparisons. |
| Linux execution under emulation | Eight mixed Clang ELF runs passed in both ABI directions. Nine runtime ELF tests and eight buffered-write tests passed. At e56278f, 18 programs × 2 levels × 4 assembler/linker combinations passed and 72 iron-ld image payloads matched LLD. |
| Hosted Stage 3 real projects | 55/55 unmodified C units at each level, outputs matched Clang. Gumbo added 17/17 library objects per level and matched 64 trees plus demo. |
| Standalone project runs | Compression, embedded Lua and SQLite matched their expected Linux ELF output at both levels, six runs total. At 7c55832 the Stage 3 ELF compiler produced 28 Lua and 12 compression objects per level identical to hosted cross-compilation. The guest linker built each archive and linked the drivers. Both workloads passed at both optimization levels. |

```sh
python3 scripts/compare.py "$stage" --flag=-O1 --flag=--verify-each --flag=-fintegrated-as --seed 12000 --count 1000 --jobs 4
python3 tests/differential.py "$stage" --count 128 --seed 97768 --jobs 4
python3 tests/tools.py build-tls "$stage"
python3.12 tests/elf_abi.py build-tls "$stage"
python3.12 tests/tls.py build-tls "$stage"
python3 tests/complex.py "$stage" scripts/clang-x86
python3 scripts/gumbo.py "$stage" --output build-tls/html
python3.12 scripts/linux.py build-tls --integrated --native-link
# Repeat the last command dropping either or both switches for the other three combinations
cmake -S . -B build-san -DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -g -fno-sanitize-recover=all"
cmake --build build-san -j4 && ctest --test-dir build-san -j3 --output-on-failure
python3 tests/malformed.py build-san/ironc 4096
```

The Linux comparison uses installed NDK LLD 21 and Apple Clang as independent tools. Object comparisons use llvm-objdump. The mixed ABI, reference, sanitizer and stage-0 builds are the only C compilations delegated to a host compiler. Generated candidate C always goes through IronC.

## Workload boundaries

- Lua 5.4.8, 34 objects. Both source and luac output printed `1 0 0 2 10 4 40 92 352 724` and then `10000 001234 3141` with tabs. The static host opens six modules from 27 unmodified units and accepts a trusted Lua chunk as its optional argument. Its runtime lacks the full I/O, OS, package and debug modules. No Lua conformance claim.
- zlib 1.3.1, 15 objects with Z_HAVE_UNISTD_H. Upstream example covers compression, dictionary handling, gzip, seeking and recovery. LZ4 1.10.0, five objects with LZ4_DISABLE_DEPRECATE_WARNINGS. 36 block round trips and a 128 KiB frame, XXH32 29816daf. The freestanding workload uses only the compression cores, checks 8,192-byte round trips and rejects corrupted data.
- SQLite 3.46.1 amalgamation, one object. SQLITE_THREADSAFE=0, SQLITE_OMIT_LOAD_EXTENSION, SQLITE_OS_OTHER=1, SQLITE_OMIT_WAL, hosted SQLITE_WITHOUT_ZONEMALLOC, and freestanding SQLITE_OMIT_LOCALTIME. IronC and the Clang reference both use native x87 long double with the original SQLite type selection. The test-only VFS has no persistent storage. No upstream full test suite, disk database, extension loading or general thread safety claim.
- Local Nokogiri 1.13.8 Gumbo fork from the Command Line Tools SDK. IronC used -fvoid-return. Clang emitted two upstream pointer-to-enum warnings. The demo prints `greeting: A & B (2 items)`.

## Recent implementation changes

- UTF-8 identifiers and universal character names resolve across preprocessing, scopes and ELF or Mach-O symbols. Trigraph translation precedes line splicing and digraph spelling is retained for macro operations. Tests cover LF, CR and CRLF. The inline linkage tests include a shared header and bidirectional calls and function addresses with Clang.
- Complex float, double and long double include conversions, arithmetic, static initializers, compound updates, variadic calls and returns. The library supplies constructors, projections and conjugation. Nonfinite recovery and extreme mixed magnitudes remain incomplete.
- Linux local-exec thread storage supports definitions, cross-file references, alignment and template relocations. Standalone startup now lives in runtime/start.s. A disassembly comparison initially misidentified the relaxed branch offsets before call main as a call mismatch. It now checks the target instruction index and the PLT relocation separately. Switching FS in a freestanding program tests two contexts. Darwin TLS, dynamic TLS and a thread library are unavailable.

The hosted demo binaries from the verified generation are in build-tls/upstream. The release compiler and explorer snapshot are in build-tls. The Stage 3 tests below use the stage variable set by the rebuild commands above. On Linux replace the Clang wrapper with cc.

```sh
python3 tests/dynamic.py "$stage" "$PWD/scripts/clang-x86" 64
python3 tests/unicode.py "$stage" "$PWD/scripts/clang-x86"
python3.12 tests/streams.py build-tls "$stage"
python3 tests/extended.py "$stage" "$PWD/scripts/clang-x86"
python3.12 tests/numeric_runtime.py build-tls "$PWD/scripts/clang-x86" "$stage"
```

- Extended floating arithmetic uses 16-byte aligned snapshots, native x87 arithmetic and software constant evaluation with 64 significand bits. Mixed Clang tests cover variadics, stacked arguments and scalar, wrapped and union returns on both targets. The opt-in -mlong-double-64 flag changes this ABI.
- The ELF compiler originally ran out of memory compiling Lua lvm.c. Live-in pruning, a single SSA renaming pass and earlier arena reclamation cut the phi count from 2,873 to 543. The optimized object shrank from 1,499,456 to 319,344 bytes. The guest rebuilt both levels within the same 64 MiB heap limit. See DESIGN.md for timings.
- The C-locale runtime supports nonlocal jumps, clock queries, frexp, ldexp, fmod, pow, elementary functions, strtof, strtod, strtold and real formatting. Clock hooks expose the emulator host's wall and process CPU clocks. No general locale or floating environment support.
- Local variable-length arrays include nested dimensions, pointer arithmetic, typedefs, declaration-time side effects and dynamic sizeof. Array parameter bounds use function-prototype scopes and run at entry in definitions. The former blocker `int f(int n){int a[n]; a[0]=42; return a[0];}` returns 42 when called with 3. The IR verifier checks stack lifetimes at joins.
- O1 now packs fixed frames, recycles block-local spill homes and replaces suitable integer arithmetic with shifts and masks. Each optimization level matched the updated Python model for all 65,536 pairs of byte inputs. The CFG builder indexes block labels. See DESIGN.md for measurements.
- Wide and UTF-prefixed literals support adjacent tokens and universal character names. At both levels 8,108 bytes covering 512 scalars in four encodings matched the external compiler and Python. Eight malformed sequences were diagnosed. The target headers now include the fixed, least and fast integer families, constants, limits and format macros.
- The new runtime uses x86-64 memory operations with a portable C implementation for hosted tests. It supports opt-in full buffering on regular output files. A test with 10,000 individual byte writes issued eight writes overall. Injected short writes, failed flushes, retries and failed closes were checked at both optimization levels. Call fclose or exit to flush explicitly buffered streams. The minimal startup stub exits directly after main. It does not call exit for the program.
- The first attempted emulated rebuild timed out compiling parse.c after 90 seconds. With buffered guest assembly output and native memory routines it rebuilt the object byte-identically within that same limit. The first Stage 3 retry encountered the same timeout under heavy concurrent emulation. The clean rerun compiled parse.c in 48.36 and 29.87 seconds in Stages 2 and 3. SQLite also hit the initial short wall timeout. Both Linux SQLite binaries passed after allowing 180 seconds for large demos with the same 1.5 billion instruction cap.

## Known limits and next steps

A remaining C17 gap is aggregate atomics. Ordinary record copies cannot be used to implement atomic operations. The current parser rejects this source with a diagnostic limiting atomic types to integers and pointers.

```sh
printf '%s\n' 'struct P { int x, y; }; _Atomic(struct P) pair;' >build-tls/atomic-record.c
build-tls/ironc --target=x86_64-linux-gnu -fintegrated-as -c build-tls/atomic-record.c -o build-tls/atomic-record.o
```

Start with naturally aligned, padding-free records fitting one machine word. Add cross-thread tests for torn reads and compare-exchange failure. Other gaps include _Noreturn, complete standard headers, special values in complex arithmetic, full function specifier constraints, dynamic linking and language modes beyond the C17 subset. GNU extensions are limited. Strict C90, C99, C11 and C23 modes need independent diagnostics and positive tests.

Continue at the latest verified checkpoint. Keep native Linux, kernel, libc and GCC testing open. Expand the freestanding library and standalone linker, test more upstream projects and measure optimization changes. The broader roadmap includes graph coloring, loop and interprocedural optimization, vectorization, PGO, LTO, DWARF, static analysis, sanitizer instrumentation and Linux AArch64. Later targets include macOS ARM64, Windows x86-64, RISC-V and WebAssembly.
