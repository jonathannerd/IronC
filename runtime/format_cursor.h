#ifndef IRON_FORMAT_CURSOR_H
#define IRON_FORMAT_CURSOR_H
#include <wchar.h>
// Only conversion specifications are ASCII. Literal wide characters
// pass directly through to the result without a multibyte round trip.
typedef struct {
    const char *bytes;
    const wchar_t *wide;
} Cursor;
static int fmt_peek(Cursor *s) {
    return s->wide ? *s->wide : (unsigned char)*s->bytes;
}
static int fmt_take(Cursor *s) {
    return s->wide ? *s->wide++ : (unsigned char)*s->bytes++;
}
#endif
