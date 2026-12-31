#include "iron.h"
#include <errno.h>
Type *tint, *tlong, *tuint, *tulong, *tchar, *tvoid;
static Type *tdouble, *tld, *tfloat, *tbool, *tschar, *tll, *tull;
static Type *tshort, *tuchar, *tushort, *tcfloat, *tcdouble, *tcld;
Type *twide;
static Token *tok;
static Function *fn;
static Symbol *func_name;
Symbol *globals;
static int brk, cont, serial;
enum { FIXED_BOUND, BLOCK_BOUND, PARAM_BOUND };
enum {
    PARAM_CONST = 1,
    PARAM_VOLATILE = 2,
    PARAM_RESTRICT = 4,
    PARAM_STATIC = 8,
    PARAM_ATOMIC = 16
};
static int local_bound;
static Symbol *vla, *break_vla, *continue_vla, *switch_vla;
int label(void) {
    return ++serial;
}
int slot(Function *f, int size, int align) {
    if (size <= 0 || size > 100000000 || f->slots > 100000000)
        fail("invalid frame size");
    f->slots = align_up(f->slots + size, align);
    return f->slots;
}
// These spellings remain preprocessing identifiers in every mode.
// C99 also permits them as ordinary identifiers after macro expansion.
static int c11_keyword(char *s) {
    return s[0] == '_' &&
           (!strcmp(s, "_Alignas") || !strcmp(s, "_Alignof") || !strcmp(s, "_Atomic") ||
            !strcmp(s, "_Generic") || !strcmp(s, "_Noreturn") || !strcmp(s, "_Static_assert") ||
            !strcmp(s, "_Thread_local"));
}
static int is(char *s) {
    return !strcmp(tok->s, s) && (language_version >= C11 || !c11_keyword(s));
}
static int take(char *s) {
    if (!is(s))
        return 0;
    tok = tok->next;
    return 1;
}
static void need(char *s) {
    if (!take(s))
        error(tok, "expected '%s', got '%s'", s, tok->s);
}
// A preprocessing identifier may name a keyword macro. Reserve C17
// keywords only when the resulting token is used as a C identifier.
static int keyword(char *s) {
    if (c11_keyword(s))
        return language_version >= C11;
    static char *words[] = {"_Bool",  "_Complex", "_Imaginary", "auto",     "break",    "case",
                            "char",   "const",    "continue",   "default",  "do",       "double",
                            "else",   "enum",     "extern",     "float",    "for",      "goto",
                            "if",     "inline",   "int",        "long",     "register", "restrict",
                            "return", "short",    "signed",     "sizeof",   "static",   "struct",
                            "switch", "typedef",  "union",      "unsigned", "void",     "volatile",
                            "while",  NULL};
    static char *table[128];
    static int ready;
    if (!ready) {
        for (int i = 0; words[i]; i++) {
            unsigned k = name_bucket(words[i]) % 128;
            while (table[k])
                k = (k + 1) % 128;
            table[k] = words[i];
        }
        ready = 1;
    }
    for (unsigned k = name_bucket(s) % 128; table[k]; k = (k + 1) % 128)
        if (!strcmp(s, table[k]))
            return 1;
    return 0;
}
static Token *ident(void) {
    Token *t = tok;
    if (t->kind != IDENT)
        error(t, "expected identifier");
    if (keyword(t->s))
        error(t, "keyword '%s' cannot be an identifier", t->s);
    tok = tok->next;
    return t;
}
static Type *type(int kind, int size, int uns) {
    Type *t = alloc(sizeof(Type));
    t->kind = kind;
    t->size = size;
    t->align = size;
    t->uns = uns;
    return t;
}
Type *ptr(Type *base) {
    Type *t = type(PTR, 8, 1);
    t->base = base;
    return t;
}
static Type *array(Type *base, int n) {
    if (base->flexible || base->size <= 0 || n < 0 || n > 100000000 / base->size)
        error(tok, "invalid array size");
    Type *t = type(ARRAY, base->size * n, 0);
    t->base = base;
    t->len = n;
    t->align = base->align;
    return t;
}
typedef struct Tag Tag;
struct Tag {
    char *name;
    Type *type;
    Tag *next;
    int level, isunion, enumeration, complete;
};
static Tag *tags;
typedef struct Binding Binding;
struct Binding {
    char *name;
    Symbol *sym;
    Type *alias, *visible;
    Node *value;
    int level;
    Binding *next, *chain;
};
struct ParameterScope {
    Binding *names;
    Tag *tags;
};
static Binding *names, *bindings[NAME_BUCKETS], *linked[NAME_BUCKETS];
static int depth;
static void enter(void) {
    depth++;
}
static void leave(void) {
    while (names && names->level == depth) {
        bindings[name_bucket(names->name)] = names->chain;
        names = names->next;
    }
    while (tags && tags->level == depth)
        tags = tags->next;
    depth--;
}
// A parameter list initially has prototype scope. Only the outer
// parameter list of a definition extends into the function body. Keep
// the original symbols so already parsed array bounds still refer to
// the arguments that receive storage in the prologue.
static void save_parameters(Type *t) {
    if ((names && names->level == depth) || (tags && tags->level == depth)) {
        t->scope = alloc(sizeof(struct ParameterScope));
        t->scope->names = names;
        t->scope->tags = tags;
    }
    leave();
}
static void enter_parameters(Type *t) {
    enter();
    if (!t->scope)
        return;
    // The file scope may have acquired the function name in the
    // meantime. Relink every bucket instead of restoring stale heads.
    Binding *b = t->scope->names;
    while (b && b->level == depth) {
        Binding *next = b->next;
        unsigned k = name_bucket(b->name);
        b->chain = bindings[k];
        bindings[k] = b;
        b->next = names;
        names = b;
        b = next;
    }
    Tag *tag = t->scope->tags;
    while (tag && tag->level == depth) {
        Tag *next = tag->next;
        tag->next = tags;
        tags = tag;
        tag = next;
    }
}
static Binding *lookup(char *name) {
    for (Binding *b = bindings[name_bucket(name)]; b; b = b->chain)
        if (!strcmp(b->name, name))
            return b;
    return NULL;
}
static Binding *bind(Token *t) {
    Binding *old = lookup(t->s);
    if (old && old->level == depth)
        error(t, "duplicate declaration of %s", t->s);
    Binding *b = alloc(sizeof(Binding));
    b->name = t->s;
    unsigned index = name_bucket(t->s);
    b->chain = bindings[index];
    bindings[index] = b;
    b->next = names;
    b->level = depth;
    names = b;
    return b;
}
static Symbol *global(char *name, Type *t) {
    Symbol *s = alloc(sizeof(Symbol));
    s->name = name;
    s->type = t;
    s->owner = fn ? fn->sym : NULL;
    s->next = globals;
    globals = s;
    return s;
}
static Symbol *place_local(Token *name, Type *t, Symbol *s) {
    if (!name || (!t->size && t->kind != ARRAY))
        error(tok, "expected named complete object");
    if (!s)
        s = alloc(sizeof(Symbol));
    s->local = 1;
    s->name = name->s;
    s->type = t;
    if (t->size)
        s->offset = slot(fn, t->kind == RECORD ? align_up(t->size, 8) : t->size, t->align);
    return s;
}
static Symbol *bind_local(Token *name, Type *t, Symbol *s) {
    s = place_local(name, t, s);
    bind(name)->sym = s;
    return s;
}
static Node *expr(int min);
static Node *num(long val, Type *t);
static Node *statement(int block_item);
static Type *declarator(Type *base, Token **name);
static int typename_start(void) {
    Binding *b = lookup(tok->s);
    return (b && b->alias) || is("_Atomic") || is("_Complex") || is("_Bool") || is("double") ||
           is("float") || is("struct") || is("union") || is("enum") || is("int") || is("char") ||
           is("long") || is("short") || is("unsigned") || is("signed") || is("void") ||
           is("const") || is("volatile") || is("restrict");
}
// A typedef may hide the pointer. Keep its shared type unchanged.
static Type *restrict_pointer(Type *t) {
    if (t->kind != PTR || t->base->kind == FUNC)
        error(tok, "restrict requires a pointer to an object or incomplete type");
    if (t->restricted)
        return t;
    Type *q = alloc(sizeof(Type));
    *q = *t;
    q->restricted = 1;
    return q;
}
static Type *qualify(Type *t, int ro, int vol) {
    if (!ro && !vol)
        return t;
    Type *q = alloc(sizeof(Type));
    *q = *t;
    if (t->kind == ARRAY) {
        q->base = qualify(t->base, ro, vol);
        return q;
    }
    if (t->kind == RECORD && !t->size) {
        q->variants = t->origin->variants;
        t->origin->variants = q;
    }
    q->ro |= ro;
    q->vol |= vol;
    return q;
}
static Type *record(void);
int extended(Type *t) {
    return t && t->kind == REAL && t->size == 16;
}
// Complex values have the layout and ABI of a pair of corresponding reals.
// They remain arithmetic scalars for conversions, initializers and operators.
static Type *pair_type(Type *base) {
    Type *t = type(RECORD, base->size * 2, 0);
    t->is_complex = 1;
    t->origin = t;
    t->base = base;
    t->align = base->align;
    t->fields = alloc(sizeof(Field));
    t->fields->next = alloc(sizeof(Field));
    t->fields->name = "$real";
    t->fields->next->name = "$imag";
    t->fields->type = t->fields->next->type = base;
    t->fields->next->offset = base->size;
    return t;
}
static Type *complex_type(Type *base) {
    if (base->kind != REAL)
        error(tok, "expected real floating complex component");
    if (base->flavor == 3)
        return tcld;
    return base->size == 4 ? tcfloat : tcdouble;
}
typedef struct {
    int internal, ext, alias, automatic, reg, inlined, align, tag, tls, no_return;
    int has_alignment, anonymous;
} Specifiers;
static int alignment(void);
static Type *spec(void);
static Type *declaration_type(Specifiers *d) {
    Type *t = NULL;
    int restricted = 0, character = 0, floating = 0;
    int imaginary = 0, ro = 0, vol = 0, atomic = 0, u = 0, sg = 0, n = 0, sh = 0, l = 0;
    for (;;) {
        if (d && take("inline"))
            d->inlined = 1;
        else if (d && take("_Noreturn"))
            d->no_return = 1;
        else if (d && take("_Thread_local"))
            d->tls++;
        else if (d && take("extern"))
            d->ext++;
        else if (d && take("typedef"))
            d->alias++;
        else if (d && take("static"))
            d->internal++;
        else if (d && take("auto"))
            d->automatic++;
        else if (d && take("register"))
            d->reg++;
        else if (d && is("_Alignas")) {
            d->has_alignment = 1;
            int a = alignment();
            if (a > d->align)
                d->align = a;
        } else if (take("const"))
            ro = 1;
        else if (take("volatile"))
            vol = 1;
        else if (take("restrict"))
            restricted = 1;
        else if (take("_Complex")) {
            if (imaginary++)
                error(tok, "duplicate complex specifier");
        } else if (take("_Atomic")) {
            atomic = 1;
            if (take("(")) {
                if (t || u || n || sh || l || sg)
                    error(tok, "invalid atomic type");
                t = declarator(spec(), NULL);
                if (t->ro || t->vol || t->atomic || t->restricted)
                    error(tok, "qualified atomic type name");
                need(")");
            }
        } else if (floating && t == tdouble && take("long"))
            l++;
        else if (character && take("signed"))
            sg++;
        else if (character && take("unsigned"))
            u++;
        else if (t)
            break;
        else if (take("unsigned"))
            u++;
        else if (take("signed"))
            sg++;
        else if (take("int"))
            n++;
        else if (take("short"))
            sh++;
        else if (take("long"))
            l++;
        else if (is("double") || is("float")) {
            floating = 1;
            t = is("double") ? tdouble : tfloat;
            tok = tok->next;
        } else if (take("_Bool"))
            t = tbool;
        else if (take("char")) {
            character = 1;
            t = tchar;
        } else if (take("void"))
            t = tvoid;
        else if (is("struct") || is("union") || is("enum")) {
            if (d) {
                d->tag = 1;
                d->anonymous = !is("enum") && !strcmp(tok->next->s, "{");
            }
            t = record();
        } else {
            Binding *b = lookup(tok->s);
            if (!n && !sh && !l && !u && !sg && b && b->alias) {
                t = b->alias;
                tok = tok->next;
            } else
                break;
        }
    }
    if (d) {
        if (d->internal + d->ext + d->alias + d->automatic + d->reg > 1)
            error(tok, "conflicting storage classes");
        if (d->tls && (d->tls > 1 || d->alias || d->reg || d->automatic))
            error(tok, "invalid thread storage class");
        if (d->tls && darwin)
            error(tok, "thread storage requires the Linux x86-64 target");
        if (d->has_alignment && (d->alias || d->reg))
            error(tok, "invalid alignment on typedef or register");
    }
    // Check the spelling before typedefs erase the distinction between a
    // built-in type specifier and a typedef denoting that same type.
    if (character) {
        if (n || sh || l)
            error(tok, "invalid character type specifiers");
        t = u ? tuchar : sg ? tschar : tchar;
    } else if (floating) {
        if (u || sg || n || sh || l > 1 || (l && t != tdouble))
            error(tok, "invalid floating type specifiers");
        if (l)
            t = tld;
    } else if (t && (u || sg || n || sh || l || imaginary))
        error(tok, "invalid type combination");
    if (u + sg > 1 || n > 1 || sh > 1 || l > 2 || (sh && l))
        error(tok, "invalid type combination");
    if (!t && !u && !sg && !n && !sh && !l)
        error(tok, "expected type");
    if (!t)
        t = l == 2 ? (u ? tull : tll)
            : l    ? (u ? tulong : tlong)
            : sh   ? (u ? tushort : tshort)
                   : (u ? tuint : tint);
    if (imaginary)
        t = complex_type(t);
    // Repeating a qualifier through a typedef has no further effect.
    // The _Atomic(type-name) form separately forbids a qualified operand.
    if (atomic && !t->atomic) {
        int record =
            t->kind == RECORD && !t->flexible &&
            (t->size == 1 || t->size == 2 || t->size == 4 || t->size == 8 || t->size == 16);
        if (record && t->size == 16 && !cx16)
            error(tok, "16-byte atomic records require -mcx16");
        int real = t->kind == REAL && !extended(t);
        if (!record && !real && t->kind != INT && t->kind != PTR)
            error(tok, "unsupported atomic type or width");
        Type *copy = alloc(sizeof(Type));
        *copy = *t;
        t = copy;
        t->atomic = 1;
        if (record && t->align < t->size)
            t->align = t->size;
    }
    return qualify(restricted ? restrict_pointer(t) : t, ro, vol);
}
static Type *spec(void) {
    return declaration_type(NULL);
}
static Type *decaytype(Type *t) {
    if (t->kind == ARRAY)
        return ptr(t->base);
    if (t->kind == FUNC)
        return ptr(t);
    return t;
}
// Check the operands of an integer constant expression even on paths
// whose values are not needed. A skipped 1/0 is fine, but a variable
// there still makes the bound nonconstant. sizeof and _Alignof of fixed
// types have already become integer literals.
static int integer_form(Node *x, int evaluated) {
    if (x->type->kind != INT)
        return 0;
    if (x->op == NUM)
        return 1;
    if (x->op == CAST)
        return (x->a->op == NUM && x->a->type->kind == REAL) || integer_form(x->a, evaluated);
    if (x->op == COND || x->op == LAND || x->op == LOR) {
        if (!integer_form(x->a, evaluated))
            return 0;
        int test = evaluated && constant_truth(x->a);
        if (x->op == COND)
            return integer_form(x->b, test) && integer_form(x->c, evaluated && !test);
        return integer_form(x->b, evaluated && (x->op == LAND ? test : !test));
    }
    if ((!evaluated && x->op == ',') || (x->op < 256 && strchr("+-*/%&|^<>", x->op)) ||
        (x->op >= EQ && x->op <= SHR))
        return integer_form(x->a, evaluated) && integer_form(x->b, evaluated);
    return 0;
}
static long integer_constant(Node *value) {
    if (!integer_form(value, 1))
        error(value->at, "expected integer constant expression");
    return constant_expr(value);
}
static int integer_zero(Node *x) {
    return integer_form(x, 1) && constant_expr(x) == 0;
}
static Type *array_suffix(Type *inner, Node *length, int n, int flags, int star) {
    if ((!inner->size && !inner->bound && !inner->star) || inner->flexible)
        error(tok, "invalid array element");
    Type *t;
    if ((!length || n) && !inner->bound && !inner->star && !star)
        t = array(inner, n);
    else {
        if (!length && local_bound != PARAM_BOUND)
            error(tok, "missing variable array bound");
        t = type(ARRAY, 0, 0);
        t->base = inner;
        t->align = inner->align;
        t->bound = length;
        t->star = star;
    }
    t->param_flags = flags;
    return t;
}
static Type *parameter_base(Specifiers *d) {
    Type *base = declaration_type(d);
    if (d->alias || d->ext || d->internal || d->automatic || d->inlined || d->has_alignment ||
        d->tls || d->no_return)
        error(tok, "invalid parameter specifier");
    return base;
}
static void adjust_parameter(Param *p, int reg) {
    Type *written = p->declared;
    for (Type *q = written->base; q && (q->kind == PTR || q->kind == ARRAY); q = q->base)
        if (q->param_flags)
            error(tok, "array qualifiers require outer parameter dimension");
    p->type = decaytype(written);
    if (written->kind == ARRAY) {
        p->type->ro = (written->param_flags & PARAM_CONST) != 0;
        p->type->vol = (written->param_flags & PARAM_VOLATILE) != 0;
        p->type->restricted = (written->param_flags & PARAM_RESTRICT) != 0;
        p->type->atomic = (written->param_flags & PARAM_ATOMIC) != 0;
    }
    if (p->name) {
        p->symbol = alloc(sizeof(Symbol));
        p->symbol->name = p->name->s;
        p->symbol->type = p->type;
        p->symbol->local = 1;
        p->symbol->reg = reg;
        bind(p->name)->sym = p->symbol;
    }
}
static Type *suffix(Type *base) {
    if (take("[")) {
        int n = 0, flags = 0, star = 0;
        Node *length = NULL;
        if (local_bound == PARAM_BOUND) {
            for (;;) {
                if (take("const"))
                    flags |= PARAM_CONST;
                else if (take("volatile"))
                    flags |= PARAM_VOLATILE;
                else if (take("restrict"))
                    flags |= PARAM_RESTRICT;
                else if (take("_Atomic"))
                    flags |= PARAM_ATOMIC;
                else if (take("static")) {
                    if (flags & PARAM_STATIC)
                        error(tok, "duplicate static bound");
                    flags |= PARAM_STATIC;
                    // A single qualifier list can precede or follow static.
                    if (flags != PARAM_STATIC)
                        break;
                } else
                    break;
            }
            if (is("*") && !strcmp(tok->next->s, "]")) {
                star = 1;
                tok = tok->next;
            }
            if (is("]") && (flags & PARAM_STATIC))
                error(tok, "static array needs a bound");
        }
        if (!take("]")) {
            int allow = local_bound;
            local_bound = 0;
            length = expr(2);
            local_bound = allow;
            if (length->type->kind != INT)
                error(tok, "expected integer array bound");
            if (integer_form(length, 1)) {
                long size = constant_expr(length);
                if (size <= 0 || size > 100000000)
                    error(tok, "expected positive array bound");
                n = size;
            } else if (!allow)
                error(length->at, "expected integer constant expression for array bound");
            need("]");
        }
        return array_suffix(suffix(base), length, n, flags, star);
    }
    if (!take("("))
        return base;
    Type *t = type(FUNC, 0, 0);
    t->base = base;
    Param **tail = &t->params;
    if (take(")")) {
        t->unspecified = 1;
        return t;
    }
    if (is("void") && !strcmp(tok->next->s, ")")) {
        tok = tok->next->next;
        return t;
    }
    // An identifier list is only legal on a definition. Its separate
    // declarations supply the types after the full declarator.
    if (tok->kind == IDENT && !keyword(tok->s) && !typename_start()) {
        t->unspecified = 1;
        do {
            Param *p = alloc(sizeof(Param));
            p->name = ident();
            for (Param *q = t->params; q; q = q->next)
                if (!strcmp(q->name->s, p->name->s))
                    error(p->name, "duplicate parameter name");
            *tail = p;
            tail = &p->next;
        } while (take(","));
        need(")");
        return t;
    }
    // Parameter names are visible to subsequent bounds. Their symbols
    // are reused in the definition so those expressions load real arguments.
    enter();
    do {
        if (take("...")) {
            if (!t->params)
                error(tok, "variadic prototype needs a named parameter");
            t->variadic = 1;
            break;
        }
        Param *p = alloc(sizeof(Param));
        int allow = local_bound;
        local_bound = FIXED_BOUND;
        Specifiers modifiers = {0};
        Type *param_base = parameter_base(&modifiers);
        local_bound = PARAM_BOUND;
        p->declared = declarator(param_base, &p->name);
        local_bound = allow;
        Type *written = p->declared;
        if (written->kind == VOID) {
            if (written == tvoid && !p->name && !t->params && !modifiers.reg && is(")"))
                break;
            error(tok, "invalid void parameter");
        }
        adjust_parameter(p, modifiers.reg);
        *tail = p;
        tail = &p->next;
    } while (take(","));
    need(")");
    save_parameters(t);
    return t;
}
// Parentheses let a later suffix change the element type of an already
// parsed array. Rebuild those dimensions from the inside out, keeping
// the actual tag object so a following definition can complete it.
static Type *fill_declarator(Type *t, Type *hole, Type *base) {
    if (t == hole)
        return base;
    Type *inner = fill_declarator(t->base, hole, base);
    if (t->kind == ARRAY) {
        Node *length = t->bound;
        if (t->len && (inner->bound || inner->star))
            length = num(t->len, tint);
        return array_suffix(inner, length, t->len, t->param_flags, t->star);
    }
    t->base = inner;
    return t;
}
static int paren_type(void);
static Type *declarator_body(Type *base, Token **name) {
    while (take("*")) {
        base = ptr(base);
        while (is("const") || is("volatile") || is("restrict") || is("_Atomic")) {
            if (take("_Atomic"))
                base->atomic = 1;
            else if (take("const"))
                base->ro = 1;
            else if (take("volatile"))
                base->vol = 1;
            else if (take("restrict"))
                base->restricted = 1;
        }
    }
    if (is("(") && (!name || local_bound == PARAM_BOUND) &&
        (paren_type() || !strcmp(tok->next->s, ")")))
        return suffix(base);
    if (take("(")) {
        Type *hole = alloc(sizeof(Type));
        hole->size = hole->align = 1;
        Type *inner = declarator_body(hole, name);
        need(")");
        return fill_declarator(inner, hole, suffix(base));
    }
    if (name && tok->kind == IDENT)
        *name = ident();
    return suffix(base);
}
static Type *declarator(Type *base, Token **name) {
    Type *result = declarator_body(base, name);
    // In (*restrict f)(void) the pointee is unknown until the suffix
    // fills the placeholder for the parenthesized declarator.
    for (Type *p = result; p && (p->kind == PTR || p->kind == ARRAY || p->kind == FUNC);
         p = p->base) {
        if (p->kind == FUNC && p->unspecified && p->params &&
            (p != result || !name || !*name || depth || local_bound))
            error(tok, "identifier list requires a function definition");
        if (p->restricted && p->base->kind == FUNC)
            error(tok, "restrict cannot qualify a function pointer");
        if (p->kind == FUNC && (p->base->kind == ARRAY || p->base->kind == FUNC))
            error(tok, "function cannot return an array or function");
    }
    // Completing an array with its initializer is specific to this
    // declarator. A typedef of unknown bound must remain incomplete.
    if (result == base && base->kind == ARRAY && !base->len && !base->bound && !base->star) {
        result = alloc(sizeof(Type));
        *result = *base;
    }
    return result;
}

