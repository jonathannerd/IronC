# Measuring the compiler and its output

![Median time and code size of eight checked workloads](results.svg)

On this host the largest improvement was code density. The candidate reduced the optimized kernel code section by **15.2%** relative to 69a7c2f. Its runtime median decreased by **1.7%**. The executable stayed the same size because segment padding absorbed the difference. The gap to Clang remains substantial. At -O1 IronC took **2.85×** as long and emitted **4.38×** the code for this program.

## Reproduction

Build the Release compiler following the [quick start](../README.md). The standard run discovers Clang and x86-64 GCC when present. The Darwin gcc alias identifies itself as Clang and counts once.

```sh
python3 benchmarks/run.py --compiler build/ironc --self-build --out build/timing.json
python3 benchmarks/chart.py build/timing.json build/timing.svg
```

To reproduce the baseline, extract the pre-change revision in a fresh ignored directory. Both compilers consume the current benchmark and the same current IronC sources.

```sh
mkdir build/old
git archive 69a7c2f | tar -x -C build/old
cmake -S build/old -B build/old-build -DCMAKE_BUILD_TYPE=Release
cmake --build build/old-build -j4
python3 benchmarks/run.py --compiler build/ironc --baseline build/old-build/ironc --baseline-id 69a7c2f --repeats 5 --self-build --out build/comparison.json
```

[Raw samples and flags](measurements.json) · [runner](../benchmarks/run.py) · [kernels](../benchmarks/kernels.c) · [chart generator](../benchmarks/chart.py)

## Method

Apple M4, Darwin 27.0.0, Apple Clang 21.0.0 (clang-2100.5.3.3). Native arm64 Stage 0 drivers built with the same Apple toolchain. IronC 3e87131 and the baseline target x86-64 with `-std=c17 -O0` or `-O1` plus `--verify-each -fintegrated-as`. Clang uses `-std=c17`, the same level and `-arch x86_64`. All measured executables, including the new compilers, ran through Rosetta. No native Linux, GCC or Unicorn samples are included. The optimization level names indicate user options, with different pass sets.

For each case the runner rotates the order of compiler and level combinations. One full warmup round precedes five measured rounds. Each build uses a fresh directory. Each newly linked binary gets one untimed run before its measured run. Wall time includes process creation, driver work and, for builds, the system link. The harness checks status, exact stdout and empty stderr even during warmup. Each invocation has a 120-second limit. Samples report the median ± median absolute deviation in milliseconds. RSS is the per-job high-water mark reported by wait4 in KiB after unit conversion. It can reflect helper processes and is not a sum over concurrent processes. No frequency pinning or statistical significance test was used.

### Combined kernels

Seed 47691 and 128 rounds arrive via argv. Each round computes a 32×32 integer matrix product, Shell sort, recursive Fibonacci, breadth-first search, a string hash, linked-list allocation and release, a sum of dyadic squares and run-length compression with checked decoding. All eight checksums reach stdout. The harness compares them with a fixed vector from the Clang -O0 reference. Unsigned wraparound is intentional. The floating sum and its conversion are in range. The combined time includes allocation and I/O and cannot isolate the cost of one operation.

| Tool | Build ms | Run ms | File bytes | Code bytes | Build / run KiB |
|---|---:|---:|---:|---:|---:|
| IronC -O0 | 30.26 ± 0.14 | 820.37 ± 1.62 | 29,312 | 23,426 | 38,256 / 3,400 |
| IronC -O1 | 30.47 ± 0.25 | 268.67 ± 1.30 | 17,024 | 8,593 | 38,144 / 3,304 |
| Prior -O0 | 30.62 ± 0.79 | 824.32 ± 2.47 | 29,312 | 23,426 | 38,176 / 3,480 |
| Prior -O1 | 30.54 ± 0.06 | 273.42 ± 1.22 | 17,024 | 10,134 | 38,144 / 3,308 |
| Clang -O0 | 38.88 ± 0.23 | 214.22 ± 1.27 | 13,152 | 3,486 | 38,224 / 3,220 |
| Clang -O1 | 54.08 ± 0.13 | 94.11 ± 0.16 | 8,952 | 1,964 | 46,480 / 3,220 |

### Compiler build

Build time covers one driver invocation on all 16 C units with `-DNDEBUG` and `-DIRON_HEADERS="$ROOT/include"` (the value includes C string quotes). Run time measures that new compiler building and linking examples/queens.c at `-O1 -fintegrated-as --verify-each`. Its exact output is checked separately. Startup and linking dominate small compiles, so this is a poor proxy for frontend throughput on large inputs.

| Producer | Build ms | Compile queens ms | Compiler file bytes | Code bytes | Build / run KiB |
|---|---:|---:|---:|---:|---:|
| IronC -O0 | 144.96 ± 1.88 | 43.08 ± 0.44 | 1,729,928 | 1,431,777 | 42,496 / 38,240 |
| IronC -O1 | 127.20 ± 1.55 | 41.17 ± 0.08 | 859,184 | 582,577 | 40,416 / 38,080 |
| Prior -O0 | 143.49 ± 0.53 | 42.93 ± 0.24 | 1,729,928 | 1,431,777 | 42,416 / 38,288 |
| Prior -O1 | 127.75 ± 0.89 | 41.34 ± 0.73 | 920,632 | 642,298 | 40,352 / 38,144 |
| Clang -O0 | 282.27 ± 0.79 | 39.70 ± 0.35 | 240,768 | 185,667 | 42,448 / 38,176 |
| Clang -O1 | 1,060.99 ± 3.21 | 40.01 ± 0.22 | 247,864 | 196,466 | 60,368 / 38,272 |

The candidate's self-compiled code section shrank **9.3%**. The [instruction-selection notes](OPTIMIZATIONS.md) connect this change to actual assembly. Code bytes are linked Mach-O __text here, or ELF .text on Linux. The SQLite tests in [applications](APPLICATIONS.md) measure correctness and persistence separately. Guest build wall times include CPU emulation and filesystem hooks.
