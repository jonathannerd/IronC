# IronC | Autonomous overnight implementation

Build IronC in this repository. Write the compiler in portable C17. Its first target is Linux x86-64, System V AMD64, LP64, ELF64. The long-term goal is a complete, optimizing, self-hosting C17 compiler with an independent native toolchain. Work on actual files, compile programs and run them. Start now.

## 1. How to spend this run

I am leaving this running unattended. Maximize the amount of **working, tested compiler functionality** you can deliver in the available session. You have discretion over routine engineering decisions, implementation details and the order of small steps.

- If starting from scratch, get a real executable returning 42 as soon as possible. Then keep going. Continue from that smoke test to real control flow, memory, multiple files and self-compilation attempts. There is no milestone cap for tonight.
- After each working increment, run its tests and the fast regression suite, fix regressions, save a checkpoint, and immediately implement the next useful increment. Never ask me whether to continue at an ordinary milestone.
- If the repo already contains code, establish a baseline, preserve working parts and resume at the first important missing or broken behavior. Read applicable repository instructions and the latest status. Confirm claims against the code and tests. Avoid repeated planning or rewrites.
- Use the work queue below. Prioritize compiling more real programs correctly over building dashboards, broad frameworks or extensive prose. Each level describes evidence to collect. Split it into small changes. While a difficult case is open, keep advancing independent features. Record partial levels accurately. When choosing between otherwise equal features, prefer the one that lets IronC compile more of its own source.
- If progress stalls, reduce the problem to a small failing C program, identify the earliest incorrect stage and try a different solution. If an external dependency is unavailable, continue the work that can be validated locally. Revisit blockers once their prerequisites change.
- Use parallel builds and independent test batches where useful. Keep feedback fast. Avoid large logs, idle waits, speculative infrastructure and long benchmark runs while important language features are missing.
- Continue while useful authorized work and session capacity remain. Keep changes recoverable throughout, since interruptions can happen without warning. Do not launch a background agent, schedule future work or try to bypass execution or permission limits.

## 2. Compiler boundaries

Implement source handling, preprocessing, lexing, parsing, type checking, constant evaluation, IronIR, optimization and x86-64 instruction selection independently. Use a handwritten recursive-descent parser with precedence climbing or Pratt parsing for expressions. Keep symbol scopes visible during parsing so typedef names and ordinary identifiers are distinguished correctly. Use established algorithms and credit references. No copied compiler implementations, LLVM dependency, parser generator, C-to-C translation, interpreter in place of code generation, input-specific shortcuts or fallbacks to another C frontend.

GCC and Clang may build the initial IronC binary, compile reference programs and ABI test partners, and provide comparison results. Early IronC may invoke a system assembler and linker. A system compiler driver may orchestrate assembly and linking **only on IronC-generated assembly, object files, startup files and libraries**. Do not pass it user C sources, preprocessed C, or IR. Do not run an external preprocessor on IronC inputs. Use direct argument vectors and unique temporary files. Make tool invocations visible with `-v`. Test these boundaries.

Using system libc, startup objects, assembler and linker is expected at first. Document exactly which pieces are external. Distinguish emitting assembly, encoding machine instructions, writing objects and linking executables.

Preserve user files and unrelated changes. Work locally. Do not reset, force-push, publish, deploy, access credentials, modify global settings or install system packages with elevated privileges. Keep generated artifacts in the build area. Use small local commits of only your own changes if the repository permits them. Otherwise preserve the working tree. When a nonessential action would require permission, take a permitted alternative and continue.

## 3. First actions

1. Inspect the repository, build files, host/target architecture, available C compilers, build tools, assembler, linker and executable runner. Keep discovery brief.
2. Prefer CMake, Ninja and CTest, with an out-of-tree build producing `build/ironc`. Use an available generator or a small Makefile/direct compile command if tools are missing. Keep the compiler core in C17. Python 3 standard library is fine for testing. Use existing project conventions when compatible.
3. On a Mac or other non-target host, prefer an already available, permitted Linux x86-64 environment, VM or compatible emulator and toolchain. Run the tests inside that environment where possible. If native execution is unavailable, continue with host-side frontend tests, an IR verifier, cross-assembly and object inspection as available. Record target execution as unverified. Keep Linux x86-64 as the first backend.
4. Build only the infrastructure needed to take the next program through the whole pipeline. Create modules and documents when their first real use arrives. Keep a single command for rebuilding and running the fast tests. Explicitly list compiler sources in the build so negative test files and example programs stay out of the compiler executable.

