# Compiler design notes

## From text to a value

Translation first converts trigraphs, then splices lines, then recognizes preprocessing tokens. A trigraph for backslash can continue a macro across a physical line. A digraph keeps its spelling for stringification and token pasting and uses the ordinary punctuator for parsing. Identifier lookup compares the decoded UTF-8 bytes, without Unicode normalization. Each physical line records its start offset in the spliced buffer. The lexer advances past all coincident offsets before assigning a token location. Ordinary source needs one integer per line for location tracking. Files containing trigraphs also retain a column map. Macro substitution records the expansion origin and a set of suppressed macros. Parameters next to # or ## use the original tokens. Other arguments are expanded before substitution. Rescanning includes the remainder of the input, allowing an object-like macro to form a function call with a following parenthesis. Macro and ordinary names use separate 4096-bucket chained tables. Scope exit unlinks each declaration in reverse binding order to expose any shadowed name. Average lookup depends on bucket occupancy and is linear in the worst case. Pathological expansion can exhaust memory.

The parser tracks tags separately from ordinary bindings and typedef names. Expression parsing climbs a fixed precedence table. In `a + b * c` the addition parses its right side with a higher minimum precedence. The multiplication binds inside that call. Assignment instead passes its own precedence, so chains group to the right. With a fixed operator set, expression parsing is linear apart from identifier lookup. A recursive declarator uses a temporary type hole for a parenthesized pointer and fills it after parsing the outer suffix.

An external function whose file-scope declarations all use inline without extern supplies only an inline definition. IronC type-checks its body and emits calls to the external definition. A later extern declaration can require emitting that same body. The parser tracks declaration state per symbol and defers this decision and the mutable-static check to a final linear pass. Static inline functions retain internal linkage.

## Target and calling convention

LP64, little endian, two's complement, plain char signed. Sizes and natural alignments in bytes are 1 for char and _Bool, 2 for short, 4 for int and float, 8 for long, long long, pointers and double, and 16 for the default long double. The implementation assumes a little-endian LP64 host with IEEE binary32 and binary64, arithmetic signed right shift, and POSIX process/file APIs. It evaluates target integer arithmetic on unsigned bit patterns and explicitly narrows results. Division by zero and the signed minimum divided by −1 are never evaluated by the host constant folder.

Aggregate members begin at multiples of their alignment. Size includes tail padding to the largest field alignment. Unions overlay their fields. System V AMD64 classifies the supported naturally aligned aggregates up to 16 bytes by eightbyte. A double followed by an int uses XMM0 and RDI when passed first, XMM0 and EAX on return. Integer members win over SSE in a shared chunk. Insufficient registers send the whole aggregate to the stack. Larger returns receive a hidden result pointer. The stack is 16-byte aligned before call, and live values that cross calls retain memory homes. Variadic functions save six GP and eight vector registers and track independent offsets into the save area and overflow stack. The ABI tests use external Clang partners in each direction.

## Optimizer

Each block ends with a return, jump, two-way branch or trap. A known _Noreturn call ends in a trap, encoded with ud2. This blocks a fallthrough edge even if an invalid callee returns. Values have a target type and a unique frame offset reserved as a fallback. Loads, stores, calls, zeroing, variadic operations and volatile accesses are explicit. O0 leaves temporaries on the stack. O1 folds integer constants and safe identities, follows reachable edges, and removes unused pure instructions. Calls, writes, va_arg and volatile reads survive dead result elimination.

Following Cooper, Harvey and Kennedy, immediate dominators are solved to a fixed point in reverse postorder. Join predecessor chains give the dominance frontiers. The compiler uses a pruned version of Cytron et al.'s iterated frontier method for direct, nonescaping locals and conditional results. For each variable, reads before the first local definition seed a backward search. An incoming value is live at those blocks and at predecessors that pass it through. Propagation stops at definitions. The frontier traversal inserts a phi only where the value is live on entry. At a join that starts with `x = 10`, neither incoming x is needed. If the first statement is `x += 10`, omitting the phi loses a live value.

The compiler indexes definitions and reads once. It reuses a queue and generation-tagged block arrays across variables. One dominator-tree traversal renames all variables and fills incoming phi operands. A change log restores previous versions after each subtree. Without rollback, a sibling can see a value computed on a path that never reaches it. The verifier checks SSA uniqueness, operand dominance and phi edges. For `int k; if (b) k=5; else k=5; return k*8+2;`, two stores become two versions of k and a join phi. Both incoming values are 5. The sparse solver can reduce the return value to 42 even though b stays unknown.

The solver follows Wegman and Zadeck's sparse conditional constant propagation. Values move from unknown to a single constant to varying. New executable edges revisit joins, and operand changes enqueue users. A loop initially presenting 0 can later receive 1 from a backedge. Folding on the first visit would miscompile that loop. The worklist must converge before rewriting. Lattice heights are bounded, though rescanning many-input joins costs extra. A small direct-mapped expression table reuses identical pure computations within one block. Natural loops with a unique unconditional preheader may move safe invariant arithmetic there. Hoisting excludes loads, side effects, floating arithmetic and divisions.

Before lowering phis, the optimizer replaces same-type scalar moves with their original SSA operands. It collects all aliases first so a loop phi can refer to a later definition. Conversions, bit-field narrowing and extended precision keep their explicit operations. The verifier checks dominance after rewriting.

Each edge needs simultaneous assignments. Skip identities and count outstanding reads of each destination. Emit overwrites with no pending readers first. Each move releases one read. After this queue drains, the remaining assignments form disjoint cycles, each needing one saved value. For `a ← b, b ← a, c ← a`, first copy a to c. Then save a, write b to a and write the saved value to b. Writing a first would corrupt both b and c. A conditional predecessor gets a split edge only if it needs moves. Scheduling and symbolic replay are linear in the number of assignments on the edge. Finding the insertion point also scans the predecessor. A slot-indexed table identifies writers for the current join.

