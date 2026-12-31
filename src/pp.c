#define _XOPEN_SOURCE 700
#include "iron.h"
#include <time.h>

typedef struct Macro Macro;
typedef struct Hide Hide;
struct Hide {
    Macro *macro;
    Hide *next;
};
struct Macro {
    char *name;
    Token *params, *body;
    int function, variadic, count;
    Macro *next;
};
static Macro *macros[NAME_BUCKETS];
typedef struct Once Once;
struct Once {
    char *path;
    Once *next;
};
static Once *once[NAME_BUCKETS];
static int have_once;
static char *current_path;
enum { QUOTED, USER_DIR, SYSTEM_DIR, DEFAULT_DIR };
typedef struct {
    char *items[128];
    int count;
} Options;
static Options dirs[DEFAULT_DIR], defs, forced, macro_files;
static int no_stdinc, remove_def[128];
static Token *expand(Token *list);
static int same(Token *t, char *s) {
    return t && !strcmp(t->s, s);
}
static Token *copy(Token *t) {
    Token *c = alloc(sizeof(Token));
    *c = *t;
    c->next = NULL;
    return c;
}
static Token *range(Token *t, Token *stop) {
    Token root = {0};
    Token *tail = &root;
    for (; t != stop; t = t->next)
        tail = tail->next = copy(t);
    return root.next;
}
static Token *append(Token *tail, Token *list) {
    tail->next = list;
    while (tail->next)
        tail = tail->next;
    return tail;
}
static Macro *find(char *s) {
    for (Macro *m = macros[name_bucket(s)]; m; m = m->next)
        if (!strcmp(m->name, s))
            return m;
    return NULL;
}
static int is_defined(char *s) {
    return find(s) || !strcmp(s, "__FILE__") || !strcmp(s, "__LINE__");
}
static int reserved_macro(Token *name) {
    return same(name, "__FILE__") || same(name, "__LINE__") || same(name, "__DATE__") ||
           same(name, "__TIME__") || same(name, "__STDC__") || same(name, "__STDC_VERSION__") ||
           same(name, "__STDC_HOSTED__");
}
static char *filename_literal(char *name) {
    char *text = alloc(4 * strlen(name) + 3);
    char *q = text;
    *q++ = '"';
    for (unsigned char *p = (unsigned char *)name; *p; ++p) {
        if (*p < 32 || *p == 127) {
            *q++ = '\\';
            *q++ = '0' + (*p >> 6);
            *q++ = '0' + ((*p >> 3) & 7);
            *q++ = '0' + (*p & 7);
        } else {
            if (*p == '"' || *p == '\\')
                *q++ = '\\';
            *q++ = *p;
        }
    }
    *q++ = '"';
    *q = 0;
    return text;
}
static void undefine(char *s) {
    Macro **p = &macros[name_bucket(s)];
    while (*p && strcmp((*p)->name, s))
        p = &(*p)->next;
    if (*p)
        *p = (*p)->next;
}
static int parameter(Macro *m, Token *t);
static int same_tokens(Token *a, Token *b, int spaces) {
    for (int first = 1; a && b; a = a->next, b = b->next, first = 0) {
        if (a->kind != b->kind || strcmp(spelling(a), spelling(b)))
            return 0;
        if (spaces && !first && a->space != b->space)
            return 0;
    }
    return !a && !b;
}
static void define(Token *at, Token *t, int command) {
    if (!t || t->kind != IDENT)
        error(at, "missing macro name");
    Macro *m = alloc(sizeof(Macro));
    m->name = t->s;
    t = t->next;
    if (same(t, "(") && !t->space) {
        m->function = 1;
        t = t->next;
        Token **p = &m->params;
        while (!same(t, ")")) {
            if (!t || (t->kind != IDENT && !same(t, "...")))
                error(at, "invalid macro parameter");
            if (same(t, "__VA_ARGS__") || parameter(m, t) >= 0)
                error(t, "invalid or duplicate macro parameter");
            *p = copy(t);
            m->count++;
            if (same(t, "...")) {
                m->variadic = 1;
                (*p)->s = "__VA_ARGS__";
            }
            t = t->next;
            p = &(*p)->next;
            if (same(t, ")"))
                break;
            if (!same(t, ",") || m->variadic)
                error(at, "expected ',' or ')'");
            t = t->next;
            if (same(t, ")"))
                error(t, "missing parameter after ','");
        }
        t = t->next;
    }
    m->body = t;
    for (; t; t = t->next) {
        if (same(t, "##") && (t == m->body || !t->next))
            error(t, "invalid token paste");
        if (m->function && same(t, "#") && parameter(m, t->next) < 0)
            error(t, "expected macro parameter after #");
        if (!m->variadic && same(t, "__VA_ARGS__"))
            error(t, "__VA_ARGS__ requires a variadic macro");
    }
    Macro *old = find(m->name);
    if (old && !command) {
        // The whitespace between replacement tokens matters for a
        // later stringification. Its amount and leading space do not.
        if (old->function != m->function || old->variadic != m->variadic ||
            !same_tokens(old->params, m->params, 0) || !same_tokens(old->body, m->body, 1))
            error(at, "incompatible redefinition of macro %s", m->name);
        return;
    }
    if (old)
        undefine(m->name);
    unsigned index = name_bucket(m->name);
    m->next = macros[index];
    macros[index] = m;
}
static int parameter(Macro *m, Token *t) {
    int i = 0;
    for (Token *p = m->params; p; p = p->next) {
        if (same(t, p->s))
            return i;
        i++;
    }
    return -1;
}
static Token *stringify(Token *at, Token *arg) {
    int n = 3;
    for (Token *t = arg; t; t = t->next)
        n += 2 * strlen(spelling(t)) + 1;
    char *buf = alloc(n), *q = buf;
    *q++ = '"';
    for (Token *t = arg; t; t = t->next) {
        if (t != arg && (t->space || t->bol))
            *q++ = ' ';
        for (char *p = spelling(t); *p; p++) {
            if (*p == '"' || *p == '\\')
                *q++ = '\\';
            *q++ = *p;
        }
    }
    *q = '"';
    Token *r = copy(at);
    r->kind = STR;
    r->s = buf;
    return r;
}
// Hide sets are immutable. All replacement tokens can share their
// invocation's suppressed macros until a nested call or paste splits them.
static int hidden(Hide *set, Macro *m) {
    for (; set; set = set->next)
        if (set->macro == m)
            return 1;
    return 0;
}
static Hide *suppress(Hide *set, Macro *m) {
    Hide *h = alloc(sizeof(Hide));
    h->macro = m;
    h->next = set;
    return h;
}
static Hide *common_hide(Hide *a, Hide *b) {
    if (a == b)
        return a;
    if (!a || !b)
        return NULL;
    Hide *result = NULL;
    for (; a; a = a->next)
        if (hidden(b, a->macro))
            result = suppress(result, a->macro);
    return result;
}
static Hide *merge_hide(Hide *a, Hide *b) {
    if (!a || a == b)
        return b;
    for (; b; b = b->next)
        if (!hidden(a, b->macro))
            a = suppress(a, b->macro);
    return a;
}
static Token *substitute(Macro *m, Token *at, Token **after) {
    Hide *inherited = at->hide;
    Token **args = alloc(m->count * sizeof(Token *));
    if (m->function) {
        Token *a = (*after)->next;
        int j = 0;
        while (j < m->count) {
            Token *p = a;
            int depth = 0;
            while (p) {
                if (!depth &&
                    (same(p, ")") || (same(p, ",") && !(m->variadic && j == m->count - 1))))
                    break;
                if (same(p, "("))
                    depth++;
                if (same(p, ")"))
                    depth--;
                p = p->next;
            }
            if (!p)
                error(at, "unclosed macro invocation");
            args[j++] = range(a, p);
            a = p;
            if (same(p, ")"))
                break;
            if (j == m->count)
                error(at, "extra macro argument");
            a = p->next;
        }
        if (!same(a, ")") || j != m->count)
            error(at, "wrong argument count for %s", m->name);
        // A following parenthesis can come from the surrounding input.
        // Carry only suppressions active at both ends of this invocation.
        inherited = common_hide(inherited, a->hide);
        *after = a->next;
    }
    Hide *disabled = suppress(inherited, m);
    Token root = {0};
    Token *tail = &root;
    int paste = 0, empty = 0;
    for (Token *t = m->body; t; t = t->next) {
        if (same(t, "##")) {
            if (t == m->body || !t->next || paste)
                error(t, "invalid token paste");
            paste = 1;
            continue;
        }
        Token *part;
        int j = parameter(m, t);
        if (same(t, "#") && m->function) {
            t = t->next;
            j = parameter(m, t);
            if (j < 0)
                error(at, "expected macro parameter after #");
            part = stringify(at, args[j]);
        } else if (j >= 0) {
            part = range(args[j], NULL);
            if (!paste && !same(t->next, "##"))
                part = expand(part);
            if (part)
                part->space = t->space;
        } else
            part = copy(t);
        if (paste && !empty && part) {
            Token *p = tokenize(at->file, fmt("%s%s", spelling(tail), spelling(part)));
            if (!p->kind || p->next->kind)
                error(at, "invalid token paste");
            tail->s = p->s;
            tail->alternative = p->alternative;
            tail->kind = p->kind;
            tail->hide = common_hide(tail->hide, part->hide);
            part = part->next;
        }
        empty = !part && (!paste || empty);
        tail = append(tail, part);
        paste = 0;
    }
    for (Token *t = root.next; t; t = t->next) {
        Token *source = copy(t);
        t->origin = source;
        t->file = at->file;
        t->line = at->line;
        t->col = at->col;
        t->bol = 0;
        t->hide = merge_hide(t->hide, disabled);
    }
    if (root.next) {
        root.next->bol = at->bol;
        root.next->space = at->space;
    }
    tail->next = *after;
    return root.next;
}
// Register immediately at the pragma, before a recursive include can
// reopen the file. Logical names set by #line do not identify files.
static int included_once(char *path, int remember) {
    if (!have_once && !remember)
        return 0;
    char *absolute = realpath(path, NULL);
    char *key = absolute ? absolute : path;
    unsigned bucket = name_bucket(key);
    for (Once *p = once[bucket]; p; p = p->next)
        if (!strcmp(p->path, key)) {
            free(absolute);
            return 1;
        }
    if (remember) {
        Once *item = alloc(sizeof(Once));
        item->path = slice(key, strlen(key));
        item->next = once[bucket];
        once[bucket] = item;
        have_once = 1;
    }
    free(absolute);
    return 0;
}
static void pragma(Token *at, Token *args) {
    if (!args)
        return;
    if (same(args, "once") && !args->next) {
        included_once(current_path, 1);
        return;
    }
    if (same(args, "STDC") && args->next && args->next->next && !args->next->next->next) {
        Token *name = args->next, *setting = name->next;
        // FP_CONTRACT and CX_LIMITED_RANGE grant permission to simplify
        // operations. IronC keeps the separate operations in every mode.
        if ((same(setting, "ON") || same(setting, "OFF") || same(setting, "DEFAULT")) &&
            (same(name, "FP_CONTRACT") || same(name, "CX_LIMITED_RANGE") ||
             same(name, "FENV_ACCESS"))) {
            if (same(name, "FENV_ACCESS") && same(setting, "ON"))
                error(at, "floating environment access is unsupported");
            return;
        }
    }
    error(at, "unsupported pragma %s", args->s);
}
static Token *pragma_operator(Token *at) {
    if (!same(at->next, "("))
        error(at, "expected '(' after _Pragma");
    Token *arg = at->next->next, *end = arg;
    int depth = 0;
    for (; end; end = end->next) {
        if (same(end, ")") && !depth)
            break;
        depth += same(end, "(") - same(end, ")");
    }
    if (!end)
        error(at, "unterminated _Pragma");
    Token *literal = expand(range(arg, end));
    if (!literal || literal->kind != STR || literal->next)
        error(at, "_Pragma requires a single string literal");
    // C destringization removes the prefix, quotes, and only the
    // backslashes that protect another backslash or a double quote.
    char *p = strchr(literal->s, '"');
    if (!p || !p[1])
        error(at, "invalid _Pragma string");
    char *buf = alloc(strlen(p)), *q = buf;
    for (++p; p[1]; ++p) {
        if (*p == '\\' && (p[1] == '\\' || p[1] == '"'))
            ++p;
        *q++ = *p;
    }
    *q = 0;
    Token *tokens = tokenize(at->file, buf), *stop = tokens;
    while (stop->kind)
        stop = stop->next;
    pragma(at, range(tokens, stop));
    return end->next;
}
static Token *expand(Token *t) {
    Token root = {0};
    Token *tail = &root;
    while (t) {
        Token *next = t->next;
        Macro *m = t->kind == IDENT ? find(t->s) : NULL;
        if (m && !hidden(t->hide, m) && (!m->function || same(next, "("))) {
            t = substitute(m, t, &next);
            continue;
        }
        if (same(t, "_Pragma")) {
            t = pragma_operator(t);
            continue;
        }
        if (same(t, "__LINE__")) {
            t->kind = NUMBER;
            t->s = fmt("%d", t->line);
        }
        if (same(t, "__FILE__")) {
            t->kind = STR;
            t->s = filename_literal(t->file);
        }
        tail = tail->next = t;
        t = next;
    }
    tail->next = NULL;
    return root.next;
}

