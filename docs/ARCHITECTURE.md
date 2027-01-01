# Architecture

IronC translates a C translation unit into x86-64 instructions. A hosted driver sequences those translations and links their products. The same encoder backs the integrated path and the standalone assembler. The Linux static linker has its own object reader.

```mermaid
flowchart LR
  C[C and headers] --> P[Lexer and macro expansion]
  P --> T[Recursive descent and typed AST]
  T --> I[IronIR]
  I --> O[O1 CFG and SSA]
  I -->|O0| X[x86-64 selection]
  O --> A[Allocation and frame layout] --> X
  X --> S[AT&T assembly]
  S --> E[IronC encoder]
  S --> H[Platform assembler]
  E --> F[ELF64]
  E --> M[Mach-O]
  F --> L[iron-ld and libiron]
  L --> B[Static Linux executable]
  F --> D[Hosted link]
  H --> D
  M --> D
  D --> R[Hosted executable]
```

## Ownership at each boundary

| Boundary | Producer | Consumer and invariant |
|---|---|---|
| Physical files → expanded tokens | [lex.c](../src/lex.c), [pp.c](../src/pp.c) | [parse.c](../src/parse.c) receives ordered tokens with spelling, position and expansion history. |
| Names and types → trees | parse.c, [eval.c](../src/eval.c), [number.c](../src/number.c), [extended.c](../src/extended.c) | [ir.c](../src/ir.c) sees resolved symbols, explicit types, object locations and conversions. |
| Trees → IR | ir.c | [opt.c](../src/opt.c) checks control flow, definitions, types and dynamic stack state. |
| IR → optimized IR | opt.c, [ssa.c](../src/ssa.c), [propagate.c](../src/propagate.c) | [allocate.c](../src/allocate.c) sees executable edge copies after SSA destruction. |
| IR → assembly | [x86.c](../src/x86.c) | [assembler.c](../src/assembler.c) consumes a specific AT&T subset including directives and symbolic references. |
| Encoded sections → object | [elf.c](../src/elf.c), [macho.c](../src/macho.c) | Hosted system linker or [link.c](../src/link.c) for the supported ELF subset. |
| Loaded image → program | [start.s](../runtime/start.s), [runtime](../runtime/) or platform startup | Static Linux starts at `_start`, sets up TLS if needed and calls main. |

[main.c](../src/main.c) owns options, temporary paths, tool invocations and final installation. On a hosted link, `-v` exposes the argument vectors. With `-fintegrated-as` the platform driver receives objects and libraries. Without that switch it can assemble IronC's text. The C frontend always belongs to IronC. The compile-only ELF variant has no subprocess path.

## Read the implementation

Start with the [interactive compiler trace](https://jonathannerd.github.io/IronC/). Use the [internals guide](INTERNALS.md) for data structures and the [optimization guide](OPTIMIZATIONS.md) for pass order. The [design notebook](DESIGN.md) contains the full algorithms, prior measurements and regression history. The [bootstrap guide](SELF_HOSTING.md) identifies which implementation handled each build step.
