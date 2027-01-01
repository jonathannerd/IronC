# Self-hosting and toolchain independence

## One-command verification

```sh
scripts/verify-bootstrap.sh
```

Use an LP64 host with the prerequisites in [testing](TESTING.md). This command configures CMake, builds Stage 0, creates a fresh bootstrap directory and verifies every generation. To retain the directory name and use an explicit Release configuration, run

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
BUILD=build scripts/verify-bootstrap.sh >build/host.log
host=$(tail -1 build/host.log)
"$host/stage3/ironc" -O1 --verify-each -fintegrated-as examples/queens.c -o build/q
build/q
```

[bootstrap.py](../scripts/bootstrap.py) takes the CMake translation-unit list and include/define flags from compile_commands.json. It selects only the compiler target and invokes the previous generation for every unit with `-O1 --verify-each -fintegrated-as`. A failed unit stops the stage. The mixed-unit debugging mode cannot satisfy verification. All commands and per-suite logs are inside the new directory.

| Generation | Producer in the verified Darwin run | Execution evidence |
|---|---|---|
| 0 | Apple Clang 21, native arm64 | Full CTest matrix, acceptance and independent suites |
| 1 | Stage 0 IronC, all 16 units | x86-64 via Rosetta. Compiled queens and Stage 2 |
| 2 | Stage 1 IronC, all 16 units | x86-64 via Rosetta. Compiled queens and Stage 3 |
| 3 | Stage 2 IronC, all 16 units | x86-64 via Rosetta. Compiled queens, differential and upstream workloads |

Each self-built generation compiled the acceptance queens case to an executable returning **92**. The separate example above prints the counts through board size eight. [verify.py](../scripts/verify.py) exercises all four compilers and compares the Stage 2/3 object sets, each object's bytes and the linked executable. Each stage passed the [recorded suites](TESTING.md). The hosted route retains the system link driver, startup objects, libc and OS. No external C frontend or preprocessor handles candidate source.

## Static Linux route

The next workflow requires Python with Unicorn 2.1.4 and a built tree. It explicitly emulates x86-64 Linux tools even when invoked on Linux. The normal native static command is shown in the [driver guide](USAGE.md#independent-elf-path).

```sh
python3.12 -m pip --isolated install --no-deps --only-binary=:all: --target build/emulator unicorn==2.1.4
python3.12 scripts/linux_bootstrap.py build >build/elf.log
guest=$(tail -1 build/elf.log)/stage3
python3.12 scripts/guest_checks.py "$guest"
```

[linux_bootstrap.py](../scripts/linux_bootstrap.py) snapshots inputs. Hosted IronC, iron-as and iron-ld produce the first static generation. Each subsequent generation runs the previous ELF binaries with bounded virtual files. The compile-only driver uses its own preprocessor, IR, optimizer, backend, assembler and ELF writer. Python schedules the three tools separately and checks output. `iron-ld --archive` builds libiron.a and `iron-ld -r` exercises partial linking. Each tool is linked directly and from the partial object. The two images must match.

All three generations matched on **44 artifacts** per generation. The set contains 31 C objects, three assembly objects, one runtime archive, three primary executables, three partial objects and three relinked executables. Each generation performed 160 program runs and rejected an invalid unit while preserving the old object. Additional Stage 3 checks ran 19 programs and four negative cases per level plus separate IR, timestamp and dependency tests.

## Binary identity at 3e87131

| Executable | Stages with matching SHA-256 |
|---|---|
| Darwin hosted, 1–3 | `c1162aa022940f41b40b7e4c83be4ae86806cb45e91264fcd861676afed13df5` |
| Static Linux, 1–3 | `737fe9bfb9ae490f0adbd5f5b3ccbf30817f73c51d8735f10e8781779a433b47` |

Identity is checked within a single fixed build. Paths embedded in hosted resource definitions, build flags and platform linkers can change the hashes in another checkout. On a mismatch start with the first different object, compare its commands, text, symbols and relocations, then inspect link metadata. A fixed point demonstrates reproducibility. Shared compiler bugs can persist in every generation, so the independent models, encoders, ABI partners and application outputs remain essential.

The emulator implements a bounded syscall model. It cannot validate kernel loading, signal delivery, the Linux dynamic linker or glibc. The [Linux workflow](../.github/workflows/linux.yml) also asks a native runner to execute the static Stage 3 compiler and linker and run their queens binary.