static Node *node(int op, Type *t, Node *a, Node *b) {
    Node *x = alloc(sizeof(Node));
    x->op = op;
    x->type = t;
    x->a = a;
    x->b = b;
    x->at = tok;
    return x;
}
static Node *num(long val, Type *t) {
    Node *x = node(NUM, t, NULL, NULL);
    x->val = val;
    return x;
}
static Node *var(Symbol *s) {
    Node *x = node(VAR, s->type, NULL, NULL);
    x->reg_object = s->reg;
    x->sym = s;
    return x;
}
static Node *cast(Node *x, Type *t) {
    if (x->type == t)
        return x;
    if ((x->type->kind == REAL && t->kind == PTR) || (t->kind == REAL && x->type->kind == PTR))
        error(tok, "invalid pointer and floating conversion");
    if (t->kind != VOID && (t->is_complex || x->type->is_complex)) {
        Type *other = t->is_complex ? x->type : t;
        if (!other->is_complex && other->kind != INT && other->kind != REAL)
            error(tok, "invalid complex conversion");
        return node(CAST, t, x, NULL);
    }
    if (t->kind != VOID && (x->type->kind == RECORD || t->kind == RECORD) &&
        (x->type->kind != t->kind || x->type->origin != t->origin))
        error(tok, "incompatible aggregate conversion");
    if (x->type->kind == VOID && t->kind != VOID)
        error(tok, "void value used");
    return node(CAST, t, x, NULL);
}
static Node *decay(Node *x) {
    if (x->reg_object && x->type->kind == ARRAY)
        error(x->at, "register array cannot decay to a pointer");
    Type *t = decaytype(x->type);
    return t == x->type ? x : node(ADDR, t, x, NULL);
}
static Type *promote(Type *t) {
    if (t->kind != INT)
        return t;
    if (t->size < 4 || (t->bits && t->bits < 32))
        return tint;
    // A complete enum promotes to its compatible integer type. The
    // enumerator constants themselves already have type int.
    if (!t->bits)
        return t->origin ? (t->uns ? tuint : tint) : t;
    if (t->bits == 32)
        return t->uns ? tuint : tint;
    // Extended bit-fields keep their declared rank above int width,
    // but arithmetic results are ordinary integers, not bit-fields.
    if (t->flavor == 2)
        return t->uns ? tull : tll;
    return t->uns ? tulong : tlong;
}
static Type *default_argument(Type *t) {
    return t->kind == REAL && t->size == 4 ? tdouble : promote(t);
}
static Type *common(Type *a, Type *b) {
    if (a->is_complex || b->is_complex)
        return complex_type(common(a->is_complex ? a->base : a, b->is_complex ? b->base : b));
    a = promote(a);
    b = promote(b);
    if (a->kind == REAL || b->kind == REAL) {
        if (a->kind != REAL)
            return b;
        if (b->kind != REAL)
            return a;
        if (a->flavor == 3 || b->flavor == 3)
            return tld;
        return a->size > b->size ? a : b;
    }
    if (a->kind == PTR)
        return a;
    if (b->kind == PTR)
        return b;
    if (a->size != b->size)
        return a->size > b->size ? a : b;
    // LP64 gives long and long long equal width but distinct ranks.
    if (a->size == 8 && (a->flavor == 2 || b->flavor == 2))
        return a->uns || b->uns ? tull : tll;
    return a->uns ? a : b;
}
static Node *deref(Node *x) {
    x = decay(x);
    if (x->type->kind != PTR || x->type->base->kind == VOID)
        error(tok, "expected pointer to object or function");
    return node(DEREF, x->type->base, x, NULL);
}
static int lvalue(Node *x) {
    return !x->temporary_member && (x->op == VAR || x->op == DEREF || x->op == LITERAL);
}
static int has_const(Type *t) {
    if (t->ro)
        return 1;
    if (t->kind == ARRAY)
        return has_const(t->base);
    if (t->kind == RECORD)
        for (Field *f = t->fields; f; f = f->next)
            if (has_const(f->type))
                return 1;
    return 0;
}
static void writable(Node *x) {
    if (!lvalue(x) || has_const(x->type) || x->type->kind == ARRAY || x->type->kind == FUNC)
        error(tok, "expected modifiable lvalue");
}
static Node *object_bytes(Type *t) {
    if (t->extent)
        return node(CAST, tulong, var(t->extent), NULL);
    if (t->bound)
        return node('*', tulong, cast(t->bound, tulong), object_bytes(t->base));
    if (!t->size)
        error(tok, "incomplete object type");
    return num(t->size, tulong);
}
static Node *scale(Node *x, Type *p) {
    if (x->type->kind != INT || (!p->base->size && !p->base->extent))
        error(tok, "invalid pointer arithmetic");
    return node('*', tlong, cast(x, tlong),
                p->base->extent ? cast(object_bytes(p->base), tlong) : num(p->base->size, tlong));
}
static int match_types(Type *a, Type *b, int exact, int qualified);
static int compatible(Type *a, Type *b) {
    return match_types(a, b, 0, 0);
}
static int same_declaration(Type *a, Type *b) {
    return match_types(a, b, 0, 1);
}
static int compatible_pointees(Type *a, Type *b) {
    return a->atomic == b->atomic && compatible(a, b);
}
static int void_null(Node *x) {
    return x->op == CAST && x->type->kind == PTR && x->type->base == tvoid && integer_zero(x->a);
}
static int object_void_pair(Type *a, Type *b) {
    return (a->kind == VOID && b->kind != FUNC) || (b->kind == VOID && a->kind != FUNC);
}
static Node *binary(int op, Node *a, Node *b) {
    a = decay(a);
    b = decay(b);
    Type *u = a->type, *v = b->type;
    if (op == ',')
        return node(op, v, a, b);
    if (u->kind == VOID || v->kind == VOID)
        error(tok, "void operand");
    if ((u->kind == RECORD && !u->is_complex) || (v->kind == RECORD && !v->is_complex))
        error(tok, "non-scalar operand");
    if (op == LAND || op == LOR)
        return node(op, tint, u->is_complex ? cast(a, tbool) : a,
                    v->is_complex ? cast(b, tbool) : b);
    if (u->is_complex || v->is_complex) {
        int equality = op == EQ || op == NE;
        if (u->kind == PTR || v->kind == PTR || (!equality && (op >= 256 || !strchr("+-*/", op))))
            error(tok, "invalid complex operator");
        Type *t = common(u, v);
        return node(op, equality ? tint : t, cast(a, u->is_complex ? t : t->base),
                    cast(b, v->is_complex ? t : t->base));
    }
    if (op == '+' && v->kind == PTR && u->kind != PTR)
        return binary(op, b, a);
    if ((op == '+' || op == '-') && u->kind == PTR) {
        if (op == '-' && v->kind == PTR) {
            if ((!u->base->size && !u->base->extent) || !compatible_pointees(u->base, v->base))
                error(tok, "pointer subtraction requires compatible complete types");
            return node('/', tlong, node('-', tlong, a, b),
                        u->base->extent ? cast(object_bytes(u->base), tlong)
                                        : num(u->base->size, tlong));
        }
        return node(op, u, a, scale(b, u));
    }
    int cmp = op == EQ || op == NE || op == '<' || op == '>' || op == LE || op == GE;
    if (cmp && (u->kind == PTR || v->kind == PTR)) {
        int equality = op == EQ || op == NE;
        if (u->kind == PTR && v->kind == PTR) {
            if (!compatible_pointees(u->base, v->base) &&
                !(equality && (object_void_pair(u->base, v->base) || void_null(a) || void_null(b))))
                error(tok, "incompatible pointers in comparison");
            if (!equality && u->base->kind == FUNC)
                error(tok, "ordered function pointer comparison");
        } else {
            Node *other = u->kind == PTR ? b : a;
            if (!equality || !integer_zero(other))
                error(tok, "expected pointer or null pointer constant");
        }
    }
    if (!cmp && (u->kind == REAL || v->kind == REAL) && (op >= 256 || !strchr("+-*/", op)))
        error(tok, "invalid floating point operator");
    if (!cmp && (u->kind == PTR || v->kind == PTR))
        error(tok, "invalid pointer operator");
    // Shift operands promote independently. Narrowing a long count to
    // the left operand could turn an invalid constant count into zero.
    if (op == SHL || op == SHR) {
        Type *left = promote(u);
        return node(op, left, cast(a, left), cast(b, promote(v)));
    }
    Type *t = common(u, v);
    return node(op, cmp ? tint : t, cast(a, t), cast(b, t));
}
static Node *update(Node *x, int op, Node *y, int post) {
    writable(x);
    Node *m = binary(op, x, y);
    if (x->type->kind == PTR && m->type->kind != PTR)
        error(tok, "invalid pointer update");
    Node *r = node(UPDATE, x->type, x, m->b);
    r->val = op;
    r->post = post;
    r->arithmetic = m->type;
    return r;
}
static Node *increment(Node *x, int op, int post) {
    if (x->type->is_complex)
        error(tok, "invalid complex increment");
    return update(x, op, num(1, tint), post);
}
// A repeated typedef must denote the same type. Ordinary declarations
// may instead provide compatible refinements such as a missing array bound.
// Ignore top-level parameter qualifiers after adjustment in either mode.
static int match_types(Type *a, Type *b, int exact, int qualified) {
    if (a == b)
        return 1;
    if (a->kind != b->kind)
        return 0;
    if (qualified && (a->ro != b->ro || a->vol != b->vol || a->atomic != b->atomic ||
                      a->restricted != b->restricted))
        return 0;
    if (a->kind == PTR)
        return match_types(a->base, b->base, exact, 1);
    if (a->kind == ARRAY) {
        if (a->len != b->len && (exact || (a->len && b->len)))
            return 0;
        if (exact && (a->star || a->bound) != (b->star || b->bound))
            return 0;
        return match_types(a->base, b->base, exact, 1);
    }
    // Distinct enumeration tags remain incompatible with one another,
    // even when each is compatible with the same ordinary integer.
    if (a->kind == RECORD)
        return a->origin == b->origin;
    if (a->kind == INT && a->origin != b->origin && (exact || (a->origin && b->origin)))
        return 0;
    if (a->kind == FUNC) {
        if (!match_types(a->base, b->base, exact, 1) || (exact && a->unspecified != b->unspecified))
            return 0;
        if ((a->unspecified && !a->params) || (b->unspecified && !b->params)) {
            // A call without a prototype applies the default promotions.
            // A later prototype must accept precisely that ABI.
            Type *prototype = a->unspecified && !a->params ? b : a;
            if (prototype->variadic)
                return 0;
            for (Param *p = prototype->params; p; p = p->next)
                if (!compatible(default_argument(p->type), p->type))
                    return 0;
            return 1;
        }
        if (a->variadic != b->variadic)
            return 0;
        Param *p = a->params, *q = b->params;
        while (p && q) {
            if (!match_types(p->type, q->type, exact, 0))
                return 0;
            p = p->next;
            q = q->next;
        }
        return !p && !q;
    }
    return a->uns == b->uns && a->size == b->size && a->boolean == b->boolean &&
           a->flavor == b->flavor;
}
// Form the composite of two compatible types. Start with the current
// declarator so parameter symbols and dynamic bounds belong to its scope.
// A prior constant array bound or a prototype can supply missing detail
// at any depth. Never modify a shared typedef or a previously parsed use.
static Type *composite(Type *current, Type *previous) {
    if (current == previous)
        return current;
    if (current->kind != ARRAY && current->kind != PTR && current->kind != FUNC)
        return current;
    if ((current->kind == ARRAY && !current->len && previous->len) ||
        (current->kind == FUNC && current->unspecified && !previous->unspecified))
        return composite(previous, current);
    Type *base = composite(current->base, previous->base);
    Param *params = current->params;
    if (current->kind == FUNC && !current->unspecified && !previous->unspecified) {
        Param *prior = previous->params, **next = &params;
        for (Param *p = current->params; p; p = p->next, prior = prior->next) {
            Type *t = composite(p->type, prior->type);
            if (t == p->type)
                continue;
            // Copy only through the last changed parameter. Leave an
            // unchanged suffix shared with the original declaration.
            while (*next != p->next) {
                Param *copy = alloc(sizeof(Param));
                *copy = **next;
                if (*next == p)
                    copy->type = t;
                *next = copy;
                next = &copy->next;
            }
        }
    }
    if (base == current->base && params == current->params)
        return current;
    Type *result = alloc(sizeof(Type));
    *result = *current;
    result->base = base;
    result->params = params;
    return result;
}
static Node *convert(Node *x, Type *t) {
    Type *from = x->type;
    if (t->kind == PTR && from->kind == PTR) {
        Type *a = t->base, *b = from->base;
        if ((!a->ro && b->ro) || (!a->vol && b->vol) || (!a->restricted && b->restricted))
            error(tok, "conversion discards qualifiers");
        if (!object_void_pair(a, b) && !compatible_pointees(a, b) && !void_null(x))
            error(tok, "incompatible pointer types");
    } else if (t->kind == PTR) {
        if (!integer_zero(x))
            error(tok, "invalid pointer conversion");
    } else if (from->kind == PTR && !t->boolean && t->kind != VOID)
        error(tok, "invalid implicit conversion from pointer");
    return cast(x, t);
}
static int variable_type(Type *t);
static Node *generic_selection(void) {
    need("(");
    Type *control = decaytype(expr(2)->type);
    need(",");
    Node *match = NULL, *fallback = NULL;
    Param *seen = NULL;
    do {
        if (take("default")) {
            if (fallback)
                error(tok, "duplicate default association");
            need(":");
            fallback = expr(2);
        } else {
            Type *choice = declarator(spec(), NULL);
            if (variable_type(choice))
                error(tok, "variably modified generic association");
            if (!choice->size)
                error(tok, "incomplete generic association");
            for (Param *q = seen; q; q = q->next)
                if (same_declaration(q->type, choice))
                    error(tok, "duplicate generic association");
            Param *item = alloc(sizeof(Param));
            item->type = choice;
            item->next = seen;
            seen = item;
            need(":");
            Node *candidate = expr(2);
            if (!choice->ro && !choice->vol && !choice->restricted && !choice->atomic &&
                compatible(control, choice)) {
                if (match)
                    error(tok, "multiple matching generic associations");
                match = candidate;
            }
        }
    } while (take(","));
    need(")");
    if (!match && !fallback)
        error(tok, "no matching generic association");
    return match ? match : fallback;
}
static Field *field(Type *t, Token *name);
static Node *offset_of(void) {
    need("(");
    Type *t = declarator(spec(), NULL);
    need(",");
    unsigned long offset = 0;
    do {
        Field *f = field(t, ident());
        if (f->type->bits)
            error(tok, "offsetof on bit-field");
        offset += f->offset;
        t = f->type;
        while (take("[")) {
            if (t->kind != ARRAY)
                error(tok, "offsetof index requires array");
            Node *index = expr(2);
            if (index->type->kind != INT)
                error(tok, "expected integer subscript");
            offset += (unsigned long)integer_constant(index) * t->base->size;
            need("]");
            t = t->base;
        }
    } while (take("."));
    need(")");
    return num(offset, tulong);
}
// A string's identity key includes every encoded byte, including bytes
// after an embedded NUL. Distinguish wide strings by element type even
// when wchar_t and char32_t have equal width on the target.
typedef struct Literal Literal;
struct Literal {
    Symbol *symbol;
    Literal *next;
};
static Literal *literals[1024];
static int reused;
static Symbol *string_object(Type *base, char *bytes, int size) {
    unsigned hash = 0;
    if (opt) {
        for (int i = 0; i < size; i++)
            hash = hash * 31 + (unsigned char)bytes[i];
        hash %= 1024;
        for (Literal *p = literals[hash]; p; p = p->next) {
            Symbol *s = p->symbol;
            if (s->type->base == base && s->type->size == size + base->size &&
                !memcmp(s->bytes, bytes, size)) {
                reused++;
                return s;
            }
        }
    }
    Symbol *s = global(fmt(".Lstr%d", label()), array(base, size / base->size + 1));
    s->bytes = bytes;
    s->literal_storage = 1;
    s->internal = s->defined = 1;
    if (opt) {
        // The first use can be in a discarded inline definition.
        s->owner = NULL;
        Literal *p = alloc(sizeof(Literal));
        p->symbol = s;
        p->next = literals[hash];
        literals[hash] = p;
    }
    return s;
}
static Node *atom(void) {
    if (take("__builtin_offsetof"))
        return offset_of();
    if (is("__builtin_huge_val") || is("__builtin_huge_valf") || is("__iron_nan_f")) {
        int single = !is("__builtin_huge_val"), nan = is("__iron_nan_f");
        tok = tok->next;
        need("(");
        need(")");
        if (single)
            return num(nan ? 0x7fc00000 : 0x7f800000, tfloat);
        return num(0x7ff0000000000000L, tdouble);
    }
    if (take("_Generic") || take("__iron_generic"))
        return generic_selection();
    Token *t = tok;
    if (take("(")) {
        Node *x = expr(1);
        need(")");
        return x;
    }
    if (t->kind == NUMBER) {
        char *end;
        int hex = !strncmp(t->s, "0x", 2) || !strncmp(t->s, "0X", 2);
        if (strchr(t->s, '.') || strchr(t->s, hex ? 'p' : 'e') || strchr(t->s, hex ? 'P' : 'E')) {
            if (tint == tlong)
                error(t, "floating literal in preprocessor condition");
            int format, se;
            long bits = floating_literal(t, &format, &se);
            tok = t->next;
            Node *literal = num(bits, format == 2 ? tld : format ? tfloat : tdouble);
            literal->exponent = se;
            return literal;
        }
        errno = 0;
        unsigned long v = strtoul(t->s, &end, 0);
        if (errno == ERANGE || end == t->s)
            error(t, "integer literal out of range");
        int u = 0, l = 0;
        char *suffix = end;
        while (*end) {
            if (*end == 'u' || *end == 'U')
                u++;
            else if (*end == 'l' || *end == 'L')
                l++;
            else
                error(t, "invalid number");
            end++;
        }
        if (u > 1 || l > 2 || (l == 2 && !strstr(suffix, "LL") && !strstr(suffix, "ll")))
            error(t, "invalid suffix");
        tok = t->next;
        int decimal = t->s[0] != '0';
        if (decimal && !u && v > 9223372036854775807UL)
            error(t, "decimal integer literal out of range");
        if (!l && tint != tlong && (v > 4294967295UL || (v > 2147483647 && !u && decimal)))
            l = 1;
        if (v > 9223372036854775807UL || (!l && tint != tlong && v > 2147483647))
            u = 1;
        return num(v, l == 2 ? (u ? tull : tll) : l ? (u ? tulong : tlong) : (u ? tuint : tint));
    }
    if (t->kind == STR || t->kind == CHARACTER) {
        if (t->kind == STR && tint == tlong)
            error(t, "string in preprocessor condition");
        Token *end = t->next;
        if (t->kind == STR)
            while (end->kind == STR)
                end = end->next;
        int prefix = 0;
        long capacity = 1;
        for (Token *p = t; p != end; p = p->next) {
            capacity += strlen(p->s);
            int kind = p->s[0];
            if (kind == '"' || kind == '\'')
                continue;
            if (p->s[1] == '8')
                kind = '8';
            if (prefix && kind != prefix)
                error(p, "incompatible string prefixes");
            prefix = kind;
        }
        Type *base = prefix == 'L' ? tint : prefix == 'U' ? tuint : prefix == 'u' ? tushort : tchar;
        int width = prefix == 'L' || prefix == 'U' ? 4 : base->size;
        int n = 0;
        if (capacity > 100000000 / width)
            error(t, "literal too long");
        char *s = end == t->next ? NULL : alloc(capacity * width);
        for (Token *p = t; p != end; p = p->next) {
            int m;
            char *part = decode(p, width, &m);
            if (s)
                memcpy(s + n, part, m);
            else
                s = part;
            n += m;
        }
        tok = end;
        if (t->kind == CHARACTER) {
            if (n != width)
                error(t, "expected exactly one code unit");
            long v = 0;
            memcpy(&v, s, width);
            if (!prefix)
                return num((signed char)v, tint);
            if (prefix == 'L')
                v = (int)v;
            return num(normalize(base, v), base);
        }
        return var(string_object(base, s, n));
    }
    Token *name = ident();
    if (fn && !strcmp(name->s, "__func__")) {
        if (!func_name) {
            func_name =
                global(fmt(".Lfunc%d", label()), array(qualify(tchar, 1, 0), strlen(fn->name) + 1));
            func_name->bytes = fn->name;
            func_name->literal_storage = 1;
            func_name->internal = func_name->defined = 1;
        }
        return var(func_name);
    }
    Binding *b = lookup(name->s);
    if (b && b->value)
        return num(b->value->val, tint);
    if (!b || !b->sym)
        error(name, "undeclared identifier '%s'", name->s);
    if (fn && b->sym->internal && !b->sym->owner)
        fn->inline_violation = name;
    Node *x = var(b->sym);
    if (b->visible)
        x->type = b->visible;
    return x;
}
static Type *typename_paren(void);
// Unlike sizeof, the alignment of a VLA never evaluates its bound.
static int type_alignment(void) {
    Type *t = typename_paren();
    if (!t->align || (!t->size && !t->bound))
        error(tok, "alignment requires a complete object type");
    return t->align;
}
static int alignment(void) {
    need("_Alignas");
    if (paren_type())
        return type_alignment();
    need("(");
    Node *value = expr(2);
    if (value->type->kind != INT)
        error(tok, "alignment requires an integer constant expression");
    long n = integer_constant(value);
    need(")");
    if (n < 0 || n > 16 || (n && (n & (n - 1))))
        error(tok, "unsupported alignment");
    return n;
}
static Type *aligned_type(Type *base, int align) {
    if (!align)
        return base;
    if (align < base->align || !base->align)
        error(tok, "invalid alignment for type");
    Type *copy = alloc(sizeof(Type));
    *copy = *base;
    copy->align = align;
    return copy;
}
// Keep anonymous containers in the physical layout for ABI classification.
// Lookup synthesizes an offset relative to the outermost containing record.
static Field *member(Type *record_type, char *name) {
    for (Field *f = record_type->fields; f; f = f->next) {
        if (f->name) {
            if (!strcmp(f->name, name))
                return f;
        } else {
            Field *inside = member(f->type, name);
            if (inside) {
                Field *copy = alloc(sizeof(Field));
                *copy = *inside;
                copy->offset += f->offset;
                copy->type = qualify(copy->type, f->type->ro, f->type->vol);
                copy->next = f->next;
                return copy;
            }
        }
    }
    return NULL;
}
static void unique_members(Type *outer, Field *list, Token *at) {
    for (Field *f = list; f; f = f->next) {
        if (!f->name)
            unique_members(outer, f->type->fields, at);
        else if (member(outer, f->name))
            error(at, "duplicate field %s", f->name);
    }
}
static void assertion(void);
static Type *record(void) {
    int un = is("union"), en = is("enum");
    tok = tok->next;
    Token *name = tok->kind == IDENT ? ident() : NULL;
    Tag *tag = tags;
    while (tag && (!name || strcmp(tag->name, name->s)))
        tag = tag->next;
    // A standalone forward declaration introduces a new tag even
    // when an identically named outer tag is already visible.
    if (!tag || ((is("{") || (!en && is(";"))) && tag->level != depth)) {
        if (en && !is("{"))
            error(name ? name : tok, "unknown enum tag");
        tag = alloc(sizeof(Tag));
        tag->name = name ? name->s : "";
        tag->isunion = un;
        tag->enumeration = en;
        // The x86-64 ABI uses unsigned int when every enumerator is
        // nonnegative and int as soon as a negative value occurs.
        tag->type = en ? type(INT, 4, 1) : type(RECORD, 0, 0);
        tag->type->origin = tag->type;
        tag->level = depth;
        if (name) {
            tag->next = tags;
            tags = tag;
        }
    }
    if (un != tag->isunion || en != tag->enumeration)
        error(name, "conflicting tag kind");
    Type *t = tag->type;
    if (!take("{")) {
        if (!name)
            error(tok, "expected tag or definition");
        if (en && !tag->complete)
            error(name, "incomplete enum type");
        return t;
    }
    if (tag->complete)
        error(tok, "duplicate tag definition");
    if (en) {
        long v = 0;
        if (is("}"))
            error(tok, "expected an enumerator");
        while (!take("}")) {
            Token *id = ident();
            if (take("=")) {
                Node *value = expr(2);
                v = integer_constant(value);
                if (value->type->uns && v < 0)
                    error(id, "enumerator outside int range");
            }
            // The next token may reset the sequence after INT_MAX.
            // Validate the chosen value before narrowing it to target int.
            if (v < INT32_MIN || v > INT32_MAX)
                error(id, "enumerator outside int range");
            if (v < 0)
                t->uns = 0;
            bind(id)->value = num(v, tint);
            v++;
            if (!take(",")) {
                need("}");
                break;
            }
        }
        tag->complete = 1;
        return t;
    }
    tag->complete = 1;
    if (t->fields || t->kind != RECORD)
        error(tok, "duplicate or conflicting tag");
    t->isunion = un;
    t->align = 1;
    // The tag stays incomplete until the closing brace. In particular, a
    // qualified self pointer must see the final layout, not a prefix.
    int cursor = 0, size = 0;
    Field **tail = &t->fields;
    while (!take("}")) {
        if (take("_Static_assert")) {
            assertion();
            continue;
        }
        if (t->flexible)
            error(tok, "flexible member must be last");
        Token *start = tok;
        Specifiers field = {0};
        Type *base = declaration_type(&field);
        if (field.internal || field.ext || field.alias || field.automatic || field.reg ||
            field.tls || field.inlined || field.no_return)
            error(start, "invalid member specifier");
        do {
            Token *id = NULL;
            Type *ft = aligned_type(declarator(base, &id), field.align);
            if (variable_type(ft))
                error(id ? id : start, "variably modified record member");
            if (ft->kind == ARRAY && !ft->len) {
                if (un || !t->fields || !id || !is(";"))
                    error(tok, "invalid flexible array member");
                t->flexible = 1;
            } else if (ft == t || !ft->size || ft->size > 100000000 || ft->flexible)
                error(tok, "invalid field");
            Field *f = alloc(sizeof(Field));
            if (take(":")) {
                if (field.has_alignment || ft->atomic)
                    error(tok, "invalid bit-field type or alignment");
                if (ft->kind != INT)
                    error(tok, "expected integer bit-field base");
                int unit = ft->size * 8;
                Node *count = expr(2);
                if (count->type->kind != INT)
                    error(tok, "expected integer bit-field width");
                long width = integer_constant(count);
                if (width < 0 || width > (ft->boolean ? 1 : unit) || (!width && id))
                    error(tok, "invalid bit-field width");
                if (un)
                    cursor = 0;
                if (!width || cursor % unit + width > unit)
                    cursor = align_up(cursor, unit);
                f->offset = (cursor / unit) * ft->size;
                Type *bits = alloc(sizeof(Type));
                *bits = *ft;
                bits->bits = width;
                bits->shift = cursor % unit;

                ft = bits;
                cursor += width;
                if ((cursor + 7) / 8 > size)
                    size = (cursor + 7) / 8;
                if (!id)
                    continue;
            } else {
                if (!id && field.anonymous && language_version < C11)
                    error(start, "anonymous members require C11");
                if (!id && !(field.anonymous && is(";") && ft->kind == RECORD))
                    error(tok, "expected member name");
                f->offset = un ? 0 : align_up(size, ft->align);
                if (f->offset + ft->size > size)
                    size = f->offset + ft->size;
                if (size > 100000000)
                    error(tok, "record too large");
                cursor = size * 8;
            }
            f->name = id ? id->s : NULL;
            f->type = ft;
            unique_members(t, f, id ? id : start);
            if (ft->align > t->align)
                t->align = ft->align;
            *tail = f;
            tail = &f->next;
        } while (take(","));
        need(";");
    }
    t->size = align_up(size, t->align);
    for (Type *q = t->variants; q; q = q->variants) {
        q->fields = t->fields;
        q->size = t->size;
        q->align = t->align;
        q->isunion = t->isunion;
        q->flexible = t->flexible;
    }
    return t;
}
static Field *field(Type *t, Token *name) {
    if (t->is_complex)
        error(name, "complex values have no named fields");
    Field *f = member(t, name->s);
    if (f)
        return f;
    error(name, "no field named %s", name->s);
    return NULL;
}
static Node *offset_node(Node *base, Type *t, int offset) {
    Node *p = node(ADDR, ptr(base->type), base, NULL);
    Node *x = deref(node('+', ptr(t), p, num(offset, tlong)));
    // A member inherits the value category and storage restrictions
    // of its containing object despite the implicit address arithmetic.
    x->reg_object = base->reg_object;
    x->temporary_member = !lvalue(base);
    return x;
}
static Node *postfix(Node *x) {
    for (;;) {
        if (take("[")) {
            x = deref(binary('+', x, expr(1)));
            need("]");
        } else if (take("(")) {
            x = decay(x);
            if (x->type->kind != PTR || x->type->base->kind != FUNC)
                error(tok, "expected function");
            Type *ft = x->type->base;
            Param *p = ft->params;
            x = node(CALL, ft->base, x, NULL);
            Node **tail = &x->b;
            if (!take(")")) {
                do {
                    Node *arg = decay(expr(2));
                    if (!p && !ft->variadic && (!ft->unspecified || ft->params))
                        error(tok, "too many arguments");
                    *tail =
                        convert(arg, p && !ft->unspecified ? p->type : default_argument(arg->type));
                    tail = &(*tail)->next;
                    if (p)
                        p = p->next;
                } while (take(","));
                need(")");
            }
            if (p)
                error(tok, "too few arguments");
        } else if (is(".") || is("->")) {
            if (take("->"))
                x = deref(x);
            else
                need(".");
            if (x->type->atomic && lvalue(x))
                error(tok, "load atomic object before selecting a member");
            Field *f = field(x->type, ident());
            x = offset_node(x, qualify(f->type, x->type->ro, x->type->vol), f->offset);
        } else if (take("++"))
            x = increment(x, '+', 1);
        else if (take("--"))
            x = increment(x, '-', 1);
        else
            return x;
    }
}
static int paren_type(void) {
    if (!is("("))
        return 0;
    Token *save = tok;
    tok = tok->next;
    int ok = typename_start();
    tok = save;
    return ok;
}
// Only expression type names get block bounds here. Fields, linkage
// declarations and generic associations keep their own constraints.
static Type *expression_type(void) {
    int previous = local_bound;
    local_bound = fn ? BLOCK_BOUND : FIXED_BOUND;
    Type *t = declarator(spec(), NULL);
    local_bound = previous;
    return t;
}
static Type *typename_paren(void) {
    need("(");
    Type *t = expression_type();
    need(")");
    return t;
}
static Node **extents(Node **tail, Type *t);
// Attach new extents to the expression that evaluates the type name.
// They must run on each visit, including every loop iteration, but never
// on an unselected branch. Typedefs already have their saved extents.
static Node *with_bounds(Type *t, Node *value) {
    if (!variable_type(t))
        return value;
    Node *first = NULL;
    extents(&first, t);
    return first ? node(',', value->type, node(BLOCK, tvoid, first, NULL), value) : value;
}
static void static_init(Symbol *s);
static Node *auto_init(Symbol *s);
static Node *literal(Type *t) {
    if (t->kind == FUNC || t->kind == VOID || t->bound)
        error(tok, "invalid compound literal");
    if (!fn) {
        Symbol *s = global(fmt(".Lcompound%d", label()), t);
        s->internal = 1;
        static_init(s);
        return var(s);
    }
    Symbol *s = alloc(sizeof(Symbol));
    s->name = fmt("compound%d", label());
    s->local = 1;
    s->type = t;
    Node *x = node(LITERAL, t, with_bounds(t, auto_init(s)), var(s));
    return x;
}
static Node *unary(void) {
    if (take("__iron_complex")) {
        need("(");
        Node *a = decay(expr(2));
        need(",");
        Node *b = decay(expr(2));
        need(")");
        Type *t = complex_type(common(a->type, b->type));
        return node(PAIR, t, cast(a, t->base), cast(b, t->base));
    }
    if (is("__iron_real") || is("__iron_imag") || is("__iron_conj")) {
        int op = is("__iron_real") ? REAL_PART : is("__iron_imag") ? IMAG_PART : CONJUGATE;
        tok = tok->next;
        need("(");
        Node *a = decay(expr(2));
        need(")");
        if (!a->type->is_complex)
            error(tok, "expected complex value");
        return node(op, op == CONJUGATE ? a->type : a->type->base, a, NULL);
    }
    if (take("__iron_fence")) {
        need("(");
        Node *order = expr(2);
        if (order->type->kind != INT)
            error(tok, "expected integer memory order");
        need(")");
        return node(FENCE, tvoid, order, NULL);
    }
    if (is("__iron_load") || is("__iron_store") || is("__iron_lock_free")) {
        int load = is("__iron_load"), query = is("__iron_lock_free");
        tok = tok->next;
        need("(");
        Node *address = decay(expr(2));
        Node *obj = deref(address);
        Type *t = obj->type;
        if (!t->atomic)
            error(tok, "expected atomic object");
        if (load || query) {
            need(")");
            if (query)
                return node(',', tbool, address, num(1, tbool));
            return postfix(node(CAST, t->kind == RECORD ? t->origin : t, obj, NULL));
        }
        writable(obj);
        need(",");
        Node *arg = convert(decay(expr(2)), t);
        need(")");
        return cast(node('=', t, obj, arg), tvoid);
    }
    if (is("__iron_fetch_add") || is("__iron_fetch_sub") || is("__iron_exchange") ||
        is("__iron_fetch_and") || is("__iron_fetch_or") || is("__iron_fetch_xor") ||
        is("__iron_compare_exchange")) {
        int op = is("__iron_fetch_add")   ? '+'
                 : is("__iron_fetch_sub") ? '-'
                 : is("__iron_fetch_and") ? '&'
                 : is("__iron_fetch_or")  ? '|'
                 : is("__iron_fetch_xor") ? '^'
                 : is("__iron_exchange")  ? EXCHANGE
                                          : COMPARE;
        tok = tok->next;
        need("(");
        Node *obj = deref(expr(2));
        writable(obj);
        Type *t = obj->type;
        if (!t->atomic)
            error(tok, "expected atomic object");
        need(",");
        Node *expect = NULL;
        if (op == COMPARE) {
            expect = decay(expr(2));
            if (expect->type->kind != PTR || expect->type->base->ro || expect->type->base->atomic ||
                !compatible(t, expect->type->base))
                error(tok, "expected pointer to matching non-atomic type");
            need(",");
        }
        Node *arg = decay(expr(2));
        if (t->kind == PTR && (op == '+' || op == '-')) {
            if (arg->type->kind != INT)
                error(tok, "expected atomic pointer increment");
            arg = cast(arg, tlong);
        } else
            arg = convert(arg, t);
        need(")");
        if (op != EXCHANGE && op != COMPARE) {
            if (t->kind != INT && t->kind != PTR)
                error(tok, "atomic fetch requires integer or pointer");
            return update(obj, op, arg, 1);
        }
        Node *x = node(op, op == COMPARE ? tbool : t->kind == RECORD ? t->origin : t, obj, arg);
        x->c = expect;
        return postfix(x);
    }
    if (is("__builtin_va_start") || is("__builtin_va_arg")) {
        int start = is("__builtin_va_start");
        tok = tok->next;
        need("(");
        Node *ap = decay(expr(2));
        need(",");
        if (start) {
            if (!fn || !fn->signature->variadic)
                error(tok, "va_start outside variadic function");
            expr(2);
            need(")");
            return node(VASTART, tvoid, ap, NULL);
        }
        Type *t = expression_type();
        if ((t->kind != INT && t->kind != PTR && t->kind != REAL && t->kind != RECORD) ||
            !t->size || (t->kind == REAL && t->size == 4) || (t->kind == INT && t->size < 4))
            error(tok, "expected complete, promoted va_arg type");
        need(")");
        return postfix(with_bounds(t, node(VAARG, t, ap, NULL)));
    }
    if (take("_Alignof"))
        return num(type_alignment(), tulong);
    if (take("sizeof")) {
        Node *operand = NULL;
        Type *t;
        if (paren_type()) {
            t = typename_paren();
            // The parentheses can start a compound literal. Its initializer
            // completes unknown bounds, and a suffix can change the type.
            if (is("{")) {
                operand = postfix(literal(t));
                t = operand->type;
            }
        } else {
            operand = unary();
            t = operand->type;
        }
        if (t->bits)
            error(tok, "invalid sizeof operand");
        Node *size = object_bytes(t);
        if (operand && t->bound)
            return node(',', tulong, operand, size);
        return size;
    }
    if (paren_type()) {
        Type *t = typename_paren();
        if (is("{"))
            return postfix(literal(t));
        Node *value = decay(unary());
        if (t->kind == ARRAY || t->kind == FUNC || (t->kind == RECORD && !t->is_complex))
            error(tok, "cast requires scalar or void type");
        // An explicit cast never yields a C lvalue, even at equal types.
        if (value->type == t && lvalue(value))
            return node(CAST, t, value, NULL);
        return with_bounds(t, cast(value, t));
    }
    if (take("&")) {
        Node *x = unary();
        if (!lvalue(x) || x->type->bits || x->reg_object)
            error(tok, "expected addressable lvalue");
        return node(ADDR, ptr(x->type), x, NULL);
    }
    if (take("*"))
        return deref(unary());
    if (take("!"))
        return binary(EQ, unary(), num(0, tint));
    if (take("-")) {
        Node *x = unary();
        if (x->type->kind == REAL || x->type->is_complex)
            return node(FNEG, x->type, x, NULL);
        return binary('-', num(0, tint), x);
    }
    if (take("+")) {
        Node *x = decay(unary());
        if (!x->type->is_complex && x->type->kind != REAL && x->type->kind != INT)
            error(tok, "expected arithmetic operand");
        return node(CAST, promote(x->type), x, NULL);
    }
    if (take("~"))
        return binary('^', num(-1, tint), unary());
    if (take("++"))
        return increment(unary(), '+', 0);
    if (take("--"))
        return increment(unary(), '-', 0);
    return postfix(atom());
}
struct Operator {
    char *s;
    int op, prec;
};
static struct Operator ops[] = {{",", ',', 1},   {"=", '=', 2},   {"+=", '+', 2},  {"-=", '-', 2},
                                {"*=", '*', 2},  {"/=", '/', 2},  {"%=", '%', 2},  {"&=", '&', 2},
                                {"|=", '|', 2},  {"^=", '^', 2},  {"<<=", SHL, 2}, {">>=", SHR, 2},
                                {"?", '?', 3},   {"||", LOR, 4},  {"&&", LAND, 5}, {"|", '|', 6},
                                {"^", '^', 7},   {"&", '&', 8},   {"==", EQ, 9},   {"!=", NE, 9},
                                {"<", '<', 10},  {">", '>', 10},  {"<=", LE, 10},  {">=", GE, 10},
                                {"<<", SHL, 11}, {">>", SHR, 11}, {"+", '+', 12},  {"-", '-', 12},
                                {"*", '*', 13},  {"/", '/', 13},  {"%", '%', 13},  {NULL, 0, 0}};