At 654fcb6 the two-value swap in tests/parallel_copy.py fell from 18 IR moves to five. All 256 four-way mappings at nine iteration counts matched an independent simultaneous update. The test also checks exactly 134 cycle saves. Using the 3ff5786 and 654fcb6 binaries on the same 654fcb6 inputs at `-O1 --verify-each -fintegrated-as --target=x86_64-linux-gnu`, the 16 compiler units fell from 719,200 to 632,241 ELF .text bytes. SQLite 3.46.1 with the FTS5 and R*Tree options fell from 4,600,390 to 4,060,437 bytes. These measurements concern code size only.

A local linear scan in the spirit of Poletto and Sarkar assigns four scratch registers and spills by farthest end. Iterating over a fixed register set is linear in instructions. Cross-edge ranges and call operands stay in memory. The dense dominance frontier matrix costs quadratic space, so functions over 1,024 blocks retain the simpler O1 passes. The liveness search costs at most one graph traversal per promoted variable. The dense frontier scan costs one pass over all blocks per definition block or inserted phi. The renaming walk visits each instruction once plus the work to fill incoming operands. Verification arrays and the sparse solver have short-lived arenas. The compiler also releases the translation unit before starting integrated assembly.

On an Apple M4, Release builds at a891039 and 401ec01 compiled Lua 5.4.8 lvm.c with `--target=x86_64-linux-gnu -fintegrated-as --verify-each -O1 --opt-report -c` and the Lua include directory. Three consecutive runs of each compiler under `/usr/bin/time -l` gave these measurements.

| Measure | a891039 | 401ec01 |
|---|---|---|
| Wall seconds | 0.27, 0.27, 0.27 | 0.04, 0.04, 0.04 |
| Peak resident bytes | 120,389,632 | 52,035,584 |
| Object bytes | 1,499,456 | 319,344 |
| Phi nodes | 2,873 | 543 |
| Sum of fixed frames, bytes | 50,800 | 28,688 |

These figures cover one input on the hosted Stage 0 compiler. They measure the combined changes to promotion and allocation lifetimes. The previous ELF compiler exhausted its 64 MiB guest heap on this unit.

## Frontend measurement

An Apple M4 running Apple Clang 21 Release builds compiled the upstream SQLite 3.46.1 amalgamation three times per configuration. Commands used the defines in scripts/upstream.py plus -fintegrated-as --verify-each -c, with /usr/bin/time -l recording wall time and maximum RSS. The earlier compiler at 905222c used linked lists, a pair of location integers per byte and a copy of every active token range. With chained tables, compact locations and ownership transfer of ordinary text, cmp reported identical Mach-O objects at each optimization level.

| Configuration | Before (s) | After (s) | Peak RSS before → after (MiB) |
|---|---|---|---|
| O0 | 3.84, 3.70, 3.74 | 0.65, 0.56, 0.55 | 602 → 498 |
| O1 | 4.06, 3.95, 3.93 | 0.76, 0.76, 0.76 | 715 → 611 |

These are local compile measurements on one input, including object encoding. The code generated for SQLite did not get faster from this change. The driver retains output paths in its arena, takes a mark, and rewinds to it after each translation unit. The unused portion of the last surviving chunk is zeroed again so the next unit sees fresh allocation state.

## Floating literals

The parser converts decimal and hexadecimal significands directly to the requested binary precision. Factoring powers of ten into fives and twos gives an integer ratio and a separate binary exponent. Normalization and long division emit 24, 53 or 64 significant bits, with fewer bits for subnormal results. Comparing twice the remainder to the denominator chooses round-to-nearest with even ties. For example 1.000000059604644775390626f lies just above a binary32 midpoint. Parsing it as binary64 first loses that distinction. Direct rounding gives 0x3f800001. Beyond 1,100 significant digits for binary32 and binary64 or 12,000 decimal digits for x87 the parser records a sticky nonzero suffix. Even the smallest binary64 midpoint has a terminating decimal representation within that bound. The bounded limb arrays make work linear in source digits plus a precision-dependent cost.

Compiler literals and the six narrow and wide runtime functions share this conversion. The parser counts positions in the original buffer. For `L"12e+?"` it backs up to the exponent marker and returns 12 with the end pointer at the third wide character. It also tests wide code points before narrowing. Truncating U+0131 to one byte would incorrectly consume the digit 1. A 13,999-character test verifies rounding above a midpoint when the determining digit falls beyond the stored prefix.

## Native extended precision

The default 16-byte long double stores an explicit 64-bit significand followed by a sign and 15 exponent bits. The last six bytes are padding. With `1.0L + 0x1p-63L`, the significand changes from 0x8000000000000000 to 0x8000000000000001. Converting to binary64 first would erase this difference. The finite constant evaluator normalizes subnormals internally, uses two words for exact products and alignment, and rounds using guard and sticky bits. Division emits 64 quotient bits by repeated comparison and subtraction. The work per expression node is bounded by the target width. Overflow and division by zero in constant evaluation are diagnosed.

An f80 IronIR value points to an aligned snapshot. Arithmetic loads at most two x87 stack entries and pops the result to a snapshot immediately. This costs extra frame space and avoids overflowing the eight-entry x87 stack in nested expressions. The caller places extended arguments on the stack at 16-byte boundaries, including in the variadic overflow area. Scalar and single-field extended returns use ST(0). Unions can change the classes of both eightbytes. A union of long double and long uses a hidden return buffer on Linux. On Darwin the second eightbyte goes in XMM0 alongside the integer register. The bidirectional tests link both layouts against the corresponding Clang target.

## Atomic transfers

For a pair of 32-bit fields, loading each field separately can mix two updates. The frontend raises atomic alignment to eight bytes, then the IR represents the transfer as one unsigned word. A local record snapshot restores the value's type for calls and member selection. Compare-exchange compares representation bits, including floating signed zeros, NaN payloads and record padding. Use padding-free records for reproducible comparisons.

Aligned loads use MOV, sequentially consistent stores use XCHG and integer fetch-add uses locked XADD. More general updates retain the address and right operand outside a compare-exchange loop. If two threads both compute 2.5 from 2.25, the second failed attempt supplies 2.5 and the retry computes 2.75 without reevaluating the C operands. Each attempt costs constant work. Contention can cause unbounded retries.

For a boolean update, the retry loop computes in the promoted type and normalizes each result before compare-exchange. Adding one to true produces two, which converts to true. Masking the low bit would give false. Atomic complex updates retry with a complete pair of components, using one eight-byte transfer for float complex or the opt-in 16-byte path for double complex.

