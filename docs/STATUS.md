# IronC verified state

The end-to-end release checkpoint at 56c214c was built on Apple M4 with Apple Clang 21 and CMake. Hosted output is Darwin x86-64 via Rosetta. ELF output is Linux x86-64 tested with Unicorn 2.1.4 and bounded syscall hooks. Native Linux, Linux system libc, GCC and a Linux kernel were unavailable.

IronC builds its compiler, assembler, linker and runtime through three generations. Its Linux tools have compiled and run the Lua interpreter and bytecode compiler, the zlib example, LZ4 file operations and SQLite queries. Release checkpoint 69ecdc7 also passed 37/37 tests in build-c17, including C17 identifier-list definitions. The latest work covers declaration layout, 64-bit bit-fields, reachability of static definitions, ELF zero-fill storage and buffered I/O. See [design notes](DESIGN.md) for implementation details and measurements.

## Rebuild and demo

```sh
cmake -S . -B build-bss -DCMAKE_BUILD_TYPE=Release
cmake --build build-bss -j4 && ctest --test-dir build-bss -j4 --output-on-failure
build-bss/ironc -v acceptance/01_pipeline/answer.c -o build-bss/answer
build-bss/answer; echo $?    # 42
build-bss/queens-demo         # 1 0 0 2 10 4 40 92
python3 scripts/explore.py --compiler build-bss/ironc -o build-bss/explorer.html
BUILD=build-bss scripts/verify-bootstrap.sh >build-bss/boot.log
stage=$(tail -1 build-bss/boot.log)/stage3/ironc
python3 scripts/upstream.py "$stage" --out build-bss/upstream
build-bss/upstream/sqlite
build-bss/upstream/lua -E tests/upstream/queens.lua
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
python3.12 scripts/linux_bootstrap.py build-bss >build-bss/elf-boot.log
python3.12 scripts/guest_checks.py "$(head -1 build-bss/elf-boot.log)/stage3"
python3.12 scripts/upstream.py "$stage" --guest-stage "$(head -1 build-bss/elf-boot.log)/stage3" --out build-bss/upstream
python3.12 scripts/upstream.py "$stage" --guest-stage "$(head -1 build-bss/elf-boot.log)/stage3" --project sqlite --out build-bss/upstream
python3.12 scripts/upstream.py "$stage" --linux --tools build-bss --out build-bss/upstream
python3.12 scripts/elf_runner.py --large build-bss/upstream/sqlite-guest-O1
python3.12 scripts/elf_runner.py --large --files build-bss/upstream/lz4-guest-O1
python3.12 scripts/elf_runner.py --large --files build-bss/upstream/lua-cli-guest-O1 -E -e " $(cat tests/upstream/standalone.lua)"
python3.12 scripts/elf_runner.py build-bss/upstream/compress-linux
python3.12 scripts/elf_runner.py --large build-bss/upstream/lua-guest-O1
python3.12 scripts/elf_runner.py build-bss/upstream/lua-linux 'print(math.sqrt(1764))'
```

The larger demo enables FTS5 and R*Tree. The saved binaries in build-align/upstream were generated with the hosted and ELF Stage 3 compilers at 3929b0a using the driver in 2adf4b3. Run either guest binary without arguments to build the database and query it in memory. The workload script exercises save and read in separate processes.

```sh
python3.12 scripts/elf_runner.py --large --files build-align/upstream/indexes-guest-O1
python3 scripts/upstream.py "$stage" --sqlite-indexes --out build-bss/upstream
python3.12 scripts/upstream.py "$stage" --linux --tools build-bss --sqlite-indexes --out build-bss/upstream
python3.12 scripts/upstream.py "$stage" --guest-stage "$(head -1 build-bss/elf-boot.log)/stage3" --sqlite-indexes --out build-bss/upstream
```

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

