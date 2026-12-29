# IronC verified state

The latest release build at 4d0ea72 was built on Apple M4 with Apple Clang 21 and CMake. Hosted output is Darwin x86-64 via Rosetta. ELF output is Linux x86-64 tested with Unicorn 2.1.4 and bounded syscall hooks. Native Linux, Linux system libc, GCC and a Linux kernel were unavailable.

## Rebuild and demo

```sh
cmake -S . -B build-checked -DCMAKE_BUILD_TYPE=Release
cmake --build build-checked -j4 && ctest --test-dir build-checked -j4 --output-on-failure
build-checked/ironc -v acceptance/01_pipeline/answer.c -o build-checked/answer
build-checked/answer; echo $?    # 42
build-checked/queens-demo         # 1 0 0 2 10 4 40 92
python3 scripts/explore.py --compiler build-checked/ironc -o build-checked/explorer.html
BUILD=build-checked scripts/verify-bootstrap.sh >build-checked/boot.log
stage=$(tail -1 build-checked/boot.log)/stage3/ironc
python3 scripts/upstream.py "$stage" --out build-checked/upstream
build-checked/upstream/sqlite
build-checked/upstream/lua -E tests/upstream/queens.lua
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
python3.12 scripts/linux_bootstrap.py build-checked >build-checked/elf-boot.log
python3.12 scripts/guest_checks.py "$(head -1 build-checked/elf-boot.log)/stage3"
python3.12 scripts/upstream.py "$stage" --guest-stage "$(head -1 build-checked/elf-boot.log)/stage3" --out build-checked/upstream
python3.12 scripts/upstream.py "$stage" --linux --tools build-checked --out build-checked/upstream
python3.12 scripts/elf_runner.py --large build-checked/upstream/sqlite-linux
python3.12 scripts/elf_runner.py build-checked/upstream/compress-linux
```

## Bootstrap evidence

- Hosted Stage 0 uses Apple Clang. The full generation suite ran under build-current. The fresh build-checked bootstrap produced identical Stage 3 objects and executable with the newer runtime and headers. Stages 1–3 compiled all 15 compiler C units with the preceding compiler at -O1 --verify-each -fintegrated-as. Each ran queens with status 92 and passed the same fixed and independent configurations as Stage 0. The 15 Stage 2 and 3 objects matched byte for byte. All three executable SHA-256 digests were c9c1224ca68d61be89d0cab396345a8ae706daab2011a2ff84b96606fd5e1b60. External components were the platform link driver, linker, SDK startup support, libSystem and Rosetta. The earlier 1/7 and 5/7 mixed builds were partial.
- Linux Stage 1 was cross-built by hosted IronC, iron-as and iron-ld. Stages 2 and 3 ran the previous ELF tools in Unicorn. Python orchestrated the processes and supplied in-memory files. Each compiled 25 C units including 15 compiler units and eight runtime units, assembled three .s files, archived libiron.a and linked three tools. All 32 products matched across the three stages. Compiler digest 68236444e4445c3292140308f13a5eddac89edf4dc8083034446ea9723fdab91. This configuration changes IRON_HEADERS to include and defines IRON_COMPILE_ONLY. It has no subprocess launcher. Each stage passed 22 compile-link-run tests and one failed-output preservation test. Stage 3 also passed 19 supplied source groups and four diagnostic checks per level, -O0 and -O1, plus IR folding inspection. The standalone and integrated object outputs matched in each run.
- Commands and per-generation logs are under the unique bootstrap directories printed by the scripts. Hosted and ELF identities are separate claims. No system assembler or system linker participated in the freestanding bootstrap.

## Test ledger