## Complex values

The type checker distinguishes complex arithmetic from record operations. A complex object occupies two consecutive real components in real-first order. Values are captured before splitting them, so evaluating a call returning a complex result once suffices for both projections. The same scalar expressions feed constant evaluation and runtime lowering. An intermediate constant is folded before its parent uses it twice, avoiding an exponential expansion of chained products. Materializing temporary pairs costs stack space and copy instructions.

On SysV x86-64, a pair of floats shares one XMM register and a pair of doubles occupies two. Long double complex arguments go on the stack, with the real and imaginary return components in ST(0) and ST(1). Returning a struct containing that last type instead needs the hidden result pointer. Mixing up these two cases corrupts the call frame.

For (a+bi)/(c+di) the real numerator is ac+bd, the imaginary numerator is bc−ad and the denominator is c²+d². Binary32 and binary64 inputs use x87 intermediates. A long double with exponent 12000 still overflows when squared. Multiplying all four components by a common power of two leaves the quotient unchanged. IronC chooses the negative of the larger denominator exponent, clamped to the range of normal powers. A denominator with both components equal to 2^12000 then becomes 1+i and its squared magnitude becomes 2. This fixed-cost method covers the tested extreme finite ratios. It does not promise correct rounding, full handling of disparate exponents or IEEE special-value recovery.

## Objects, archives and executable layout

The assembler translates the emitted AT&T subset into opcodes, REX prefixes, ModR/M, SIB, immediates and placeholder displacement fields. A reference to a forward branch reserves four bytes. Once the target offset is known, the displacement is the target minus the address after that field. For a field beginning at 12 and a target at 40 the stored displacement is 24. Forgetting the four-byte bias lands four bytes past the target.
For unaligned text the assembler starts local jumps at the shortest width and lengthens those outside −128…127. If an inner jump grows by three bytes, an outer conditional spanning 127 bytes now spans 130 and must grow on the next pass. A sorted list of original ends and prefix sums of savings maps old to new offsets by binary search. With no alignment padding, widening other branches can only increase the magnitude of a crossing displacement. Explicit text alignment and nonlocal targets keep the near form. B candidates take at most B+1 passes, O(B² log B) worst-case time and O(B) extra space. The final pass compacts the bytes and relocates every symbol and fixup. Assembling the same 16 compiler units at 9037192 with build-tls/iron-as and build-relax/iron-as reduced their combined ELF .text sections from 730,330 to 703,242 bytes (3.71%). Input assembly came from -O1 --verify-each --target=x86_64-linux-gnu -S with the build manifest definitions and includes. This measures code size only.

The ELF writer emits relocatable x86-64 code with symbol and relocation tables. The Mach-O writer uses the same encoded instructions and platform relocations. The Linux linker reads little-endian ET_REL inputs, lays out allocated sections by alignment, collects definitions, reserves GOT entries, applies supported relocations and emits a read-only header PT_LOAD, executable code, an optional read-only literal segment and writable storage on separate pages. Literal ownership is explicit. A string literal belongs in .rodata or Mach-O __TEXT,__const, whereas an array initialized from a literal can be mutated. This distinction also matters to Darwin printf, which aborted on %n when the literal format lived in writable data. An unresolved strong symbol, malformed object or out-of-range relocation must stop the link before output installation. An archive member is pulled when it defines a pending name. Repeated scans allow one member to request an earlier member at the cost of quadratic worst-case archive work. There is no general linker-script, shared-object or dynamic loader implementation.

## Linux thread storage

The ELF writer marks thread-local definitions and references STT_TLS. The code loads the thread pointer from %fs:0 and adds a signed R_X86_64_TPOFF32 displacement. The linker places initialized .tdata inputs first. The aligned .tbss tail contributes to PT_TLS memory size only. Startup copies the file bytes into an anonymous mapping and leaves the tail zeroed. The file offset after .tdata can be reused by an ordinary GOT slot because the .tbss address is interpreted only relative to the thread pointer. A 16-byte template with a variable at offset 4 requires displacement −12 from the thread pointer. Ordinary data symbols cannot satisfy a TLS relocation.

The process entry walks argv, envp and the auxiliary vector to find the program headers. For PT_TLS it maps zeroed memory, copies the initialized bytes and sets FS with arch_prctl. This takes linear time in the header count and template size. The test runner supplies the Linux auxiliary vector and emulates that syscall. It delegates address arithmetic, template copying and initialization to the actual x86-64 startup code. Context-switch tests alternate FS between two blocks while observing independent local counters and a common global. No thread scheduler or dynamic loader is provided.

## Freestanding execution

Linux startup preserves the return status in R12D. It takes the addresses of two ELF weak symbols with RIP-relative displacements. A missing symbol gives address zero and a weak reference alone does not extract archive members. This lets a bare main return without libc and lets a buffered program flush even when it registers no callbacks. The normal handler stack pops each callback before invoking it so newly registered callbacks run first. A separate stack serves quick_exit. Each stack holds 32 entries.

The Linux runtime supplies private anonymous mappings, C-locale character tests, integer conversion, selected string, file and formatted I/O functions and exit handlers. An allocation has a 32-byte header and its own page-rounded mapping. This keeps free simple and makes small allocations expensive. Raw syscall wrappers have a restricted error interface. The C-locale formatter supports integers, strings, characters, pointers and real conversions. For a value `m * 2^-k` it computes `m * 5^k` in base 10^9 and moves the decimal point left k places. For example 3/8 becomes 375 with three fractional places. Rounding happens once, before choosing the exponent style for %g. The number of limb operations grows quadratically with the exponent, with fixed storage for the largest x87 case. Very large precisions on streams can require long writes. A shared integer-ratio parser supplies strtof, strtod and strtold with end pointers and range diagnostics. There is no general locale, threading or complete libc implementation.

