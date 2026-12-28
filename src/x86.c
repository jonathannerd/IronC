#include "iron.h"
void assembly(Function *f) {
    char *name=darwin?fmt("_%s",f->name):f->name;
    fprintf(out,".text\n.globl %s\n%s:\n",name,name);
    for(Inst *i=f->first;i;i=i->next)
        if(i->op==NUM) fprintf(out,"  movl $%ld, %%eax\n",i->val);
        else fprintf(out,"  ret\n");
    if(!darwin) fprintf(out,".section .note.GNU-stack,\"\",@progbits\n");
}