The saved SQLite demo in build-arena/upstream/sqlite-guest-O1 includes the UTC date row shown under workload boundaries. The Lua CLI, luac and LZ4 guest artifacts from 7a27e44 are in build-scaled/upstream. The commands above create a new set in build-bss/upstream. The optional SQLite compilation is substantially larger than the other guest builds. It gets a separate 640 MiB heap, 96 MiB per file and a ten-minute watchdog for the amalgamation.

The guest-built Lua program runs N-queens, table sorting, error recovery, UTF-8, floating math, collection and a coroutine. It prints the following lines.

```text
Lua 5.4	1 0 0 2 10 4 40 92
pi=3.141592653590	1.4142135623731
item-042	22	42	ok
```

## Bootstrap evidence

- Hosted Stage 0 uses Apple Clang. The full generation suite ran under build-bss. Stages 1–3 compiled all 16 compiler C units with the preceding compiler at -O1 --verify-each -fintegrated-as. Each ran queens with status 92 and passed the same fixed and independent configurations as Stage 0. The 16 Stage 2 and 3 objects matched byte for byte. All three executable SHA-256 digests were 71a77d472516a73c18e16ad7773f73512c5d7dae83d7f4291999b55543b7d15f. External components were the platform link driver, linker, SDK startup support, libSystem and Rosetta. The earlier 1/7 and 5/7 mixed builds were partial.
- Linux Stage 1 was cross-built by hosted IronC, iron-as and iron-ld. Stages 2 and 3 ran the previous ELF tools in Unicorn. Python orchestrated the processes and supplied in-memory files. Each compiled 30 C units including 16 compiler units and twelve runtime units, assembled three .s files, archived libiron.a and linked three tools. All 37 products matched across the three stages. Compiler digest cf820b964927734565a26cb55f35b20fb0b18e7d23bc92f0e809bf69a428fa16. This configuration changes IRON_HEADERS to include and defines IRON_COMPILE_ONLY. It has no subprocess launcher. Each stage passed 70 compile-link-run tests and one failed-output preservation test. Stage 3 also passed 19 supplied source groups and four diagnostic checks per level, -O0 and -O1, plus IR folding inspection, two reproducible dates and rejection of a malformed epoch. The standalone and integrated object outputs matched in each run.
- Commands and per-generation logs are under the unique bootstrap directories printed by the scripts. Hosted and ELF identities are separate claims. No system assembler or system linker participated in the freestanding bootstrap.

## Test ledger