static Node *scalar_condition(Node *x) {
    x = decay(x);
    if (x->type->is_complex)
        return cast(x, tbool);
    if (x->type->kind == VOID || x->type->kind == RECORD)
        error(x->at, "expected scalar condition");
    return x;
}
static Type *conditional_type(Node *a, Node *b) {
    Type *u = a->type, *v = b->type;
    if (u->kind == VOID || v->kind == VOID) {
        if (u->kind != v->kind)
            error(tok, "both conditional operands must be void");
        return tvoid;
    }
    if (u->kind == PTR && v->kind == PTR) {
        if (void_null(a))
            return v;
        if (void_null(b))
            return u;
        Type *p = u->base, *q = v->base;
        if (!compatible_pointees(p, q) && !object_void_pair(p, q))
            error(tok, "incompatible conditional pointers");
        Type *base = object_void_pair(p, q) ? (p->kind == VOID ? p : q) : composite(p, q);
        if (base->kind != VOID && (p->restricted || q->restricted))
            base = restrict_pointer(base);
        return ptr(qualify(base, p->ro || q->ro, p->vol || q->vol));
    }
    if (u->kind == PTR || v->kind == PTR) {
        Node *other = u->kind == PTR ? b : a;
        if (!integer_zero(other))
            error(tok, "expected null pointer constant");
        return u->kind == PTR ? u : v;
    }
    return common(u, v);
}
static Node *expr(int min) {
    Node *x = unary();
    for (;;) {
        struct Operator *o = ops;
        while (o->s && !is(o->s))
            o++;
        int p = o->prec, op = o->op;
        if (p < min)
            return x;
        tok = tok->next;
        if (op == '?') {
            Node *a = decay(expr(1));
            need(":");
            Node *b = decay(expr(3));
            Type *t = conditional_type(a, b);
            x = node(COND, t, scalar_condition(x), cast(a, t));
            x->c = cast(b, t);
        } else if (p == 2) {
            writable(x);
            Node *y = decay(expr(p));
            if (op == '=')
                x = node('=', x->type, x, convert(y, x->type));
            else
                x = update(x, op, y, 0);
        } else
            x = binary(op, x, expr(p + 1));
    }
}