The math subset computes square roots by extending the integer root one bit at a time. Changing a trial prefix from 2r to 2r+1 increases its square by 4r+1. The remainder then determines final rounding. For trigonometric functions, Payne and Hanek's range reduction uses 1,280 bits of 2/π. Multiplication by the 53-bit significand locates the nearest quadrant and the signed fraction of a quarter turn. Complementing a negative fraction before converting it to extended precision preserves small differences near multiples of π/2. A direct double subtraction of large multiples of π/2 could lose the entire remainder. The fixed-width reduction and polynomial sums have bounded cost. Transcendental functions are approximations with sampled comparisons against the platform library. The compiler explicitly calls exit in the compile-only build to run its cleanup handlers.

Hosted self-compilation uses platform linking and system libc. The freestanding bootstrap takes its compiler list and flags from CMake, changes the header root to the virtual working directory and defines IRON_COMPILE_ONLY. The test fixture maps only explicitly supplied inputs, implements the regular-file operations used by the tools in memory and limits guest time and mapped heap. No guest file path triggers an operation on the host filesystem. The checked ELF stage outputs are ordinary x86 machine code. A comparison across stages tests reproducibility but cannot detect a shared wrong-code bug, which motivates the independent ABI, differential and constant-bit tests.

## Variable-length arrays

For `int a[n][m]`, the declaration saves `4*m` and `n*(4*m)` in hidden locals. A later change to m cannot change the stride of a previously declared array. Adding one to a pointer to a row advances by the saved row size. Parameters undergo the array-to-pointer adjustment, with their bound expressions evaluated at entry. A prototype has its own name scope so `int f(int n, int a[][n])` uses the parameter n even if a file-scope n exists.

A dynamic allocation records the old stack pointer in a fixed slot and rounds the space up to 16 bytes. Each branch out of a scope restores the appropriate saved pointer. A return uses the normal epilogue. A typedef with a variable bound also introduces a scope barrier. Jumping into its scope would skip the evaluation that supplies the stride. The verifier propagates the active declaration chain along reachable edges and checks that incoming chains agree at every join. Its work is linear in the graph and instructions plus the cost of walking the scopes being exited. There is no runtime bounds or stack-overflow check.

## Compact frames and integer rewrites

During lowering, a value gets a virtual number measured in bytes. After linear scan, a register value needs no stack storage. Record snapshots, return buffers, locals, saved stack pointers and ABI save areas get stable addresses. A single-definition temporary confined to one block can return its eight-byte slot to a free list at its last use. Call arguments are read before the result is written, so the result may reuse an argument slot. Values used across edges keep distinct slots. Otherwise the last textual use on a loop backedge could incorrectly free a value needed on the next iteration. The allocation pass is linear in instructions and operands, with storage proportional to the virtual slot count.

At commit 0d36903, compiling SQLite 3.46.1 with the hosted flags in scripts/upstream.py and `-O1 --verify-each -S` produced 2,300 functions. The largest fixed prologue reservation fell from 227,920 to 17,424 bytes. The sum across functions fell from 4,009,792 to 515,936. For examples/queens.c the largest fell from 736 to 160 bytes. These static counts exclude dynamic allocations and outgoing arguments. Peak runtime stack usage depends on the call graph and inputs.

The late integer pass reduces `x / 256UL` to a logical right shift by eight and `x % 256UL` to a mask of 255. It creates a new constant because a previous pass can make the divisor shared. Zero products and masks can discard a result while leaving the call, volatile load or atomic read that computed the operand. tests/rewrite.py compares both optimization levels against Python for every pair of input bytes, mixing 32-bit and 64-bit arithmetic.

For signed division by a power of two, an arithmetic shift rounds negative dividends down. C rounds toward zero. IronC uses `sdiv_pow2` and `srem_pow2` with the signed divisor embedded in the IR. For −9 divided by 8, sign extension and a logical right shift produce a bias of 7. Adding it gives −2. Shifting right by three gives a quotient of −1. Masking −2 with 7 gives 6, then subtracting the bias gives a remainder of −1. A negative divisor negates only the quotient. The bias is zero for nonnegative dividends. For masks wider than 31 bits a shift pair avoids x86 immediate sign extension. The backend emits a bounded number of operations without rereading the dividend. tests/signed_division.py checks all 190 representable signed power-of-two divisors for int and long, omitting the undefined minimum divided by −1.

## Control-flow construction

The graph builder maps sparse label numbers to dense per-function block indices. It detects duplicates while inserting, then resolves forward edges once all labels are known. Linear probing at less than half occupancy makes lookup constant-time on average. Collisions can still cause quadratic behavior. Before this change, each edge and label required a linear search even for sequential IDs.

On the Apple M4 host at 57bf4ab and 90f6ce4, two Release builds compiled the same inputs using `-O1 --verify-each -fintegrated-as -c` and the hosted SQLite defines. The synthetic function initialized unsigned x to zero, tested `if (n == k) x += k;` for 2,000 consecutive constants starting at zero, then returned x. The two builds produced identical Mach-O objects on both inputs.

| Input | Before, seconds | After, seconds | Peak RSS before → after, MiB |
|---|---|---|---|
| 2,000 branches | 3.14, 3.26, 3.51 | 0.20, 0.11, 0.10 | 29.3 → 29.9 |
| SQLite | 5.98, 5.65, 6.10 | 3.02, 3.07, 3.08 | 642.1 → 645.9 |

These wall times include other test activity on the host and vary with system load. The extra mapping costs memory. Compare only within this run.

## Character encodings

Source literals use UTF-8. Adjacent tokens are scanned first to pick the common prefix, then decoded into the requested code units. A numeric escape writes one unit. A universal character name names a scalar. For U+1F642 the UTF-16 encoder subtracts 0x10000 and splits the result into ten-bit halves, yielding 0xd83d and 0xde42. A UTF-16 string can contain both, but a char16_t character constant must fit one unit. Invalid UTF-8, surrogate scalar values and out-of-range escapes are diagnosed. Decoding and concatenation take linear work in the literal bytes. The target uses 32-bit signed wchar_t, 16-bit unsigned char16_t and 32-bit unsigned char32_t. The runtime supplies wide memory, string and classification operations. Its C-locale multibyte routines accept the 128 ASCII values. An encoded wide literal can contain values beyond that range even though the byte conversion routines reject them.

The memory formatters and scanners use a cursor with either a byte pointer or a wide pointer. Literal characters retain their original width. Calendar formatting can switch to a byte format for a composite directive such as %F and still write into the original wide destination. The output limit reserves one element for termination, so expansion never writes past the caller’s buffer.

