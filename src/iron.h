#ifndef IRON_H
#define IRON_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <ctype.h>
enum { C99 = 199901, C11 = 201112, C17 = 201710 };
extern int language_version;
extern char *header_dir;
typedef struct Token Token;
typedef struct Type Type;
typedef struct Node Node;
typedef struct Symbol Symbol;
typedef struct Inst Inst;
typedef struct Function Function;
enum { END, IDENT, NUMBER, STR, CHARACTER, PUNCT, HEADER_NAME };
struct Token {
    int kind, line, col, space, bol, alternative;
    char *file, *s;
    Token *next, *origin;
    struct Hide *hide;
};
enum { VOID, INT, PTR, ARRAY, FUNC, RECORD, REAL };
typedef struct Field Field;
struct Field {
    char *name;
    Type *type;
    int offset;
    Field *next;
};
typedef struct Reloc Reloc;
struct Reloc {
    int offset;
    long addend;
    Symbol *sym;
    Reloc *next;
};
typedef struct Param Param;
struct Param {
    Type *type, *declared;
    Symbol *symbol;
    Token *name;
    Param *next;
};
struct Type {
    int kind, size, align, uns, ro, vol, boolean, bits, shift, flavor, atomic, restricted;
    Type *base, *origin, *variants;
    Param *params;
    struct ParameterScope *scope;
    int variadic, unspecified, len, isunion, flexible;
    Field *fields;
    int param_flags, star, is_complex;
    Node *bound;
    Symbol *extent;
};
enum {
    NUM = 256,
    RET,
    VAR,
    DEREF,
    ADDR,
    CAST,
    CALL,
    COND,
    BLOCK,
    IF,
    LOOP,
    JUMP,
    LABEL,
    EQ,
    NE,
    LE,
    GE,
    SHL,
    SHR,
    LAND,
    LOR,
    UPDATE,
    LOAD,
    STORE,
    MOVE,
    BR,
    ZERO,
    VASTART,
    VAARG,
    PHI,
    SWITCH,
    LITERAL,
    FNEG,
    PAIR,
    REAL_PART,
    IMAG_PART,
    CONJUGATE,
    IR_REF,
    DIV_SCALE,
    SDIV_POW2,
    SREM_POW2,
    FETCH,
    FETCH_AND,
    FETCH_OR,
    FETCH_XOR,
    FENCE,
    EXCHANGE,
    COMPARE,
    STACK_ALLOC,
    STACK_RESTORE,
    STACK_MARK,
    TRAP
};
struct Symbol {
    char *name;
    Type *type;
    int offset, local, defined, internal, escapes, reg;
    char *bytes;
    Reloc *relocs;
    Symbol *next, *param, *outer_vla;
    int saved_stack, promotion, external_definition, tls, no_return, alignment;
    Token *inline_declaration, *tentative;
    Symbol *owner;
    Function *definition;
    int live, literal_storage;
};
struct Node {
    int op;
    unsigned char reg_object, temporary_member;
    Type *type;
    Token *at;
    Node *a, *b, *c, *d, *next;
    union {
        Node *case_next;
        Node **cases;
    };
    Symbol *sym;
    long val;
    int label, end, post, exponent;
    Type *arithmetic;
};
struct Function {
    char *name;
    Symbol *sym, *params;
    Type *signature;
    Node *body;
    Token *inline_violation;
    Inst *first, *last;
    int *reg, *homes;
    int frame;
    int slots, sret, save, ngp, nfp, nstack;
    Function *next;
};
struct Inst {
    int op, dst, x, y;
    Type *type, *from;
    long val;
    Inst *next;
    Symbol *sym;
    int result, exponent, *args, *incoming, argc, yes, no;
    Type **types;
};
extern Symbol *globals;
extern Type *tlong, *tuint, *tulong, *tchar, *tvoid;
Type *ptr(Type *base);
int align_up(int n, int a);
int slot(Function *f, int size, int align);
int label(void);
char *decode(Token *t, int width, int *len);
char *opname(int op);
extern int darwin, verbose, void_return, long_double64, cx16, freestanding, common_symbols;
extern FILE *out;
extern Type *tint;
extern Type *twide;
typedef struct ArenaMark {
    void *chunk;
    char *pool;
    int left;
} ArenaMark;
void mark_arena(ArenaMark *mark);
void rewind_arena(ArenaMark *mark);
void release_arena(void);
enum { NAME_BUCKETS = 4096 };
unsigned name_bucket(char *s);
void *alloc(int n);
char *slice(char *s, int n);
char *fmt(char *format, ...);
_Noreturn void fail(char *format, ...);
_Noreturn void error(Token *at, char *format, ...);
char *spelling(Token *t);
Token *lex(char *name);
Token *tokenize(char *name, char *p);
typedef struct Dependency Dependency;
struct Dependency {
    char *path;
    int system;
    Dependency *next, *chain;
};
Token *preprocess(char *file, Dependency **files);
int pp_option(char *s, int *index, int argc, char **argv);
Function *parse(Token *tokens);
unsigned long field_mask(Type *t);
long normalize(Type *t, unsigned long x);
int evaluate(int op, Type *from, long a, long b, long *result);
typedef struct {
    Node *re, *im;
} Parts;
Parts components(Token *at, int op, Type *to, Parts a, Parts b);
Node *constant_real_part(Node *x);
void store_complex(Node *x, char *p);
long constant_expr(Node *x);
long integer_from_real(Node *x, int negative, unsigned long value);
void store_extended(Node *x, char *p);
int constant_truth(Node *x);
long extended_operand(Node *x);
long floating_literal(Token *t, int *format, int *se);
int extended(Type *t);
int wide_atomic(Inst *i);
int indirect_return(Type *t);
int object_home(Function *f, Type *t);
int pp_eval(Token *tokens);
typedef struct Block Block;
struct Block {
    Inst *start, *end;
    int rank, idom, child, sibling;
    char *front;
    int succ[2], count, *pred, npred, live;
};
typedef struct Graph Graph;
struct Graph {
    Function *fn;
    Block *blocks;
    int *labels, n;
};
Graph *graph(Function *f);
extern int opt, verify_each, report, emit_ssa, phi_count, promoted;
extern int forwarded, cycles, transfers;
extern int propagated, numbered, hoisted, assigned, spills;
void allocate_registers(Function *f);
int *operand_uses(Function *f);
void propagate(Graph *g);
void number_values(Graph *g);
void ssa(Function *f);
void dump_cfg(Function *f);
void optimize(Function *f);
Function *retain_definitions(Function *functions);
void lower(Function *fn);
void dump_ast(Function *f);
void dump(Function *fn);
void assemble_object(char *input, char *output, int mac);
void assembly(Function *fn);
#endif