// A jump may drop any suffix of the active allocation chain. It may
// never enter the scope of a bound whose declaration has not run.
static Symbol *unwind_to(Symbol *from, Symbol *to, Token *at) {
    Symbol *restore = NULL;
    while (from != to) {
        if (!from)
            error(at, "jump enters scope of variably modified declaration");
        restore = from;
        from = from->outer_vla;
    }
    return restore;
}
static Node *block(void) {
    Symbol *entry = vla;
    Node *x = node(BLOCK, tvoid, NULL, NULL);
    Node **tail = &x->a;
    while (!take("}")) {
        if (!tok->kind)
            error(tok, "expected '}'");
        *tail = statement(1);
        tail = &(*tail)->next;
    }
    if (vla != entry) {
        *tail = node(STACK_RESTORE, tvoid, NULL, NULL);
        (*tail)->sym = unwind_to(vla, entry, tok);
        vla = entry;
    }
    return x;
}
static Node *test(void) {
    need("(");
    Node *x = scalar_condition(expr(1));
    need(")");
    return x;
}
// Flatten recursive aggregate initializers to typed stores in source order.
typedef struct Init Init;
struct Init {
    Type *type;
    int offset;
    Node *value;
    Init *next;
};
// Direct union subobjects in the same enclosing member have disjoint
// storage. Nested unions need a separate list even at the same offset.
typedef struct Selection Selection;
struct Selection {
    int offset;
    Field *field;
    Selection *next, *inside;
};
typedef struct {
    Init *first, *last;
    int end;
    Selection *choices;
} InitList;
static void leaf(InitList *list, Type *t, int offset, Node *value) {
    if (offset < list->end && (t->kind == ARRAY || t->kind == RECORD)) {
        // An aggregate copy or reset replaces all previous member choices.
        Selection **p = &list->choices;
        while (*p) {
            int pos = (*p)->offset;
            if (offset <= pos && pos < offset + t->size)
                *p = (*p)->next;
            else
                p = &(*p)->next;
        }
    }
    Init *i = alloc(sizeof(Init));
    i->type = t;
    i->offset = offset;
    i->value = value;
    if (list->last)
        list->last->next = i;
    else
        list->first = i;
    list->last = i;
    if (offset + t->size > list->end)
        list->end = offset + t->size;
}
static Selection *select_field(InitList *list, Type *t, int off, Field *f) {
    if (off < list->end)
        for (Selection *s = list->choices; s; s = s->next)
            if (s->offset == off) {
                if (s->field == f)
                    return s;
                // Switching members discards all bytes and relocations,
                // including earlier fields outside the new partial write.
                leaf(list, t, off, NULL);
                break;
            }
    Selection *s = alloc(sizeof(Selection));
    s->offset = off;
    s->field = f;
    s->next = list->choices;
    list->choices = s;
    return s;
}
static void initializer(InitList *list, Type *t, int off);
// A leading literal can also be part of a scalar expression in braces,
// such as int values[] = { "a"[0], "b"[0] }.
static int bare_string(Token *p) {
    if (p->kind != STR)
        return 0;
    while (p->kind == STR)
        p = p->next;
    return !strcmp(p->s, ",") || !strcmp(p->s, "}") || !strcmp(p->s, ";");
}
static int string_initializer(Type *t, Token *p) {
    return t->kind == ARRAY && t->base->kind == INT && bare_string(p);
}
static int aggregate(Type *t) {
    return t->kind == ARRAY || (t->kind == RECORD && !t->is_complex);
}
static void contents(InitList *list, Type *t, int off, int braced, Node *pending);
static void element(InitList *list, Type *t, int off, Node *pending) {
    if (!pending && (is(".") || is("[")))
        error(tok, "expected initializer after designator");
    // A replacement list or string resets all omitted children. Elided
    // braces only replace the leaves actually reached by the list.
    if (!pending && (is("{") || string_initializer(t, tok))) {
        if (aggregate(t) && off < list->end)
            leaf(list, t, off, NULL);
        initializer(list, t, off);
        return;
    }
    if (aggregate(t)) {
        // A bare string cannot be a record copy. Keep its literal tokens
        // available for a char array reached through brace elision.
        if (t->kind == RECORD && (pending || !bare_string(tok))) {
            if (!pending)
                pending = expr(2);
            if (compatible(t, pending->type)) {
                leaf(list, t, off, convert(pending, t));
                return;
            }
        }
        contents(list, t, off, 0, pending);
        return;
    }
    leaf(list, t, off, convert(decay(pending ? pending : expr(2)), t));
}
// Return the physical field so anonymous containers participate in the
// continuation path. Leave .name for the child when crossing one.
static Field *designated_field(Type *t) {
    Token *dot = tok;
    need(".");
    Token *name = ident();
    for (Field *f = t->fields; f; f = f->next) {
        if (f->name && !strcmp(f->name, name->s))
            return f;
        if (!f->name && member(f->type, name->s)) {
            tok = dot;
            return f;
        }
    }
    error(name, "no field named %s", name->s);
    return NULL;
}
// Each aggregate keeps its own next subobject. After .a[1]=2,3,4 the
// inner call consumes a[2] before returning to the field after a. Only
// the nearest explicit brace list can start a new designator.
static void contents(InitList *list, Type *t, int off, int braced, Node *pending) {
    int index = 0, max = 0;
    Field *f = t->fields;
    for (;;) {
        int designated = !pending && (is(".") || is("["));
        Selection *choice = NULL, *outer = NULL;
        Type *child;
        int pos;
        if (t->kind == ARRAY) {
            if (designated) {
                need("[");
                Node *subscript = expr(2);
                if (subscript->type->kind != INT)
                    error(subscript->at, "expected integer array designator");
                long k = integer_constant(subscript);
                if (k < 0 || k >= 100000000 / t->base->size)
                    error(subscript->at, "invalid array designator");
                index = k;
                need("]");
            }
            if ((t->len && index >= t->len) || index >= 100000000 / t->base->size)
                error(tok, "too many array initializers");
            child = t->base;
            pos = off + index++ * child->size;
            if (index > max)
                max = index;
        } else {
            if (designated)
                f = designated_field(t);
            if (!f || !f->type->size)
                error(tok, "invalid or excess record initializer");
            if (t->isunion) {
                choice = select_field(list, t, off, f);
                outer = list->choices;
                list->choices = choice->inside;
            }
            child = f->type;
            pos = off + f->offset;
            f = t->isunion ? NULL : f->next;
        }
        if (designated && (is(".") || is("["))) {
            if (!aggregate(child))
                error(tok, "designator requires an aggregate");
            contents(list, child, pos, 0, NULL);
        } else {
            if (designated)
                need("=");
            element(list, child, pos, pending);
        }
        if (choice) {
            choice->inside = list->choices;
            list->choices = outer;
        }
        pending = NULL;
        if (!is(","))
            break;
        if (!braced) {
            if (t->kind == ARRAY ? index >= t->len : !f || !f->type->size)
                break;
            char *next = tok->next->s;
            if (!strcmp(next, "}") || !strcmp(next, ".") || !strcmp(next, "["))
                break;
        }
        need(",");
        if (is("}"))
            break;
    }
    if (t->kind == ARRAY && !t->len) {
        t->len = max;
        t->size = max * t->base->size;
    }
}
static void initializer(InitList *list, Type *t, int off) {
    if (is("{") && string_initializer(t, tok->next)) {
        need("{");
        initializer(list, t, off);
        take(",");
        need("}");
        return;
    }
    if (string_initializer(t, tok)) {
        Token *start = tok;
        Symbol *s = atom()->sym;
        int len = s->type->len, width = t->base->size;
        if ((width != 1 || t->base->boolean || s->type->base->size != 1) &&
            !compatible(t->base, s->type->base))
            error(start, "wrong array type for string initializer");
        if (!t->len) {
            t->len = len;
            t->size = width * len;
        }
        if (len - 1 > t->len)
            error(start, "string too long");
        for (int j = 0; j < len && j < t->len; j++) {
            long v = 0;
            memcpy(&v, s->bytes + j * width, width);
            leaf(list, t->base, off + j * width, num(normalize(t->base, v), t->base));
        }
        return;
    }
    if (!take("{")) {
        if (t->kind == ARRAY)
            error(tok, "expected array initializer");
        leaf(list, t, off, convert(decay(expr(2)), t));
        return;
    }
    if (is("}"))
        error(tok, "empty initializer list");
    if (aggregate(t))
        contents(list, t, off, 1, NULL);
    else {
        initializer(list, t, off);
        take(",");
    }
    need("}");
}
static long address_expr(Node *n, Symbol **sym) {
    // A relocation names only the chosen object. Do not visit or retain
    // a symbol from the unselected arm of a constant conditional.
    if (n->op == COND)
        return address_expr(constant_truth(n->a) ? n->b : n->c, sym);
    // Only representation-preserving conversions can carry a relocation
    // unchanged. Evaluate narrowing and floating conversions numerically.
    if (n->op == CAST && n->type->size == 8 && n->a->type->size == 8 &&
        (n->a->type->kind == PTR || n->a->type->kind == INT))
        return address_expr(n->a, sym);
    if (n->op == '+' || n->op == '-') {
        unsigned long a = address_expr(n->a, sym);
        if (!*sym)
            return constant_expr(n);
        unsigned long b = constant_expr(n->b);
        return n->op == '+' ? a + b : a - b;
    }
    if (n->op == ADDR) {
        if (n->a->op == DEREF)
            return address_expr(n->a->a, sym);
        if (n->a->op != VAR || n->a->sym->local || n->a->sym->tls)
            error(n->at, "invalid static address");
        *sym = n->a->sym;
        return 0;
    }
    return constant_expr(n);
}
static void static_init(Symbol *s) {
    if (s->bytes)
        error(tok, "duplicate initializer");
    InitList list = {0};
    initializer(&list, s->type, 0);
    s->defined = 1;
    s->bytes = alloc(s->type->size);
    Reloc **cursor = &s->relocs;
    int previous = 0;
    for (Init *i = list.first; i; i = i->next) {
        if (i->offset < 0 || i->type->size > s->type->size - i->offset)
            error(tok, "invalid static initializer");
        // Maintain an ordered list of surviving addresses. A later write
        // can replace an address with data, another address or null.
        if (i->offset < previous)
            cursor = &s->relocs;
        previous = i->offset;
        while (*cursor && (*cursor)->offset + 8 <= i->offset)
            cursor = &(*cursor)->next;
        while (*cursor && (*cursor)->offset < i->offset + i->type->size)
            *cursor = (*cursor)->next;
        if (!i->value) {
            memset(s->bytes + i->offset, 0, i->type->size);
            continue;
        }
        if (i->type->is_complex) {
            store_complex(i->value, s->bytes + i->offset);
            continue;
        }
        if (extended(i->type)) {
            store_extended(i->value, s->bytes + i->offset);
            continue;
        }
        Symbol *sym = NULL;
        unsigned long v =
            i->type->kind == PTR ? address_expr(i->value, &sym) : constant_expr(i->value);
        if (i->type->size > 8)
            error(tok, "invalid static initializer");
        if (sym) {
            if (i->type->size != 8)
                error(tok, "invalid address size");
            Reloc *r = alloc(sizeof(Reloc));
            r->offset = i->offset;
            r->addend = v;
            r->sym = sym;
            r->next = *cursor;
            *cursor = r;
        } else {
            if (i->type->bits) {
                unsigned long old = 0;
                for (int j = 0; j < i->type->size; j++)
                    old |= (unsigned long)(unsigned char)s->bytes[i->offset + j] << (8 * j);
                unsigned long mask = field_mask(i->type);
                v = (old & ~mask) | ((v << i->type->shift) & mask);
            }
            for (int j = 0; j < i->type->size; j++)
                s->bytes[i->offset + j] = v >> (8 * j);
        }
    }
}
static Node *auto_init(Symbol *s) {
    InitList list = {0};
    Type *t = s->type;
    int braces = is("{");
    initializer(&list, t, 0);
    if (!s->offset)
        s->offset = slot(fn, t->size, t->align);
    Node *x = node(BLOCK, tvoid, NULL, NULL);
    Node **tail = &x->a;
    if (t->kind == ARRAY || (braces && t->kind == RECORD)) {
        *tail = node(ZERO, t, var(s), NULL);
        tail = &(*tail)->next;
    }
    for (Init *i = list.first; i; i = i->next) {
        Node *dst = var(s);
        if (i->type != t || i->offset)
            dst = offset_node(dst, i->type, i->offset);
        *tail = node(i->value ? '=' : ZERO, i->type, dst, i->value);
        tail = &(*tail)->next;
    }
    return x;
}

