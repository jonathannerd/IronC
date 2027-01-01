# IronC 0.1.0 release checklist

The release covers a C17 subset on x86-64. The [test guide](TESTING.md) records native Linux, Unicorn and Rosetta results separately.

## P0 · Correctness and release blockers

- [x] Reproduce the hosted Stage 2 and 3 executable and all 16 objects. Three ELF generations agreed on all 44 artifacts with 160 runs and one rejection per stage. See [status](STATUS.md).
- [x] Verify atomic _Bool conversions against the independent value model and contention checks on hosted Stages 0–3. Preserve the Clang discrepancy.
- [x] Commit the integer rounding oracle and check all 2,052 scaling inputs at both levels, including the two disputed near-halfway x87 inputs.
- [x] Complete the Debug suite. Recheck the guest SQLite -O0 timeout under the original 600-second cap. The full build completed in 199.48 seconds.
- [x] No known unresolved wrong code or crashes for the documented workload. Reduce every new failure and keep a regression.
- [x] Pass clean Release, Debug, ASan/UBSan, original acceptance, mixed ABI and bootstrap checks.

## P1 · Release readiness

- [x] Audit C17 coverage by feature, implementation and test. Separate hosted headers from the freestanding runtime.
- [x] Measure a real code generation bottleneck, land a tested improvement and compare equivalent workloads before and after.
- [x] Supply repeatable benchmarks with checked output, warmups, samples, tool versions, timing variation, code size and execution environment.
- [x] Run pinned upstream projects, including database reopen and compression round trips. Record source provenance and configuration.
- [x] Verify fresh hosted generations and the strongest available ELF path. Provide a one-command verification entry point.
- [x] Validate a curated static explorer with source, tokens, AST, IR, CFG, assembly, diagnostics and checked output at both levels.
- [x] Provide Linux GCC and Clang CI for PRs plus deeper scheduled or manual verification. Validate locally where possible.
- [x] Test installation, quick start and demos. Supply architecture, internals, optimization, testing, self-hosting and interview guides.
- [x] Review license boundaries, README, release notes, known limits, tracked files, baseline acceptance tree and clean working tree.

## P2 · Future work

Full ISO coverage, complete libc and libm, additional architectures, PGO, LTO, vectorization and a live WebAssembly explorer are deferred.

## Local evidence

The [performance samples](BENCHMARKS.md) and [macOS workload results](APPLICATIONS.md) use compiler revision 3e87131. The only subsequent change in the compiler sources was the version string. The 0.1.0 Release build passed 58/58 suites, and both [bootstrap paths](SELF_HOSTING.md) reproduced their artifacts. The installed tools built and ran queens, and the driver and explicit partial link produced identical static ELF images. The demo was regenerated and exercised in Chrome. The original acceptance tree matches 43702f4.

## Publication checks

- [x] Run the [native GCC and Clang matrix](https://github.com/jonathannerd/IronC/actions/runs/53157534101) and the [hosted bootstrap and application workloads](https://github.com/jonathannerd/IronC/actions/runs/53157533050) on Ubuntu 24.04.
- [x] MIT selected for original work. The source distribution excludes downloaded dependencies and SDK code. See [attribution](APPLICATIONS.md#attribution-boundary).
- [x] Verify the public source and [deployed explorer](https://jonathannerd.github.io/IronC/) in Chrome.
