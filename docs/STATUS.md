# IronC verified state

The reproducible baseline at 8497f66 was built on Apple M4 with Apple Clang 21 and CMake. Hosted output is Darwin x86-64 via Rosetta. ELF output is Linux x86-64 tested with Unicorn 2.1.4 and bounded syscall hooks. Native Linux, Linux system libc, GCC and a Linux kernel were unavailable. Later changes and reruns appear below.

## Rebuild and demo

```sh
cmake -S . -B build-verified -DCMAKE_BUILD_TYPE=Release
cmake --build build-verified -j4 && ctest --test-dir build-verified -j4 --output-on-failure
build-verified/ironc -v acceptance/01_pipeline/answer.c -o build-verified/answer
build-verified/answer; echo $?    # 42
build-verified/queens-demo         # 1 0 0 2 10 4 40 92
python3 scripts/explore.py --compiler build-verified/ironc -o build-verified/explorer.html
BUILD=build-verified scripts/verify-bootstrap.sh >build-verified/boot.log
stage=$(tail -1 build-verified/boot.log)/stage3/ironc
python3 scripts/upstream.py "$stage" --out build-verified/upstream
build-verified/upstream/sqlite
build-verified/upstream/lua -E tests/upstream/queens.lua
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
python3.12 scripts/linux_bootstrap.py build-verified >build-verified/elf-boot.log
python3.12 scripts/guest_checks.py "$(head -1 build-verified/elf-boot.log)/stage3"
python3.12 scripts/upstream.py "$stage" --linux --tools build-verified --out build-verified/upstream
python3.12 scripts/elf_runner.py --large build-verified/upstream/sqlite-linux
python3.12 scripts/elf_runner.py build-verified/upstream/compress-linux
```

## Bootstrap evidence

- Hosted Stage 0 uses Apple Clang. Stages 1–3 compiled all 15 compiler C units with the preceding compiler at -O1 --verify-each -fintegrated-as. Each ran queens with status 92 and passed the same fixed and independent configurations as Stage 0. The 15 Stage 2 and 3 objects matched byte for byte. All three executable SHA-256 digests were 113dae215d05d0619cb8de3ceaff1a1a9795f409b86562328bcbdc6ecc75369d. External components were the platform link driver, linker, SDK startup support, libSystem and Rosetta. The earlier 1/7 and 5/7 mixed builds were partial.
- Linux Stage 1 was cross-built by hosted IronC, iron-as and iron-ld. Stages 2 and 3 ran the previous ELF tools in Unicorn. Python orchestrated the processes and supplied in-memory files. Each compiled 25 C units including 15 compiler units and eight runtime units, assembled two .s files, archived libiron.a and linked three tools. All 31 products matched across the three stages. Compiler digest f853e2fdb382fedfb024f8ef202a469cfd6bc1ebc5c3550705eeabb1e8fa47fe. This configuration changes IRON_HEADERS to include and defines IRON_COMPILE_ONLY. It has no subprocess launcher. Each stage passed 14 compile-link-run tests and one failed-output preservation test. Stage 3 also passed 19 supplied source groups and four diagnostic checks per level, -O0 and -O1, plus IR folding inspection. The standalone and integrated object outputs matched in each run.
- Commands and per-generation logs are under the unique bootstrap directories printed by the scripts. Hosted and ELF identities are separate claims. No system assembler or system linker participated in the freestanding bootstrap.

## Test ledger at 8497f66

| Check | Result |
|---|---|
| Release and ASan/UBSan CTest | 12/12 groups each, zero failures or skips |
| Unchanged acceptance suite on each hosted generation | 28/28 default -O0, 24/24 through level 5 at -O1, 28/28 integrated -O1. The four level 6 cases explicitly select their own flags. |
| Independent hosted tests | 116 checks each at -O0, -O1 and integrated -O1 per generation, including threaded integer atomics and bidirectional Clang ABI |
| Stage 3 differential vs Clang x86-64 | 1,000 distinct programs at -O1 with integrated assembly and verification, seeds 7000–7999, 6,000 input pairs. Another 128 two-unit programs at both levels, seeds 97128–97255. |
| Constant and optimizer checks | 1,050 literal encodings matched Clang. 65,536 input pairs matched the independent arithmetic model at each level. |
| Damaged inputs under sanitizers | 4,096 mutations, 3,809 diagnosed, 287 accepted, no crashes, timeouts or sanitizer findings. Some mutations remain valid. |
| Object encoders | 172,342 decoded instructions and branch targets matched Clang across 83 objects. Standalone tools passed 14 rejection checks plus archive and image comparisons. |
| Linux execution under emulation | 18 programs × 2 levels × 4 assembler/linker combinations passed. 72 iron-ld image payloads matched LLD. Eight mixed Clang ELF runs passed in both ABI directions. Five runtime ELF tests passed. |
| Hosted Stage 3 real projects | 55/55 unmodified C units at each level, outputs matched Clang. Gumbo added 17/17 library objects per level and matched 64 trees plus demo. |
| Standalone project runs | LZ4 + zlib core and SQLite each matched expected output as Linux ELF at both levels, four runs total. |

```sh
python3 scripts/compare.py "$stage" --flag=-O1 --flag=--verify-each --flag=-fintegrated-as --seed 7000 --count 1000 --jobs 4
python3 tests/differential.py "$stage" --count 128 --seed 97128 --jobs 4
python3 tests/tools.py build-verified "$stage"
python3.12 tests/elf_abi.py build-verified "$stage"
python3 scripts/gumbo.py "$stage" --output build-verified/html
python3.12 scripts/linux.py build-verified --integrated --native-link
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

## Subsequent changes

Local variable-length arrays now work with multiple dimensions, pointer arithmetic, typedefs, declaration-time side effects and dynamic sizeof. The former blocker `int f(int n){int a[n]; a[0]=42; return a[0];}` returns 42 when called with 3. The stack verifier checks lexical lifetime at control-flow joins. Debug CTest passed 12/12 groups with 129 independent checks per configuration. See tests/vla.c.
