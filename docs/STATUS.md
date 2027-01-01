# IronC verified state

## 0.1.0-rc.1 · compiler 3e87131

On Apple M4 with Apple Clang 21, clean Release, Debug and ASan+UBSan each passed **58/58** CTest suites with zero skips. The sanitizer build processed 1,024 mutations from seed 94632 (956 diagnosed, 68 accepted) and 512 advanced mutations from 86864 (496 diagnosed, 16 accepted). No sanitizer reports, timeouts or crashes occurred. Accepted mutations can be valid.

Hosted stages 1–3 produced the same SHA-256, `c1162aa022940f41b40b7e4c83be4ae86806cb45e91264fcd861676afed13df5`. Stages 2 and 3 matched on all 16 compiler objects. For stages 0–3 individually, the supplied tests passed 28/28 at -O0, 24/24 selected through Level 5 at -O1, and 28/28 with integrated assembly and -O1. All three configurations passed the 259 independent checks. Stage 3 matched Apple Clang on 200 further generated programs (seeds 26000–26199, 1,200 inputs) and 64 two-unit programs (99560–99623, both levels). All four pinned applications, both SQLite extensions and the local Nokogiri Gumbo parser ran at both levels.

Under Unicorn 2.1.4 the ELF stages agreed across all 44 artifacts. Compiler SHA-256 was `737fe9bfb9ae490f0adbd5f5b3ccbf30817f73c51d8735f10e8781779a433b47`. Each stage passed 160 executions and a rejection. The final stage passed another 19 executions and four rejection checks per level, plus IR, timestamps, Make rules, forced includes and dependency checks. Logs are under the ignored build-portfolio, build-rc-dbg and build-rc-san directories. Native Linux and GCC remain unverified locally.

A second clean Release build in build-consumer reproduced the compiler byte for byte and passed all 58 suites. The installed tools compiled and executed N-queens on the host and under Unicorn. A direct link matched the explicit partial link. The four project workloads also ran as static ELF at both levels. At -O0 and -O1 the emulated Stage 3 compiler rebuilt SQLite with FTS5 and R*Tree in 199.48 and 121.32 seconds respectively under the original 600-second cap. Both matched hosted objects and ran the two-process persistence test. A final playback matched the hosted database reopen output exactly. See [applications](APPLICATIONS.md).

For immediate local playback in this checkout, run

```sh
build-consumer/prefix/bin/ironc --version
build-consumer/queens
build-portfolio/apps/lua -E tests/upstream/queens.lua
python3.12 scripts/elf_runner.py --large --files build-portfolio/apps/indexes-guest-O1
```

For a fresh checkout use the [quick start](../README.md) and [bootstrap commands](SELF_HOSTING.md). There is no open P0 in the tested scope. The next verification target is native Linux GCC and Clang. The [checklist](RELEASE_CHECKLIST.md) tracks outstanding external gates. The [offline explorer](explorer.html) includes seven programs checked at both levels and one expected error. The candidate uses the same compiler sources throughout this verification.

## Historical checkpoints

The release compiler at 77c9a86 was built on Apple M4 with Apple Clang 21 and CMake. Hosted output is Darwin x86-64 via Rosetta. ELF output is Linux x86-64 tested with Unicorn 2.1.4 and bounded syscall hooks. Native Linux, Linux system libc, GCC and a Linux kernel were unavailable.

IronC builds its compiler, assembler, linker and runtime through three generations. Its Linux tools have compiled and run the Lua interpreter and bytecode compiler, the zlib example, LZ4 file operations and SQLite queries. At 6dbad56 the compiler also rebuilt itself with Make. A simulated change to object.h rebuilt three units and a change to iron.h rebuilt all 16. Clean builds ran no recipes. Outputs were identical and the rebuilt compiler passed N-queens. At 115dd19, literal include names and multiline comments passed 42/42 suites in build-direct. See [design notes](DESIGN.md) for implementation details and measurements.

At 7754048, Release, Debug and ASan/UBSan each passed all 53 suites with no skips. The hosted Stage 3 compiler matched the reference output for Lua 5.4.8, zlib 1.3.1, LZ4 1.10.0 and SQLite 3.46.1 at both levels, 55 upstream objects per level. Both SQLite Session and the two-process FTS5 and R*Tree test passed at both levels, including the 57,344-byte database round trip. The Gumbo test passed with 17 library objects, a driver, a demo and 64 trees per level. All 256 four-way copy patterns matched Python and Clang across 2,304 outputs. The [design notes](DESIGN.md) record code size changes.

At 77c9a86 the hosted and ELF tools both reached Stage 3. The hosted compiler passed all four upstream projects at both levels in each of C99, C11 and C17 mode. The same compiler passed 55 Release suites after the math updates at 614843e. At 83e9a09 IronC also handles variably modified expression type names and postfix operations on variadic arguments. See the ledger below for the exact versions tested.

## Rebuild and demo

