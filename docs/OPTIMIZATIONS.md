# Optimizations and correctness boundaries

## Follow one function

```sh
build/ironc -O0 --dump-ir explorer/examples/mix.c
build/ironc -O1 --emit-ssa --verify-each explorer/examples/mix.c
build/ironc -O1 --dump-ir --optimization-report --verify-each explorer/examples/mix.c
build/ironc -O1 --dump-asm explorer/examples/mix.c -o build/mix.s
```

The [example](../explorer/examples/mix.c) multiplies an unsigned input by 33, selects a constant true branch, then XORs with 17 and adds seven. The O1 report for the translation unit counts one simplified branch, two unreachable blocks and two promoted values. Total fixed frames fall from 240 to 48 bytes. Those counters include main.

Profiling generated text revealed repeated materialization of short constants and copies through %rcx. In 69a7c2f the multiplication used the following sequence after x was placed in %r8.

```asm
movabsq $33, %rax
movl %eax, %eax
movq %rax, %r9
movq %r8, %rax
movq %r9, %rcx
imulq %rcx, %rax
movl %eax, %eax
```

With [direct operand selection](../src/x86.c) the corresponding instructions are

```asm
movq %r8, %rax
imulq $33, %rax
movl %eax, %eax
```

`integer_source` can use the right operand's assigned register or frame slot. Adjacent literals must have one use and fit after target normalization. A 64-bit arithmetic immediate sign-extends its 32-bit field. Thus 4,294,967,295 cannot substitute for −1 in a wide operation. Shifts check the target bit width. `integer_literal` uses a zeroing XOR or a zero-extending 32-bit write when exact. `integer_result` can pass an adjacent single-use return value directly in %rax. These changes do not move C object loads across stores or calls.

The integrated assembler handles signed short and full immediate multiply encodings, including high registers. [integer_sources.py](../tests/integer_sources.py) compares 100 equivalent expression pairs over 73 inputs against Python and the reference compiler. [immediates.s](../tests/immediates.s), [encoding.py](../tests/encoding.py) and [tools.py](../tests/tools.py) cover encoding boundaries and invalid operands. The full cross-encoder run compared 334,211 decoded instructions and branch destinations from 127 objects.

## Pass order at -O1

| Step | Decision and safety condition | Regression |
|---|---|---|
| [optimize](../src/opt.c) | Verify, fold, reduce strengths, prune unreachable blocks and remove unused discardable values. Preserve volatile reads, stores, calls, atomic operations and variadic advancement. Power-of-two signed division needs bias for negative dividends. | rewrite.py, signed_division.py, check.py |
| [ssa](../src/ssa.c) | Compute dominators and iterated dominance frontiers. Place live-in phis for eligible nonescaping locals. Rename along the dominator tree and roll back at sibling boundaries. | check.py, dynamic.py |
| [propagate](../src/propagate.c) | Sparse conditional constant propagation tracks executable edges and a three-state lattice. Loop backedges can turn a constant into a varying value. | acceptance/06_optimizer, check.py |
| Forward, number, hoist | Forward same-type copies, reuse pure expressions within blocks and hoist selected safe integer operations into a unique preheader. Loads, floating arithmetic and divisions stay out of speculative hoisting. | check.py, parallel_copy.py |
| Destroy SSA | Schedule simultaneous transfers on incoming edges, splitting edges when required. Break cycles with a temporary and verify by replay. Refold, prune and eliminate. | parallel_copy.py checks 256 four-way mappings |
| [Allocate](../src/allocate.c) | Linear scan within safe regions uses %r8 through %r11. Under pressure prefer the shorter-lived value. Cross-block and call-spanning values retain memory homes. Reuse eligible frame slots after last use. | check.py, arena.py, elf_abi.py |
| [Select and encode](../src/x86.c) | Combine compare and branch, use scaled addressing, select direct sources, then relax eligible local jumps during assembly. | conditions.py, addressing.py, integer_sources.py, branches.py |

`--verify-each` enables additional internal checks. `--emit-ssa` stops before sparse propagation. The dense frontier matrix limits SSA to 1,024 blocks per function. Larger functions keep the simpler O1 passes and reject a requested SSA dump. General alias-based dead-store elimination, interprocedural inlining and vectorization remain future work.

With identical `-O1 --verify-each --target=x86_64-linux-gnu -fintegrated-as -c` options, ELF .text fell from 181,718 to 160,317 bytes for Lua's lvm.c and from 65,534 to 58,926 for LZ4's lz4.c. The [benchmarks](BENCHMARKS.md) include a compiler build and checked runtime comparisons. See the [optimizer notebook](DESIGN.md#optimizer) for algorithm references, complexity and earlier measurements.