## Wide atomic records

With -mcx16 the parser raises a 16-byte atomic record's alignment to 16. The two halves of an ordinary record can still be unaligned. The IR keeps an addressable snapshot for values returned from loads and exchanges. CMPXCHG16B compares the expected RDX:RAX pair with memory and writes RCX:RBX on success. For a load, both register pairs start at zero. Either memory was zero and remains zero or a failed comparison returns the observed bits. This operation needs writable memory even for reads. A failed store or exchange retries with the new observation. Compare-exchange instead updates the caller's expected pair. MOV and POP preserve the success flag until SETE reads it. RBX must survive the function call. The feature is opt-in because a baseline x86-64 CPU may lack this instruction.

## Switch dispatch and branch selection

The parser converts case labels to the promoted control type and sorts a separate pointer array. The comparison never subtracts signed keys. Label numbers break ties in source order, so two equal converted keys diagnose the later label even when the host qsort is unstable. For example, -1 and 4294967295U collide for an unsigned int switch. The body stays in source order for fallthrough. The standalone runtime uses an in-place binary max heap for qsort. Sifting after removing each maximum costs O(log n) comparisons, so sorting takes O(n log n) comparisons and constant auxiliary space. The parser uses O(n) extra pointers.

At -O1 a switch with at least eight cases splits at the middle sorted key. Sparse leaves compare up to four keys before falling back to default. A contiguous range first checks the unsigned offset. For -4 through 3, the offset of -5 wraps to UINT_MAX and fails the bound of eight. Within the range a binary split always identifies a unique label, so the leaves need no equality test. Dispatch requires O(log n) comparisons, O(n) code and O(log n) compiler recursion depth. The -O0 path retains a linear equality chain. Across tests/switches.py the largest comparison depth fell from 128 to 8 for dense switches and 129 to 9 for sparse switches.

When an integer comparison feeds only the following branch, instruction selection uses the processor flags directly. A second use would need the comparison value, so a linear operand count guards the transformation. A literal can join the comparison only when signed 32-bit extension gives the same 64-bit value. For instance, unsigned 4294967295 must stay in a register. If the positive destination is the next label, the code inverts the condition and jumps only to the other destination. Floating comparisons keep their unordered handling.

### Switch measurements

Run `python3 scripts/switch_cost.py build-sort/ironc build-flags/ironc` for the two Release builds at d0302cf and 7ae035e. On the Apple M4, both use -O1 --verify-each -fintegrated-as. The script measures one function's ELF .text, compilation of 16 functions to a Linux object and execution of 2,097,152 hosted x86-64 lookups via Rosetta. Half the lookups miss. Each program was warmed up, then timed three times in alternating order with the checksum verified. Timings include process startup.

| Keys and build | Text bytes | Compile ms | Run ms |
|---|---:|---|---|
| Dense, d0302cf | 9,523 | 23.76, 24.09, 24.39 | 110.99, 109.84, 109.98 |
| Dense, 7ae035e | 4,662 | 17.90, 17.34, 17.30 | 16.23, 17.31, 15.47 |
| Sparse, d0302cf | 9,523 | 23.70, 24.15, 23.84 | 110.24, 110.51, 110.21 |
| Sparse, 7ae035e | 5,529 | 19.34, 19.51, 19.81 | 17.95, 16.63, 19.24 |

The intermediate tree-only version at bcf053c grew dense text to 9,586 bytes and sparse text to 11,234 bytes. Fusing branches recovered the extra space in this example. The measurements apply only to this workload and machine.

## UTC calendar and translation timestamps

The Linux runtime uses UTC for both local and universal time. Each 400-year Gregorian cycle has 146,097 days. The calendar first divides by complete cycles, then removes centuries, four-year blocks and years. It caps the final century and year indices at three so the last day of a leap cycle stays in that cycle. Integer division must round down for negative seconds. At timestamp −1 the day is −1 and the second of day is 86,399. Truncation toward zero would place it on January 1. The inverse normalizes months first and combines the other fields in signed 64-bit arithmetic. Both paths use bounded work and reject years that cannot fit tm_year. There is no daylight saving or time zone database.

The preprocessor captures one UTC timestamp per driver invocation. Both builds optionally accept SOURCE_DATE_EPOCH, a decimal count from 0 through 253402300799. The emulator passes only variables explicitly supplied by the test. Logical filenames affect __FILE__, conditional directives and diagnostics. The original physical path still controls relative includes.

## Declarations and preprocessing

A typedef can hide the spelling of a type. For example, if D is a typedef for double, C17 accepts double long and rejects D long. The parser keeps track of explicit floating and character specifiers while counting the integer modifiers. It checks their combinations before constructing the type. The parser also checks the result of a function declarator after resolving parenthesized declarators. A function can return a pointer to an array, but cannot return the array itself.

An ordinary declaration can refine `extern int row[]` to `extern int row[4]`. Repeating a typedef with those different bounds is an error. The same recursive comparison checks type identity for typedefs and compatibility for declarations, descending through pointers, arrays, return types and adjusted parameters. It preserves enum identity and the distinction between prototypes and unspecified arguments in exact comparisons. A qualifier in `int a[_Atomic 2]` applies to the adjusted pointer. In `_Atomic int a[2]` it applies to each element. The distinction changes which address is updated by a locked instruction.

A preprocessing identifier can spell a C keyword. Checking reserved words at the point of C identifier use lets macros expand first. The parser uses a fixed table with linear probing and compares strings to resolve collisions. A translation unit also has a separate table of canonical paths for pragma once. Logical names from #line cannot make two physical headers share an entry. Symlinks resolve to their target and distinct hard links may still have separate entries.

## Indexed loads and address arithmetic

At -O1 the backend matches adjacent, single-use intermediates after allocation. For an int array and long index, IronIR produces a shift by two, an address addition and a four-byte load. If the base and index live in R8 and R9, one AT&T instruction reads the element, `mov (%r8,%r9,4), %eax`. A following sign extension preserves negative elements. A spilled operand first moves into RAX or RCX. A pointer value with another use still gets its own LEA. A 32-bit shift can wrap before the addition, so this pattern requires a full-width shift. Atomic operations keep their separate lowering. Single-use counts and matching take linear time in the number of operands.