```sh
cmake -S . -B build-dialects -DCMAKE_BUILD_TYPE=Release
cmake --build build-dialects -j4 && ctest --test-dir build-dialects -j4 --output-on-failure
build-dialects/ironc -v acceptance/01_pipeline/answer.c -o build-dialects/answer
build-dialects/answer; echo $?    # 42
build-dialects/ironc -O1 --verify-each -fintegrated-as examples/queens.c -o build-dialects/queens-demo
build-dialects/queens-demo         # 1 0 0 2 10 4 40 92
python3 scripts/explore.py --compiler build-dialects/ironc -o build-dialects/explorer.html
BUILD=build-dialects scripts/verify-bootstrap.sh >build-dialects/boot.log
stage=$(tail -1 build-dialects/boot.log)/stage3/ironc
python3 scripts/upstream.py "$stage" --out build-dialects/apps
for mode in c99 c11 c17; do
    python3 scripts/upstream.py "$stage" --std "$mode" --out "build-dialects/stage3-$mode"
done
build-dialects/apps/sqlite
build-dialects/apps/lua -E tests/upstream/queens.lua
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
python3.12 scripts/linux_bootstrap.py build-dialects >build-dialects/elf-boot.log
python3.12 scripts/guest_checks.py "$(head -1 build-dialects/elf-boot.log)/stage3"
python3.12 scripts/upstream.py "$stage" --guest-stage "$(head -1 build-dialects/elf-boot.log)/stage3" --out build-dialects/apps
python3.12 scripts/upstream.py "$stage" --guest-stage "$(head -1 build-dialects/elf-boot.log)/stage3" --project sqlite --out build-dialects/apps
python3.12 scripts/upstream.py "$stage" --linux --tools build-dialects --out build-dialects/apps
python3.12 scripts/elf_runner.py --large build-dialects/apps/sqlite-guest-O1
python3.12 scripts/elf_runner.py --large --files build-dialects/apps/lz4-guest-O1
python3.12 scripts/elf_runner.py --large --files build-dialects/apps/lua-cli-guest-O1 -E -e " $(cat tests/upstream/standalone.lua)"
python3.12 scripts/elf_runner.py build-dialects/apps/compress-linux
python3.12 scripts/elf_runner.py --large build-dialects/apps/lua-guest-O1
python3.12 scripts/elf_runner.py build-dialects/apps/lua-linux 'print(math.sqrt(1764))'
```

The larger demo enables FTS5 and R*Tree. The saved optimized program in build-wio/upstream was built by ELF Stage 3 at 7754048. Its 4,354,120-byte SQLite object matched hosted cross-compilation. The archive and partial links produced identical 4,192,320-byte executables. The optimized compilation took 516.21 seconds under concurrent load. Two concurrent unoptimized attempts at 7754048 reached the 600-second watchdog. An isolated -O0 run using 83e9a09 Stage 3 in build-rc/upstream passed in 188.24 seconds with the same cap. The 10,093,496-byte object matched cross-compilation, both link paths produced the same 9,955,392-byte image, and separate processes exchanged a 57,344-byte database. Use `--guest-opt=-O0` to run that level alone. Run the optimized binary without arguments to build the database and query it in memory. The workload script exercises save and read in separate processes.

