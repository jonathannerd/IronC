#include "gumbo.h"
#include <stdio.h>
#include <string.h>

static int count(GumboNode *node, GumboTag tag) {
    if (node->type != GUMBO_NODE_ELEMENT)
        return 0;
    GumboVector *children = &node->v.element.children;
    int n = node->v.element.tag == tag;
    for (unsigned i = 0; i < children->length; i++)
        n += count(children->data[i], tag);
    return n;
}
static GumboNode *child(GumboNode *node, unsigned i) {
    if (node->type != GUMBO_NODE_ELEMENT || i >= node->v.element.children.length)
        return NULL;
    return node->v.element.children.data[i];
}
static void tree(GumboNode *n) {
    printf("(%d", n->type);
    if (n->type == GUMBO_NODE_ELEMENT || n->type == GUMBO_NODE_TEMPLATE) {
        GumboElement *el = &n->v.element;
        printf(":%d:%d", el->tag, el->tag_namespace);
        for (unsigned i = 0; i < el->attributes.length; i++) {
            GumboAttribute *a = el->attributes.data[i];
            printf(" %s=%s", a->name, a->value);
        }
        for (unsigned i = 0; i < el->children.length; i++)
            tree(el->children.data[i]);
    } else if (n->type != GUMBO_NODE_DOCUMENT)
        printf(":%s", n->v.text.text);
    putchar(')');
}
int main(int argc, char **argv) {
    if (argc > 1) {
        for (int i = 1; i < argc; i++) {
            GumboOutput *output = gumbo_parse(argv[i]);
            if (!output || !output->root)
                return 7;
            printf("%d/%d/%u ", output->status, output->document_error, output->errors.length);
            tree(output->root);
            putchar('\n');
            gumbo_destroy_output(output);
        }
        return 0;
    }
    GumboOutput *doc = gumbo_parse(
        "<!doctype html><title>IronC</title><p id='greeting'>A &amp; B</p><ul><li>one<li>two</ul>");
    if (!doc || !doc->root)
        return 1;
    GumboNode *html = doc->root;
    if (count(html, GUMBO_TAG_LI) != 2 || count(html, GUMBO_TAG_P) != 1)
        return 2;
    GumboNode *body = child(html, 1);
    if (!body || body->v.element.tag != GUMBO_TAG_BODY)
        return 3;
    GumboNode *p = child(body, 0);
    if (!p || p->v.element.tag != GUMBO_TAG_P)
        return 4;
    GumboAttribute *id = gumbo_get_attribute(&p->v.element.attributes, "id");
    GumboNode *text = child(p, 0);
    if (!id || strcmp(id->value, "greeting") || !text || text->type != GUMBO_NODE_TEXT)
        return 5;
    if (strcmp(text->v.text.text, "A & B"))
        return 6;
    printf("%s: %s (%d items)\n", id->value, text->v.text.text, count(html, GUMBO_TAG_LI));
    gumbo_destroy_output(doc);
    return 0;
}