| Check | Result |
|---|---|
| Release and ASan/UBSan CTest | 37/37 Release, 35/35 sanitized at 3929b0a, zero failures or skips |
| Unchanged acceptance suite on each hosted generation | 28/28 default -O0, 24/24 through level 5 at -O1, 28/28 integrated -O1. The four level 6 cases explicitly select their own flags. |
| Independent hosted tests | 255 checks each at -O0, -O1 and integrated -O1 per generation, including threaded atomics and bidirectional Clang ABI |
| Additional hosted checks per generation | 2,220 switch results and 3,924 integer condition bytes at each level. CX16 passed ten executions including four-thread updates, register preservation and bidirectional Clang calls, plus three rejections. Five predefined macro executions, four pragma executions and 17 related diagnostics passed. The declaration suite checked 68 type orderings and 120 rejections. Each level also matched 384 mixed-width bit-fields before and after updates across 48 record layouts and rejected seven invalid fields. Each level checked 1,028 indexed reads and 3,072 arithmetic results plus a spill case. Each precision mode and level matched 27 signed classification results and 2,430 relational predicates with the same Clang long double configuration. |
| Stage 3 differential vs Clang x86-64 at 7a27e44 | 1,000 distinct programs at -O1 with integrated assembly and verification, seeds 15000–15999, 6,000 input pairs. Another 128 distinct two-unit programs at both levels, seeds 98152–98279. |
| Constant and optimizer checks | 1,050 binary32 and binary64 literal encodings matched Clang. The x87 suite matched all 2,558 results at each level, including 944 runtime operations. 65,536 input pairs matched the independent arithmetic model at each level. |
| Complex arithmetic and TLS | Per hosted generation, 2,560 complex results per level and 12 TLS diagnostics plus four TLS object checks. Stage 0 passed 20 Linux TLS executions and two cross-unit storage mismatch rejections. |
| Numeric runtime | 3,484 math results per level. Exact bit comparisons for splitting, scaling, rounding, remainder and square root. Largest sampled transcendental error was two ulps. All 258 string conversions and end positions per level matched, plus 14,837 bytes of formatted output. For subnormal %a, the test computes the Linux spelling independently of Darwin. |
| Damaged inputs under sanitizers at 3929b0a | 4,096 mutations, 3,828 diagnosed and 268 accepted. Another 2,048 advanced mutations yielded 1,977 diagnostics and 71 successful compilations. No crashes, timeouts or sanitizer findings. Some mutations remain valid. |
| Object encoders | 317,322 decoded instructions and branch targets matched Clang across 122 objects. 44 branch layouts passed. Standalone tools passed 38 rejection checks plus archive, weak symbol and image comparisons. |
| Linux execution under emulation | 12 mixed Clang ELF runs in both ABI directions, ten runtime ELF tests, 24 stream and termination runs, 1,218 UTC dates per level. Each level also covered 51 aligned allocations and a nested arena test. At 9efc0e8, 18 programs × 2 levels × 4 assembler/linker combinations passed and 72 iron-ld image payloads matched LLD. |
| Formatted input | 14 string and file checks at both levels. All 256 generated records per level matched Clang with read sizes 1, 37 and 4,096. The three chunk sizes reuse the same inputs. Integer conversion separately checked 534 inputs across four narrow and wide functions per level. |
| Hosted Stage 3 real projects at 3929b0a | 55/55 unmodified C units at each level, outputs matched Clang. Gumbo added 17/17 library objects per level and matched 64 trees plus demo. |
| Cross-built Linux applications at 3929b0a | At each level, compression cores, all zlib units and example, complete LZ4 library, embedded Lua and SQLite matched full output. The original Lua CLI also ran source and bytecode produced by the upstream luac program. |
| Stage 3 ELF applications at 7a27e44 | Per level, 12 compression objects, 16 zlib objects, six LZ4 objects and 35 Lua objects including test drivers matched hosted cross-compilation byte for byte. These 69 object comparisons include overlapping source units from different workloads. The guest linker built the archives and executables. Both levels passed, including independent decompression of foo.gz, the Lua CLI and luac. |
| ELF zero-fill storage at 56c214c | Eight TLS and BSS runs across two assemblers, two linkers and two levels. A pure BSS load and two mixed GOT tests passed. Five invalid directives preserved the destination. The first board comparison placed LLD's orphan BSS before the GOT. Specifying BSS last in tests/layout.ld gave 72 matching payloads and executions with iron-ld. |
| Indexed SQLite at 3929b0a | At both levels the Clang, hosted, cross-built and guest-built programs produced the same 57,344-byte serialized database and reopened it read-only. Both guest objects matched hosted cross-compilation, including both driver objects. SQLite compilation took 261.54 s at -O1 and 473.43 s at -O0, with 393,924,608 and 324,448,256 peak mapped bytes respectively. Objects were 5,037,928 and 10,104,104 bytes. These are single runs with concurrent tests. |
| Stage 3 ELF SQLite at 60085e5 | The original guest attempt at 7a27e44 timed out in the compiler after 600 seconds. The new arena completed -O1 in 200.90 seconds, peaking at 338,132,992 mapped bytes. The -O0 build took 295.38 seconds and peaked at 282,341,376 bytes. The -O1 and -O0 objects of 5,408,392 and 9,507,328 bytes and both drivers matched hosted cross-compilation. The guest archive, link, SQL results and integrity check passed at both levels. |

