# Reading the implementation

## What survives a translation unit

[iron.h](../src/iron.h) defines the compiler data model. A Token holds a kind, spelling, file, line, column, whitespace flags, an origin and a macro suppression set. The lexer also implements the allocation arena. `mark_arena` and `rewind_arena` bound short-lived work. The driver keeps output paths alive while it reclaims source, trees and IR before integrated assembly. Keeping a pointer into that reclaimed region would make the next translation unit corrupt the current one. [arena.py](../tests/arena.py) tests nested marks and guest memory accounting.

`preprocess` recreates macro state per unit. `process` interprets directives, with include search order and dependency collection handled in pp.c. Expansion must rescan across the boundary between a replacement and following input. For example, an object macro can expand to the name of a function macro followed by a parenthesis from the caller. Suppression sets keep self-reference finite. See [the rescanning example](DESIGN.md#rescanning-across-a-macro-boundary).

## Types, names and values

A Type carries size, alignment, qualifiers, signedness, referenced types, fields or parameters and optional run-time extent data. Symbol records storage, linkage and definition state. A Node contains the operation, result type, source token, child links, a symbol or immediate and operation-specific metadata. Parsing and checking interleave because a typedef can change whether a parenthesis starts a cast. `declarator_body` builds a placeholder for nested declarators and `fill_declarator` reconstructs the surrounding types. `expr` climbs precedence, `convert` inserts conversions, and `writable` checks assignment targets.

`static_init` can emit bytes plus symbol and addend records for the linker. `auto_init` produces operations that execute on entry to the declaration. Arrays with variable dimensions save byte extents when evaluated. The stack verifier must see compatible active allocation chains on every incoming edge. Follow [VLA lowering](DESIGN.md#variable-length-arrays) for the worked two-dimensional case.

## Lowering and machine state

A Function owns the body and linked list of Inst records. Instructions name a destination, operands, types, optional branch targets and call arguments. Virtual values are numbered in slot units. An IR name such as v48 can end up in a register or a compacted frame slot. `addr` computes a location, `lower_node` requests a value, and `condition` routes short-circuit expressions along edges. A read of a volatile object must remain an observable operation even when its result is unused.

The backend's `place` classifies argument locations while `bank` selects registers. The prologue establishes a frame relative to %rbp. Fixed objects, saved inputs, variadic register data, spills and dynamic stack marks have separate lifetimes. The outgoing stack must be 16-byte aligned before a call. A dynamic allocation saves %rsp, rounds the decrement and restores the old pointer when leaving its scope. [Frame compaction](DESIGN.md#compact-frames-and-integer-rewrites) must preserve stable addresses.

## From symbols to bytes

[object.h](../src/object.h) is the interface between assembly and object serialization. `operand` parses addressing modes, `encode` builds instruction fields, and `relax_branches` resolves local short versus near jumps. Relocations retain references that require final layout. ELF metadata is serialized little-endian with explicit padding. Symbols describe names, binding, type, section and offset. A relocation names the patch position, operation, symbol and addend.

The linker validates input ranges, selects archive members for unresolved names, resolves definitions, aligns sections, prepares required GOT slots and applies relocations. A partial link preserves unresolved references. A final image splits headers, executable code, read-only constants and writable data into segments. File size and memory size differ for zero storage. For TLS, `layout_tls` and startup agree on the initial template and the offset from %fs. See [layout](DESIGN.md#objects-archives-and-executable-layout), [TLS](DESIGN.md#linux-thread-storage) and [partial linking](DESIGN.md#partial-elf-linking).

## A debugging sequence

First freeze the failing source, flags and full output. Compare tokens and typed AST before looking at the IR. Compare O0, the SSA snapshot, optimized IR and assembly. Assemble the same text with both encoders and compare disassembly. For a link-only failure, inspect symbols and relocations before comparing the loaded segments. This order separates parser errors, incorrect transformations, ABI mistakes and object encoding failures.