## 4. Implementation queue

### Level 1 — Source to native executable

Build the smallest genuine path from source locations and tokens through a handwritten parser, typed syntax tree, minimal IronIR, x86-64 assembly and system assembly/linking. Support `-o` and `-S`. Add a readable `--emit-ir` dump. Record the first successful commands.

```c
int main(void) { return 42; }
```

Verify normal process termination with status 42, then a different literal such as 117 with comments and unusual whitespace. Treat nonzero expected program results separately from compiler failures. Inspect the assembly to verify the return value comes from the input. Reject a missing semicolon and trailing garbage with a nonzero compiler status, a `file:line:column` diagnostic on stderr and no newly produced executable. Preserve any existing destination on failure.

### Level 2 — Functions and control flow

Add integer arithmetic with precedence and signed division, comparisons, assignment, nested scopes, local variables, recursion, parameters, return values, if/else, loops, break, continue, short-circuit logic and conditional expressions. Use basic blocks and explicit branches. Start with stack slots and a small scratch register set. Respect stack alignment and live values across calls.

Verify nested calls such as `3 * fib(10) - fib(8)` returning 144 with `fib(0)=0` and `fib(1)=1`. Exercise negative remainders, shadowing, inner-loop break/continue and skipped side effects. Reject undeclared identifiers and invalid jumps. Start small reference comparisons now.

### Level 3 — Memory, calls and a real demonstration

Implement signed and unsigned integer widths, promotions, casts, char, void, pointers, address/dereference, scaled arithmetic, array decay, arrays, strings, basic qualifiers, sizeof, function prototypes, external calls and `-c`. Add a target layout description. Keep host sizes out of target arithmetic.

Compile a recursive N-queens solver using a local array and backtracking. Check the solution counts for sizes 1 through 8 against `1, 0, 0, 2, 10, 4, 40, 92`. Make it a reproducible demo. Also test a pointer swap, string indexing and a call to libc `puts`. A correct explicit prototype is fine before headers work.

Compile and link mixed objects in both directions with GCC or Clang. Use an eight-integer-argument weighted sum with distinct coefficients so stack arguments and ordering matter. Confirm negative arguments, nested calls, stack alignment and preservation of callee-saved registers. A same-compiler round trip alone cannot establish interoperability.

### Level 4 — Headers and multiple files

Add preprocessing tokens, line splicing, comment replacement, quoted and system includes, guards, `-I`, `-D`, conditional directives, object and function macros, prescan, substitution, rescanning, suppression of recursive expansion, stringification, token pasting and variadics. Add `-E`. Retain macro and include locations for diagnostics. Introduce these pieces incrementally, starting with a project header.

Implement globals, static storage and linkage, extern declarations, tentative definitions, typedefs, structure layout, field access, alignment and initializers. Support compiling two source files together and separately, then linking the resulting objects with IronC. Test a guarded header included twice, cross-file state, identical internal names, nested macros and struct offsets. Verify object symbols with available inspection tools.

### Level 5 — Practical C17 and the path to self-hosting

Use real failures in IronC's source to drive remaining implementation. Prioritize nested declarators, typedef shadowing, function pointers, enums, unions, static and designated initializers, switch and fallthrough, goto, labels, bitwise operations, compound assignments, increments, constant expressions and conversions. Implement floating point, aggregate passing/return and variadics including `va_list` with explicit ABI tests. Add a small, documented set of compatible target headers as needed. Do not silently strip unsupported system-header constructs.

Verify a function-pointer dispatch table, an integer variadic sum crossing the register boundary, a mixed double/integer struct passed and returned by value, and rejection of writes through const-qualified lvalues. Add bidirectional cross-compiler tests for every new ABI class. Track missing C17 features individually. Continue toward full language support without making it a prerequisite for bootstrapping or optimization.

