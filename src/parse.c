#include "iron.h"
Type *tint;
static Token *tok;
static int take(char *s) {
    if(strcmp(tok->s,s)) return 0;
    tok=tok->next;
    return 1;
}
static void need(char *s) {
    if(!take(s)) error(tok,"expected '%s'",s);
}
Function *parse(Token *tokens) {
    tok=tokens;
    tint=alloc(sizeof(Type));
    tint->kind=INT; tint->size=4; tint->align=4;
    Function *fn=alloc(sizeof(Function));
    need("int");
    if(tok->kind!=IDENT) error(tok,"expected name");
    fn->name=tok->s; tok=tok->next;
    need("("); take("void"); need(")"); need("{"); need("return");
    if(tok->kind!=NUMBER) error(tok,"expected integer");
    Node *r=alloc(sizeof(Node)), *x=alloc(sizeof(Node));
    r->op=RET; r->type=tint; r->a=x;
    x->op=NUM; x->type=tint; x->at=tok; x->val=strtol(tok->s,NULL,10);
    tok=tok->next;
    need(";"); need("}");
    if(tok->kind) error(tok,"unexpected token '%s'",tok->s);
    fn->body=r;
    return fn;
}
