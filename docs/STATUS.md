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
