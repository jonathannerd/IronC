#include "iron.h"

void fail(char *format, ...) {
    va_list ap;
    va_start(ap, format);
    fprintf(stderr, "ironc: ");
    vfprintf(stderr, format, ap);
    va_end(ap);
    fprintf(stderr, "\n");
    exit(1);
}
void error(Token *at, char *format, ...) {
    va_list ap;
    va_start(ap, format);
    fprintf(stderr, "%s:%d:%d: error: ", at->file, at->line, at->col);
    vfprintf(stderr, format, ap);
    va_end(ap);
    fprintf(stderr, "\n");
    for (Token *t = at->origin; t; t = t->origin)
        fprintf(stderr, "%s:%d:%d: note: expanded from here\n", t->file, t->line, t->col);
    exit(1);
}

// All translation-unit data has the same lifetime.
static char *pool;
static int left;
typedef struct Chunk Chunk;
struct Chunk {
    Chunk *prev;
    char *data;
};
static Chunk *chunks;
void mark_arena(ArenaMark *mark) {
    mark->chunk = chunks;
    mark->pool = pool;
    mark->left = left;
}
void rewind_arena(ArenaMark *mark) {
    while (chunks != mark->chunk) {
        Chunk *chunk = chunks;
        chunks = chunk->prev;
        free(chunk->data);
        free(chunk);
    }
    pool = mark->pool;
    left = mark->left;
    if (left)
        memset(pool, 0, left);
}
void release_arena(void) {
    ArenaMark start = {0};
    rewind_arena(&start);
}
unsigned name_bucket(char *s) {
    unsigned h = 0;
    while (*s)
        h = h * 31 + (unsigned char)*s++;
    return h % NAME_BUCKETS;
}
void *alloc(int n) {
    if (n < 0 || n > 268435456)
        fail("allocation size out of range");
    n = (n + 15) & -16;
    if (!n)
        n = 16;
    if (left < n) {
        left = n > 65536 ? n : 65536;
        pool = calloc(1, left);
        if (!pool)
            fail("out of memory");
        Chunk *chunk = malloc(sizeof(Chunk));
        if (!chunk)
            fail("out of memory");
        chunk->prev = chunks;
        chunk->data = pool;
        chunks = chunk;
    }
    void *p = pool;
    pool += n;
    left -= n;
    return p;
}
char *slice(char *s, int n) {
    char *r = alloc(n + 1);
    memcpy(r, s, n);
    return r;
}
char *fmt(char *format, ...) {
    va_list ap;
    va_start(ap, format);
    int n = vsnprintf(NULL, 0, format, ap);
    va_end(ap);
    char *s = alloc(n + 1);
    va_start(ap, format);
    vsnprintf(s, n + 1, format, ap);
    va_end(ap);
    return s;
}
static char *ops[] = {"<<=", ">>=", "...", "++", "--", "->", "==", "!=", "<=", ">=", "&&", "||",
                      "+=",  "-=",  "*=",  "/=", "%=", "|=", "&=", "^=", "<<", ">>", "##", NULL};

char *decode(Token *t, int *len) {
    char *p = t->s + 1, *r = alloc(strlen(p) + 1);
    int n = 0;
    while (p[1]) {
        int c = *p++;
        if (c == '\\') {
            c = *p++;
            if (c == 'n')
                c = '\n';
            else if (c == 't')
                c = '\t';
            else if (c == 'r')
                c = '\r';
            else if (c == 'b')
                c = '\b';
            else if (c == 'a')
                c = '\a';
            else if (c == 'f')
                c = '\f';
            else if (c == 'v')
                c = '\v';
            else if (c >= '0' && c <= '7') {
                c -= '0';
                for (int i = 1; i < 3 && *p >= '0' && *p <= '7'; i++)
                    c = c * 8 + *p++ - '0';
            } else if (c == 'x') {
                if (!isxdigit((unsigned char)*p))
                    error(t, "missing hex digit");
                c = 0;
                while (isxdigit((unsigned char)*p)) {
                    int d = tolower((unsigned char)*p++);
                    c = (c * 16 + (d >= 'a' ? d - 'a' + 10 : d - '0')) & 255;
                }
            } else if (!strchr("\\\"'?", c))
                error(t, "invalid escape");
        }
        r[n++] = c;
    }
    *len = n;
    return r;
}