```sh
python3 scripts/compare.py "$stage" --flag=-O1 --flag=--verify-each --flag=-fintegrated-as --seed 15000 --count 1000 --jobs 4
python3 tests/differential.py "$stage" --count 128 --seed 98152 --jobs 4
python3 tests/tools.py build-bss "$stage"
python3.12 tests/elf_abi.py build-bss "$stage"
python3.12 tests/tls.py build-bss "$stage"
python3 tests/complex.py "$stage" "$PWD/scripts/clang-x86"
python3 tests/switches.py "$stage" "$PWD/scripts/clang-x86"
python3 tests/conditions.py "$stage"
python3 tests/predefined.py "$stage"
python3 tests/pragmas.py "$stage"
python3 tests/declarations.py "$stage" "$PWD/scripts/clang-x86"
python3 tests/addressing.py "$stage"
python3 tests/bitfields.py "$stage" "$PWD/scripts/clang-x86"
python3 tests/retention.py "$stage" "$PWD/scripts/clang-x86"
python3.12 tests/bss.py build-bss "$stage"
python3 tests/classification.py "$stage" "$PWD/scripts/clang-x86"
python3.12 tests/process.py build-bss "$stage"
python3.12 tests/arena.py build-bss "$stage"
python3.12 tests/scan.py build-bss "$PWD/scripts/clang-x86" "$stage"
python3 tests/cx16.py "$stage"
python3.12 tests/calendar.py build-bss "$stage"
python3 scripts/gumbo.py "$stage" --output build-bss/html
python3.12 scripts/linux.py build-bss --integrated --native-link
# Repeat the last command dropping either or both switches for the other three combinations
cmake -S . -B build-san -DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -g -fno-sanitize-recover=all"
cmake --build build-san -j4 && ctest --test-dir build-san -j3 --output-on-failure
python3 tests/malformed.py build-san/ironc 4096 --seed 37288 --jobs 3
python3 tests/malformed.py build-san/ironc 2048 --advanced --seed 58192 --jobs 3
```

The Linux comparison uses installed NDK LLD 21 and Apple Clang as independent tools. Object comparisons use llvm-objdump. The mixed ABI, reference, sanitizer and stage-0 builds are the only C compilations delegated to a host compiler. Generated candidate C always goes through IronC.

## Workload boundaries

- Lua 5.4.8, 34 objects. Both source and luac output printed `1 0 0 2 10 4 40 92 352 724` and then `10000 001234 3141` with tabs. The six-module embedded host accepts a trusted Lua chunk as its optional argument. The separate static CLI opens the standard modules including I/O, OS, package and debug. It ran tests/upstream/standalone.lua directly and as 1,810 bytes of luac bytecode, including a line-buffered writer and simultaneous reader. There is no shell, popen support or dynamic module loader. The emulator models signal registration without asynchronous signal delivery. No Lua conformance claim.
- zlib 1.3.1, 15 objects with Z_HAVE_UNISTD_H. Upstream example covers compression, dictionary handling, gzip, seeking and recovery. LZ4 1.10.0, five objects with LZ4_DISABLE_DEPRECATE_WARNINGS. 36 block round trips and a 128 KiB frame, XXH32 29816daf. A separate core-only workload checks 8,192-byte round trips and rejects corrupted data. The original 1.5 billion instruction allowance was insufficient for unoptimized LZ4 high compression. The isolated file workloads have a four billion instruction cap.
- SQLite 3.46.1 amalgamation, one object. SQLITE_THREADSAFE=0, SQLITE_OMIT_LOAD_EXTENSION, SQLITE_OS_OTHER=1, SQLITE_OMIT_WAL, hosted SQLITE_WITHOUT_ZONEMALLOC, and freestanding HAVE_LOCALTIME_R=1 since 3a54713. Both optimization levels now exercise UTC localtime on leap day 2000 and one second past signed 32-bit time. The Linux output adds `2000-02-29 00:00:00|2038-01-19 03:14:08` before the version line. IronC and the Clang reference both use native x87 long double with the original SQLite type selection. The test-only VFS has no persistent storage. No upstream full test suite, disk database, extension loading or general thread safety claim.
- Local Nokogiri 1.13.8 Gumbo fork from the Command Line Tools SDK. IronC used -fvoid-return. Clang emitted two upstream pointer-to-enum warnings. The demo prints `greeting: A & B (2 items)`.