static void alias_type(Token *name, Type *t) {
    Binding *old = lookup(name->s);
    if (old && old->level == depth && old->alias) {
        if (language_version < C11)
            error(name, "repeated typedef requires C11");
        if (variable_type(old->alias) || variable_type(t) || !match_types(old->alias, t, 1, 1))
            error(name, "conflicting typedef for %s", name->s);
        return;
    }
    bind(name)->alias = t;
}
// Lexical visibility ends at the closing brace. Objects and functions with
// linkage must still resolve to the same symbol on a later declaration.
static Symbol *linked_symbol(Token *name, Type *t, Specifiers *d) {
    int internal = d->internal, ext = d->ext, tls = d->tls;
    unsigned k = name_bucket(name->s);
    Binding *entry = linked[k];
    while (entry && strcmp(entry->name, name->s))
        entry = entry->chain;
    if (!entry) {
        entry = alloc(sizeof(Binding));
        entry->name = name->s;
        entry->sym = global(name->s, t);
        entry->sym->internal = internal;
        entry->sym->tls = tls;
        entry->chain = linked[k];
        linked[k] = entry;
    }
    Symbol *s = entry->sym;
    if (s->tls != tls || !same_declaration(s->type, t) ||
        (entry->visible && !same_declaration(entry->visible, t)))
        error(name, "conflicting declaration of %s", name->s);
    if (t->kind == FUNC && ((t->unspecified && is("{") && s->type->params) ||
                            (s->type->unspecified && !s->type->params && s->defined && t->params)))
        error(name, "empty parameter list in definition of %s conflicts with prototype", name->s);
    if ((internal && !s->internal) || (s->internal && !internal && !ext && t->kind != FUNC))
        error(name, "conflicting linkage of %s", name->s);
    Binding *b = lookup(name->s);
    // Linkage determines which object is named. Only a visible prior
    // declaration contributes to the type of expressions in this scope.
    Type *visible = t;
    if (b && b->sym == s)
        visible = composite(t, b->visible ? b->visible : s->type);
    if (!b || b->level != depth) {
        b = bind(name);
        b->sym = s;
    } else if (b->sym != s)
        error(name, "conflicting declaration of %s", name->s);
    entry->visible = entry->visible ? composite(visible, entry->visible) : visible;
    if (depth)
        b->visible = visible;
    else
        s->type = visible;
    if (t->kind != FUNC) {
        // Type compatibility ignores alignment. Keep the strongest valid
        // requirement even if an earlier declaration supplied the bound.
        if (d->has_alignment) {
            if ((s->alignment || s->defined) && s->alignment != t->align)
                error(name, "inconsistent alignment of %s", name->s);
            s->alignment = t->align;
        } else if (s->alignment && (!ext || is("=")))
            error(name, "missing alignment on definition of %s", name->s);
        if (s->alignment > s->type->align)
            s->type = aligned_type(s->type, s->alignment);
    }
    return s;
}
// Store a byte extent per dynamic dimension. Evaluate each bound once,
// including bounds used by both sizeof and later pointer arithmetic.
static int variable_type(Type *t) {
    for (; t && (t->kind == ARRAY || t->kind == PTR); t = t->base)
        if (t->bound)
            return 1;
    return 0;
}
static Node **extents(Node **tail, Type *t) {
    if (t->extent || (t->kind != ARRAY && t->kind != PTR))
        return tail;
    tail = extents(tail, t->base);
    if (!t->bound)
        return tail;
    Symbol *size = alloc(sizeof(Symbol));
    size->name = fmt("extent.%d", label());
    size->local = 1;
    size->type = tulong;
    size->offset = slot(fn, 8, 8);
    t->extent = size;
    Node *bytes = node('*', tulong, cast(t->bound, tulong), object_bytes(t->base));
    *tail = node('=', tulong, var(size), bytes);
    return &(*tail)->next;
}
static void function_specifiers(Specifiers *d, Type *t, Token *name) {
    if (d->no_return && (t->kind != FUNC || d->alias))
        error(name, "_Noreturn requires a function");
    if (d->inlined && (t->kind != FUNC || d->alias || !strcmp(name->s, "main")))
        error(name, "invalid inline declaration");
    if (t->kind == FUNC && (d->reg || d->automatic || d->tls || d->has_alignment))
        error(name, "invalid function storage class or alignment");
}
static int declaration_start(void) {
    return typename_start() || is("extern") || is("_Alignas") || is("typedef") || is("static") ||
           is("register") || is("auto") || is("inline") || is("_Thread_local") || is("_Noreturn");
}
static Node *declaration(int loop) {
    Specifiers d = {0};
    Type *base = declaration_type(&d);
    int internal = d.internal, ext = d.ext, alias = d.alias, align = d.align;
    Node *x = node(BLOCK, tvoid, NULL, NULL);
    if (loop && (internal || ext || alias || d.tls || is(";")))
        error(tok, "for declaration requires automatic objects");
    if (d.tls && !internal && !ext)
        error(tok, "block thread storage requires static or extern");
    if (d.tag && !d.alias && !d.inlined && !d.tls && !d.no_return && take(";"))
        return x;
    Node **tail = &x->a;
    do {
        Token *name = NULL;
        local_bound = ext ? FIXED_BOUND : BLOCK_BOUND;
        Type *t = aligned_type(declarator(base, &name), align);
        local_bound = 0;
        if (!name)
            error(tok, "expected name");
        function_specifiers(&d, t, name);
        if (loop && t->kind == FUNC)
            error(name, "function declaration in for initializer");
        int dynamic = variable_type(t);
        if (dynamic) {
            // A block static pointer can use a runtime stride. The pointer
            // has a fixed size, and its declaration introduces no linkage.
            if (ext || (internal && t->bound))
                error(name, "invalid storage for variably modified declaration");
            tail = extents(tail, t);
            if (alias || !t->bound) {
                // A typedef or pointer can introduce a runtime bound without
                // allocating array storage. Jumps must respect its scope too.
                Symbol *mark = alloc(sizeof(Symbol));
                mark->local = 1;
                mark->name = name->s;
                mark->type = t;
                mark->saved_stack = slot(fn, 8, 8);
                mark->outer_vla = vla;
                vla = mark;
                *tail = node(STACK_MARK, tvoid, NULL, NULL);
                (*tail)->sym = mark;
                tail = &(*tail)->next;
            }
        }
        if (alias) {
            alias_type(name, t);
        } else if (ext || t->kind == FUNC) {
            if (internal || is("="))
                error(name, "invalid block linkage declaration");
            Symbol *s = linked_symbol(name, t, &d);
            if (d.no_return)
                s->no_return = 1;
            if (d.inlined)
                s->inline_declaration = name;
        } else if (internal) {
            Type *element = t;
            while (element->kind == ARRAY)
                element = element->base;
            if (!element->ro)
                fn->inline_violation = name;
            Symbol *s = global(fmt(".Lstatic%d", label()), t);
            s->tls = d.tls;
            s->internal = s->defined = 1;
            bind(name)->sym = s;
            if (take("="))
                static_init(s);
            if (!t->size)
                error(name, "incomplete static local");
        } else {
            Symbol *s = bind_local(name, t, NULL);
            s->reg = d.reg;
            if (t->bound) {
                if (is("="))
                    error(tok, "variable length array cannot have an initializer");
                s->offset = slot(fn, 8, 8);
                s->saved_stack = slot(fn, 8, 8);
                s->outer_vla = vla;
                vla = s;
                *tail = node(STACK_ALLOC, tvoid, object_bytes(t), NULL);
                (*tail)->sym = s;
                tail = &(*tail)->next;
            } else if (take("=")) {
                *tail = auto_init(s);
                tail = &(*tail)->next;
            } else if (!s->offset)
                error(name, "incomplete object");
        }
    } while (take(","));
    need(";");
    return x;
}
typedef struct Target Target;
struct Target {
    Token *name;
    int id, defined;
    Symbol *scope;
    Node *jumps;
    Target *next;
};
static Target *targets;
static Node *switch_node;
static int goto_target(Token *name, Node *jump) {
    Target *p = targets;
    while (p && strcmp(p->name->s, name->s))
        p = p->next;
    if (!p) {
        p = alloc(sizeof(Target));
        p->name = name;
        p->id = label();
        p->next = targets;
        targets = p;
    }
    if (jump) {
        jump->sym = vla;
        jump->case_next = p->jumps;
        p->jumps = jump;
    } else {
        if (p->defined)
            error(name, "duplicate label");
        p->defined = 1;
        p->scope = vla;
    }
    return p->id;
}
static void assertion(void) {
    need("(");
    long value = integer_constant(expr(2));
    need(",");
    if (tok->kind != STR)
        error(tok, "expected assertion message");
    Token *message = tok;
    while (tok->kind == STR) {
        int n;
        if (*tok->s != '"')
            error(tok, "expected ordinary assertion message");
        decode(tok, 1, &n);
        tok = tok->next;
    }
    if (!value)
        error(message, "static assertion failed: %s", message->s);
    need(")");
    need(";");
}
static Node *controlled(void) {
    Symbol *entry = vla;
    // Each controlled statement has block scope, even without braces.
    // A compound statement manages its own enter/leave pair.
    int implicit = !is("{");
    if (implicit)
        enter();
    Node *body = statement(0);
    if (implicit)
        leave();
    if (vla != entry)
        error(tok, "variable array requires compound statement");
    return body;
}
// Order the dispatch table independently of the statement list. The label
// numbers break ties in source order for deterministic duplicate diagnostics.
static int signed_case(const void *a, const void *b) {
    Node *x = *(Node *const *)a, *y = *(Node *const *)b;
    if (x->val == y->val)
        return (x->label > y->label) - (x->label < y->label);
    return x->val > y->val ? 1 : -1;
}
static int unsigned_case(const void *a, const void *b) {
    Node *x = *(Node *const *)a, *y = *(Node *const *)b;
    if (x->val == y->val)
        return signed_case(a, b);
    return (unsigned long)x->val > (unsigned long)y->val ? 1 : -1;
}
static void order_cases(Node *s) {
    if (s->val < 2)
        return;
    s->cases = alloc(s->val * sizeof(Node *));
    int count = 0;
    for (Node *p = s->c; p; p = p->case_next)
        s->cases[count++] = p;
    qsort(s->cases, count, sizeof(Node *), s->a->type->uns ? unsigned_case : signed_case);
    for (int j = 1; j < count; ++j)
        if (s->cases[j]->val == s->cases[j - 1]->val)
            error(s->cases[j]->at, "duplicate case");
}
static Node *statement(int block_item) {
    if (block_item && take("_Static_assert")) {
        assertion();
        return node(BLOCK, tvoid, NULL, NULL);
    }
    if (take("goto")) {
        Node *n = node(JUMP, tvoid, NULL, NULL);
        n->label = goto_target(ident(), n);
        need(";");
        return n;
    }
    if (take("switch")) {
        enter();
        Node *old = switch_node;
        Symbol *old_break = break_vla, *old_switch = switch_vla;
        break_vla = switch_vla = vla;
        int prev = brk;
        Node *x = node(SWITCH, tvoid, test(), NULL);
        if (x->a->type->kind != INT)
            error(tok, "switch requires integer");
        x->a = cast(x->a, promote(x->a->type));
        switch_node = x;
        x->end = brk = label();
        x->b = controlled();
        order_cases(x);
        switch_node = old;
        break_vla = old_break;
        switch_vla = old_switch;
        brk = prev;
        leave();
        return x;
    }
    if (is("case") || is("default")) {
        if (!switch_node)
            error(tok, "label outside switch");
        if (switch_vla != vla)
            error(tok, "switch enters scope of variable length array");
        Node *n = node(LABEL, tvoid, NULL, NULL);
        n->label = label();
        if (take("case")) {
            n->val = normalize(switch_node->a->type, integer_constant(expr(2)));
            switch_node->val++;
            n->case_next = switch_node->c;
            switch_node->c = n;
        } else {
            need("default");
            if (switch_node->label)
                error(tok, "duplicate default");
            switch_node->label = n->label;
        }
        need(":");
        n->a = statement(0);
        return n;
    }
    if (tok->kind == IDENT && !strcmp(tok->next->s, ":")) {
        Node *n = node(LABEL, tvoid, NULL, NULL);
        n->label = goto_target(ident(), NULL);
        need(":");
        n->a = statement(0);
        return n;
    }

    if (take("{")) {
        enter();
        Node *x = block();
        leave();
        return x;
    }
    if (take("return")) {
        Type *t = fn->signature->base;
        Node *x = node(RET, t, NULL, NULL);
        if (!is(";")) {
            Node *value = decay(expr(1));
            if (t->kind == VOID && (!void_return || value->type->kind != VOID))
                error(tok, "return expression in void function");
            x->a = convert(value, t);
        } else if (t->kind != VOID)
            error(tok, "expected return value");
        need(";");
        return x;
    }
    if (take("if")) {
        enter();
        Node *x = node(IF, tvoid, test(), NULL);
        x->b = controlled();
        if (take("else"))
            x->c = controlled();
        leave();
        return x;
    }
    if (is("for") || is("while") || is("do")) {
        Node *x = node(LOOP, tvoid, NULL, NULL);
        int outer = brk, prev = cont;
        Symbol *entry = vla, *old_break = break_vla, *old_continue = continue_vla;
        x->end = brk = label();
        x->label = cont = label();
        enter();
        if (take("for")) {
            need("(");
            if (declaration_start())
                x->a = declaration(1);
            else if (!take(";")) {
                x->a = expr(1);
                need(";");
            }
            if (!take(";")) {
                x->b = scalar_condition(expr(1));
                need(";");
            }
            if (!take(")")) {
                x->c = expr(1);
                need(")");
            }
        } else if (take("while"))
            x->b = test();
        else {
            need("do");
            x->post = 1;
        }
        break_vla = continue_vla = vla;
        x->d = controlled();
        x->sym = unwind_to(vla, entry, tok);
        vla = entry;
        break_vla = old_break;
        continue_vla = old_continue;
        if (x->post) {
            need("while");
            x->b = test();
            need(";");
        }
        leave();
        brk = outer;
        cont = prev;
        return x;
    }
    if (is("break") || is("continue")) {
        Node *x = node(JUMP, tvoid, NULL, NULL);
        x->label = is("break") ? brk : cont;
        x->sym = unwind_to(vla, is("break") ? break_vla : continue_vla, tok);
        if (!x->label)
            error(tok, "invalid jump");
        tok = tok->next;
        need(";");
        return x;
    }
    if (declaration_start()) {
        if (!block_item)
            error(tok, "expected a statement before declaration");
        return declaration(0);
    }
    if (take(";"))
        return node(BLOCK, tvoid, NULL, NULL);
    Node *x = expr(1);
    need(";");
    return x;
}
static void init_types(Token *tokens) {
    tok = tokens;
    tags = NULL;
    names = NULL;
    memset(bindings, 0, sizeof bindings);
    globals = NULL;
    fn = NULL;
    tbool = type(INT, 1, 1);
    tbool->boolean = 1;
    tschar = type(INT, 1, 0);
    tschar->flavor = 1;
    tll = type(INT, 8, 0);
    tull = type(INT, 8, 1);
    tll->flavor = tull->flavor = 2;
    tdouble = type(REAL, 8, 0);
    tld = type(REAL, long_double64 ? 8 : 16, 0);
    tld->flavor = 3;
    tfloat = type(REAL, 4, 0);
    tcfloat = pair_type(tfloat);
    tcdouble = pair_type(tdouble);
    tcld = pair_type(tld);
    twide = long_double64 ? type(REAL, 16, 0) : tld;
    tint = type(INT, 4, 0);
    tuint = type(INT, 4, 1);
    tlong = type(INT, 8, 0);
    tulong = type(INT, 8, 1);
    tshort = type(INT, 2, 0);
    tushort = type(INT, 2, 1);
    tchar = type(INT, 1, 0);
    tuchar = type(INT, 1, 1);
    tvoid = type(VOID, 0, 0);
}
int pp_eval(Token *tokens) {
    init_types(tokens);
    tint = tlong;
    tuint = tulong;
    Node *n = expr(3);
    if (tok->kind)
        error(tok, "invalid conditional expression");
    return constant_expr(n) != 0;
}
// C17 identifier-list definitions get incoming promoted arguments.
// Bind the source type now so subsequent bounds and the body refer to
// the declared object. The prologue converts from its incoming value.
static void parameter_declarations(Param *params) {
    while (!is("{")) {
        Specifiers d = {0};
        Type *base = parameter_base(&d);
        do {
            Token *name = NULL;
            local_bound = PARAM_BOUND;
            Type *written = declarator(base, &name);
            local_bound = FIXED_BOUND;
            if (!name || written->kind == VOID)
                error(tok, "expected named parameter");
            Param *p = params;
            while (p && strcmp(p->name->s, name->s))
                p = p->next;
            if (!p || p->declared)
                error(name, "unknown or repeated parameter %s", name->s);
            p->declared = written;
            adjust_parameter(p, d.reg);
            p->type = default_argument(p->type);
        } while (take(","));
        need(";");
    }
    for (Param *p = params; p; p = p->next)
        if (!p->declared)
            error(p->name, "missing declaration of parameter %s", p->name->s);
}
Function *parse(Token *tokens) {
    init_types(tokens);
    memset(literals, 0, sizeof literals);
    reused = 0;
    memset(linked, 0, sizeof linked);
    Function *result = NULL, **tail = &result;
    while (tok->kind) {
        if (take("_Static_assert")) {
            assertion();
            continue;
        }
        Specifiers d = {0};
        Type *base = declaration_type(&d);
        int ext = d.ext, alias = d.alias, align = d.align;
        if (d.reg || d.automatic)
            error(tok, "invalid storage class at file scope");
        if (d.tag && !d.alias && !d.inlined && !d.tls && !d.no_return && take(";"))
            continue;
        int definition = 0, declarators = 0;
        do {
            declarators++;
            Token *name = NULL;
            Type *t = aligned_type(declarator(base, &name), align);
            if (!name)
                error(tok, "expected identifier");
            function_specifiers(&d, t, name);
            Param *legacy = t->kind == FUNC && t->unspecified ? t->params : NULL;
            if (legacy) {
                if (alias)
                    error(name, "typedef cannot have an identifier list");
                t->params = NULL;
            }
            if (alias) {
                alias_type(name, t);
                continue;
            }
            if (t->kind == VOID)
                error(name, "object has void type");
            Symbol *s = linked_symbol(name, t, &d);
            if (t->kind != FUNC) {
                if (!ext) {
                    s->defined = 1;
                    if (!t->size && !s->tentative)
                        s->tentative = name;
                }
                if (take("="))
                    static_init(s);
                continue;
            }
            if (d.no_return)
                s->no_return = 1;
            if (d.inlined)
                s->inline_declaration = name;
            if (ext || !d.inlined)
                s->external_definition = 1;
            if (legacy) {
                enter();
                parameter_declarations(legacy);
                t->params = legacy;
                if (!same_declaration(s->type, t))
                    error(name, "parameter declarations conflict with prototype of %s", name->s);
            }
            if (!take("{"))
                continue;
            if (t == base || declarators != 1)
                error(name, "expected a single function declarator in definition");
            if (s->defined)
                error(name, "function redefinition");
            // The function symbol has its composite prototype. Parameter
            // objects in the body use the definition's own declarators.
            if (legacy && s->type->unspecified)
                s->type = t;
            s->defined = definition = 1;
            fn = alloc(sizeof(Function));
            fn->sym = s;
            // Later compatible declarations can refine the public symbol
            // without changing the typed body or its return instructions.
            fn->signature = s->type;
            fn->name = s->name;
            *tail = fn;
            tail = &fn->next;
            if (!legacy)
                enter_parameters(t);
            Symbol **param = &fn->params;
            Node *prologue = NULL, **next = &prologue;
            for (Param *p = legacy ? legacy : t->params; p; p = p->next) {
                for (Type *q = p->declared; q && (q->kind == PTR || q->kind == ARRAY); q = q->base)
                    if (q->star)
                        error(tok, "[*] only allowed in a prototype");
                if (legacy) {
                    Symbol *object = place_local(p->name, p->symbol->type, p->symbol);
                    if (object->type != p->type) {
                        *param = place_local(p->name, p->type, NULL);
                        *next = node('=', object->type, var(object),
                                     convert(var(*param), object->type));
                        next = &(*next)->next;
                    } else
                        *param = object;
                } else
                    *param = place_local(p->name, p->type, p->symbol);
                param = &(*param)->param;
            }
            // Identifier-list order may differ from declaration order.
            // All incoming conversions precede evaluation of VLA bounds.
            for (Param *p = legacy ? legacy : t->params; p; p = p->next)
                next = extents(next, p->declared);
            targets = NULL;
            func_name = NULL;
            fn->body = block();
            if (prologue) {
                *next = fn->body->a;
                fn->body->a = prologue;
            }
            for (Target *p = targets; p; p = p->next) {
                if (!p->defined)
                    error(p->name, "undefined label %s", p->name->s);
                for (Node *jump = p->jumps; jump; jump = jump->case_next)
                    jump->sym = unwind_to(jump->sym, p->scope, jump->at);
            }
            leave();
            fn = NULL;
            break;
        } while (take(","));
        if (!definition)
            need(";");
    }
    // A later declaration can turn an inline definition into the TU's
    // external definition. Delay the decision until all declarations are
    // visible. IronC always calls the external copy when one is required.
    for (Symbol *s = globals; s; s = s->next)
        if (s->inline_declaration && !s->internal && !s->defined)
            error(s->inline_declaration, "inline function missing its definition");
    Function **link = &result;
    while (*link) {
        Function *f = *link;
        Symbol *s = f->sym;
        if (!s->internal && !s->external_definition) {
            if (f->inline_violation)
                error(f->inline_violation,
                      "internal linkage or mutable static object in inline definition");
            s->defined = 0;
            *link = f->next;
        } else
            link = &f->next;
    }
    // At end of translation unit a tentative incomplete array has one
    // zero-initialized element. Other incomplete definitions are invalid.
    for (Symbol *s = globals; s; s = s->next) {
        if (s->internal && s->owner && !s->owner->defined)
            s->defined = 0;
        if (!s->defined || s->type->kind == FUNC || s->type->size)
            continue;
        if (s->type->kind != ARRAY || s->internal || s->bytes)
            error(s->tentative ? s->tentative : tok, "incomplete definition of %s", s->name);
        s->type = aligned_type(array(s->type->base, 1), s->alignment);
    }
    if (report && reused)
        fprintf(stderr, "pooled %d repeated string literals\n", reused);
    return result;
}
