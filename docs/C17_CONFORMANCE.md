# C17 implementation audit

**Scope** · Compiler 3e87131, LP64 x86-64. The release targets a usable subset. This is a source and regression audit, with no conformance certification or percentage. “Implemented” means the stated behavior has direct implementation and execution or rejection tests. “Partial” identifies a narrower boundary. “Insufficiently verified” marks a claim the available evidence cannot establish. Optional features are qualified individually.

Paths below are relative to [src](../src/) and [tests](../tests/). The fixed acceptance pack and all 58 CTest suites passed on the [local matrix](TESTING.md). See [design notes](DESIGN.md) for representations and worked cases.

## Translation and declarations

| Area | Assessment and boundary | Implementation | Evidence |
|---|---|---|---|
| Translation phases | Partial. Trigraphs before splicing, comment separation, digraph spelling, adjacent literal handling and physical locations. No general source character set conversion. | lex.c `lex`, `scan`, parse.c `string_object` | spelling.c, unicode.py, directives.py |
| Preprocessing | Partial. Object, function and variadic macros, rescanning, paste, stringify, conditional groups, includes, line control, predefined macros and selected pragmas. Unknown pragmas can be rejected. | pp.c `expand`, `substitute`, `process`, `pragma` | rescan.c, pragmas.py, predefined.py, header_options.py |
| Lexical analysis | Partial. Numbers, punctuators, escapes, UTF-8 identifiers, universal character names, wide and Unicode strings. Identifier comparison uses bytes without normalization. | lex.c `identifier`, `decode`, number.c | identifiers.c, literals.py, unicode.py |
| Declarations and declarators | Implemented for prototypes, nested pointers, typedef shadowing, tags, storage classes, old-style definitions and inline linkage. Some specifier constraints remain open. | parse.c `spec`, `declarator_body`, `fill_declarator`, `parse` | declarations.py, parameter_scope.c, legacy.c, retention.py |
| Compatibility and conversions | Partial. Composite types, integer promotions, qualifiers, pointer checks, argument and assignment conversion. No exhaustive compatibility proof across units. | parse.c `match_types`, `composite`, `convert`, `common` | composite.c, conversion.c, qualifiers.c, parameter_promotion.c |
| Enumerations | Implemented for int-range enumerators, compatible types, promotions and linkage on this target. | parse.c `spec`, `integer_form` | enums.py, enums.c |
| Static assertions | Implemented for integer constant conditions, including failure diagnostics. | parse.c `assertion` | check.py, constant_limits.py |

## Expressions, storage and execution