## Recent implementation changes

- At 1a28150 the 16-byte atomic suite passed 100 runs of 4 × 6,000 compare-exchange increments. Test code checks complementary halves and the caller’s RBX. CX16 storage must be writable even for an atomic load. The compiler rejects these records by default. See tests/cx16.py for the flags and ABI partners.
- At 7ae035e the 128-key dispatch benchmark reduced ELF text from 9,523 to 4,662 bytes for consecutive keys and 5,529 for keys spaced 101 apart. See scripts/switch_cost.py and DESIGN.md for timing samples and the intermediate size regression.
- At 7c8013a the previously rejected `typedef int *P; P restrict p;` now works. Atomic and volatile types remain distinct for generic selections and pointer conversions. Both inhibit local promotion and unused-load deletion.
- Returning from main now runs atexit handlers before flushing output. quick_exit and _Exit bypass those steps. The separate registration lists each hold 32 callbacks. Weak references allow a library-free program to link with the same startup.

- Naturally aligned atomic integers, pointers, float, double and 1, 2, 4 or 8 byte records support load, store, exchange and compare-exchange. Valid memory orders receive sequential consistency. A 100-run host stress test at adb69bd completed 2.4 million updates per counter with four threads, including complementary record halves and floating updates. The tests include signed zero and NaN payloads.
- Direct calls to functions declared _Noreturn now terminate their IR path with a trap. At -O1 tests/noreturn.c loses the unreachable sentinel and exits with status 42. The assembler now shortens local branches on both targets. The 16 compiler units saved 27,088 ELF text bytes at 9037192. See DESIGN.md for conditions.

- UTF-8 identifiers and universal character names resolve across preprocessing, scopes and ELF or Mach-O symbols. Trigraph translation precedes line splicing and digraph spelling is retained for macro operations. Tests cover LF, CR and CRLF. The inline linkage tests include a shared header and bidirectional calls and function addresses with Clang.
- Complex float, double and long double include conversions, arithmetic, static initializers, compound updates, variadic calls and returns. The library supplies constructors, projections and conjugation. Nonfinite recovery and extreme mixed magnitudes remain incomplete.
- Linux local-exec thread storage supports definitions, cross-file references, alignment and template relocations. Standalone startup now lives in runtime/start.s. A disassembly comparison initially misidentified the relaxed branch offsets before call main as a call mismatch. It now checks the target instruction index and the PLT relocation separately. Switching FS in a freestanding program tests two contexts. Darwin TLS, dynamic TLS and a thread library are unavailable.

The hosted demo binaries and explorer snapshot at 3929b0a are in build-align. The release compiler at 56c214c is in build-bss. The Stage 3 tests below use the stage variable set by the rebuild commands above. On Linux replace the Clang wrapper with cc.

```sh
python3 tests/dynamic.py "$stage" "$PWD/scripts/clang-x86" 64
python3 tests/unicode.py "$stage" "$PWD/scripts/clang-x86"
python3.12 tests/streams.py build-bss "$stage"
python3 tests/extended.py "$stage" "$PWD/scripts/clang-x86"
python3.12 tests/numeric_runtime.py build-bss "$PWD/scripts/clang-x86" "$stage"
```