| Check | Result |
|---|---|
| Release and ASan/UBSan CTest | 15/15 groups each, zero failures or skips |
| Unchanged acceptance suite on each hosted generation | 28/28 default -O0, 24/24 through level 5 at -O1, 28/28 integrated -O1. The four level 6 cases explicitly select their own flags. |
| Independent hosted tests | 161 checks each at -O0, -O1 and integrated -O1 per generation, including threaded integer atomics and bidirectional Clang ABI |
| Stage 3 differential vs Clang x86-64 | 1,000 distinct programs at -O1 with integrated assembly and verification, seeds 8000–8999, 6,000 input pairs. Another 128 distinct two-unit programs at both levels, seeds 97256–97383. |
| Constant and optimizer checks | 1,050 literal encodings matched Clang. 65,536 input pairs matched the independent arithmetic model at each level. |
| Damaged inputs under sanitizers | 4,096 mutations, 3,809 diagnosed, 287 accepted, no crashes, timeouts or sanitizer findings. Some mutations remain valid. |
| Object encoders | 195,653 decoded instructions and branch targets matched Clang across 86 objects. Standalone tools passed 14 rejection checks plus archive and image comparisons. |
| Linux execution under emulation | Eight mixed Clang ELF runs passed in both ABI directions. Eight runtime ELF tests and eight buffered-write tests passed. At 8497f66, 18 programs × 2 levels × 4 assembler/linker combinations passed and 72 iron-ld image payloads matched LLD. |
| Hosted Stage 3 real projects | 55/55 unmodified C units at each level, outputs matched Clang. Gumbo added 17/17 library objects per level and matched 64 trees plus demo. |
| Standalone project runs | LZ4 + zlib core and SQLite each matched expected output as Linux ELF at both levels, four runs total. The Stage 3 ELF compiler also produced 12 compression objects per level identical to hosted cross-compilation. The guest linker archived both libraries, linked the driver and passed both full-output runs. |

```sh
python3 scripts/compare.py "$stage" --flag=-O1 --flag=--verify-each --flag=-fintegrated-as --seed 8000 --count 1000 --jobs 4
python3 tests/differential.py "$stage" --count 128 --seed 97256 --jobs 4
python3 tests/tools.py build-checked "$stage"
python3.12 tests/elf_abi.py build-checked "$stage"
python3 scripts/gumbo.py "$stage" --output build-checked/html
python3.12 scripts/linux.py build-checked --integrated --native-link
# Repeat the last command dropping either or both switches for the other three combinations
cmake -S . -B build-san -DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -g -fno-sanitize-recover=all"
cmake --build build-san -j4 && ctest --test-dir build-san -j3 --output-on-failure
python3 tests/malformed.py build-san/ironc 4096
```

The Linux comparison uses installed NDK LLD 21 and Apple Clang as independent tools. Object comparisons use llvm-objdump. The mixed ABI, reference, sanitizer and stage-0 builds are the only C compilations delegated to a host compiler. Generated candidate C always goes through IronC.

## Workload boundaries

- Lua 5.4.8, 34 objects. Both source and luac output printed `1 0 0 2 10 4 40 92 352 724` and then `10000 001234 3141` with tabs. The script checks recursion, table sorting, collection, error handling and coroutines.
- zlib 1.3.1, 15 objects with Z_HAVE_UNISTD_H. Upstream example covers compression, dictionary handling, gzip, seeking and recovery. LZ4 1.10.0, five objects with LZ4_DISABLE_DEPRECATE_WARNINGS. 36 block round trips and a 128 KiB frame, XXH32 29816daf. The freestanding workload uses only the compression cores, checks 8,192-byte round trips and rejects corrupted data.
- SQLite 3.46.1 amalgamation, one object. SQLITE_THREADSAFE=0, SQLITE_OMIT_LOAD_EXTENSION, SQLITE_OS_OTHER=1, SQLITE_OMIT_WAL, hosted SQLITE_WITHOUT_ZONEMALLOC, freestanding SQLITE_OMIT_LOCALTIME, and -mlong-double-64. Clang reference uses LONGDOUBLE_TYPE=double. The test-only VFS has no persistent storage. No upstream full test suite, disk database, extension loading or general thread safety claim.
- Local Nokogiri 1.13.8 Gumbo fork from the Command Line Tools SDK. IronC used -fvoid-return. Clang emitted two upstream pointer-to-enum warnings. The demo prints `greeting: A & B (2 items)`.

