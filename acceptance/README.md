# IronC acceptance checks

These files are independent test inputs. Several intentionally contain invalid C. Keep them out of the compiler build. The implementation prompt is in the parent directory.

Run from the project root inside a Linux x86-64 environment with Python 3.8+, a candidate compiler, and a compatible system C toolchain. The scripts use only the Python standard library. They execute local programs with timeouts in fresh working directories. Use a controlled development environment and trusted tools. Temporary directories and timeouts do not provide a security sandbox.

## Fixed tests

```sh
python3 acceptance/run.py ./build/ironc --through 1
python3 acceptance/run.py ./build/ironc --case queens
python3 acceptance/run.py ./build/ironc --through 3 --cc gcc
python3 acceptance/run.py ./build/ironc --through 5 --cc gcc --flag=-O1
python3 acceptance/run.py ./build/ironc --cc gcc
```

| Level | Checks added | What the examples exercise |
| --- | ---: | --- |
| 1 | 4 | Two return values, nonempty assembly output, invalid source |
| 2 | 7 | Arithmetic, nested calls, loops, scope, short-circuit evaluation, two diagnostics |
| 3 | 5 | Pointer operations, eight queens, libc output, calls across two compilers in both directions |
| 4 | 3 | Separate and combined builds, header guards, linkage and macro expansion |
| 5 | 5 | Function pointers, integer rules, varargs, mixed structures and const errors |
| 6 | 4 | Behavior of two programs at both -O0 and -O1 |

The default runs all 28 checks. The level selector is cumulative. Each negative test requires a nonzero diagnostic exit, a file:line:column message on stderr and no output binary. The queens program exits with 92 on success. The mixed-object checks use the reference driver to link. The separate-file check uses the candidate to link. Inspect IR and assembly separately to confirm that optimizations actually fired.

## Seeded comparisons

```sh
python3 acceptance/compare.py ./build/ironc --cc gcc --count 16 --seed 2027
python3 acceptance/compare.py ./build/ironc --cc clang --count 100 --seed 3000 --flag=-O1
```

Each seed generates one C17 source file with a loop, integer expressions, a branch and six input pairs. Every update stays between -31 and 31. A four-digit encoding of the final pair goes to stdout through putchar. The candidate must produce identical output to the reference at -O0 and terminate successfully. The script stops at the first problem and saves the C input and trace under the build directory. Keep that C input for exact reproduction across Python versions. Include compiler versions when promoting a failure into the regression suite.

## Check the harness independently

```sh
python3 acceptance/run.py gcc --cc gcc --flag=-std=c17 --flag=-pedantic-errors
python3 acceptance/compare.py gcc --cc gcc --flag=-O2 --count 10 --seed 2027
```

These commands use GCC as the candidate. They validate the examples and runner only. Use the IronC binary as the candidate for project results.
