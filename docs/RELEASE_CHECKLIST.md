# IronC 0.1.0-rc.1 release checklist

This is a local release candidate for a C17 subset. Check marks require recorded executions or a reviewable artifact. Linux x86-64 under Unicorn and Darwin x86-64 under Rosetta are separate environments. Neither is native Linux evidence.

## P0 · Correctness and release blockers

- [x] Reconcile the 83e9a09 bootstrap logs. Hosted Stages 2 and 3 agree on 16 objects and the executable. Three ELF generations agree on all 44 artifacts, with 158 runs per stage. See [status](STATUS.md).
- [x] Verify atomic _Bool conversions against the independent value model and contention checks on hosted Stages 0–3. Preserve the Clang discrepancy.
- [x] Commit the integer rounding oracle and check all 2,052 scaling inputs at both levels, including the two disputed near-halfway x87 inputs.
- [x] Close the interrupted Debug suite. Resolve or isolate both 600-second guest SQLite -O0 timeouts without discarding the optimized evidence.
- [x] No known unresolved wrong code or crashes for the documented workload. Reduce every new failure and keep a regression.
- [x] Final candidate passes clean Release, Debug, ASan/UBSan, original acceptance, mixed ABI and bootstrap checks. Separate blocked platforms and tests.

## P1 · Portfolio release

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

Full ISO coverage, complete libc and libm, additional architectures, PGO, LTO, vectorization and a live WebAssembly explorer are deferred. The candidate does not depend on them.

## Local verdict

Ready for local demonstration. The [verification matrix](TESTING.md), [two bootstrap paths](SELF_HOSTING.md), [workload results](APPLICATIONS.md) and [measured performance](BENCHMARKS.md) cover compiler source revision 3e87131. A separate clean build reproduced the Release binary and passed 58/58 suites. The installed tools built and ran queens, and the driver and explicit partial link produced identical static ELF images. The demo was regenerated and exercised in Chrome. The original acceptance tree matches 43702f4.

## Publication checks

- [ ] Obtain native Linux x86-64 GCC and Clang results from the [workflow](../.github/workflows/linux.yml), including the manual deep job. No Linux kernel or GCC toolchain was available locally.
- [x] MIT selected for original work. The source distribution excludes downloaded dependencies and SDK code. See [attribution](APPLICATIONS.md#attribution-boundary).
- [ ] Verify the public source, deployed explorer and release links.
