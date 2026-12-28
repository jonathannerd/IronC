#include "iron.h"
static void line(char *s,...) {
    va_list ap;
    va_start(ap,s);
    vfprintf(out,s,ap);
    va_end(ap);
    fputc('\n',out);
}
static char *mangle(Symbol *s) { return darwin?fmt("_%s",s->name):s->name; }
static char *reg(int size) {
    if(size==1) return "%al";
    if(size==2) return "%ax";
    if(size==4) return "%eax";
    return "%rax";
}
static void widen(Type *t) {
    if(t->size==1) line("  mov%cbq %%al, %%rax",t->uns?'z':'s');
    if(t->size==2) line("  mov%cwq %%ax, %%rax",t->uns?'z':'s');
    if(t->size==4) line(t->uns?"  movl %%eax, %%eax":"  movslq %%eax, %%rax");
}
static char *gp[]={"%rdi","%rsi","%rdx","%rcx","%r8","%r9"};
static void call(Inst *i) {
    int stack=i->argc>6?i->argc-6:0;
    if(stack%2) line("  subq $8, %%rsp");
    for(int j=i->argc-1;j>=6;j--) line("  pushq -%d(%%rbp)",i->args[j]);
    for(int j=0;j<i->argc && j<6;j++) line("  movq -%d(%%rbp), %s",i->args[j],gp[j]);
    line("  xorl %%eax, %%eax");
    line("  call *-%d(%%rbp)",i->x);
    if(stack) line("  addq $%d, %%rsp",align_up(stack*8,16));
}
static void instruction(Inst *i) {
    int op=i->op;
    if(op==LABEL) { line("L%d:",i->yes); return; }
    if(op==JUMP) { line("  jmp L%d",i->yes); return; }
    if(i->x) line("  movq -%d(%%rbp), %%rax",i->x);
    if(i->y) line("  movq -%d(%%rbp), %%rcx",i->y);
    if(op==BR) {
        line("  testq %%rax, %%rax");
        line("  jne L%d",i->yes);
        line("  jmp L%d",i->no);
        return;
    }
    if(op==RET) { line("  leave"); line("  ret"); return; }
    int u=i->from && i->from->uns;
    if(op==NUM) line("  movabsq $%ld, %%rax",i->val);
    else if(op==ADDR) {
        Symbol *s=i->sym;
        if(s->local) line("  leaq -%d(%%rbp), %%rax",s->offset);
        else if(s->internal || s->defined) line("  leaq %s(%%rip), %%rax",mangle(s));
        else line("  movq %s@GOTPCREL(%%rip), %%rax",mangle(s));
    } else if(op==LOAD) line("  mov (%%rax), %s",reg(i->type->size));
    else if(op==STORE) {
        line("  xchgq %%rax, %%rcx");
        line("  mov %s, (%%rcx)",reg(i->type->size));
        return;
    } else if(op==CALL) call(i);
    else if(op=='+') line("  addq %%rcx, %%rax");
    else if(op=='-') line("  subq %%rcx, %%rax");
    else if(op=='*') line("  imulq %%rcx, %%rax");
    else if(op=='/' || op=='%') {
        line(u?"  xorq %%rdx, %%rdx":"  cqto");
        line(u?"  divq %%rcx":"  idivq %%rcx");
        if(op=='%') line("  movq %%rdx, %%rax");
    } else if(op=='&') line("  andq %%rcx, %%rax");
    else if(op=='|') line("  orq %%rcx, %%rax");
    else if(op=='^') line("  xorq %%rcx, %%rax");
    else if(op==SHL) line("  shlq %%cl, %%rax");
    else if(op==SHR) line(u?"  shrq %%cl, %%rax":"  sarq %%cl, %%rax");
    else if(op!=CAST && op!=MOVE) {
        char *cc=NULL;
        if(op==EQ) cc="e";
        if(op==NE) cc="ne";
        if(op=='<') cc=u?"b":"l";
        if(op=='>') cc=u?"a":"g";
        if(op==LE) cc=u?"be":"le";
        if(op==GE) cc=u?"ae":"ge";
        if(!cc) fail("unimplemented operation %d",op);
        line("  cmpq %%rcx, %%rax");
        line("  set%s %%al",cc);
        line("  movzbq %%al, %%rax");
    }
    widen(i->type);
    line("  movq %%rax, -%d(%%rbp)",i->dst);
}
void assembly(Function *f) {
    line(".data");
    for(Symbol *s=globals;s;s=s->next) {
        if(!s->defined || s->type->kind==FUNC) continue;
        if(!s->internal) line(".globl %s",mangle(s));
        line(".balign %d",s->type->align);
        line("%s:",mangle(s));
        if(s->bytes) {
            for(int j=0;j<s->type->size;j++) line("  .byte %d",(unsigned char)s->bytes[j]);
        } else line("  .zero %d",s->type->size);
    }
    line(".text");
    for(;f;f=f->next) {
        char *name=mangle(f->sym);
        if(!f->sym->internal) line(".globl %s",name);
        line("%s:",name);
        line("  pushq %%rbp");
        line("  movq %%rsp, %%rbp");
        line("  subq $%d, %%rsp",align_up(f->slots,16));
        int j=0;
        for(Symbol *p=f->params;p;p=p->param) {
            if(j<6) line("  movq %s, %%rax",gp[j]);
            else line("  movq %d(%%rbp), %%rax",16+(j-6)*8);
            line("  mov %s, -%d(%%rbp)",reg(p->type->size),p->offset);
            j++;
        }
        for(Inst *i=f->first;i;i=i->next) instruction(i);
    }
    if(!darwin) line(".section .note.GNU-stack,\"\",@progbits");
}