The assembler uses ModR/M r/m 4 to select SIB. Scale occupies two bits and the high index bit is REX.X. An index field of 4 without REX.X means no index, which rules out RSP and leaves R12 available. A zero displacement with RBP or R13 as base still needs an encoded disp8. Otherwise the bits would request no base and a 32-bit displacement.

For the same 16 compiler sources at 893da3f, the compiler from build-frame emitted 696,910 ELF text bytes and the compiler at 7a27e44 emitted 631,383. All 16 units shrank. The comparison used their build-scaled manifest include paths and definitions with -O1 --verify-each -fintegrated-as --target=x86_64-linux-gnu and counted section 1 in each relocatable object. These numbers measure code size only.

## Memory allocation

The Linux heap tracks the original mapping and its byte count in a 32-byte header immediately before the payload. For alignment 8192, the payload can be several pages into the mapping. Rounding the payload down to a page would lose the correct address to unmap. The allocator reserves enough extra space to align the payload and verifies all additions before rounding up. Reallocation copies the requested bytes only after the new allocation succeeds.

The compiler allocates small objects from zeroed blocks, starting with 64 KiB and doubling up to 1 MiB. An oversized request gets its own block. A block stores its link before the payload. Saving a mark is constant time. Rewinding frees blocks above the mark and clears the used tail of the original block for reuse. Skipping the clear can leave stale token pointers in the next syntax tree. A larger block trades some unused tail space for fewer system calls. On tests/arena.c the old implementation made 1,038 mappings and peaked at 14,712,832 mapped bytes, compared with 42 and 11,522,048 under the new implementation. Both runs used IronC -O1, the same Linux runtime and Unicorn hooks. Both released every mapping.

## File positions

A stream's position equals its kernel offset plus pending output minus unread buffered input and any pushed byte. After reading the first byte of a six-byte file, the descriptor can be at six while ftell reports one. Seeking zero bytes relative to the current position must subtract the five unread bytes. Ignoring them makes the next update append accidentally. A successful seek discards pushback. A buffered append accounts for the end of the file before accepting a pending write and uses O_APPEND on the actual write. The single-threaded implementation does not synchronize independent writers.

Temporary files are created exclusively, opened for update and immediately unlinked. The guest filesystem keeps a reference to the original bytes on each open descriptor. Closing the final descriptor releases an unnamed file. Tests check that temporary paths and handles do not survive the workload.

## Declarators and bit-fields

In `int (v[2])[n]` the parser sees the two-element dimension before it knows that each element is a variable-length row. It replaces the placeholder with the real base and reconstructs the enclosing dimensions inside out. At n equal to 3, each row occupies 12 bytes and sizeof v is 24. Copying the row into the placeholder left the old two-byte extent in place. Reconstructing the enclosing types costs one walk per parenthesis group, quadratic in deeply nested declarators. Reusing the original tag also lets `struct S (*p)` see the eventual completion of S. A record's size stays zero until the closing brace so a qualified self pointer cannot capture a partial layout.

The parser tracks the presence of _Alignas separately from its numeric result. Zero leaves the layout unchanged but cannot appear on a parameter. Multiple requests select the maximum. _Alignof checks type completeness and parses variable bounds without evaluating them.

An integer field uses the aligned allocation unit of its declared type. With three unsigned char bits followed by nine signed short bits the second field starts at bit three in the same two-byte unit. Reading it shifts its sign into bit 63 and then shifts back arithmetically. Stores preserve neighboring fields. The mask starts with all bits set and shifts right by 64 minus the width, which also handles width 64 without undefined shifts. Widths below 32 promote to int, width 32 uses the corresponding signed or unsigned int and wider fields retain their declared rank. This policy targets the tested x86-64 Clang ABI.

## Internal definitions and local symbols

After function optimization, a work queue starts with externally visible definitions. Visiting a function follows the symbol operands in its remaining IR. Visiting data follows initializer relocations. For an exported pointer to a private table of callbacks, both the table and the callbacks survive even when the translation unit contains no direct call. Each definition enters the queue once, so cycles terminate and the walk costs linear time in definitions, instructions and relocations. The queue takes one pointer per symbol. At -O0 ordinary static definitions are additional roots. The AST dump retains the original function list. This pass saves output space but still pays the cost of parsing and optimizing each body.

ELF temporary labels begin with .L to avoid collisions with ordinary names like L1. After branch relaxation, local PC-relative references within one section can be patched directly. Absolute and cross-section relocations still need a symbol table entry. Dropping every temporary label would break a data pointer to a text label. tests/branches.py checks this case.

Compiling the 16 compiler units from 6d5ad96 with the Release binaries at 3b5e234 and 3929b0a using `--target=x86_64-linux-gnu -fintegrated-as -O1 --verify-each -c` produced 1,251,608 and 995,128 total ELF object bytes. The .symtab totals fell from 270,576 to 58,200 bytes and .strtab from 66,083 to 21,960. Both builds emitted 647,750 bytes of text and 168,471 bytes of data. A separate test that only includes math.h and returns 42 eliminates all six unused inline helpers. The resulting object matches the one without the header at each optimization level.

## Buffered streams

A stream uses its caller-supplied buffer or an internal page. On line-buffered writes, each iteration searches only the bytes that fit for the first newline, flushes through that byte or at capacity, and continues with the suffix. A large write can therefore complete several lines while leaving a partial one pending. Work is linear in the number of bytes on successful writes. A short write advances only the transmitted prefix. A failed flush retains the suffix and marks the stream for error inspection. Unbuffered input and line-buffered input that needs a refill flush pending line-buffered output, which costs one pass over the buffered output list. The file test records individual Linux calls and checks the boundaries after redirection as well as the final bytes.

## Aggregate initializers

Each recursive call keeps a position within its own array or record. Given `struct S { int a[3], b; }` and `{.a[1]=2,3,4}`, the first descent selects a[1]. The child consumes 3 for a[2]. The parent resumes at b for 4. A new designator always returns to the nearest explicit brace list. A bare string stays available for an array even when parsing an enclosing record without braces. A record-valued expression instead initializes the entire record.

