#include "iron.h"

void fail(char *format, ...) {
    va_list ap;
    va_start(ap,format);
    fprintf(stderr,"ironc: ");
    vfprintf(stderr,format,ap);
    va_end(ap);
    fprintf(stderr,"\n");
    exit(1);
}
void error(Token *at,char *format,...) {
    va_list ap;
    va_start(ap,format);
    fprintf(stderr,"%s:%d:%d: error: ",at->file,at->line,at->col);
    vfprintf(stderr,format,ap);
    va_end(ap);
    fprintf(stderr,"\n");
    exit(1);
}

// All translation-unit data has the same lifetime.
static char *pool;
static int left;
void *alloc(int n) {
    if (n<0 || n>268435456) fail("allocation size out of range");
    n=(n+15)&-16;
    if (!n) n=16;
    if (left<n) {
        left=n>65536?n:65536;
        pool=calloc(1,left);
        if (!pool) fail("out of memory");
    }
    void *p=pool;
    pool+=n;
    left-=n;
    return p;
}
char *slice(char *s,int n) {
    char *r=alloc(n+1);
    memcpy(r,s,n);
    return r;
}
char *fmt(char *format,...) {
    va_list ap;
    va_start(ap,format);
    int n=vsnprintf(NULL,0,format,ap);
    va_end(ap);
    char *s=alloc(n+1);
    va_start(ap,format);
    vsnprintf(s,n+1,format,ap);
    va_end(ap);
    return s;
}
Token *lex(char *name) {
    FILE *f=fopen(name,"rb");
    if (!f) fail("cannot open %s",name);
    fseek(f,0,SEEK_END);
    long n=ftell(f);
    if(n<0 || n>16000000) fail("bad input size");
    rewind(f);
    char *p=alloc(n+4);
    if (fread(p,1,n,f)!=(size_t)n) fail("read error");
    fclose(f);
    Token head={0};
    Token *last=&head;
    int line=1, col=1;
    for (;;) {
        if (*p=='\n') { line++; col=1; p++; continue; }
        if (isspace((unsigned char)*p)) { col++; p++; continue; }
        if (!strncmp(p,"//",2)) { while (*p && *p!='\n') { p++; col++; } continue; }
        Token *t=alloc(sizeof(Token));
        t->file=name; t->line=line; t->col=col;
        if (!strncmp(p,"/*",2)) {
            p+=2; col+=2;
            while (*p && strncmp(p,"*/",2)) {
                if (*p++=='\n') { line++; col=1; } else col++;
            }
            if (!*p) error(t,"unterminated comment");
            p+=2; col+=2; continue;
        }
        last=last->next=t;
        char *s=p;
        if (!*p) { t->s=""; return head.next; }
        if (isalpha((unsigned char)*p) || *p=='_') {
            t->kind=IDENT;
            while (isalnum((unsigned char)*p) || *p=='_') p++;
        } else if (isdigit((unsigned char)*p)) {
            t->kind=NUMBER;
            while (isdigit((unsigned char)*p)) p++;
        } else { t->kind=PUNCT; p++; }
        t->s=slice(s,p-s);
        col+=p-s;
    }
}
