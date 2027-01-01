# Defending IronC in a technical interview

## Start with a checkable claim

“IronC compiles its own 16 compiler units, emits real x86-64 objects and reaches byte-identical second and third generations. I also rebuilt its assembler, static linker and runtime with its own ELF tools. I verified the hosted compiler on native Linux and rebuilt the static tools in an x86-64 emulator. I checked the results against separate implementations because a compiler can reproduce its own defects.”

Be ready to show the [bootstrap logs and method](SELF_HOSTING.md), then open the [explorer](https://jonathannerd.github.io/IronC/). Choose one program and explain each change in representation. Avoid using lines of code or a sum of repeated test runs as a measure of correctness.

## Walkthrough 1 · A local that disappears

Open [mix.c](../explorer/examples/mix.c). The function computes `x * 33u`, assigns it to y, then returns `(y ^ 17u) + 7u` along a constant true edge. For input five the product is 165, the XOR result is 180 and the printed value is 187.

```sh
cc=build/ironc
src=explorer/examples/mix.c
"$cc" --dump-tokens "$src"
"$cc" --dump-ast "$src"
"$cc" -O0 --dump-cfg "$src"
"$cc" -O1 --emit-ssa "$src"
"$cc" -O1 --dump-ir --optimization-report --verify-each "$src"
"$cc" -O1 --dump-asm "$src" -o build/mix.s
"$cc" -O1 -fintegrated-as "$src" -o build/mix
build/mix
```

1. **Tokenization and preprocessing.** [lex.c](../src/lex.c) performs trigraph replacement and line splicing, recognizes preprocessing tokens and preserves spelling and locations. [pp.c](../src/pp.c) handles includes, conditional groups and macros. `expand` tracks disabled macro names per expansion and `substitute` distinguishes ordinary substitution, stringification and pasting. The token dump is after expansion. For a visible substitution, switch to matrix.c and find the occurrences of N that became 2.
2. **Parsing and semantics.** [parse.c](../src/parse.c) has recursive-descent declarations and statements. `expr` climbs precedence. Parentheses force the XOR before the addition. `lookup` distinguishes a typedef name from a value in the current scope. `common` selects an arithmetic type and `convert` enforces conversion rules. The typed AST has a u32 multiplication with children var x and const 33. A [Node](../src/iron.h) stores that operation, type, token and links to operands. Try assigning to a const object in [diagnostic.c](../explorer/examples/diagnostic.c) to see `writable` reject it.
3. **Lowering.** In [ir.c](../src/ir.c), `addr` and `lower_node` separate the location of y from its stored value. Before optimization the CFG has true and false successors of B2. In the optimized dump, `v48 = *.u32 v128 v40` supplies the product. The branch is now an unconditional edge to B3. The return uses `v104`. Virtual names may change when the compiler changes.
4. **Optimization.** [opt.c](../src/opt.c) removes unreachable blocks and dead pure results. [ssa.c](../src/ssa.c) promotes eligible locals. The product flows directly to the XOR. Value numbering and move forwarding preserve types. The [before-and-after assembly](OPTIMIZATIONS.md) shows why a single-use literal need not occupy a temporary register.
5. **Encoding.** [x86.c](../src/x86.c) selects `imulq $33, %rax`. A 32-bit write to eax clears the high half, implementing the unsigned truncation. [assembler.c](../src/assembler.c) chooses an immediate multiply encoding and the register fields. The integrated route serializes those bytes and fixups directly to the target object.

**Question. Why keep a branch to the next block in the printed IR?** A terminator makes the CFG explicit for verification and transformation. The emitter can recognize a fall-through while laying out assembly. IR instruction count alone is a poor machine-code metric.

## Walkthrough 2 · A loop, a backedge and simultaneous assignment

In [pointers.c](../explorer/examples/pointers.c), `result += *p++` must load the old pointee. Run the following commands.

```sh
build/ironc --emit-ssa explorer/examples/pointers.c
build/ironc -O1 --dump-ir explorer/examples/pointers.c
build/ironc -O1 --dump-cfg explorer/examples/pointers.c
```

The SSA snapshot at this revision has two loop-header phis.

```text
v256 = phi.i32 [B4: v272] [B2: v288]
v232 = phi.u64 [B4: v240] [B2: v280]
```

B4 supplies the initial sum and pointer. B2 supplies the values after an iteration. The optimized body computes `v160 = +.u64 v232 v152` with v152 equal to four and also computes `v168 = load.i32 v232`. Computing a new address before the load is safe because the load still names the old pointer. The loop returns 42.

**How do phis get there?** `dominance` computes immediate dominators. `place_phis` uses the iterated dominance frontier and live-in information. `rename_tree` changes versions along the dominator tree and restores the previous versions when leaving each subtree. A version assigned in one sibling cannot silently appear in another. The dense frontier representation explains the 1,024-block cutoff.

**Why would early folding be unsound?** A sparse solver might first see only zero entering the header. The backedge can make the value varying. [propagate.c](../src/propagate.c) tracks executable edges and users until the worklist converges. Rewriting too early freezes the first iteration's value.

**How do you execute a phi?** Put transfers on the corresponding incoming edge. Split a conditional edge if its copies would otherwise execute along the wrong path. For `a ← b, b ← a, c ← a` first copy a to c. Save a, overwrite a with b, restore the saved value into b. `copies` and `verify_copies` implement scheduling and symbolic replay. [The regression](../tests/parallel_copy.py) enumerates all 256 four-way mappings.

**Where do spills go?** [allocate.c](../src/allocate.c) records local ranges. It can reuse %r8–%r11 after a last use and chooses a farthest-ending range under pressure. Values live through a call or between blocks keep stack homes. `compact` reuses eligible temporary homes. Stable object addresses and saved stack marks stay fixed. This simplicity costs extra loads on hot loop edges. A global allocator would need live-in/out sets and an explicit call-clobber model.

## Walkthrough 3 · ABI and stack frame

Generate assembly for [points.c](../explorer/examples/points.c) with `build/ironc -O1 -S explorer/examples/points.c -o build/points.s`. Point contains two doubles. `move` receives them in %xmm0 and %xmm1 and receives dx in %xmm2. The prologue pushes %rbp, sets the frame base, subtracts 32 from %rsp and stores those three inputs at −16, −8 and −24. It returns the updated pair in %xmm0 and %xmm1. The caller prints `(3.75, 4.00)`.

- **How is a mixed record passed?** `classify`, `merge_class` and `place` in x86.c classify consecutive eightbytes. For a leading double followed by int, the first available vector and integer registers can carry the two parts. If either bank is exhausted for that record, the whole argument goes to memory. A large aggregate return uses a hidden destination pointer.
- **What about ordinary calls?** The integer argument bank is RDI, RSI, RDX, RCX, R8, R9. The vector bank is XMM0–XMM7. The stack is 16-byte aligned immediately before call. The return address occupies eight bytes at entry. RAX carries ordinary integer results. A default real long double result uses the x87 stack.
- **What makes printf different?** Default promotions include float to double. The caller communicates vector-register usage through AL. `va_start_code` sets the initial GP and FP offsets. `va_arg_code` and `va_record` choose the register save area or overflow area and advance the state. [va_postfix.py](../tests/va_postfix.py) exercises postfix expressions on the argument result in register and stack cases.
- **Why save %rsp for a VLA?** Its size becomes known at execution. Save the prior pointer, align the new allocation and restore it on exits from the declaration's scope. A branch entering after the allocation would miss the initialization. `verify_stack` checks incoming scope chains.

## Walkthrough 4 · From an unresolved name to an executable

```sh
python3 scripts/runtime.py build
build/ironc --target=x86_64-linux-gnu -fintegrated-as -O1 -c examples/queens.c -o build/q.o
build/iron-as runtime/start.s -o build/start.o
build/iron-ld -r build/q.o -o build/partial.o
build/iron-ld build/start.o build/partial.o build/libiron.a -o build/standalone
```

On Linux use `readelf -h -S -s -r build/q.o` and `readelf -l build/standalone`. The first file carries sections, symbols and pending references such as putchar. The second has an entry address and loadable segments. [elf.c](../src/elf.c) writes headers and tables explicitly. [link.c](../src/link.c) resolves names, extracts required archive members, aligns sections, reserves GOT entries where needed and applies fixups. The entry code in [start.s](../runtime/start.s) calls main.

**Work out a relocation.** For a PC-relative field at offset 12, target 40 and addend −4, `S + A − P` is 24. The processor adds this to 16, the address after the field, reaching 40. Forgetting the bias jumps four bytes too far. The linker checks that the displacement fits. Local branch relaxation must reconsider outer jumps when an inner jump widens.

**Why separate sections and segments?** Sections organize object data for linking. Program headers describe mappings for the loader. BSS contributes memory without storing a page of zeros in the file. An address in TLS is relative to a thread pointer and cannot be resolved as an ordinary data address.

## Hard questions and regression stories

| Question | Answer to defend |
|---|---|
| What does byte identity prove? | Deterministic convergence for these inputs, flags and tools. A consistent miscompile could survive. Show the independent math model, reference disassembly and mixed ABI tests alongside [bootstrap results](SELF_HOSTING.md). |
| How do you debug a disagreement with Clang? | Check defined behavior and ABI first. Reduce the expression and model its conversions. For atomic boolean addition, true plus one promotes to integer two and converts back to true. The observed low-bit result differed. [The test](../tests/atomic_boolean.py) compares an ordinary boolean model and separately stresses contention. |
| Why did an extended-precision result disagree with libm? | A value just above half the least positive subnormal must round upward under nearest rounding. The integer oracle retains the discarded bits. Darwin returned signed zero on samples 854 and 855. Compare [the exact model](../tests/scaling_model.py) with the recorded precision and input. |
| Describe a frontend bug. | A parenthesized multidimensional declarator left an enclosing array size computed from a placeholder. Rebuilding the surrounding types fixed the row stride. See [the worked case](DESIGN.md#declarators-and-bit-fields). |
| Can literal placement change execution? | Yes. Darwin printf rejected a %n format placed in writable data. String literals now have read-only storage. A writable array initialized from a literal still needs its own copy. See [readonly.py](../tests/readonly.py). |
| How does this compare with GCC, Clang or TinyCC? | Demonstrate IronC's particular scope. It exposes a small SSA pipeline, handwritten x86 selector, two object formats and a static linker in one tree. GCC and Clang serve as independent references where available. TinyCC is another compact compiler worth comparing for implementation size and compilation latency. There is no TinyCC measurement here. The [measured Clang comparison](BENCHMARKS.md) shows the generated-code gap. |

## Exercises

1. Replace 33u with 32u in a scratch copy of mix.c. Predict the arithmetic and compare IR, optimization report and assembly. Explain why the low 32 bits matter.
2. Add a third double to Point. Predict the change in return convention, then test both caller and callee directions using [elf_abi.py](../tests/elf_abi.py) as a pattern.
3. Add a counter for immediate selections in `integer_source`. Print it after assembly, since the IR report runs earlier. Check that enabling the counter leaves assembled bytes identical.
4. Add a regression for a local branch spanning exactly 127 bytes and grow the body one byte. Inspect the changed encoding and redo the displacement calculation.
5. Disable one safe optimization on a local branch, rerun its focused test and measure code bytes, runtime and compile time independently. Explain any conflicting results.