Repeated scalar designators replace only the addressed leaf. A replacement brace list clears omitted children. When switching members of a union, clear the whole old member before applying partial writes to the new one. Tracking active members by offset within each enclosing union distinguishes nested unions at the same address. In `{.one.a=4,.two.b=2}`, failing to clear storage left 4 in two.a. Another failure cleared siblings during brace elision. tests/initializers.py models 96 records independently and checks both storage durations.

Static initialization inserts address relocations in order and removes any covered by a later store. A cursor makes ascending writes linear in the number of stores and relocations. Unordered overrides can still require quadratic work. Emission scans bytes once, coalescing runs of zeroes and stopping at each surviving address. For an 8,192-pointer array with three nonzero entries, -O1 ELF assembly shrank from 65,570 lines and 656,003 bytes at 69ecdc7 to 60 lines and 910 bytes at c9f4f27. This changes assembly volume. The pointer array still occupies 65,536 bytes.

## Storage and symbol resolution

The static linker reserves GOT slots before assigning ordinary BSS addresses. Otherwise adding a slot would move storage after assigning its address. Normal writable NOBITS sections without relocation writes consume memory only. A relocation that must write into NOBITS forces materialization. tests/bss.py checks a pure zero-fill segment, addresses in initialized data and a mixed Clang GOT reference.

With -fcommon, external tentative definitions use ELF SHN_COMMON. The symbol value holds alignment and the size holds the storage requirement. An explicit initializer such as `int x=0;` remains a regular definition. At link time a regular definition wins over common storage, and common storage wins over a weak definition. The linker merges sizes and alignments independently before allocating the result after BSS. Combining 65,537 bytes aligned to 16 with eight bytes aligned to 256 therefore requires 65,537 bytes aligned to 256. Looking up each definition in the symbol hash table takes expected constant time. Two regular definitions remain an error in either order.

## Identifier-list definitions

In `int f(x) float x; {return sizeof x;}`, an unprototyped call passes a double through the ABI. The prologue converts the incoming value to float and the body sees a four-byte object. Incoming small integer parameters similarly use integer promotions. The compiler validates a visible prototype against the promoted types, then converts all parameters before evaluating variable array bounds. Reading a bound before its parameter conversion could use an uninitialized local. tests/legacy.c checks both call directions against Clang.

## Partial ELF linking

For `iron-ld -r a.o b.o -o pair.o`, keep each input section separate. Offsets and addends remain relative to their original sections. A section map translates each symbol's section number and each RELA target. A second map translates the symbol index in every relocation. Local symbols stay distinct even if two source files use the same static name. After emitting locals, emit global definitions in first-definition order, then unresolved references. Allocation of COMMON storage and GOT entries waits for the final link.

If a.o calls f and b.o defines f, both symbol indexes become the same output index. Choosing that index on first reference made the partially linked compiler's GOT order differ from a direct link. Restoring definition order made both 827,608-byte files identical for the 2e4ab92 sources. The bootstrap now compares direct and partial links for all three tools. Expected time and space are linear in the input bytes, sections, symbols and relocations with ordinary hash-table behavior. Retaining duplicate section names costs more section headers, so the partial linker rejects section counts requiring extended indexes.

The accepted inputs are ordinary x86-64 ELF relocatables. There is no archive selection in -r mode, COMDAT group support or general section metadata rewriting. Clang's excluded address-significance table refers to the old symbol numbering. Dropping this optimization hint conservatively preserves distinct addresses. Unsupported metadata is diagnosed.

## Literal reuse

At -O1 a translation-unit hash table maps the element type, length and complete encoded bytes of a literal to its storage. For example, "a" and "\x61" may share an object. "a\0b" and "a\0c" differ after the embedded zero, so strcmp would give the wrong result. The hash narrows the candidates and a byte comparison checks equality even on a collision. A writable array initializer still gets its own copy. Retention follows the live references even if the first appearance of the literal was in a discarded inline function. Space and expected lookup work scale with the total literal bytes, with longer chains as the fixed table fills.

Using the same 16 compiler units at 7bd7db0 with -O1, integrated ELF assembly and verification, reuse reduced total relocatable bytes from 882,192 to 862,216 with 492 repeated uses. The .text total held at 669,950. For SQLite 3.46.1 with FTS5 and R*Tree, 525 reuses reduced the object from 5,037,016 to 5,015,544 bytes with 4,600,390 text bytes in each. This comparison measures object size only.

## Dependency generation

Store physical input paths in first-seen order and index them by their spelling. A logical name supplied by #line belongs in diagnostics only. A symlink and its target both belong in a rule even when #pragma once suppresses the second body. Retargeting the symlink could otherwise leave a stale object. Collecting paths costs expected linear time in the total path bytes and space proportional to the unique names. Skipped conditional groups add no dependencies.

The lexer treats the literal operand of #include as one token. Defining a macro named stddef cannot change the path in <stddef.h>. A computed operand still passes through macro expansion. A multiline comment contributes one space without breaking a directive, while the physical line table preserves the next token's line and column.

## Rescanning across a macro boundary

With `#define X Y` and `#define Y(x) X + x`, the input `X(35)` first produces `Y(35)`. The Y token carries a suppression for X. The closing parenthesis came from the caller and carries none. Intersect the suppression sets at both ends and add Y while rescanning its body. Now X can expand to Y, giving `Y + 35`. Carrying every suppression from the name left a spurious X in the result. Pasted tokens likewise inherit only the suppressions common to both operands.

The sets are immutable linked lists. Most tokens share the entire list of their invocation. Lookup is linear in the number of suppressed macros and the worst-case cost to intersect two lists is the product of their lengths. tests/rescan.c covers the boundary above, self-reference, mutual recursion, token pasting and matching redefinitions.

## Parameter scopes and incoming values

The parser initially enters a scope for each parameter list. It saves the bindings when the declarator ends. For a function definition it restores only the defining parameter list, including tags and enumerators. Rebuilding each bucket chain keeps the newly declared function visible under any temporary shadowing. This work is linear in the number of names and tags introduced by that list. For `int f(enum E { Answer = 42 } e) { return Answer; }` the constant is visible in f. If f had been merely a prototype, the name would disappear at the closing parenthesis. A nested callback prototype likewise cannot export names into f.

