# Compiler design notes

## From text to a value

Splicing precedes tokenization. Each physical line records its start offset in the spliced buffer. The lexer advances past all coincident offsets before assigning a token location. This preserves source positions with one integer per line. Macro substitution records the expansion origin and a set of suppressed macros. Parameters next to # or ## use the original tokens. Other arguments are expanded before substitution. Rescanning includes the remainder of the input, allowing an object-like macro to form a function call with a following parenthesis. Macro and ordinary names use separate 4096-bucket chained tables. Scope exit unlinks each declaration in reverse binding order to expose any shadowed name. Average lookup depends on bucket occupancy and is linear in the worst case. Pathological expansion can exhaust memory.

The parser tracks tags separately from ordinary bindings and typedef names. Expression parsing climbs a fixed precedence table. In `a + b * c` the addition parses its right side with a higher minimum precedence. The multiplication binds inside that call. Assignment instead passes its own precedence, so chains group to the right. With a fixed operator set, expression parsing is linear apart from identifier lookup. A recursive declarator uses a temporary type hole for a parenthesized pointer and fills it after parsing the outer suffix.

## Target and calling convention

LP64, little endian, two's complement, plain char signed. Sizes and natural alignments in bytes are 1 for char and _Bool, 2 for short, 4 for int and float, 8 for long, long long, pointers and double. The implementation assumes a little-endian LP64 host with IEEE binary32 and binary64, arithmetic signed right shift, and POSIX process/file APIs. It evaluates target integer arithmetic on unsigned bit patterns and explicitly narrows results. Division by zero and the signed minimum divided by −1 are never evaluated by the host constant folder.

Aggregate members begin at multiples of their alignment. Size includes tail padding to the largest field alignment. Unions overlay their fields. System V AMD64 classifies the supported naturally aligned aggregates up to 16 bytes by eightbyte. A double followed by an int uses XMM0 and RDI when passed first, XMM0 and EAX on return. Integer members win over SSE in a shared chunk. Insufficient registers send the whole aggregate to the stack. Larger returns receive a hidden result pointer. The stack is 16-byte aligned before call, and live values that cross calls retain memory homes. Variadic functions save six GP and eight vector registers and track independent offsets into the save area and overflow stack. The ABI tests use external Clang partners in each direction.

## Optimizer

Each block ends with a return, jump or two-way branch. Values have a target type and a unique frame offset reserved as a fallback. Loads, stores, calls, zeroing, variadic operations and volatile accesses are explicit. O0 leaves temporaries on the stack. O1 folds integer constants and safe identities, follows reachable edges, and removes unused pure instructions. Calls, writes, va_arg and volatile reads survive dead result elimination.

Following Cooper, Harvey and Kennedy, immediate dominators are solved to a fixed point in reverse postorder. Join predecessor chains give the dominance frontiers. Cytron et al.'s iterated frontier method places phi functions for direct, nonescaping scalar locals and conditional results. A dominator-tree traversal renames definitions and records predecessor operands. The verifier checks SSA uniqueness, operand dominance and phi edges. For `int k; if (b) k=5; else k=5; return k*8+2;`, two stores become two versions of k and a join phi. Both incoming values are 5. The sparse solver can reduce the return value to 42 even though b stays unknown.

The solver follows Wegman and Zadeck's sparse conditional constant propagation. Values move from unknown to a single constant to varying. New executable edges revisit joins, and operand changes enqueue users. A loop initially presenting 0 can later receive 1 from a backedge. Folding on the first visit would miscompile that loop. The worklist must converge before rewriting. Lattice heights are bounded, though rescanning many-input joins costs extra. A small direct-mapped expression table reuses identical pure computations within one block. Natural loops with a unique unconditional preheader may move safe invariant arithmetic there. Hoisting excludes loads, side effects, floating arithmetic and divisions.

Phi lowering stages every incoming value in a fresh slot before writing any destination. This handles swaps at the cost of extra copies. Conditional predecessors get split edges. A local linear scan in the spirit of Poletto and Sarkar assigns four scratch registers and spills by farthest end. Iterating over a fixed register set is linear in instructions. Cross-edge ranges and call operands stay in memory. The dense dominance frontier matrix costs quadratic space, so functions over 1,024 blocks retain the simpler O1 passes. Per-variable promotion currently rescans the function, favoring inspection over compile speed.