- Extended floating arithmetic uses 16-byte aligned snapshots, native x87 arithmetic and software constant evaluation with 64 significand bits. Mixed Clang tests cover variadics, stacked arguments and scalar, wrapped and union returns on both targets. The opt-in -mlong-double-64 flag changes this ABI.
- The ELF compiler originally ran out of memory compiling Lua lvm.c. Live-in pruning, a single SSA renaming pass and earlier arena reclamation cut the phi count from 2,873 to 543. The optimized object shrank from 1,499,456 to 319,344 bytes. The guest rebuilt both levels within the same 64 MiB heap limit. See DESIGN.md for timings.
- The C-locale runtime supports nonlocal jumps, clock queries, frexp, ldexp, fmod, pow, elementary functions, strtof, strtod, strtold and real formatting. Clock hooks expose the emulator host's wall and process CPU clocks. No general locale or floating environment support.
- Local variable-length arrays include nested dimensions, pointer arithmetic, typedefs, declaration-time side effects and dynamic sizeof. Array parameter bounds use function-prototype scopes and run at entry in definitions. The former blocker `int f(int n){int a[n]; a[0]=42; return a[0];}` returns 42 when called with 3. The IR verifier checks stack lifetimes at joins.
- O1 now packs fixed frames, recycles block-local spill homes and replaces suitable integer arithmetic with shifts and masks. Each optimization level matched the updated Python model for all 65,536 pairs of byte inputs. The CFG builder indexes block labels. See DESIGN.md for measurements.
- Wide and UTF-prefixed literals support adjacent tokens and universal character names. At both levels 8,108 bytes covering 512 scalars in four encodings matched the external compiler and Python. Eight malformed sequences were diagnosed. The target headers now include the fixed, least and fast integer families, constants, limits and format macros.
- The new runtime uses x86-64 memory operations with a portable C implementation for hosted tests. It supports full and line buffering, setbuf and redirected standard streams. A test with 10,000 individual byte writes issued eight writes overall. Injected short writes, failed flushes, retries and failed closes were checked at both optimization levels. Starting at 4e11790, normal return from main runs handlers before flushing pending output. No library is needed by programs that use neither facility.
- The first attempted emulated rebuild timed out compiling parse.c after 90 seconds. With buffered guest assembly output and native memory routines it rebuilt the object byte-identically within that same limit. The first Stage 3 retry encountered the same timeout under heavy concurrent emulation. The clean rerun compiled parse.c in 48.36 and 29.87 seconds in Stages 2 and 3. SQLite also hit the initial short wall timeout. Both Linux SQLite binaries passed after allowing 180 seconds for large demos with the same 1.5 billion instruction cap.

## Known limits and next steps

At 69ecdc7 the legacy declaration tests cover 135 rejections and bidirectional Clang calls at both levels. Clang 21 compiled the minimal C17 definition `int f(int); int f(i) _Bool i; {return i;}` with a low-bit mask, giving zero on f(4). IronC converts the nonzero incoming integer to one. tests/legacy_bool.c preserves the isolated case. The mixed ABI checks use boolean inputs in the common range.

Repeated designators can leave a stale relocation or part of the previous array value. This returns 7 with 69ecdc7 and zero with the Clang reference.

```sh
cat >build-c17/overwrite.c <<'EOF'
int n;
int *p[] = {[0]=&n,[0]=0};
struct R {int x[2];};
static struct R a={.x={1,2},.x={42}};
int main(void){struct R b={.x={1,2},.x={42}}; return (p[0]!=0)+2*(a.x[1]!=0)+4*(b.x[1]!=0);}
EOF
build-c17/ironc -O1 -fintegrated-as --verify-each build-c17/overwrite.c -o build-c17/overwrite
build-c17/overwrite; echo $?
```

Clear the overwritten subobject, remove covered relocations, and compare both storage durations at both levels. Other gaps include oversized atomics, time zones, special values in complex arithmetic, full function specifier constraints, dynamic linking and language modes beyond the C17 subset. GNU extensions are limited. Strict C90, C99, C11 and C23 modes need independent diagnostics and positive tests.

Continue at the latest verified checkpoint. Keep native Linux, kernel, libc and GCC testing open. Expand the freestanding library and standalone linker, test more upstream projects and measure optimization changes. The broader roadmap includes graph coloring, loop and interprocedural optimization, vectorization, PGO, LTO, DWARF, static analysis, sanitizer instrumentation and Linux AArch64. Later targets include macOS ARM64, Windows x86-64, RISC-V and WebAssembly.