Token *lex(char *name) {
    FILE *f = fopen(name, "rb");
    if (!f)
        fail("cannot open %s", name);
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    if (n < 0 || n > 16000000)
        fail("bad input size");
    rewind(f);
    char *p = alloc(n + 4);
    if (fread(p, 1, n, f) != (size_t)n)
        fail("read error");
    fclose(f);
    for (int i = 0; i < n; i++)
        if (!p[i])
            fail("%s: embedded NUL", name);
    return tokenize(name, p);
}
Token *tokenize(char *name, char *raw) {
    int n = strlen(raw);
    char *p = alloc(n + 4), *start = p;
    // Record physical line starts in the spliced buffer. Empty spliced
    // lines share one offset. Advancing through all of them preserves columns.
    int count = 1;
    for (int j = 0; j < n; j++)
        if (raw[j] == '\n')
            count++;
    int *begins = alloc(count * sizeof(int));
    int l = 0, k = 0;
    for (int j = 0; j <= n; j++) {
        if (raw[j] == '\\' && (raw[j + 1] == '\n' || (raw[j + 1] == '\r' && raw[j + 2] == '\n'))) {
            j += raw[j + 1] == '\n' ? 1 : 2;
            begins[++l] = k;
            continue;
        }
        p[k++] = raw[j];
        if (raw[j] == '\n')
            begins[++l] = k;
    }
    l = 0;
    Token head = {0};
    Token *last = &head;
    int line = 1, lastline = 0;
    char *end = p;
    for (;;) {
        if (*p == '\n') {
            line++;
            p++;
            continue;
        }
        if (isspace((unsigned char)*p)) {
            p++;
            continue;
        }
        if (!strncmp(p, "//", 2)) {
            while (*p && *p != '\n') {
                p++;
            }
            continue;
        }
        Token *t = alloc(sizeof(Token));
        t->file = name;
        while (l + 1 < count && begins[l + 1] <= p - start)
            l++;
        t->line = l + 1;
        t->col = (int)(p - start) - begins[l] + 1;
        t->space = p != end;
        t->bol = lastline != line;
        if (!strncmp(p, "/*", 2)) {
            p += 2;
            while (*p && strncmp(p, "*/", 2)) {
                if (*p++ == '\n') {
                    line++;
                }
            }
            if (!*p)
                error(t, "unterminated comment");
            p += 2;
            continue;
        }
        last = last->next = t;
        char *s = p;
        if (!*p) {
            t->s = "";
            return head.next;
        }
        if (isalpha((unsigned char)*p) || *p == '_') {
            t->kind = IDENT;
            while (isalnum((unsigned char)*p) || *p == '_')
                p++;
        } else if (isdigit((unsigned char)*p) || (*p == '.' && isdigit((unsigned char)p[1]))) {
            t->kind = NUMBER;
            while (isalnum((unsigned char)*p) || *p == '.') {
                if (strchr("eEpP", *p) && (p[1] == '-' || p[1] == '+'))
                    p++;
                p++;
            }
        } else if (*p == '"' || *p == '\'') {
            int quote = *p++;
            t->kind = quote == '"' ? STR : CHARACTER;
            while (*p && *p != quote && *p != '\n') {
                if (*p == '\\' && p[1])
                    p++;
                p++;
            }
            if (*p != quote)
                error(t, "unclosed literal");
            p++;
        } else {
            t->kind = PUNCT;
            int i = 0;
            while (ops[i] && strncmp(p, ops[i], strlen(ops[i])))
                i++;
            p += ops[i] ? strlen(ops[i]) : 1;
        }
        t->s = slice(s, p - s);
        lastline = line;
        end = p;
    }
}

int align_up(int n, int a) {
    if (n < 0 || n > 1000000000 || a <= 0)
        fail("object too large or incomplete");
    return (n + a - 1) / a * a;
}
