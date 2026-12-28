#include "iron.h"
// Arithmetic is performed on unsigned bits, then normalized to target width.
long normalize(Type *t,unsigned long x) {
    if(t->boolean) return x!=0;
    if(t->size>=8 || !t->size) return x;
    int bits=t->size*8;
    unsigned long sign=1UL<<(bits-1);
    x&=sign*2-1;
    if(!t->uns && (x&sign)) x|=0UL-sign;
    return x;
}
int evaluate(int op,Type *from,long a,long b,long *result) {
    unsigned long x=a,y=b;
    int u=from && from->uns;
    if(op=='+') *result=x+y;
    else if(op=='-') *result=x-y;
    else if(op=='*') *result=x*y;
    else if(op=='/' || op=='%') {
        if(!b || (!u && x==(1UL<<63) && b==-1)) return 0;
        if(op=='/') *result=u?x/y:(unsigned long)(a/b);
        else *result=u?x%y:(unsigned long)(a%b);
    } else if(op==SHL || op==SHR) {
        if(y>=64) return 0;
        if(op==SHL) *result=x<<y;
        else *result=u?x>>y:(unsigned long)(a>>y);
    } else if(op=='|') *result=x|y;
    else if(op=='&') *result=x&y;
    else if(op=='^') *result=x^y;
    else if(op==EQ) *result=x==y;
    else if(op==NE) *result=x!=y;
    else if(op=='<') *result=u?x<y:a<b;
    else if(op=='>') *result=u?x>y:a>b;
    else if(op==LE) *result=u?x<=y:a<=b;
    else if(op==GE) *result=u?x>=y:a>=b;
    else if(op==CAST || op==MOVE) *result=a;
    else return 0;
    return 1;
}
long constant_expr(Node *x) {
    if(x->op==NUM) return normalize(x->type,x->val);
    if(!x->a) error(x->at,"constant expression required");
    long a=constant_expr(x->a);
    if(x->op==COND) return constant_expr(a?x->b:x->c);
    if(x->op==LAND) return a && constant_expr(x->b);
    if(x->op==LOR) return a || constant_expr(x->b);
    long b=x->b?constant_expr(x->b):0,r=0;
    if(!evaluate(x->op,x->a->type,a,b,&r)) error(x->at,"invalid constant expression");
    return normalize(x->type,r);
}