```sh
python3.12 scripts/elf_runner.py --large --files build-wio/upstream/indexes-guest-O1
python3 scripts/upstream.py "$stage" --sqlite-indexes --out build-dialects/apps
python3.12 scripts/upstream.py "$stage" --linux --tools build-dialects --sqlite-indexes --out build-dialects/apps
python3.12 scripts/upstream.py "$stage" --guest-stage "$(head -1 build-dialects/elf-boot.log)/stage3" --sqlite-indexes --check-partial --out build-dialects/upstream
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

The saved SQLite demo in build-arena/upstream/sqlite-guest-O1 includes the UTC date row shown under workload boundaries. The Lua CLI, luac and LZ4 guest artifacts from c9f4f27 are in build-data/upstream. The commands above create a new set in build-dialects/apps. The optional SQLite compilation is substantially larger than the other guest builds. It gets a separate 640 MiB heap, 96 MiB per file and a ten-minute watchdog for the amalgamation.

The guest-built Lua program runs N-queens, table sorting, error recovery, UTF-8, floating math, collection and a coroutine. It prints the following lines.

```text
Lua 5.4	1 0 0 2 10 4 40 92
pi=3.141592653590	1.4142135623731
item-042	22	42	ok
```

## Replicating changes with SQLite

Using the 654fcb6 Linux Stage 3 binaries and tests/upstream/changes.c, the Session extension captured one insert, one update and one delete. The target connection already held a conflicting value of 777. Aborting the apply preserved the target. Retrying with replacement reproduced the source. An inverse changeset restored the initial rows.

```sh
python3.12 scripts/elf_runner.py --large build-moves/upstream/changes-guest-O1
python3 scripts/upstream.py "$stage" --sqlite-changes --out build-dialects/apps
python3.12 scripts/upstream.py "$stage" --linux --tools build-dialects --sqlite-changes --out build-dialects/apps
python3.12 scripts/upstream.py "$stage" --guest-stage "$(head -1 build-dialects/elf-boot.log)/stage3" --sqlite-changes --check-partial --out build-dialects/apps
```

```text
source|1:42:00,3:30:,4:19:00FF
changes|1|1|1
aborted|1:777:00,2:20:4142,3:30:
replica|1:42:00,3:30:,4:19:00FF
undone|1:10:00,2:20:4142,3:30:
ok
```

## Bootstrap evidence

At 77c9a86 in build-dialects, all 16 hosted compiler objects and the executable matched across Stages 2 and 3. Stages 1–3 shared SHA-256 cdef9568e90ffe118ad86d274cd5c28585dca593b78b36b9d681951fbb368661. Stages 0–3 passed the three acceptance and independent configurations and language-mode tests. The hosted bootstrap at 614843e in build-phase reproduced this digest and passed the additional type-generic checks on all four generations.

The ELF compiler digest in build-dialects was f1a37c50956c7908d0e787983e5f91e38fb10dc37286008af6b49f5c0560b0ca. All 44 artifacts matched across the three generations. Each completed 142 guest compile, link and execution checks, including the three standard modes at both levels. At e5a85b8 in build-generic all 44 artifacts matched again across three generations and each ran 152 checks. In both builds each generation preserved an output after a rejection. Stage 3 passed an additional 19 runs and four rejections at each level plus IR, timestamp, header and dependency checks.

At 7754048 in build-wio the hosted Stages 1 through 3 shared SHA-256 12aa11f47fef20dc3b641c7ac7d05b46452812ee2003e8ed0c42fc87b26add51. All 16 hosted objects and the compiler matched in Stages 2 and 3. Each generation including Stage 0 passed the three acceptance and independent configurations in the table. The ELF compiler digest was 97c428a61701de9bff6321e986a1ae77ef34f2ea93605736f7ae18f939963780. All 44 artifacts matched across Stages 1–3. Each generation ran 68 programs at each level and preserved an existing output after a rejection. Stage 3 passed 19 additional runs and four rejections per level, plus IR, timestamp, header and dependency checks.

At 8b6fba1 in build-same, all 16 compiler objects and the executable matched byte for byte across hosted Stages 2 and 3. The compiler digest in Stages 1–3 was ef6ded3f1f68a0e4fcb9aec14fa92ae7b16c65ecf2779eb64de5db14f159e105. All four generations passed the three acceptance configurations and 259 independent checks per configuration. Each also passed 226 declaration diagnostics, the signed power-of-two tests and the boolean and complex atomic suites.

The ELF compiler digest was 21cf078ad2b31d4889c4d54152762a540d5cbb5ec32cd10f3f991b8904a05977. The three generations matched across 44 artifacts. Each passed 126 guest compile, link and execution checks covering 63 fixtures at two optimization levels and one preserved-output rejection. Guest Stage 3 passed another 19 runs and four rejections per level plus IR, timestamp, header and dependency checks.

At 654fcb6 in build-moves all 16 hosted objects and the executable were identical in Stages 2 and 3. Stages 1–3 shared SHA-256 8745646c10de7b5d2199b92675907784776484d85a7af163bb403e8d5fe47be4. All four hosted generations passed the three acceptance and independent configurations below. Each also passed the new parallel transfer tests, 154 declaration rejections, 25 directive rejections, 22 header option rejections and four hosted and four ELF read-only literal checks.

The Linux ELF compiler digest was 3568728a314014bb3a08c8d5bafecfb5da8ac095a67524cef291b07411220b55. All 44 artifacts matched across the three generations, including 31 C and three assembly objects, libiron.a, the three tools, their partial objects and three relinked images. Each stage passed 50 guest programs at both levels and one rejection. Stage 3 also passed 19 additional runs and four rejections per level, IR folding, timestamp and dependency checks. Hosted IronC built Stage 1. The earlier ELF tools built each later stage in Unicorn with Python file and syscall hooks.

A second hosted path uses cmake/IronC.cmake with the Unix Makefiles generator. CMake 4.5.1 detected the ABI with its own compile and link probe, while the compiler ID stayed unknown. Starting with the Release binary in build-cmake, three applications of the README command using the previous compiler produced build-iron, build-iron2 and build-iron3. All 24 manifest objects, including objects built for multiple targets, and all three tools matched byte for byte. The hosted compiler digest was 8b3c010228a86a433f123f5b3aaf1728ed10a721190750786a134d003eb8beb6. The third generation passed all 43 CTest suites. A same-second edit could escape detection by Make in the new incremental test. Waiting for the next whole second before the edit passed six consecutive runs.

At 6dbad56 in build-deps, all 16 hosted compiler objects and the executables matched between Stage 2 and Stage 3. Stages 1–3 shared SHA-256 72f4060a2ede8ec4b608eab39101d9ab9392d027afe5373174adef68fd1b9141. All four generations passed the three fixed configurations and three independent suites in the table below. Each also passed the dependency checks.

The ELF compiler digest was ec6053127a634f99f1b167d6690c517f35213e77e87d1251b8e014f157c5e3b7. All 43 artifacts matched through Stage 3. Each stage passed 86 runs and one rejection. Stage 3 also passed 19 runs and four diagnostics per level, optimization and timestamp checks, Make rules and paired output preservation. At 7b1e861 in build-pooled, guest partial links matched archive images for all ten combinations of compression, zlib, LZ4, Lua and SQLite Session at -O0 and -O1. The two SQLite images were 8,432,472 and 4,140,248 bytes respectively.

At e9d3c4f the hosted and ELF bootstraps also passed in build-reloc. Hosted stages 1–3 shared SHA-256 a14d7f7cf24ba1217db1bed60755bd035cdfe060f88f63f34b2b5fbb7dbc9b09. The ELF compiler digest was 4f866d368b02f11a83d0ac513b1ce59f880fa7adf7f715bbd2beeaa3cae9f286. The Linux check now compares 43 artifacts, adding three combined objects and three final images linked from them. All nine partial links matched direct links. Each ELF generation passed 82 runs and one negative check. The following details describe the application build at 2e4ab92.

- Hosted Stage 0 uses Apple Clang. The full generation suite ran under build-tbss. Stages 1–3 compiled all 16 compiler C units with the preceding compiler at -O1 --verify-each -fintegrated-as. Each ran queens with status 92 and passed the same fixed and independent configurations as Stage 0. The 16 Stage 2 and 3 objects matched byte for byte. All three executable SHA-256 digests were 75ae3c819a76afdc36aaaac46b13605d50a19edeaa650e75ff9e01bb9a8e3ca7. External components were the platform link driver, linker, SDK startup support, libSystem and Rosetta. The earlier 1/7 and 5/7 mixed builds were partial.
- Linux Stage 1 was cross-built by hosted IronC, iron-as and iron-ld. Stages 2 and 3 ran the previous ELF tools in Unicorn. Python orchestrated the processes and supplied in-memory files. Each compiled 30 C units including 16 compiler units and twelve runtime units, assembled three .s files, archived libiron.a and linked three tools. All 37 products matched across the three stages. Compiler digest 3d33436227b0eba7b3ac96e32d1d06d59080f6793c0c87268b6126407b0e6e04. This configuration changes IRON_HEADERS to include and defines IRON_COMPILE_ONLY. It has no subprocess launcher. Each stage passed 82 compile-link-run tests and one failed-output preservation test. Stage 3 also passed 19 supplied source groups and four diagnostic checks per level, -O0 and -O1, plus IR folding inspection, two reproducible dates and rejection of a malformed epoch. The standalone and integrated object outputs matched in each run.
- Commands and per-generation logs are under the unique bootstrap directories printed by the scripts. Hosted and ELF identities are separate claims. No system assembler or system linker participated in the freestanding bootstrap.

## Test ledger

| Check | Result |
|---|---|
| Release | 54/54 in build-dialects at 77c9a86, 55/55 in build-generic at e5a85b8 and build-phase at 614843e. |
| Language modes | Last option wins across eight preprocessing checks. The driver rejects five unsupported standard options. Tests check 16 C11 features, seven keyword transitions, four C11-only headers and three executable fixtures at both levels. In build-dialects the hosted Stage 3 compiler built 55 upstream objects per mode and level. Lua, zlib, LZ4 and SQLite outputs matched the Clang GNU17 references in all 24 combinations. |
| Differential at 77c9a86 | Hosted Stage 3 matched Clang for 1,000 distinct programs at integrated -O1 with 6,000 inputs, seeds 25000–25999. Another 128 two-unit programs matched at both levels, seeds 99432–99559. |
| Math at 614843e | Per level, 6,912 bit-exact step, sign, extrema and difference results. Another 6,912 roots and magnitudes matched the integer model within 0, 1 and 1 ulps for sqrt, hypot and cabs respectively. Across 1,944 atan2 and carg comparisons, maximum differences for float, double and long double were 1, 0 and 1 ulps. |
| Expression bounds at 83e9a09 | 96 generated function pairs gave 1,536 matching results per level. Six runs across three modes each counted 168 evaluations, with eight output-preserving diagnostics. Variadic indexing, member access and calls passed 24 invocations per configuration at each level using IronC and both Clang ABI directions, plus six diagnostics. |
| CTest at 7754048 | 53/53 each for Debug, Release and ASan/UBSan. No failures or skips. |
| Damaged inputs at 7754048 | ASan/UBSan diagnosed 3,858 and accepted 238 of 4,096 inputs from seed 86440. In advanced mode it diagnosed 1,944 and accepted 104 of 2,048 inputs from seed 82768. No crashes, timeouts or sanitizer failures. |
| CTest at 8b6fba1 | 51/51 each for Debug, Release and ASan/UBSan, zero failures or skips. The ELF ABI test now includes 28 mixed Clang runs. |
| Damaged inputs at 8b6fba1 | Under ASan/UBSan, 4,096 mutations from seed 78248 gave 3,810 diagnostics and 286 accepted inputs. Another 2,048 from seed 78672 in advanced mode gave 1,938 diagnostics and 110 accepted inputs. No crashes, timeouts or sanitizer failures. |
| Differential at 8b6fba1 | Hosted Stage 3 matched Clang for 1,000 distinct programs at -O1, 6,000 inputs starting at seed 24000, plus 128 two-unit programs at both levels starting at seed 99304. |
| Unchanged acceptance suite on each hosted generation | 28/28 default -O0, 24/24 through level 5 at -O1, 28/28 integrated -O1. The four level 6 cases explicitly select their own flags. |
| Independent hosted tests | 259 checks each at -O0, -O1 and integrated -O1 per generation, including threaded atomics and bidirectional Clang ABI |
| Additional hosted checks per generation | 2,220 switch results and 3,924 integer condition bytes at each level. CX16 passed ten executions including four-thread updates, register preservation and bidirectional Clang calls, plus three rejections. Five predefined macro executions, four pragma executions and 17 related diagnostics passed. The declaration suite checked 68 type orderings and 135 rejections at 2e4ab92, increased to 148 at 3af0767. Each level also matched 384 mixed-width bit-fields before and after updates across 48 record layouts and rejected seven invalid fields. Each level checked 1,028 indexed reads and 3,072 arithmetic results plus a spill case. Each precision mode and level matched 27 signed classification results and 2,430 relational predicates with the same Clang long double configuration. |
| Stage 3 differential vs Clang x86-64 at 7b1e861 | 1,000 distinct programs at -O1 with integrated assembly and verification, seeds 19000–19999, 6,000 input pairs. Another 128 distinct two-unit programs at both levels, seeds 98664–98791. |
| Constant and optimizer checks | 1,050 binary32 and binary64 literal encodings matched Clang. The x87 suite matched all 2,558 results at each level, including 944 runtime operations. 65,536 input pairs matched the independent arithmetic model at each level. |
| Complex arithmetic and TLS | Per hosted generation, 2,560 complex results per level and 12 TLS diagnostics plus four TLS object checks. Stage 0 passed 20 Linux TLS executions and two cross-unit storage mismatch rejections. |
| Numeric runtime | 3,484 math results per level. Exact bit comparisons for splitting, scaling, rounding, remainder and square root. Largest sampled transcendental error was two ulps. All 258 string conversions and end positions per level matched, plus 14,837 bytes of formatted output. For subnormal %a, the test computes the Linux spelling independently of Darwin. |
| Damaged inputs under sanitizers at 6dbad56 | 4,096 mutations from seed 57768, 3,834 diagnosed and 262 accepted. Another 2,048 advanced mutations from seed 68432 yielded 1,950 diagnostics and 98 successful compilations. No crashes, timeouts or sanitizer findings. Some mutations remain valid. |
| Object encoders | At 8b6fba1, 310,942 decoded instructions and branch targets matched Clang across 126 objects. 44 branch layouts passed. At e9d3c4f standalone tools passed 54 rejection checks plus archive, weak symbol and image comparisons. |
| Linux execution under emulation | 16 mixed Clang ELF runs in both ABI directions, ten runtime ELF tests, 24 stream and termination runs, 1,218 UTC dates per level. Each level also covered 51 aligned allocations and a nested arena test. At 2e4ab92, 18 programs × 2 levels × 4 assembler/linker combinations passed and 72 iron-ld image payloads matched LLD. |
| Formatted input | 14 string and file checks at both levels. All 256 generated records per level matched Clang with read sizes 1, 37 and 4,096. The three chunk sizes reuse the same inputs. Integer conversion separately checked 534 inputs across four narrow and wide functions per level. |
| Hosted Stage 3 real projects at 6dbad56 | 55/55 unmodified C units at each level, outputs matched Clang. Gumbo at 7b1e861 added 17/17 library objects per level and matched 64 trees plus demo. |
| Cross-built Linux applications at 6dbad56 | At each level, compression cores, all zlib units and example, complete LZ4 library, embedded Lua and SQLite matched full output. The original Lua CLI also ran source and bytecode produced by the upstream luac program. |
| Stage 3 ELF applications at 7b1e861 | Per level, 12 compression objects, 16 zlib objects, six LZ4 objects and 35 Lua objects including test drivers matched hosted cross-compilation byte for byte. These 69 object comparisons include overlapping source units from different workloads. The guest linker built the archives and executables. Both levels passed, including independent decompression of foo.gz, the Lua CLI and luac. |
| ELF zero-fill storage at 56c214c | Eight TLS and BSS runs across two assemblers, two linkers and two levels. A pure BSS load and two mixed GOT tests passed. Five invalid directives preserved the destination. The first board comparison placed LLD's orphan BSS before the GOT. Specifying BSS last in tests/layout.ld gave 72 matching payloads and executions with iron-ld. |
| Indexed SQLite at c9f4f27 | At both levels the Clang, hosted, cross-built and guest-built programs produced the same 57,344-byte serialized database and reopened it read-only. Both guest objects matched hosted cross-compilation, including both driver objects. SQLite compilation took 179.19 s at -O1 and 217.02 s at -O0, with 393,924,608 and 324,448,256 peak mapped bytes respectively. Objects were 5,036,880 and 10,103,048 bytes. These are single runs with concurrent tests. |
| SQLite Session at 2e4ab92 | Clang, hosted, cross-built and ELF Stage 3 runs agreed. Both guest driver and library objects matched hosted cross-compilation at each level. The amalgamation compiled in 166.63 s at -O1 and 186.93 s at -O0. The optimized binaries initially differed. Relinking the same objects in build-tbss/ordering with the driver first reproduced the guest file and putting SQLite first reproduced the cross-built file byte for byte. |
| Initializers | At both levels, 96 generated records matched a flattened model and Clang at both storage durations. 320 pointer assignments left 213 verified ELF relocations. All 12 malformed lists preserved the destination. |
| Common and thread storage | At e9d3c4f, 60 common-symbol executions with both linkers and 16 failures preserving output. TLS added 12 runs of an 8 MiB zero-initialized thread array and five directive rejections. |
| Partial links at e9d3c4f | Both assembler paths passed 36 partial versus direct image comparisons each. The 72 payloads also matched LLD. LLD accepted each combined compiler object. |
| Stage 3 ELF SQLite at 60085e5 | The original guest attempt at 7a27e44 timed out in the compiler after 600 seconds. The new arena completed -O1 in 200.90 seconds, peaking at 338,132,992 mapped bytes. The -O0 build took 295.38 seconds and peaked at 282,341,376 bytes. The -O1 and -O0 objects of 5,408,392 and 9,507,328 bytes and both drivers matched hosted cross-compilation. The guest archive, link, SQL results and integrity check passed at both levels. |

```sh
python3 scripts/compare.py "$stage" --flag=-O1 --flag=--verify-each --flag=-fintegrated-as --seed 25000 --count 1000 --jobs 3
python3 tests/differential.py "$stage" --count 128 --seed 99432 --jobs 3
python3 tests/tools.py build-tbss "$stage"
python3.12 tests/elf_abi.py build-tbss "$stage"
python3.12 tests/tls.py build-tbss "$stage"
python3 tests/complex.py "$stage" "$PWD/scripts/clang-x86"
python3 tests/switches.py "$stage" "$PWD/scripts/clang-x86"
python3 tests/conditions.py "$stage"
python3 tests/predefined.py "$stage"
python3 tests/pragmas.py "$stage"
python3 tests/declarations.py "$stage" "$PWD/scripts/clang-x86"
python3 tests/addressing.py "$stage"
python3 tests/bitfields.py "$stage" "$PWD/scripts/clang-x86"
python3 tests/retention.py "$stage" "$PWD/scripts/clang-x86"
python3.12 tests/bss.py build-tbss "$stage"
python3.12 tests/common.py build-reloc
python3 tests/initializers.py "$stage" "$PWD/scripts/clang-x86"
python3 tests/classification.py "$stage" "$PWD/scripts/clang-x86"
python3.12 tests/process.py build-tbss "$stage"
python3.12 tests/arena.py build-tbss "$stage"
python3.12 tests/scan.py build-tbss "$PWD/scripts/clang-x86" "$stage"
python3 tests/cx16.py "$stage"
python3.12 tests/calendar.py build-tbss "$stage"
python3 scripts/gumbo.py "$stage" --output build-tbss/html
python3.12 scripts/linux.py build-tbss --integrated --native-link
# Repeat the last command dropping either or both switches for the other three combinations
cmake -S . -B build-san -DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -g -fno-sanitize-recover=all"
cmake --build build-san -j4 && ctest --test-dir build-san -j3 --output-on-failure
python3 tests/malformed.py build-san/ironc 4096 --seed 78248 --jobs 3
python3 tests/malformed.py build-san/ironc 2048 --advanced --seed 78672 --jobs 3
```

The Linux comparison uses installed NDK LLD 21 and Apple Clang as independent tools. Object comparisons use llvm-objdump. The mixed ABI, reference, sanitizer and stage-0 builds are the only C compilations delegated to a host compiler. Generated candidate C always goes through IronC.

## Workload boundaries

- Lua 5.4.8, 34 objects. Both source and luac output printed `1 0 0 2 10 4 40 92 352 724` and then `10000 001234 3141` with tabs. The six-module embedded host accepts a trusted Lua chunk as its optional argument. The separate static CLI opens the standard modules including I/O, OS, package and debug. It ran tests/upstream/standalone.lua directly and as 1,810 bytes of luac bytecode, including a line-buffered writer and simultaneous reader. There is no shell, popen support or dynamic module loader. The emulator models signal registration without asynchronous signal delivery. No Lua conformance claim.
- zlib 1.3.1, 15 objects with Z_HAVE_UNISTD_H. Upstream example covers compression, dictionary handling, gzip, seeking and recovery. LZ4 1.10.0, five objects with LZ4_DISABLE_DEPRECATE_WARNINGS. 36 block round trips and a 128 KiB frame, XXH32 29816daf. A separate core-only workload checks 8,192-byte round trips and rejects corrupted data. The original 1.5 billion instruction allowance was insufficient for unoptimized LZ4 high compression. The isolated file workloads have a four billion instruction cap.
- SQLite 3.46.1 amalgamation, one object. SQLITE_THREADSAFE=0, SQLITE_OMIT_LOAD_EXTENSION, SQLITE_OS_OTHER=1, SQLITE_OMIT_WAL, hosted SQLITE_WITHOUT_ZONEMALLOC, and freestanding HAVE_LOCALTIME_R=1 since 3a54713. Both optimization levels now exercise UTC localtime on leap day 2000 and one second past signed 32-bit time. The Linux output adds `2000-02-29 00:00:00|2038-01-19 03:14:08` before the version line. IronC and the Clang reference both use native x87 long double with the original SQLite type selection. The Session workload adds SQLITE_ENABLE_SESSION and SQLITE_ENABLE_PREUPDATE_HOOK. The test-only VFS has no persistent storage. No upstream full test suite, disk database, extension loading or general thread safety claim.
- Local Nokogiri 1.13.8 Gumbo fork from the Command Line Tools SDK. IronC used -fvoid-return. Clang emitted two upstream pointer-to-enum warnings. The demo prints `greeting: A & B (2 items)`.

## Recent implementation changes

- At 487f3c9 and 83e9a09, pointer casts, pointer compound literals and variadic pointer arguments evaluate new array dimensions as part of the expression. Temporary record members from va_arg cannot be assigned to or addressed.
- At 7aa32bd, f068adb, e5a85b8 and 614843e the numeric library added adjacent values, roots, magnitudes, phase, projection, addressable complex components and selected type-generic operations. Test coverage includes x87 and binary64 long double. For the complex input (2^1000, 2^-300) the Darwin reference gave zero for the imaginary component of the square root. IronC gave 2^-801, matching the product identity in the design notes. The system single-precision angle at negative zero was one representable step below rounded π.

- At edc0c35 and 7754048 the freestanding runtime gained wide character, line and formatted stream I/O. Tests include 128 records through a 17-byte buffer, embedded zeros, a field 300 characters wide, pushback, positions, redirection and invalid encodings.
- At f3d5347 and de59a85 integer constant expressions gained separate operand checks. The suite covers 176 generated assertions and 183 preserved-output diagnostics. A static pointer initialized with `(int *)(unsigned char)256` now holds null. Static conditional pointers emit a relocation for the selected symbol only. Initializer diagnostics rose to 16.

- At 11b16e6, all 52 Release suites passed in build-limit. The constant checks now include 158 rejections. All four Linux assembler and linker combinations passed 18 programs at each level for 144 executions. The 72 iron-ld payloads matched LLD and 72 partial links matched direct links. The programs ran under Unicorn.

- At ea362ff, required constant expressions reject signed overflow, division of a signed minimum by −1 and shifts outside the promoted width. The test covers 176 generated assertions and 105 preserved-output diagnostics.
- At 33db073 the freestanding archive supplies sinh, cosh, tanh, their inverses, expm1 and log1p. The 5,328 comparisons per level against Clang with the system library and 100-digit Decimal formulas showed a maximum difference of one ulp. This is a sampled result.
- At 8b6fba1, repeated typedefs require identical types. Ordinary declarations can still refine compatible prototypes and array bounds. Array parameter qualifiers apply to the adjusted pointer. Apple Clang 21 discarded _Atomic inside array brackets in a probe, so tests/array_qualifiers.c uses its explicit pointer spelling for the reference.
- At cab844d, signed power-of-two division and remainder passed 83,282 result pairs per level across 190 divisors against Python and Clang. The optimized test emitted no idivq. At 64f6ebd and b3530b6, wide floating conversion matched 258 values and offsets per level, and wide calendar formatting matched 1,218 UTC dates per level.

- At 194b502, atomic float complex and opt-in double complex matched Clang in both caller directions on Darwin and Linux ELF. Each precision and level passed 24,000 updates from four threads. Compare-exchange distinguishes signed zero components. Complex operands also work on scalar atomic objects.
- At 70c9c42, each level passed 6,144 modeled atomic boolean updates and 24,000 contended toggles. Apple Clang 21 produced zero for a true atomic boolean plus one. IronC normalizes the promoted sum to true. The independent checks compare Python and ordinary C boolean operations.
- Wide output at d596137 and wide input at c26511d matched 256 formatted rows and 256 parsed rows per optimization level. For a wide format containing an embedded zero, Darwin reported three characters but stopped copying at the zero. Both hosted compilers agreed. Linux libiron wrote the remaining character and terminator.
- At 27fb302 a condition's local enum no longer escapes its selection statement. At b2c1893 array qualifiers and composite declarations were corrected. A pointer-returning function followed by a prototype had caused an IR verification failure in SQLite FTS5. Keeping the definition signature stable fixed it. The parameter list reproducer at 654fcb6 was fixed at 9f4fceb. Parameter promotion at b64699e and enum identity at ccc68d5 are described in DESIGN.md.

- At 3ff5786 Release, Debug and ASan/UBSan each passed 46/46. Stage 3 SQLite Session at both levels matched the hosted cross compiler byte for byte, with direct and partial images of 8,450,928 and 4,158,320 bytes. A heavily concurrent LZ4 run timed out at 90 seconds. The full cross suite passed with the same limit on retry. Two assemblers and both optimization levels passed 72 independent ELF runs and 72 LLD comparisons across 18 programs.
- The Linux string library now includes wide memory, string and classification functions, ASCII multibyte conversions and wide fields in byte-oriented formatted I/O. At each level the string test matched 557,056 bytes on 512 generated strings and 1,548 classification bytes. Darwin's scanner reported 16 for the mixed wide-input %n test where 13 bytes were consumed. Hosted tests compare with the platform. The freestanding check counts bytes independently.
- A Darwin abort on a literal printf format containing %n led to read-only string sections at 6aa9493. The static linker now separates headers, executable code, literals and writable pages. The integrated assembler accepts ELF .rodata and Mach-O __TEXT,__const. The tests cover alignment, relocation, TLS and an invalid entry point.
- At 54555dd, closing-parenthesis rescanning, paste suppression and multiline includes passed. The hosted Stage 3 compiler matched 1,000 distinct sources at -O1 with 6,000 inputs starting at seed 20000 and 128 two-unit programs at both levels starting at 98792.

- At 1a28150 the 16-byte atomic suite passed 100 runs of 4 × 6,000 compare-exchange increments. Test code checks complementary halves and the caller’s RBX. CX16 storage must be writable even for an atomic load. The compiler rejects these records by default. See tests/cx16.py for the flags and ABI partners.
- At 7ae035e the 128-key dispatch benchmark reduced ELF text from 9,523 to 4,662 bytes for consecutive keys and 5,529 for keys spaced 101 apart. See scripts/switch_cost.py and DESIGN.md for timing samples and the intermediate size regression.
- At 7c8013a the previously rejected `typedef int *P; P restrict p;` now works. Atomic and volatile types remain distinct for generic selections and pointer conversions. Both inhibit local promotion and unused-load deletion.
- Returning from main now runs atexit handlers before flushing output. quick_exit and _Exit bypass those steps. The separate registration lists each hold 32 callbacks. Weak references allow a library-free program to link with the same startup.

- Naturally aligned atomic integers, pointers, float, double and 1, 2, 4 or 8 byte records support load, store, exchange and compare-exchange. Valid memory orders receive sequential consistency. A 100-run host stress test at adb69bd completed 2.4 million updates per counter with four threads, including complementary record halves and floating updates. The tests include signed zero and NaN payloads.
- Direct calls to functions declared _Noreturn now terminate their IR path with a trap. At -O1 tests/noreturn.c loses the unreachable sentinel and exits with status 42. The assembler now shortens local branches on both targets. The 16 compiler units saved 27,088 ELF text bytes at 9037192. See DESIGN.md for conditions.

- UTF-8 identifiers and universal character names resolve across preprocessing, scopes and ELF or Mach-O symbols. Trigraph translation precedes line splicing and digraph spelling is retained for macro operations. Tests cover LF, CR and CRLF. The inline linkage tests include a shared header and bidirectional calls and function addresses with Clang.
- Complex float, double and long double include conversions, arithmetic, static initializers, compound updates, variadic calls and returns. The library supplies constructors, projections and conjugation. Nonfinite recovery and extreme mixed magnitudes remain incomplete.
- Linux local-exec thread storage supports definitions, cross-file references, alignment and template relocations. Standalone startup now lives in runtime/start.s. A disassembly comparison initially misidentified the relaxed branch offsets before call main as a call mismatch. It now checks the target instruction index and the PLT relocation separately. Switching FS in a freestanding program tests two contexts. Darwin TLS, dynamic TLS and a thread library are unavailable.

The hosted demo binaries and explorer at 2e4ab92 are in build-tbss. The Stage 3 tests below use the stage variable set by the rebuild commands above. On Linux replace the Clang wrapper with cc.

```sh
python3 tests/dynamic.py "$stage" "$PWD/scripts/clang-x86" 64
python3 tests/unicode.py "$stage" "$PWD/scripts/clang-x86"
python3.12 tests/streams.py build-tbss "$stage"
python3 tests/extended.py "$stage" "$PWD/scripts/clang-x86"
python3.12 tests/numeric_runtime.py build-tbss "$PWD/scripts/clang-x86" "$stage"
```

- Extended floating arithmetic uses 16-byte aligned snapshots, native x87 arithmetic and software constant evaluation with 64 significand bits. Mixed Clang tests cover variadics, stacked arguments and scalar, wrapped and union returns on both targets. The opt-in -mlong-double-64 flag changes this ABI.
- The ELF compiler originally ran out of memory compiling Lua lvm.c. Live-in pruning, a single SSA renaming pass and earlier arena reclamation cut the phi count from 2,873 to 543. The optimized object shrank from 1,499,456 to 319,344 bytes. The guest rebuilt both levels within the same 64 MiB heap limit. See DESIGN.md for timings.
- The C-locale runtime supports nonlocal jumps, clock queries, frexp, ldexp, fmod, pow, elementary functions, strtof, strtod, strtold and real formatting. Clock hooks expose the emulator host's wall and process CPU clocks. No general locale or floating environment support.
- Local variable-length arrays include nested dimensions, pointer arithmetic, typedefs, declaration-time side effects and dynamic sizeof. Array parameter bounds use function-prototype scopes and run at entry in definitions. The former blocker `int f(int n){int a[n]; a[0]=42; return a[0];}` returns 42 when called with 3. The IR verifier checks stack lifetimes at joins.
- O1 now packs fixed frames, recycles block-local spill homes and replaces suitable integer arithmetic with shifts and masks. Each optimization level matched the updated Python model for all 65,536 pairs of byte inputs. The CFG builder indexes block labels. See DESIGN.md for measurements.
- Wide and UTF-prefixed literals support adjacent tokens and universal character names. At both levels 8,108 bytes covering 512 scalars in four encodings matched the external compiler and Python. Eight malformed sequences were diagnosed. The target headers now include the fixed, least and fast integer families, constants, limits and format macros.
- The new runtime uses x86-64 memory operations with a portable C implementation for hosted tests. It supports full and line buffering, setbuf and redirected standard streams. A test with 10,000 individual byte writes issued eight writes overall. Injected short writes, failed flushes, retries and failed closes were checked at both optimization levels. Starting at 4e11790, normal return from main runs handlers before flushing pending output. No library is needed by programs that use neither facility.
- The first attempted emulated rebuild timed out compiling parse.c after 90 seconds. With buffered guest assembly output and native memory routines it rebuilt the object byte-identically within that same limit. The first Stage 3 retry encountered the same timeout under heavy concurrent emulation. The clean rerun compiled parse.c in 48.36 and 29.87 seconds in Stages 2 and 3. SQLite also hit the initial short wall timeout. Both Linux SQLite binaries passed after allowing 180 seconds for large demos with the same 1.5 billion instruction cap.

## Earlier investigations

At 83e9a09 Release and ASan/UBSan passed all 56 suites. The interrupted Debug run completed 51. All five outstanding suites passed on retry. Sanitizer mutation runs at seeds 90536 and 84816 respectively diagnosed 3,850 of 4,096 and 1,950 of 2,048 with no crashes, timeouts or sanitizer reports. Hosted Stages 2 and 3 in build-extents matched on 16 objects and the compiler. All 44 artifacts matched through ELF Stage 3 in build-args. Each ELF generation passed 158 executions and one rejection. Hosted and ELF compiler digests were 0055dff775311a277070a7da371bb3bbce80a5d02a45f342f2364649cdca34be and 40f4b0d77b9f7c2aa85a6f52c93eb4415000088e92fc5047b5687fe794b85492.

The scale.c investigation is closed. Both optimization levels matched all 66,096 bytes from tests/scaling_model.py across 2,052 inputs. At x87 precision the exact magnitude (1/2 + 2^-64) times 2^-16445 is just above halfway. Round-to-nearest selects the least subnormal, with the original sign. Darwin instead returned signed zero for samples 854 and 855. The system scalblnl extreme-long-exponent check also disagreed. The integer oracle and explicit candidate checks are independent of these library results. Run `python3.12 tests/numeric_runtime.py build-args "$PWD/scripts/clang-x86"` to reproduce.

See [release checklist](RELEASE_CHECKLIST.md) for the current priorities.

At 69ecdc7 the legacy declaration tests cover 135 rejections and bidirectional Clang calls at both levels. Clang 21 compiled the minimal C17 definition `int f(int); int f(i) _Bool i; {return i;}` with a low-bit mask, giving zero on f(4). IronC converts the nonzero incoming integer to one. tests/legacy_bool.c preserves the isolated case. The mixed ABI checks use boolean inputs in the common range.

Block static pointers with runtime extents are covered by tests/static_vm.c. Other gaps include oversized atomics, time zones, special values in complex arithmetic, full function specifier constraints and dynamic linking. GNU extensions are limited. C90 and C23 are unsupported.

## Release optimization checkpoint

Against the saved 69a7c2f Release compiler, the same `-O1 --verify-each --target=x86_64-linux-gnu -fintegrated-as -c` invocation reduced ELF .text for Lua 5.4.8 src/lvm.c from 181,718 to 160,317 bytes and LZ4 1.10.0 lib/lz4.c from 65,534 to 58,926. These are section sizes, independent of link padding and execution time. Seven targeted suites passed, followed by the updated encoding and tool rejection checks and the new 100-pair integer test. See tests/integer_sources.py and tests/immediates.s.