static int test_line(Token *at, Token *t) {
    Token root = {0};
    Token *tail = &root;
    while (t) {
        if (same(t, "defined")) {
            Token *r = copy(t);
            r->kind = NUMBER;
            t = t->next;
            int paren = same(t, "(");
            if (paren)
                t = t->next;
            if (!t || t->kind != IDENT)
                error(at, "expected macro name");
            r->s = is_defined(t->s) ? "1" : "0";
            t = t->next;
            if (paren) {
                if (!same(t, ")"))
                    error(at, "expected ')'");
                t = t->next;
            }
            tail = tail->next = r;
        } else {
            tail = tail->next = copy(t);
            t = t->next;
        }
    }
    root.next = expand(root.next);
    tail = &root;
    while (tail->next) {
        tail = tail->next;
        if (tail->kind == IDENT) {
            tail->kind = NUMBER;
            tail->s = "0";
        }
    }
    tail->next = copy(at);
    tail->next->kind = END;
    tail->next->s = "";
    return pp_eval(root.next);
}
// Keep first-use order and the actual search path. A #line directive
// changes diagnostics only. An alias that hits a once guard still matters
// to a build system because the alias can be retargeted independently.
static Dependency *paths[NAME_BUCKETS], **last_path;
static void dependency(char *path, int system) {
    if (!last_path)
        return;
    while (path[0] == '.' && path[1] == '/' && path[2] && path[2] != '/')
        path += 2;
    unsigned h = name_bucket(path);
    for (Dependency *d = paths[h]; d; d = d->chain) {
        if (!strcmp(d->path, path)) {
            if (!system)
                d->system = 0;
            return;
        }
    }
    Dependency *d = alloc(sizeof(Dependency));
    d->path = path;
    d->system = system;
    d->chain = paths[h];
    paths[h] = d;
    *last_path = d;
    last_path = &d->next;
}
static Token *process(Token *list, int depth, int system);
static Token *load_header(Token *at, char *name, int quote, int depth, char *physical,
                          int parent_system) {
    if (!*name)
        error(at, "empty include path");
    if (depth >= 100)
        error(at, "include nesting too deep");
    // Direct and forced includes share search order, dependency recording
    // and once guards. A forced name starts in the working directory.
    int absolute = *name == '/';
    int first = absolute || quote ? -1 : USER_DIR;
    int last = absolute ? -1 : no_stdinc ? SYSTEM_DIR : DEFAULT_DIR;
    for (int group = first; group <= last; group++) {
        int count = group < 0 || group == DEFAULT_DIR ? 1 : dirs[group].count;
        for (int i = 0; i < count; i++) {
            char *path;
            if (absolute)
                path = name;
            else {
                char *dir;
                if (group < 0) {
                    char *end = strrchr(physical, '/');
                    dir = end ? slice(physical, end - physical) : ".";
                } else
                    dir = group == DEFAULT_DIR ? IRON_HEADERS : dirs[group].items[i];
                path = fmt("%s/%s", dir, name);
            }
            FILE *f = fopen(path, "r");
            if (!f)
                continue;
            fclose(f);
            int system = !absolute && (group >= SYSTEM_DIR || (group < 0 && parent_system));
            dependency(path, system);
            if (included_once(path, 0))
                return NULL;
            Token *input = lex(path);
            for (Token *p = input; p; p = p->next)
                p->origin = at;
            return process(input, depth + 1, system);
        }
    }
    error(at, "header not found: %s", name);
}
static Token *include_file(Token *at, Token *args, int depth, char *physical, int parent_system) {
    Token *a = args && args->kind == HEADER_NAME ? args : expand(args);
    char *name = NULL;
    int quote = a && a->s[0] == '"';
    if (a && (a->kind == HEADER_NAME || (quote && a->kind == STR)) && !a->next)
        name = slice(a->s + 1, strlen(a->s) - 2);
    else if (same(a, "<")) {
        name = "";
        for (a = a->next; a && !same(a, ">"); a = a->next)
            name = fmt("%s%s%s", name, a->space ? " " : "", spelling(a));
        if (!a || a->next)
            error(at, "invalid #include");
    } else
        error(at, "expected include path");
    return load_header(at, name, quote, depth, physical, parent_system);
}
typedef struct IfState IfState;
struct IfState {
    int outer, done, other;
    IfState *prev;
};
static void remap(Token *t, int delta, char *logical) {
    if ((long)t->line + delta > 2147483647L)
        error(t, "logical line number exceeds 2147483647");
    t->line += delta;
    if (logical)
        t->file = logical;
}
static Token *process(Token *list, int depth, int system) {
    char *parent = current_path;
    current_path = list->file;
    Token root = {0};
    Token *tail = &root, *t = list;
    IfState *state = NULL;
    int active = 1, delta = 0;
    char *logical = NULL;
    while (t->kind) {
        Token *at = t;
        if (!(t->bol && same(t, "#"))) {
            Token *last = at;
            while (t->kind && !(t->bol && same(t, "#"))) {
                last = t;
                remap(t, delta, logical);
                t = t->next;
            }
            if (active) {
                // Ordinary text is consumed exactly once. Macro definitions
                // retain separate copies so they may be used repeatedly.
                last->next = NULL;
                tail = append(tail, expand(at));
            }
            continue;
        }
        t = t->next;
        if (!t->kind || t->bol)
            continue;
        Token *key = t;
        t = t->next;
        while (t->kind && !t->bol)
            t = t->next;
        int physical_line = at->line;
        char *physical = at->file;
        for (Token *p = at; p != t; p = p->next)
            remap(p, delta, logical);
        Token *arg = range(key->next, t);
        if (same(key, "if") || same(key, "ifdef") || same(key, "ifndef")) {
            IfState *frame = alloc(sizeof(IfState));
            frame->outer = active;
            frame->prev = state;
            state = frame;
            if (active && !arg)
                error(at, "missing condition");
            if (active) {
                if (same(key, "if"))
                    active = test_line(at, arg);
                else {
                    if (arg->kind != IDENT || arg->next)
                        error(arg, "expected one macro name");
                    active = is_defined(arg->s) != same(key, "ifndef");
                }
            }
            state->done = active;
        } else if (same(key, "elif") || same(key, "else")) {
            if (!state || state->other)
                error(at, "misplaced conditional directive");
            state->other = same(key, "else");
            if (state->outer && state->other && arg)
                error(arg, "extra tokens after #else");
            active = state->outer && !state->done && (state->other || test_line(at, arg));
            if (active)
                state->done = 1;
        } else if (same(key, "endif")) {
            if (!state)
                error(at, "unmatched #endif");
            if (state->outer && arg)
                error(arg, "extra tokens after #endif");
            active = state->outer;
            state = state->prev;
        } else if (active) {
            if ((same(key, "define") || same(key, "undef")) && reserved_macro(arg))
                error(arg, "cannot change predefined macro %s", arg->s);
            if (same(key, "line")) {
                arg = expand(arg);
                if (!arg || arg->kind != NUMBER)
                    error(at, "expected #line number");
                char *end;
                long n = strtol(arg->s, &end, 10);
                if (*end || n < 1 || n > 2147483647L)
                    error(at, "invalid line number");
                delta = n - physical_line - 1;
                if (arg->next) {
                    if (arg->next->kind != STR || arg->next->s[0] != '"' || arg->next->next)
                        error(at, "invalid #line filename");
                    int len;
                    logical = decode(arg->next, 1, &len);
                }
            } else if (same(key, "define"))
                define(at, arg, 0);
            else if (same(key, "undef")) {
                if (!arg || arg->kind != IDENT || arg->next)
                    error(at, "expected one macro name");
                undefine(arg->s);
            } else if (same(key, "include"))
                tail = append(tail, include_file(at, arg, depth, physical, system));
            else if (same(key, "pragma"))
                pragma(at, arg);
            else if (same(key, "error"))
                error(at, "#error %s", arg ? arg->s : "");
            else
                error(key, "unsupported directive %s", key->s);
        }
    }
    if (state)
        error(t, "unterminated conditional");
    if (!depth)
        tail->next = t;
    current_path = parent;
    return root.next;
}
int pp_option(char *s, int *index, int argc, char **argv) {
    Options *list;
    int len = 2;
    if (!strncmp(s, "-I", 2))
        list = &dirs[USER_DIR];
    else if (!strncmp(s, "-D", 2) || !strncmp(s, "-U", 2))
        list = &defs;
    else if (!strncmp(s, "-iquote", 7)) {
        len = 7;
        list = &dirs[QUOTED];
    } else if (!strncmp(s, "-isystem", 8)) {
        len = 8;
        list = &dirs[SYSTEM_DIR];
    } else if (!strcmp(s, "-include") || !strcmp(s, "-imacros")) {
        len = 8;
        list = s[2] == 'n' ? &forced : &macro_files;
    } else if (!strcmp(s, "-nostdinc")) {
        no_stdinc = 1;
        return 1;
    } else
        return 0;
    if (list->count == 128)
        fail("too many preprocessor options");
    char *arg = s + len;
    if (!*arg) {
        if (*index + 1 == argc)
            fail("missing option argument for %s", s);
        arg = argv[++*index];
    }
    if (!*arg || strchr(arg, '\n') || strchr(arg, '\r'))
        fail("invalid preprocessor argument");
    if (list == &defs)
        remove_def[list->count] = s[1] == 'U';
    list->items[list->count++] = arg;
    return 1;
}
static void builtin(char *s) {
    Token *t = tokenize("<command-line>", s);
    Token *end = t;
    while (end->kind)
        end = end->next;
    define(t, range(t, end), 1);
}
// Capture one UTC instant per driver invocation. Arena-backed macro
// bodies are recreated when each translation unit starts.
static void date_macros(void) {
    static int ready;
    static time_t stamp;
    if (!ready) {
        stamp = time(NULL);
        char *epoch = getenv("SOURCE_DATE_EPOCH");
        if (epoch) {
            stamp = 0;
            if (!*epoch)
                fail("empty SOURCE_DATE_EPOCH");
            while (*epoch) {
                if (*epoch < '0' || *epoch > '9')
                    fail("invalid SOURCE_DATE_EPOCH");
                stamp = 10 * stamp + (*epoch++ - '0');
                if (stamp > 253402300799L)
                    fail("SOURCE_DATE_EPOCH exceeds the year 9999");
            }
        }
        ready = 1;
    }
    struct tm *t = gmtime(&stamp);
    if (!t || t->tm_year < -1900 || t->tm_year > 8099)
        fail("cannot represent translation date");
    static char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                             "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    builtin(fmt("__DATE__ \"%s %2d %04d\"", months[t->tm_mon], t->tm_mday, 1900 + t->tm_year));
    builtin(fmt("__TIME__ \"%02d:%02d:%02d\"", t->tm_hour, t->tm_min, t->tm_sec));
}
Token *preprocess(char *file, Dependency **files) {
    last_path = files;
    if (files) {
        memset(paths, 0, sizeof paths);
        dependency(file, 0);
    }
    memset(macros, 0, sizeof macros);
    memset(once, 0, sizeof once);
    have_once = 0;
    date_macros();
    builtin("__IRONC__ 1");
    if (cx16)
        builtin("__IRON_CX16__ 1");
    builtin("__x86_64__ 1");
    builtin("__STDC__ 1");
    builtin(freestanding ? "__STDC_HOSTED__ 0" : "__STDC_HOSTED__ 1");
    if (language_version >= C11)
        builtin("__STDC_NO_THREADS__ 1");
    builtin("__LP64__ 1");
    if (darwin)
        builtin("__MACH__ 1");
    if (long_double64)
        builtin("__LONG_DOUBLE_64__ 1");
    builtin(fmt("__STDC_VERSION__ %dL", language_version));
    builtin(darwin ? "__APPLE__ 1" : "__linux__ 1");
    for (int j = 0; j < defs.count; j++) {
        char *s = defs.items[j], *p = strchr(s, '=');
        Token *name = tokenize("<command-line>", p ? slice(s, p - s) : s);
        if (name->kind != IDENT || reserved_macro(name))
            error(name, "invalid or reserved command-line macro name");
        if (remove_def[j]) {
            if (p || name->next->kind)
                error(name, "expected one macro name for -U");
            undefine(name->s);
        } else {
            if (name->next->kind) {
                Token *end = name->next;
                if (!same(end, "(") || end->space)
                    error(name, "invalid macro name for -D");
                while (end->kind && !same(end, ")"))
                    end = end->next;
                if (!end->kind || end->next->kind)
                    error(name, "invalid parameter list for -D");
            }
            builtin(p ? fmt("%s %s", slice(s, p - s), p + 1) : fmt("%s 1", s));
        }
    }
    Token root = {0};
    Token *tail = &root;
    if (macro_files.count || forced.count) {
        Token *at = tokenize("<command-line>", "#");
        for (int i = 0; i < macro_files.count; i++)
            load_header(at, macro_files.items[i], 1, 0, "", 0);
        for (int i = 0; i < forced.count; i++)
            tail = append(tail, load_header(at, forced.items[i], 1, 0, "", 0));
    }
    tail->next = process(lex(file), 0, 0);
    return root.next;
}