### Level 6 — An optimizer whose work can be inspected

Start this incrementally once the relevant IR is stable, even if Level 5 is incomplete. Keep a simple, correct `-O0` path. Define typed operations, target widths, memory effects, block terminators, control-flow edges and call signatures. Validate these invariants before and after transformations. Expose `--emit-ir`, `--emit-cfg`, `--verify-each` and a concise optimization report as they become real.

Start `-O1` with constant folding, safe algebraic simplification, constant branch folding, unreachable block removal and dead value elimination. Check both semantics and actual changes in IR or assembly. For example, fold `10 * 20`, eliminate a false branch and simplify `x + 0`. Test a call with an unused return value but visible side effects, a store visible through an alias and an observable volatile read. Never let the compiler itself invoke undefined behavior while evaluating target expressions.

Then construct dominators and dominance frontiers, promote eligible locals to SSA, insert and verify phi nodes, rename values and lower parallel copies correctly, including critical edges. Keep escaping, aliased, atomic or volatile objects in memory when required. Add sparse conditional constant propagation, value numbering, loop-invariant code motion and linear scan allocation with spills as justified. Test branch joins, loop backedges, swaps, register pressure and calls. Verify optimized and unoptimized results match on well-defined programs.

## 5. Self-hosting is an early, continuous target

Begin as soon as attempting a real compiler source file yields actionable diagnostics. Do not wait for a custom assembler, linker, libc, a browser UI, all optimizations or complete C17 conformance.

- Derive a manifest of actual compiler translation units, include directories and definitions from the real build. Keep it current. Prefer straightforward portable C17 and a small explicit platform layer. Preserve necessary functionality.
- Compile one real unit at a time with IronC. Track preprocessing, parsing, object generation, linking and runtime separately. Use actual object success counts over the full manifest. Group failures by root cause and fix the issue unlocking the most units. Preserve a reduced regression for each.
- Try a mixed build replacing one host-built compiler object with its IronC-built counterpart. Run the compiler tests with that binary. Increase coverage toward a full rebuild. Label all mixed builds as partial.
- Automate isolated clean builds in `scripts/bootstrap.sh` and verification in `scripts/verify-bootstrap.sh` when useful. Stage 0 is IronC built by a host compiler. Stage 0 compiles all IronC C sources to produce Stage 1. Stage 1 rebuilds them to produce Stage 2. Repeat for Stage 3 when possible. Use separate output trees, capture commands and forbid fallback to a host C compiler or stale objects.
- Run the same relevant test suite on each generation. Compare later generations under identical flags, paths and deterministic settings. Investigate differences. Report self-compilation, a passing self-built compiler, repeatable bootstrap and binary identity separately. Disclose every external tool, library and header dependency.

## 6. Evidence during development