The ABI prologue still gives every parameter its normal home. Eligible scalar parameters get a fresh SSA definition from a single entry load. New slots lie outside the original promotion table, so the renamer cannot replace the initial load with its own result. A parameter overwritten before use can lose the load entirely. A call with `&x` disqualifies x because the call may change its memory. Atomic and volatile parameters retain all observable accesses. The ordinary swap probe now has two additional transfers for its loop counter. The volatile-counter version retains five moves. On the same 9f4fceb inputs, adding parameter promotion changed combined ELF .text for the 16 compiler units from 634,614 to 618,650 bytes. SQLite with FTS5 and R*Tree went from 4,060,437 to 3,939,887 bytes under the same flags as the move comparison above.

## Enumeration compatibility

Each enum definition has a distinct origin. Named and anonymous definitions both use four-byte storage. With C17 enumerators restricted to int range, IronC selects unsigned int if the minimum enumerator is nonnegative and int otherwise. The constants themselves always have type int. Converting −1 to a nonnegative enum produces 4,294,967,295. Treating the type as signed int instead changed comparisons and widening to unsigned long. Two distinct enumeration types can each be compatible with unsigned int while being incompatible with each other. A generic selection on an unsigned integer must diagnose that ambiguous pair of associations.

## Composite declarations

For `extern int (*p)[]` followed by `extern int (*p)[3]`, the known bound makes `sizeof *p` equal to 12. A later declaration without a bound must preserve this information. Recursively merge compatible arrays, pointers and function types, copying only the changed paths and parameter prefixes. A nested prototype can supply detail that neither top-level declarator exposes directly. Type merging is linear in the traversed declaration tree. An array's element qualifiers still participate in compatibility. A block-local extern can complete a type locally while the file-scope name keeps its original visible type. A separate table checks declarations referring to the same linked object.

The body retains the function signature that was in force at its definition. Later declarations can refine the public type. Using the most recent symbol type in the verifier caused SQLite FTS5 to fail after a later prototype rebuilt an equivalent pointer return type. With the definition signature stored on Function, the verifier still checks exact identity on returns.

## Constant operands and static addresses

The parser checks the form of an integer constant expression before calculating its value. A skipped branch may contain `1/0` because it never executes, but a reference to an ordinary variable still disqualifies the expression. The parser visits both arms and evaluates tests only on live paths. A floating literal is allowed immediately below an integer cast. The evaluator checks whether the truncated value fits its destination using unsigned magnitudes, including the asymmetric signed minimum. A single tree walk over operands costs linear time. Evaluating nested tests again can cost quadratic time on a skewed conditional tree.

A static address carries at most one symbol and a byte offset. For `1 ? a + 3 : b` with int arrays, the emitter needs only a relocation to a plus 12. A discarded arm must never supply a symbol. Dropping every cast turned `(int *)(unsigned char)256` into address 256. Only full-width integer and pointer conversions preserve a symbol unmodified. A narrower conversion requires a numerical value and fails if it would truncate a relocation.

## Stream orientation

An unopened direction is recorded as zero. The first byte or wide operation selects a negative or positive direction. Both interfaces share raw buffered operations below that check. Calling public byte routines from a wide conversion would conflict with its own orientation. In the single-byte ASCII C locale, one successful wide character advances the file by exactly one byte. A pushed-back character decrements the logical position, and a successful reopen resets orientation. Stream output can report EILSEQ after a valid prefix has reached the file. Wide memory destinations store code points directly. Processing n characters costs O(n) time with bounded stream buffers.

## Language selection and variable bounds in expressions

The driver resolves the last standard selection before lexing inputs. The same version controls the predefined macros, the lexer, the parser and the bundled headers. For example, in C99 a macro named `u8` can expand immediately before a string. C11 instead lexes `u8"x"` as one string token. Deciding this after macro expansion would already have changed the token stream. Keyword recognition belongs after expansion. Checking the small fixed set of extra spellings preserves a linear token scan.

For `((int (*)[width(n)])p)[1][1]`, the pointer has fixed width but the row size is only available when the cast executes. With n equal to three, the row stride is twelve bytes and the final offset is sixteen. The parser attaches a block of extent assignments to the value of the cast. The next visit recomputes them. A skipped conditional arm never runs the block. Putting these assignments in the function prologue would hoist side effects out of loops and branches. Existing typedef extents are reused. This costs one saved word per new dynamic dimension and one traversal of the pointer and array chain. The pointer compound literal puts the block in its initializer so its address remains available.

A variadic extraction is a complete operand for postfix syntax. `va_arg(ap, Item).key` materializes one Item and then loads the field. Treating extraction as the end of the expression left a stray dot in the parser. The same suffix handling covers indexing a variadic pointer and calling a variadic function pointer. A field of a temporary record remains nonmodifiable.

## Adjacent values and roots

Compare a nexttoward direction before narrowing it. Extended 1 + 2^-63 is greater than double 1 but converts to exactly double 1. The result should be 1 + 2^-52. For binary32 and binary64 a step changes the magnitude encoding by one. For x87 the integer bit is explicit, so the predecessor of the smallest normal has exponent zero and significand 2^63 − 1. Updating the full stored representation as a single integer would produce an invalid encoding. The step takes constant time.

The extended square root normalizes the significand, pairs its bits with trailing zeros and uses a 64-step digit recurrence. With partial root r, setting the next bit changes the square by 4r + 1. The implementation retains the carry from shifting the remainder, including on the last step. The midpoint square is r² + r + 1/4, so an integral remainder larger than r rounds up. The test oracle independently compares integer squares of midpoints after aligning exponents. It never rounds extended inputs to Python floats.

For `csqrt(x + i*y)`, normalize the larger coordinate before computing the magnitude and compute the larger root component first. Recover the smaller component from the original y divided by twice the larger component. For x = 2^1000 and y = 2^-300 the correct rounded pair is (2^500, 2^-801). Rescaling y to binary64 by 2^-1000 loses the second component. The sign of zero on the imaginary axis selects the side of the negative real branch cut. This costs a fixed number of real roots. It avoids cancellation near the axes without establishing a universal ulp bound.
