# IronC

IronC is a self-compiling C17 subset compiler targeting x86-64 Linux and a Darwin x86-64 test backend. It uses its own preprocessor, recursive descent parser, type and layout engine, constant evaluator, typed IronIR, optimizer and machine instruction selection. This is an experimental compiler. Use trusted inputs. See [status](docs/STATUS.md) for tested coverage and known limitations.

## Quick start

On Linux x86-64 use a native C17 toolchain. On Apple Silicon use Xcode Command Line Tools and Rosetta. Both paths need CMake and Python 3 for the test suite.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4 && ctest --test-dir build -j4 --output-on-failure
build/ironc -O1 --verify-each --opt-report acceptance/03_memory/queens.c -o build/queens
build/queens; echo $?    # 92 after checking sizes 1 through 7
scripts/verify-bootstrap.sh
python3 scripts/explore.py
```

Open `build/explorer.html` locally. Generate another snapshot with `python3 scripts/explore.py path/to/input.c`. The explorer never executes the input.

## Driver

The default links a program from one or more .c or .o files. Select one output mode per invocation. Use `-o path` to put output on disk. Successful compilations replace the destination by rename. For a header search path or macro definition use `-I dir` and `-DNAME=value`.

| Mode | Product |
|---|---|
| `-E` | Preprocessed tokens, spaced for inspection |
| `--emit-ast` | Typed function bodies |
| `--emit-ir` | Lowered IR at the selected optimization level |
| `--emit-ssa` | Intermediate SSA snapshot before constant propagation |
| `--emit-cfg` | Graphviz DOT |
| `-S` | AT&T assembly |
| `-c` | Relocatable object |
| `--linux-static --ld=/path/to/ld.lld` | Linux executable with a minimal entry point, no libc |

`-O0` is the default. `-O1` enables optimization. Add `--verify-each` for intermediate invariants, `--opt-report` for counts and `-v` to trace external commands. Apple builds default to x86-64 Mach-O. Use `--target=x86_64-linux-gnu -c` for an ELF object there. The opt-in `-fvoid-return` permits returning a void expression in a void function.

The compiler searches the bundled `include/` using the absolute path recorded by CMake. Rebuild after relocating the source tree. No external C preprocessor or fallback frontend is used. The host compiler builds Stage 0. The platform driver normally assembles IronC assembly and links objects with the target runtime. Cross-building freestanding Linux programs uses LLD. The dedicated tests in `acceptance/` are the unchanged starter pack.

## More checks

```sh
python3 scripts/linux.py
python3 scripts/compare.py build/ironc --flag=-O1 --flag=--verify-each
python3 tests/differential.py build/ironc --count 64
python3 tests/malformed.py build/ironc 512
python3 scripts/gumbo.py
build/html
```

Gumbo uses the local Nokogiri 1.13.8 fork from the Mac SDK, or specify `--src /path/to/gumbo-parser/src`. It remains outside this repository. The demo parses real HTML and prints `greeting: A & B (2 items)`. The script also compares tree output and parser error counts with a reference build.
