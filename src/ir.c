#include "iron.h"
static Inst *emit(Function *f,int op,Type *t) {
    Inst *i=alloc(sizeof(Inst));
    i->op=op; i->type=t;
    if(f->last) f->last->next=i; else f->first=i;
    f->last=i;
    return i;
}
void lower(Function *f) {
    Node *r=f->body;
    Inst *v=emit(f,NUM,r->a->type);
    v->dst=++f->slots; v->val=r->a->val;
    emit(f,RET,r->type)->x=v->dst;
}
void dump(Function *f) {
    fprintf(out,"func %s\nentry:\n",f->name);
    for(Inst *i=f->first;i;i=i->next)
        if(i->op==NUM) fprintf(out,"  v%d = i32 %ld\n",i->dst,i->val);
        else fprintf(out,"  ret v%d\n",i->x);
}
