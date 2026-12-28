#ifndef IRON_H
#define IRON_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <ctype.h>
typedef struct Token Token;
typedef struct Type Type;
typedef struct Node Node;
typedef struct Symbol Symbol;
typedef struct Inst Inst;
typedef struct Function Function;
enum { END, IDENT, NUMBER, STR, CHARACTER, PUNCT };
struct Token {
    int kind, line, col, space, bol;
    char *file, *s;
    Token *next;
};
enum { VOID, INT, PTR, ARRAY, FUNC, RECORD, REAL };
struct Type {
    int kind, size, align, uns, ro, vol;
    Type *base;
};
enum { NUM, RET };
struct Node {
    int op;
    Type *type;
    Token *at;
    Node *a, *b, *c, *next;
    long val;
};
struct Function {
    char *name;
    Node *body;
    Inst *first, *last;
    int slots;
};
struct Inst {
    int op, dst, x, y;
    Type *type;
    long val;
    Inst *next;
};
extern int darwin, verbose;
extern FILE *out;
extern Type *tint;
void *alloc(int n);
char *slice(char *s, int n);
char *fmt(char *format, ...);
void fail(char *format, ...);
void error(Token *at, char *format, ...);
Token *lex(char *name);
Function *parse(Token *tokens);
void lower(Function *fn);
void dump(Function *fn);
void assembly(Function *fn);
#endif
