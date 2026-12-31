#include "iron.h"

int language_version = C17;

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
    int capacity;
};
_Static_assert(sizeof(Chunk) % 16 == 0, "arena header must preserve payload alignment");
static Chunk *chunks;
void mark_arena(ArenaMark *mark) {
    mark->chunk = chunks;
    mark->pool = pool;
    mark->left = left;
}
void rewind_arena(ArenaMark *mark) {
    int used = mark->left - (chunks == mark->chunk ? left : 0);
    while (chunks != mark->chunk) {
        Chunk *chunk = chunks;
        chunks = chunk->prev;
        free(chunk);
    }
    pool = mark->pool;
    left = mark->left;
    if (used)
        memset(pool, 0, used);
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
        // A separate allocation for each link doubles the mapping count
        // under the Linux runtime. Store it in front of the aligned bytes.
        // Grow regular blocks geometrically. One large array must not
        // permanently raise the block size for subsequent small objects.
        int capacity = chunks ? chunks->capacity : 65536;
        if (chunks && capacity < 1048576 && n <= capacity)
            capacity *= 2;
        left = n > capacity ? n : capacity;
        Chunk *chunk = calloc(1, sizeof(Chunk) + left);
        if (!chunk)
            fail("out of memory");
        chunk->prev = chunks;
        chunk->capacity = capacity;
        pool = (char *)(chunk + 1);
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

// A numeric escape denotes one code unit. A source character or universal
// character name denotes a scalar that must be encoded in the final width.
static unsigned hex_digit(int c) {
    c = tolower((unsigned char)c);
    return c >= 'a' ? c - 'a' + 10 : c - '0';
}
static unsigned scalar(Token *t, char **cursor) {
    char *p = *cursor;
    unsigned a = (unsigned char)*p++;
    if (a < 128) {
        *cursor = p;
        return a;
    }
    if (a < 0xc2 || a > 0xf4)
        error(t, "invalid UTF-8 leading byte");
    int n = a < 0xe0 ? 1 : a < 0xf0 ? 2 : 3;
    unsigned c = a & (63 >> n);
    for (int j = 0; j < n; j++) {
        unsigned b = (unsigned char)*p++;
        if ((b & 0xc0) != 0x80)
            error(t, "invalid UTF-8 continuation");
        c = (c << 6) | (b & 63);
    }
    if ((n == 2 && c < 0x800) || (n == 3 && c < 0x10000))
        error(t, "overlong UTF-8 sequence");
    *cursor = p;
    return c;
}
static int write_unit(char *r, int width, unsigned c) {
    for (int j = 0; j < width; j++)
        r[j] = c >> (8 * j);
    return width;
}
static int encode_scalar(Token *t, char *r, int width, unsigned c) {
    if (c > 0x10ffff || (c >= 0xd800 && c < 0xe000))
        error(t, "invalid Unicode scalar");
    if (width == 2 && c >= 0x10000) {
        c -= 0x10000;
        write_unit(r, 2, 0xd800 + (c >> 10));
        write_unit(r + 2, 2, 0xdc00 + (c & 1023));
        return 4;
    }
    if (width > 1 || c < 128)
        return write_unit(r, width, c);
    int n = c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
    for (int j = n - 1; j > 0; j--) {
        r[j] = 0x80 | (c & 63);
        c >>= 6;
    }
    r[0] = (n == 2 ? 0xc0 : n == 3 ? 0xe0 : 0xf0) | c;
    return n;
}
// Consume a universal character name starting just after the backslash.
static unsigned universal(Token *t, char **cursor) {
    char *p = *cursor;
    int digits = *p++ == 'u' ? 4 : 8;
    unsigned c = 0;
    for (int j = 0; j < digits; j++) {
        if (!isxdigit((unsigned char)*p))
            error(t, "incomplete universal character name");
        c = c * 16 + hex_digit(*p++);
    }
    if (c < 0xa0 && c != 0x24 && c != 0x40 && c != 0x60)
        error(t, "invalid universal character name");
    *cursor = p;
    return c;
}
// C17 Annex D, including the additional noninitial-only ranges.
// Treat UTF-8 in the source and the equivalent universal name identically.
static int identifier_scalar(unsigned c, int initial) {
    static unsigned ranges[][2] = {
        {0xa8, 0xa8},     {0xaa, 0xaa},     {0xad, 0xad},     {0xaf, 0xaf},     {0xb2, 0xb5},
        {0xb7, 0xba},     {0xbc, 0xbe},     {0xc0, 0xd6},     {0xd8, 0xf6},     {0xf8, 0x167f},
        {0x1681, 0x180d}, {0x180f, 0x1fff}, {0x200b, 0x200d}, {0x202a, 0x202e}, {0x203f, 0x2040},
        {0x2054, 0x2054}, {0x2060, 0x218f}, {0x2460, 0x24ff}, {0x2776, 0x2793}, {0x2c00, 0x2dff},
        {0x2e80, 0x2fff}, {0x3004, 0x3007}, {0x3021, 0x302f}, {0x3031, 0xd7ff}, {0xf900, 0xfd3d},
        {0xfd40, 0xfdcf}, {0xfdf0, 0xfe44}, {0xfe47, 0xfffd}};
    if (c >= 0x10000)
        return c <= 0xefffd && (c & 0xffff) < 0xfffe;
    if (initial && ((c >= 0x300 && c <= 0x36f) || (c >= 0x1dc0 && c <= 0x1dff) ||
                    (c >= 0x20d0 && c <= 0x20ff) || (c >= 0xfe20 && c <= 0xfe2f)))
        return 0;
    for (unsigned i = 0; i < sizeof ranges / sizeof ranges[0]; i++) {
        if (c < ranges[i][0])
            return 0;
        if (c <= ranges[i][1])
            return 1;
    }
    return 0;
}
static int non_ascii(char *p) {
    return (unsigned char)*p >= 128 || (*p == '\\' && (p[1] == 'u' || p[1] == 'U'));
}
// Rewrite just the identifier in place. UTF-8 never needs more bytes than
// the original spelling. Keep the read cursor for physical source columns.
static char *identifier(Token *t, char *p) {
    char *start = p, *out = p;
    while (1) {
        if (non_ascii(p)) {
            unsigned c;
            if (*p == '\\') {
                p++;
                c = universal(t, &p);
            } else
                c = scalar(t, &p);
            if (!identifier_scalar(c, out == start))
                error(t, "invalid identifier character U+%04X", c);
            out += encode_scalar(t, out, 1, c);
        } else if (isalnum((unsigned char)*p) || *p == '_') {
            *out++ = *p++;
        } else
            break;
    }
    t->s = slice(start, out - start);
    return p;
}
char *decode(Token *t, int width, int *len) {
    char *p = t->s;
    if (*p != '"' && *p != '\'')
        p += p[1] == '8' ? 2 : 1;
    p++;
    char *r = alloc((strlen(p) + 1) * width);
    int n = 0;
    while (p[1]) {
        if (*p != '\\') {
            n += encode_scalar(t, r + n, width, scalar(t, &p));
            continue;
        }
        p++;
        unsigned c = (unsigned char)*p++;
        if (c == 'u' || c == 'U') {
            p--;
            c = universal(t, &p);
            n += encode_scalar(t, r + n, width, c);
            continue;
        }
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
                if (c > 0xfffffff)
                    error(t, "hex escape out of range");
                c = c * 16 + hex_digit(*p++);
            }
        } else if (!strchr("\\\"'?", c))
            error(t, "invalid escape");
        if ((width == 1 && c > 255) || (width == 2 && c > 65535))
            error(t, "escape out of range");
        n += write_unit(r + n, width, c);
    }
    *len = n;
    return r;
}