If the optional `acceptance/` pack exists, use its tests as an independent baseline. Leave the supplied checks intact and add your own regression suite. If absent, implement equivalent checks as each feature lands. No external download is required. Example commands from the project root on a compatible Linux host follow. Adjust build paths to match the repository.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
python3 acceptance/run.py ./build/ironc --through 1
python3 acceptance/run.py ./build/ironc --through 3 --cc gcc
python3 acceptance/compare.py ./build/ironc --cc gcc --seed 2027 --count 16
python3 acceptance/run.py ./build/ironc --through 6 --cc gcc
python3 acceptance/run.py ./build/ironc --through 5 --flag=-O1 --cc clang
python3 acceptance/compare.py ./build/ironc --cc clang --flag=-O1 --seed 3000 --count 100
```

Run only commands whose prerequisites exist. Increase `--through` as features land. Use `--case queens` for a focused check. The supplied comparator needs loops, calls, modulo, logic and an external `putchar` declaration. Substitute an available reference compiler and report which one ran. The fixed checks sample each level. Add independent unseen cases and tests for the rest of each level.

- Launch each test with fresh outputs and a timeout. Check compiler diagnostics, program stdout, stderr and status. For larger values compare full outputs, since exit status alone loses information. Exercise invalid and malformed source, diagnostics, repeated compilation and failures that should leave no broken artifacts.
- Compare only defined, deterministic behavior with matching targets. Start with small seeded batches and scale toward 1,000 distinct programs once stable. Expand the generator beyond arithmetic to pointers, aggregates and multiple units. Track distinct programs separately from inputs, flags, retries and reference compiler runs. Investigate reference failures and source validity before attributing a difference to IronC.
- On a discrepancy, preserve source, seed, flags, tool versions, actual and expected output. Minimize, fix and retain the regression. Periodically run the compiler under AddressSanitizer and UndefinedBehaviorSanitizer where available. Verify release builds too. Keep a fast local test path even if CI or external packages are unavailable.
- Do not disable a failing test, silently ignore an option or accept syntax whose meaning is lost. Diagnose unsupported constructs. Record passes, failures, skips and blocked checks separately. Never claim conformance, performance, self-hosting or compatibility from projected results.

## 7. Continue beyond the initial targets

If the main path is stable and work time remains, keep implementing the highest-value unfinished items. Keep the full project vision in the roadmap. Bring a small IR demo forward as soon as the underlying compiler dumps work, without delaying core implementation.

1. Fill C17 language gaps with positive and negative tests, including bit-fields, compound literals, alignment, generic selections, qualifiers, optional features and atomics. Document implementation-defined choices. Distinguish language coverage, library coverage and GNU extensions. Add accurate C90, C99, C11 and C23 modes progressively.
2. Build and run an available, appropriately licensed real C project. Start small, then target unmodified Lua, zlib, LZ4 and SQLite. Record version, flags, changes, tests passed and known failures. Never count parsing as successful execution.
3. Once IR and optimizations are meaningful, build a small local explorer showing actual C source, diagnostics, typed AST, CFG, IR before/after and assembly. Start with a static report generated from compiler dumps. Keep it separate from the core. Avoid exposing a service for executing arbitrary code.
4. Validate selected rewrite rules using exhaustive small domains, randomized equivalence checks and an optional IR interpreter used only for verification. Compare generated code and compile time on reproducible workloads. Record hardware, flags, repeated measurements, variability and regressions.
5. Extend native independence through shared instruction encoding, relocatable ELF writing, a standalone `iron-as`, archive support, a static `iron-ld`, a freestanding runtime and eventually IronLibC. Test mixed objects, symbols, relocations and system-library interoperability at each step.
6. Pursue graph coloring, advanced loop and interprocedural optimization, vectorization, PGO, LTO, DWARF, static analysis, sanitizer instrumentation and additional targets beginning with Linux AArch64. Leave macOS ARM64, Windows x86-64, RISC-V and WebAssembly until the primary backend is reliable. Do not build empty scaffolding for future work.

## 8. Checkpoints and the morning handoff

Keep records short and useful to the next session. Respect existing `AGENTS.md` instructions. Put stable build commands and invariants there if appropriate. Maintain `docs/STATUS.md` with the latest working demo, exact commands, test counts, active defects, first reproducible blocker and next concrete implementation step. Track language support, bootstrap progress and design decisions as evidence accumulates. Explain important algorithms with one worked example, tradeoffs, complexity and a failure case so I can defend the implementation in an interview.

At each stable checkpoint, make the repository resumable and keep working. Before ending, if possible rebuild from a fresh build directory, rerun the strongest supported checks and reproduce the best demo. Leave me a concise report with these items.

- The most advanced program actually compiled and run by IronC, its output and the commands I can use to repeat it.
- What IronC implements itself, what is external, and the strongest bootstrap stage actually verified.
- Real test counts by suite, target, compiler and optimization level, including failures and checks that could not run.
- The most important unresolved defect, its reproducer and the next implementation action.
- One short continuation instruction pointing the next session to the saved state.

A passing reference run with GCC or Clang is evidence about the test harness only. Count an IronC result only when the candidate executable actually used was the current IronC build.

Begin with repository inspection and the first working program now. If a compiler already exists, verify its strongest claim and extend it immediately.