| Area | Assessment and boundary | Implementation | Evidence |
|---|---|---|---|
| Expressions | Implemented for precedence, assignment, short circuit, conditional, comma, calls and prefix/postfix updates. | parse.c `expr`, `postfix`, ir.c `condition`, `updated_value` | check.py, compound.c, va_postfix.py |
| Constant expressions | Partial. Integer constraints, static addresses and relocatable initializers checked. Exceptional floating environments remain outside scope. | eval.c `constant_expr`, parse.c `address_expr` | constant_limits.py, static_addresses.c |
| Statements and control flow | Implemented for loops, break/continue, switch, labels, goto, returns and scope exit. | parse.c `statement`, `unwind_to`, ir.c `lower_switch` | switches.py, statement_scope.c, noreturn.c, dynamic.py |
| Integer semantics | Implemented for target widths, promotions, signed division, unsigned modular arithmetic and shifts with defined counts. No general runtime undefined-behavior detection. | eval.c `normalize`, `evaluate`, x86.c `signed_division` | signed_division.py, integer_sources.py, integer_conversion.py |
| Floating-point | Partial. Binary32/64, x87 extended and explicit binary64 long-double variant. Default rounding assumed. `FENV_ACCESS ON` is rejected. | number.c, extended.c, x86.c `floating` | classification.py, extended.py, numeric_runtime.py, scaling_model.py |
| Pointers and arrays | Implemented for indexing, scaled arithmetic, array decay, parameter adjustment and multidimensional arrays. | parse.c `scale`, `adjust_parameter`, ir.c `addr` | array_qualifiers.c, addressing.py, parameter_scope.c |
| Variable-length arrays | Optional, implemented for tested automatic arrays, row pointers, typedefs, entry bounds and expression extents. Positive in-range bounds and sufficient stack space are assumed. | parse.c `extents`, `with_bounds`, opt.c `verify_stack` | vla.c, vm_expression.c, static_vm.c, dynamic.py |
| Structures, unions, bit-fields | Partial. Natural layout, anonymous members, flexible tails, overlapping storage and signed/unsigned bit extraction. Packed and vector ABIs are outside scope. | parse.c `record`, ir.c `extract_bits`, `store_bits` | bitfields.py, abi_caller.c, alignment.c |
| Function pointers | Implemented for nested declarators, indirect calls and initialization. | parse.c `suffix`, `postfix`, x86.c `call` | differential.py, integer_sources.py, explorer/examples/dispatch.c at repository root |
| Variadic functions | Implemented for the tested AMD64 register and overflow-area cases, including aggregate arguments. | x86.c `va_start_code`, `va_record`, `va_arg_code` | elf_abi.py, va_postfix.py, abi_callee.c |
| Compound literals | Implemented for tested file and block scope objects and member access. | parse.c `literal`, `static_init`, `auto_init` | compound.c, vm_expression.c, check.py |
| Designated initialization | Implemented for nested, out-of-order, repeated and continuing initializers. | parse.c `contents`, `initializer`, `designated_field` | initializers.py, designators.c, overrides.c |
| Generic selection | Implemented for compatible type matching and unevaluated associations in C11/C17. | parse.c `generic_selection` | generic_math.py, language_modes.py, check.py |
| Alignment and representation | Partial. Natural alignment, supported explicit alignments, padding, offsets and literal storage. Extended alignments are bounded. | parse.c `alignment`, `aligned_type`, x86.c `data_bytes` | alignment.c, readonly.py, bitfields.py |
| Qualifiers | Partial. Const modifiability, volatile operations and restrict typing. Optimizations derive no general no-alias guarantees from restrict. | parse.c `qualify`, `writable`, opt.c `discardable` | qualifiers.c, array_qualifiers.c, check.py |
| Atomics | Optional, partial. Sequentially consistent operations on supported scalar and record widths. Selected 16-byte operations need `-mcx16`, aligned writable storage and CPU support. | ir.c `atomic_update`, x86.c `atomic_pair`, ../include/stdatomic.h | atomic_boolean.py, cx16.py, atomic_complex.py, atomic_widths.c |
| Complex arithmetic | Optional, partial. Three component widths, calls, casts and arithmetic. Recovery for extreme magnitudes and nonfinite values is incomplete. | ir.c `complex_op`, eval.c `constant_parts` | complex.py, phase.c, generic_math.py |
| Thread-local storage | Partial. ELF local-exec model and static TLS initialization. Darwin TLS and dynamic TLS are unsupported. | elf.c, link.c `layout_tls`, ../runtime/start.s | tls.py, tls_bad.py, tls_context.s |
| Required diagnostics | Insufficiently verified overall. Syntax, invalid conversions, constant constraints, scope, macro and lvalue errors have negative tests. A malformed-input stress test checks robustness only. | lex.c `error`, pp.c, parse.c, eval.c | declarations.py, constant_limits.py, directives.py, malformed.py |

## Target choices and library boundary

Plain char is signed. Bytes have eight bits. Integers use two's complement and signed right shift is arithmetic. Little-endian LP64 uses 1/2/4/8-byte char, short, int and long. Pointers and long long occupy eight bytes. Float and double occupy four and eight bytes. Default long double has 64 significand bits in 16 bytes. `-mlong-double-64` changes ABI. These choices can be inspected in parse.c `init_types`, the [target headers](../include/) and tests/widths.c. See [bit-field layout](DESIGN.md#declarators-and-bit-fields) and [enumeration compatibility](DESIGN.md#enumeration-compatibility). Documentation of every implementation-defined choice remains incomplete.

| Environment | Assessment | Boundary and evidence |
|---|---|---|
| Hosted driver | Partial | Bundled declarations plus system startup, libc and optional libm. Header coverage differs from platform SDKs. Hosted checks include formatted I/O and [applications](APPLICATIONS.md). |
| Freestanding | Partial | `-ffreestanding` changes the hosted macro. The static Linux path adds the project entry code and explicitly supplied [libiron](../runtime/). Tests include streams.py, scan.py, strings.py, calendar.py, wide_streams.py and numeric_runtime.py. |
| Library extensions and omissions | Unsupported or partial | No threads.h, fenv.h, full locale collection, full complex math, Annex K or general dynamic loader. The preprocessor defines `__STDC_NO_THREADS__` for C11 and later. Hosted thread partners test atomics independently. |

`-std=c99`, `-std=c11` and `-std=c17` select dialect subsets. This compiler accepts some extensions and can miss constraints. Applications should run their own tests on the intended target.
