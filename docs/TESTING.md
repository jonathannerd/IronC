# Verification guide

Use CMake 3.20+, a C17 toolchain, Python 3.10+ with assertions enabled and Make. The core build accepts CMake 3.16. Full checks additionally use Clang and llvm-objdump, LLD for the independent layout comparison, a CX16-capable execution environment, and either native x86-64 Linux or an appropriate ELF runner. The guest bootstrap specifically uses Unicorn. On Apple Silicon install the Xcode command-line tools and Rosetta first. See [self-hosting](SELF_HOSTING.md) for the isolated emulator option.

## Native Linux

The [Ubuntu 24.04 run](https://github.com/jonathannerd/IronC/actions/runs/53157534101) used x86-64 runners. Each normal build selected its host compiler as `cc` for the build, reference tests and system link. Tests that require specific Clang behavior select Clang explicitly.

| Configuration | CTest | Additional checks |
|---|---|---|
| GCC Debug and Release | 58/58 each | 36 static ELF programs per build, executed natively |
| Clang Debug and Release | 58/58 each | Same 36 programs per build, plus browser and documentation checks in Release |
| Clang Debug with ASan+UBSan | 58/58 | 1,024 mutations and 512 advanced mutations, both seeded |

No suites were skipped. Linux runners also install Unicorn for tests that inspect or constrain syscalls. The [hosted bootstrap and static application runs](https://github.com/jonathannerd/IronC/actions/runs/53157533050) execute natively. The ELF toolchain bootstrap intentionally uses emulation for its virtual filesystem.

## Local matrix

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
ctest --test-dir build -j3 --output-on-failure
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug -j3
ctest --test-dir build-debug -j2 --output-on-failure
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -g -fno-sanitize-recover=all"
cmake --build build-asan -j3
ctest --test-dir build-asan -j2 --output-on-failure
python3 tests/malformed.py build-asan/ironc 1024 --jobs 2 --seed 94632
python3 tests/malformed.py build-asan/ironc 512 --advanced --jobs 2 --seed 86864
```

Use `ctest --test-dir build -R '^(acceptance|integrated|integer_sources|installation)$' --output-on-failure` for a focused check. Inspect skipped tests and blocked messages when comparing machines. Installing the emulator under build/emulator lets separate CMake trees find it. The sanitizer flags instrument the compiler and tools built by the host. They do not add instrumentation to generated programs.

## Evidence for compiler 3e87131

Apple M4, Darwin 27, Apple Clang 21. Darwin x86-64 output ran through Rosetta. Linux x86-64 output ran under Unicorn 2.1.4. The supplied [acceptance directory](../acceptance/) is unchanged from 43702f4.

| Population | Result and interpretation |
|---|---|
| Clean Release / Debug / ASan+UBSan | 58/58 CTest suites in each, zero skipped. The same suite can cover many inputs. |
| Hosted Stages 0–3 | Per compiler, 28/28 supplied cases through Level 6 at -O0, 24/24 through Level 5 at -O1 and 28/28 at integrated -O1. Four cases unselected in the middle configuration. 259 independent checks per configuration. |
| Encoder and linker | 334,211 instructions and destinations compared in 127 objects against Clang and llvm-objdump. 36 executed static programs, each matching its partial link and the LLD reference payload. |
| ABI | 28 mixed IronC/Clang ELF caller/callee runs at the two levels. Additional hosted tests include records, variadics, complex, enums, legacy definitions and threaded atomic operations. |
| Sanitized input mutations | Seed 94632 yielded 956 diagnostics and 68 accepted. Advanced seed 86864 yielded 496 diagnostics and 16 accepted. No crash, timeout or sanitizer report. Acceptance can be correct after mutation. |
| Generated C, hosted Stage 3 | 200 distinct single-unit programs and 1,200 inputs at integrated -O1. 64 more distinct two-unit programs at both levels. Separate earlier batches are in [status](STATUS.md). |
| Mathematical models | 2,052 exact scaling inputs per level. 100 equivalent unsigned-expression pairs, 7,300 expected values per configuration. 6,144 modeled boolean updates plus 24,000 contended toggles per level. Counts represent inputs or operations, not independent C programs. |

## Independent checks

```sh
python3 scripts/compare.py build/ironc --flag=-O1 --flag=--verify-each --flag=-fintegrated-as --count 200 --seed 26000 --jobs 2
python3 tests/differential.py build/ironc --count 64 --seed 99560 --jobs 2
python3 scripts/linux.py build --integrated --native-link
node --check explorer/app.js
python3 tests/explorer.py build/ironc
python3 scripts/check_release.py
```

Pass `--chrome google-chrome` or a browser executable path to the explorer test to exercise every available pane and optimization mode at three viewport sizes. Custom C files are inspected without executing their programs. The release checker recalculates medians and median absolute deviations, regenerates the chart, validates image formats and checks local documentation paths and anchors.

The supplied seeded generator tests control flow and calls. [differential.py](../tests/differential.py) generates separate translation units with bounded or unsigned arithmetic, small records and callbacks. [integer_sources.py](../tests/integer_sources.py) explicitly masks to the target width and limits shifts. [scaling_model.py](../tests/scaling_model.py) uses integer rounding independent of host libm. The historical [investigations](STATUS.md#earlier-investigations) retain the Darwin scaling and boolean disagreements. A disagreement requires checking the C input, target ABI, expected bits and reference assumptions before assigning blame.

## Automation

[Linux CI](../.github/workflows/linux.yml) has GCC and Clang Debug/Release jobs plus a Clang sanitizer job. It selects cc in a job-local directory, runs hosted and native ELF tests, validates the demo and checks a short benchmark. Scheduled and manual jobs add bootstrap, expanded generators, digest-checked upstream builds, emulated ELF generations and native replay. Use the [Actions history](https://github.com/jonathannerd/IronC/actions/workflows/linux.yml) to inspect a specific revision. Ordinary pushes run the five build jobs. Select **Run workflow** on the default branch to include the longer bootstrap job.

Retain the failing command, seed, generated source and exact outputs when reducing a discrepancy. Prefer a small regression under tests/ over editing the supplied checks. Use [the bootstrap guide](SELF_HOSTING.md) and [application tests](APPLICATIONS.md) to verify a fix at a stable checkpoint.