## Frontend measurement

An Apple M4 running Apple Clang 21 Release builds compiled the upstream SQLite 3.46.1 amalgamation three times per configuration. Commands used the defines in scripts/upstream.py plus -fintegrated-as --verify-each -c, with /usr/bin/time -l recording wall time and maximum RSS. The earlier compiler at 905222c used linked lists, a pair of location integers per byte and a copy of every active token range. With chained tables, compact locations and ownership transfer of ordinary text, cmp reported identical Mach-O objects at each optimization level.

| Configuration | Before (s) | After (s) | Peak RSS before → after (MiB) |
|---|---|---|---|
| O0 | 3.84, 3.70, 3.74 | 0.65, 0.56, 0.55 | 602 → 498 |
| O1 | 4.06, 3.95, 3.93 | 0.76, 0.76, 0.76 | 715 → 611 |

These are local compile measurements on one input, including object encoding. The code generated for SQLite did not get faster from this change. The driver retains output paths in its arena, takes a mark, and rewinds to it after each translation unit. The unused portion of the last surviving chunk is zeroed again so the next unit sees fresh allocation state.

## Floating literals

The parser converts decimal and hexadecimal significands directly to the requested binary precision. Factoring powers of ten into fives and twos gives an integer ratio and a separate binary exponent. Normalization and long division emit 24 or 53 significant bits, with fewer bits for subnormal results. Comparing twice the remainder to the denominator chooses round-to-nearest with even ties. For example 1.000000059604644775390626f lies just above a binary32 midpoint. Parsing it as binary64 first loses that distinction. Direct rounding gives 0x3f800001. Beyond 1100 significant digits the parser records a sticky nonzero suffix. Even the smallest binary64 midpoint has a terminating decimal representation within that bound. The bounded limb arrays make work linear in source digits plus a precision-dependent cost.

## Objects, archives and executable layout

The assembler translates the emitted AT&T subset into opcodes, REX prefixes, ModR/M, SIB, immediates and placeholder displacement fields. A reference to a forward branch reserves four bytes. Once the target offset is known, the displacement is the target minus the address after that field. For a field beginning at 12 and a target at 40 the stored displacement is 24. Forgetting the four-byte bias lands four bytes past the target. The encoder can use fixed-width near branches without iterating a relaxation pass. Encoding and filling known fixups take linear work apart from name lookups.

The ELF writer emits relocatable x86-64 code with symbol and relocation tables. The Mach-O writer uses the same encoded instructions and platform relocations. The Linux linker reads little-endian ET_REL inputs, lays out allocated sections by alignment, collects definitions, reserves GOT entries, applies supported relocations and emits separate executable and writable PT_LOADs. An unresolved strong symbol, malformed object or out-of-range relocation must stop the link before output installation. An archive member is pulled when it defines a pending name. Repeated scans allow one member to request an earlier member at the cost of quadratic worst-case archive work. There is no general linker-script, shared-object or dynamic loader implementation.

## Freestanding execution

The Linux runtime supplies private anonymous mappings, C-locale character tests, integer conversion, selected string, file and formatted I/O functions and exit handlers. An allocation has a 16-byte header and its own page-rounded mapping. This keeps free simple and makes small allocations expensive. Raw syscall wrappers have a restricted error interface. Formatting handles integer, string and character conversions. There is no general libc, locale system, floating printf or threading implementation. The compiler explicitly calls exit in the compile-only build to run its cleanup handlers.

Hosted self-compilation uses platform linking and system libc. The freestanding bootstrap takes its compiler list and flags from CMake, changes the header root to the virtual working directory and defines IRON_COMPILE_ONLY. The test fixture maps only explicitly supplied inputs, implements the regular-file operations used by the tools in memory and limits guest time and mapped heap. No guest file path triggers an operation on the host filesystem. The checked ELF stage outputs are ordinary x86 machine code. A comparison across stages tests reproducibility but cannot detect a shared wrong-code bug, which motivates the independent ABI, differential and constant-bit tests.
