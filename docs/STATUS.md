# IronC checkpoint
Apple Silicon, Apple Clang 21, x86-64 Mach-O via Rosetta. Linux ELF64 object generation inspected, Linux execution pending.

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
    cmake --build build -j4 && ctest --test-dir build --output-on-failure
    build/ironc -v acceptance/01_pipeline/answer.c -o build/answer
    build/answer; echo $?   # 42
    build/ironc --target=x86_64-linux-gnu -c acceptance/01_pipeline/answer.c -o build/answer.o
    xcrun llvm-objdump -d build/answer.o

First checkpoint passed 4/4 through Level 1. Trailing garbage preserved an existing binary. Next, lower expressions and branches.