## Recent implementation changes

The hosted demo binaries from the verified generation are in build-current/upstream. The release compiler and explorer snapshot are in build-checked. The Stage 3 tests below use the stage variable set by the rebuild commands above. On Linux replace the Clang wrapper with cc.

```sh
python3 tests/dynamic.py "$stage" "$PWD/scripts/clang-x86" 64
python3 tests/unicode.py "$stage" "$PWD/scripts/clang-x86"
python3.12 tests/streams.py build-checked "$stage"
```

- Local variable-length arrays include nested dimensions, pointer arithmetic, typedefs, declaration-time side effects and dynamic sizeof. Array parameter bounds use function-prototype scopes and run at entry in definitions. The former blocker `int f(int n){int a[n]; a[0]=42; return a[0];}` returns 42 when called with 3. The IR verifier checks stack lifetimes at joins.
- O1 now packs fixed frames, recycles block-local spill homes and replaces suitable integer arithmetic with shifts and masks. Each optimization level matched the updated Python model for all 65,536 pairs of byte inputs. The CFG builder indexes block labels. See DESIGN.md for measurements.
- Wide and UTF-prefixed literals support adjacent tokens and universal character names. At both levels 8,108 bytes covering 512 scalars in four encodings matched the external compiler and Python. Eight malformed sequences were diagnosed. The target headers now include the fixed, least and fast integer families, constants, limits and format macros.
- The new runtime uses x86-64 memory operations with a portable C implementation for hosted tests. It supports opt-in full buffering on regular output files. A test with 10,000 individual byte writes issued eight writes overall. Injected short writes, failed flushes, retries and failed closes were checked at both optimization levels. Call fclose or exit to flush explicitly buffered streams. The minimal startup stub exits directly after main. It does not call exit for the program.
- The first attempted emulated rebuild timed out compiling parse.c after 90 seconds. With buffered guest assembly output and native memory routines it rebuilt the object byte-identically within that same limit. The first Stage 3 retry encountered the same timeout under heavy concurrent emulation. The clean rerun compiled parse.c in 48.36 and 29.87 seconds in Stages 2 and 3. SQLite also hit the initial short wall timeout. Both Linux SQLite binaries passed after allowing 180 seconds for large demos with the same 1.5 billion instruction cap.

## Known limits and next steps

The principal ABI gap is native extended long double. Reproduce the diagnostic in the build directory.

```sh
printf '%s\n' 'long double f(long double x) { return x + 1.0L; }' >build-checked/extended.c
build-checked/ironc --target=x86_64-linux-gnu -fintegrated-as -c build-checked/extended.c -o build-checked/extended.o
```

Begin with 16-byte aligned storage for the 80-bit x87 format, exact parsing at 64 bits of significand, and a bidirectional Clang test for a stack argument and an ST0 return. Currently the opt-in binary64 mode changes the ABI. Other gaps include complex arithmetic, thread-local storage, general atomic types and orders, universal names in identifiers, full inline linkage rules, full standard header coverage and full language modes beyond the existing C17 subset. GNU extensions are limited. Strict C90, C99, C11 and C23 modes need independent diagnostics and positive tests.

Continue at the latest verified checkpoint. Keep native Linux, kernel, libc and GCC testing open. Expand the freestanding library and standalone linker, test more upstream projects and measure optimization changes. The broader roadmap includes graph coloring, loop and interprocedural optimization, vectorization, PGO, LTO, DWARF, static analysis, sanitizer instrumentation and Linux AArch64. Later targets include macOS ARM64, Windows x86-64, RISC-V and WebAssembly.
