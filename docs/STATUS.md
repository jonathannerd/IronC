# IronC checkpoint
Apple Silicon, Apple Clang 21, x86-64 Mach-O via Rosetta. Linux ELF64 object generation inspected, Linux execution pending.

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
    cmake --build build -j4 && ctest --test-dir build --output-on-failure
    build/ironc -v acceptance/01_pipeline/answer.c -o build/answer
    build/answer; echo $?   # 42
    build/ironc --target=x86_64-linux-gnu -c acceptance/01_pipeline/answer.c -o build/answer.o
    xcrun llvm-objdump -d build/answer.o

First checkpoint passed 4/4 through Level 1. Trailing garbage preserved an existing binary. Next, lower expressions and branches.

Level 3 checkpoint passed 16/16 supplied, 12 independent and 16 differential programs (2027–2042) at default optimization. Use scripts/clang-x86 for --cc here. First self-compile attempt stops at #include in src/ir.c.

Level 4 checkpoint passed 19/19 supplied and 12 independent. ELF nm shows local bias and external update/visited. Self-build reaches missing stdio.h in iron.h. Next, initializers, target headers and variadic calls.

Self-build checkpoint on x86-64 Darwin. Mixed builds with 1/7 and 5/7 IronC objects passed 19 supplied and 12 independent tests each. All three self-built generations then passed those tests, with 7/7 compiler units. Initial executable differences isolated to LC_UUID (16 bytes). Suppressing UUID broke dyld, so the driver now links under a stable basename in a private unique directory. Repeating python3 scripts/bootstrap.py produced identical executables across stages and queens returned 92 each time. Floating point and aggregate ABI remain open.

Level 5 checkpoint passed 24/24 supplied plus 19 independent checks. Clang in both directions covers integer and SSE exhaustion, mixed record, two SSE chunks, two integer chunks, hidden-result returns and mixed variadic lists. Self-build still reaches Stage 3. Next, verified IR optimization.

First optimizer checkpoint passed all 28 supplied plus the 24 cases through Level 5 under -O1 and 25 independent checks per mode. The same suites passed with the host compiler instrumented by ASan/UBSan. Stage 3 rebuilt all 8 units with -O1 --verify-each. Next, SSA promotion and C17 statement gaps.

SSA checkpoint rebuilt 9/9 units through Stage 3 under -O1 --verify-each. CTest passes all four suites. Use build/ironc --emit-ssa acceptance/02_control/loops.c for phi operands and predecessor labels. The pre-SSA optimized compiler matched 100 programs starting at seed 3000.

Release build at the SSA checkpoint matched 1,000 distinct optimized programs, seeds 4000–4999. Added switch/goto, static assertions, compound literals, nested designators, #line, __func__ and an opt-in -fvoid-return extension. Nokogiri 1.13.8 Gumbo, unmodified, 17/17 objects. python3 scripts/gumbo.py builds two IronC variants and a Clang reference and compares 64 HTML parse trees. build/html prints "greeting: A & B (2 items)".

Full bootstrap checks are now one command with scripts/verify-bootstrap.sh. First run passed on all four generations with identical Stage 1/2/3 executables. scripts/linux.py cross-built 9 units, linked them with ld.lld -r, and inspected 18 static x86-64 executables per optimization mode including queens. Linux execution remains blocked.

Optimizer now includes executable-edge propagation, local expression numbering, natural-loop hoisting and local linear scan. The pressure regression triggers four spills. All 11 compiler units reached Stage 3 and both Gumbo builds still matched Clang.

A standalone iron-as and the -fintegrated-as path now encode the emitted x86-64 subset and write ELF64 relocatable objects independently. The first encoding comparison matched 115,189 decoded instructions across 61 objects, including branch target checks. scripts/linux.py --integrated also passed all link inspections. Linux execution still pending.

The same encoder now writes Darwin x86-64 Mach-O too. The first integrated build compiled all 14 compiler units through Stage 3 without a system assembler. All three executables identical and queens passed. The host linker and libc remain external.

iron-ld now writes static Linux x86-64 ET_EXEC images. Both clang-assembled and integrated objects (18 programs × 2 modes × 2 assemblers) matched LLD-linked memory payloads using tests/layout.ld. The standalone tools also rebuilt with IronC and matched host-built output. tests/tools.py verified 12 clean rejections. Linux runtime still unverified.

GNU indexed archive creation and lazy static linking pass with LLVM-produced archives and external LLD. Added bit-fields, alignments, generic selection, more pointer diagnostics and sequentially consistent integer atomics. Four Clang-created threads performed 24,000 updates on each of two IronC atomic objects. All eight CTest groups passed.

Optional Unicorn 2.1.4 installed only under build/emulator. 144 ELF runs passed (18 sources or source groups × 2 optimization modes × 4 assembler/linker combinations). Three runtime programs also ran as ELF, including build/queens-demo-linux. This is CPU emulation with write/exit hooks. There was no Linux kernel or target libc involved.

All 55 unmodified project units now build at both levels. Run python3 scripts/upstream.py (add --fetch for missing archives). The optimized demos live under build/upstream. Lua and luac both ran tests/upstream/queens.lua, zlib example passed, LZ4 round-tripped 36 blocks and a frame, SQLite executed in-memory relational and JSON queries with integrity_check ok. All stdout matched Clang reference builds. See scripts/upstream.py for exact options. SQLite uses an in-memory test VFS and -mlong-double-64. Stage 3 now passes the system and integrated assembler suites, 72 independent tests per configuration, identical to Stage 2 across 14 objects and the executable.

Linux ELF bootstrap reached Stage 3. Run python3.12 scripts/linux_bootstrap.py build with Unicorn present. All 25 C objects including 15 compiler units, both assembly objects, libiron.a and all three executables are byte-identical throughout. Stages 2 and 3 used ELF tools under CPU emulation with in-memory files. IRON_COMPILE_ONLY forbids spawning tools, and Python orchestrates each independent tool. 14 compile-link-run checks and one failure-preservation check per stage. Eight extra Clang mixed ELF checks passed.