// The preprocessor needs the original digraph spelling for # and ##.
// The parser and directive recognizer always see the ordinary punctuator.
static char *digraphs[] = {"", "%:%:", "<:", ":>", "<%", "%>", "%:", NULL};
static char *primary[] = {"", "##", "[", "]", "{", "}", "#"};
char *spelling(Token *t) {
    return t->alternative ? digraphs[t->alternative] : t->s;
}
static int newline(char *p) {
    if (*p == '\r')
        return p[1] == '\n' ? 2 : 1;
    return *p == '\n';
}
static Token *scan(char *name, char *raw, int source);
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
    return scan(name, p, 1);
}
Token *tokenize(char *name, char *raw) {
    return scan(name, raw, 0);
}
static Token *scan(char *name, char *raw, int source) {
    int n = strlen(raw);
    char *p = alloc(n + 4), *start = p;
    // Record physical line starts in the spliced buffer. Empty spliced
    // lines share one offset. Advancing through all of them preserves columns.
    int count = 1;
    for (int j = 0; j < n; j++) {
        if (newline(raw + j)) {
            count++;
            j += newline(raw + j) - 1;
        }
    }
    int *begins = alloc(count * sizeof(int));
    int *columns = NULL;
    int l = 0, k = 0, first = 0;
    for (int j = 0; j <= n; j++) {
        int col = j - first + 1;
        char c = raw[j];
        if (source && c == '?' && raw[j + 1] == '?' && raw[j + 2]) {
            char *keys = "=/'()!<>-";
            char *match = strchr(keys, raw[j + 2]);
            if (match) {
                if (!columns)
                    columns = alloc((n + 1) * sizeof(int));
                c = "#\\^[]|{}~"[match - keys];
                j += 2;
            }
        }
        // Phase 1 runs before splicing, including inside comments and literals.
        if (c == '\\' && newline(raw + j + 1)) {
            j += newline(raw + j + 1);
            begins[++l] = k;
            first = j + 1;
            continue;
        }
        if (columns)
            columns[k] = col;
        if (c == '\n' || c == '\r') {
            j += newline(raw + j) - 1;
            p[k++] = '\n';
            begins[++l] = k;
            first = j + 1;
        } else
            p[k++] = c;
    }
    l = 0;
    Token head = {0};
    Token *last = &head;
    int line = 1, lastline = 0, directive = 0;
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
        t->col =
            columns && columns[p - start] ? columns[p - start] : (int)(p - start) - begins[l] + 1;
        t->space = p != end;
        t->bol = lastline != line;
        if (!strncmp(p, "/*", 2)) {
            p += 2;
            // A comment contributes a single space, even across physical
            // lines. Source positions still come from the line-start table.
            while (*p && strncmp(p, "*/", 2))
                p++;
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
        if (directive == 2 && !t->bol && (*p == '<' || *p == '"')) {
            // Direct #include operands are a single preprocessing token.
            // Keep spaces, punctuation and identifiers in the path verbatim.
            char close = *p++ == '<' ? '>' : '"';
            while (*p && *p != close && *p != '\n')
                p++;
            if (*p != close || p == s + 1)
                error(t, "invalid header name");
            p++;
            t->kind = HEADER_NAME;
            t->s = slice(s, p - s);
            directive = 0;
            lastline = line;
            end = p;
            continue;
        }
        if ((*p == 'L' || (language_version >= C11 && (*p == 'u' || *p == 'U'))) &&
            (p[1] == '"' || p[1] == '\''))
            p++;
        else if (language_version >= C11 && p[0] == 'u' && p[1] == '8' && p[2] == '"')
            p += 2;
        if (isalpha((unsigned char)*p) || *p == '_' || non_ascii(p)) {
            t->kind = IDENT;
            p = identifier(t, p);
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
            if (strchr("%<:", *p)) {
                for (int j = 1; digraphs[j]; j++) {
                    int len = strlen(digraphs[j]);
                    if (!strncmp(p, digraphs[j], len)) {
                        t->alternative = j;
                        t->s = primary[j];
                        p += len;
                        break;
                    }
                }
            }
            if (!t->alternative) {
                int i = 0;
                while (ops[i] && strncmp(p, ops[i], strlen(ops[i])))
                    i++;
                p += ops[i] ? strlen(ops[i]) : 1;
            }
        }
        if (!t->s)
            t->s = slice(s, p - s);
        if (source) {
            if (t->bol)
                directive = !strcmp(t->s, "#");
            else
                directive = directive == 1 && !strcmp(t->s, "include") ? 2 : 0;
        }
        lastline = line;
        end = p;
    }
}

int align_up(int n, int a) {
    if (n < 0 || n > 1000000000 || a <= 0)
        fail("object too large or incomplete");
    return (n + a - 1) / a * a;
}
